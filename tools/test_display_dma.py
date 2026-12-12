import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
ADAPTER_PATH = PROJECT / "components/display_dma/display_dma.c"
HEADER_PATH = PROJECT / "components/display_dma/include/display_staging.h"


class DisplayDmaContractTests(unittest.TestCase):
    def adapter(self):
        self.assertTrue(ADAPTER_PATH.exists(), "ESP display DMA adapter is missing")
        return ADAPTER_PATH.read_text(encoding="utf-8")

    def test_resident_capacity_is_exactly_one_twenty_line_rgb565_buffer(self):
        header = HEADER_PATH.read_text(encoding="utf-8")
        self.assertIn("DISPLAY_STAGING_CAPACITY (472u * 20u * 2u)", header)
        self.assertIn("DISPLAY_STAGING_CAPACITY == 18880u", header)

    def test_adapter_uses_static_internal_dma_storage_instead_of_heap(self):
        source = self.adapter()
        self.assertIn(
            "static uint8_t staging_storage[DISPLAY_STAGING_CAPACITY]", source
        )
        init = source.split("esp_err_t display_dma_init", 1)[1]
        self.assertNotIn("MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL", init)
        self.assertNotIn("heap_caps_free(staging_storage)", init)
        self.assertIn("display_staging_init(", init)
        self.assertIn("staging_storage", init)
        self.assertIn("esp_lv_adapter_set_draw_bitmap_callbacks", init)

    def test_lvgl_draw_buffer_is_twenty_rows_in_psram(self):
        source = self.adapter()
        self.assertIn("#define DISPLAY_DRAW_BUFFER_PIXELS (472u * 20u)", source)
        self.assertIn("static lv_disp_draw_buf_t draw_buffer", source)
        self.assertIn("DISPLAY_DRAW_BUFFER_PIXELS * 2u", source)
        self.assertIn("MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT", source)
        self.assertIn("lv_disp_draw_buf_init(", source)
        self.assertIn("disp->driver->draw_buf = &draw_buffer", source)

    def test_custom_flush_reuses_storage_and_calls_the_panel_once(self):
        draw = self.adapter().split("static esp_err_t draw_bitmap", 1)[1].split(
            "esp_err_t display_dma_init", 1
        )[0]
        self.assertIn("display_staging_copy(", draw)
        self.assertEqual(1, draw.count("esp_lcd_panel_draw_bitmap("))
        self.assertNotIn("heap_caps_malloc(", draw)
        self.assertNotIn("heap_caps_free(", draw)

    def test_acceptance_defaults_enable_periodic_logging_without_changing_normal_defaults(self):
        normal = (PROJECT / "sdkconfig.defaults").read_text(encoding="utf-8")
        acceptance_path = PROJECT / "sdkconfig.acceptance"
        self.assertTrue(acceptance_path.is_file(), "acceptance defaults are missing")
        self.assertNotIn("CONFIG_APP_HEAP_LOG_PERIODIC=y", normal)
        self.assertEqual(
            "CONFIG_APP_HEAP_LOG_PERIODIC=y\n",
            acceptance_path.read_text(encoding="utf-8"),
        )

    def test_periodic_heap_logging_is_opt_in_and_runs_every_thirty_seconds(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        kconfig = (PROJECT / "main/Kconfig.projbuild").read_text(encoding="utf-8")
        cmake = (PROJECT / "main/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('#include "diag_periodic.h"', main)
        self.assertIn("config APP_HEAP_LOG_PERIODIC", kconfig)
        config = kconfig.split("config APP_HEAP_LOG_PERIODIC", 1)[1]
        self.assertIn("default n", config)
        self.assertIn("#ifdef CONFIG_APP_HEAP_LOG_PERIODIC", main)
        periodic = main.split("#ifdef CONFIG_APP_HEAP_LOG_PERIODIC", 1)[1].split(
            "#endif", 1
        )[0]
        self.assertIn("static uint32_t last_heap_log_ms", periodic)
        self.assertIn(
            "diag_periodic_due(now_ms(), &last_heap_log_ms, 30000u)", main
        )
        self.assertIn('display_dma_log_memory("periodic")', main)
        unlock = main.index("unlock_runtime(NULL);", main.index("for (;;)"))
        call = main.index('display_dma_log_memory("periodic")')
        self.assertLess(unlock, call)
        self.assertIn("diag_periodic", cmake)

    def test_statistics_include_internal_and_psram_free_memory(self):
        source = self.adapter()
        self.assertIn(
            "heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)",
            source,
        )
        self.assertIn(
            "heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)",
            source,
        )
        self.assertIn("internal_free=%u psram_free=%u", source)

    def test_statistics_include_free_largest_and_historical_minimum_dma_memory(self):
        source = self.adapter()
        self.assertIn("heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)", source)
        self.assertIn("heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)", source)
        self.assertIn("heap_caps_get_minimum_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)", source)
        self.assertIn("free=%u largest=%u minimum=%u", source)

    def test_dma_statistics_cover_boot_softap_http_and_display_failures(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        wifi = (PROJECT / "components/esp_wifi_gateway/esp_wifi_gateway.c").read_text(
            encoding="utf-8"
        )
        http = (PROJECT / "components/esp_http_gateway/esp_http_gateway.c").read_text(
            encoding="utf-8"
        )
        adapter = self.adapter()
        self.assertIn('display_dma_log_memory("boot_before_staging")', main)
        self.assertIn('display_dma_log_memory("boot_after_staging")', main)
        self.assertIn('display_dma_log_memory("softap_started")', wifi)
        self.assertIn('display_dma_log_memory("softap_start_failed")', wifi)
        self.assertIn('display_dma_log_memory("provisioning_http_started")', http)
        self.assertIn('display_dma_log_memory("provisioning_http_start_failed")', http)
        self.assertIn('display_dma_log_memory("api_http_started")', http)
        self.assertIn('display_dma_log_memory("api_http_start_failed")', http)
        self.assertIn('display_dma_log_memory("display_draw_failed")', adapter)

    def test_display_initialization_reserves_dma_before_wireless_startup(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        display = main.index("bsp_knob_15_md50et_init(&handles)")
        nimble = main.index("nimble_transport_init(&ble_transport)")
        wifi = main.index("esp_wifi_gateway_init(&wifi_gateway")
        self.assertLess(display, nimble)
        self.assertLess(display, wifi)

    def test_firmware_registers_staging_after_bsp_without_blocking_the_runtime(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        bsp = main.index("bsp_knob_15_md50et_init(&handles)")
        self.assertIn("display_dma_init(handles.disp, handles.panel)", main[bsp:])
        init = main.index("display_dma_init(handles.disp, handles.panel)", bsp)
        loop = main.index("for (;;)", init)
        self.assertLess(bsp, init)
        self.assertLess(init, loop)
        staging_end = main.index('display_dma_log_memory("boot_after_staging")', init)
        self.assertNotIn("stop_after_error", main[init:staging_end])
        cmake = (PROJECT / "main/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("display_dma", cmake)

    def test_firmware_replaces_the_draw_buffer_while_holding_the_lvgl_lock(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        before = main.index('display_dma_log_memory("boot_before_staging")')
        section = main[before:main.index("ui_view_init", before)]
        self.assertIn("bsp_knob_15_md50et_lock(-1)", section)
        self.assertIn("display_dma_init(handles.disp, handles.panel)", section)
        self.assertIn("bsp_knob_15_md50et_unlock()", section)
        lock = section.index("bsp_knob_15_md50et_lock(-1)")
        init = section.index("display_dma_init(handles.disp, handles.panel)", lock)
        unlock = section.index("bsp_knob_15_md50et_unlock()", init)
        self.assertLess(lock, init)
        self.assertLess(init, unlock)
        self.assertNotIn("stop_after_error", section[init:unlock])

    def test_display_staging_tests_are_in_the_host_regression(self):
        runner = (PROJECT / "tests/host/run_tests.sh").read_text(encoding="utf-8")
        self.assertIn("test_display_staging.c", runner)
        self.assertIn("display_staging.c", runner)
        self.assertIn("test_display_dma.py", runner)


if __name__ == "__main__":
    unittest.main()
