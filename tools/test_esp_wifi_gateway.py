import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SOURCE_PATH = PROJECT / "components/esp_wifi_gateway/esp_wifi_gateway.c"


class EspWifiGatewayTest(unittest.TestCase):
    def source(self):
        self.assertTrue(SOURCE_PATH.exists(), "ESP Wi-Fi gateway is missing")
        return SOURCE_PATH.read_text(encoding="utf-8")

    def test_softap_uses_the_fixed_private_address_and_wpa2(self):
        source = self.source()
        self.assertIn("IP4_ADDR(&ip, 192, 168, 8, 1)", source)
        self.assertIn("IP4_ADDR(&gateway, 192, 168, 8, 1)", source)
        self.assertIn("IP4_ADDR(&netmask, 255, 255, 255, 0)", source)
        self.assertIn("WIFI_AUTH_WPA2_PSK", source)
        self.assertIn("WIFI_AP_PASSWORD_LENGTH", source)

    def test_softap_cannot_downgrade_to_open_or_log_its_password(self):
        source = self.source()
        softap = source.split("static esp_err_t start_softap", 1)[1].split(
            "static esp_err_t stop_softap", 1)[0]
        self.assertNotIn("WIFI_AUTH_OPEN", softap)
        for line in source.splitlines():
            if "ESP_LOG" in line:
                self.assertNotIn("password", line.lower())
                self.assertNotIn("ap_password", line)

    def test_wifi_events_drive_the_transactional_model(self):
        source = self.source()
        self.assertIn("esp_wifi_set_storage(WIFI_STORAGE_RAM)", source)
        self.assertIn("wifi_manager_on_got_ip", source)
        self.assertIn("wifi_manager_on_connection_failed", source)
        self.assertIn("IP_EVENT_STA_GOT_IP", source)
        self.assertIn("WIFI_EVENT_STA_DISCONNECTED", source)

    def test_ram_storage_is_selected_after_wifi_driver_initialization(self):
        source = self.source()
        init = source.split("esp_err_t esp_wifi_gateway_init", 1)[1]
        self.assertLess(init.index("esp_wifi_init(&init_config)"),
                        init.index("esp_wifi_set_storage(WIFI_STORAGE_RAM)"))

    def test_process_applies_softap_and_sta_lifecycle(self):
        source = self.source()
        self.assertIn("provisioning_active", source)
        self.assertIn("WIFI_MODE_APSTA", source)
        self.assertIn("WIFI_MODE_STA", source)
        self.assertIn("esp_wifi_connect", source)
        self.assertIn("esp_wifi_disconnect", source)
        process = source.split("void esp_wifi_gateway_process", 1)[1]
        self.assertLess(process.index("if (gateway->intentional_disconnect || gateway->connect_pending)"),
                        process.index("if (gateway->sta_connected || gateway->sta_attempt_active)"))

    def test_softap_start_result_updates_ready_or_failed_visibility(self):
        process = self.source().split("void esp_wifi_gateway_process", 1)[1]
        start = process.index("const esp_err_t result = start_softap(gateway)")
        self.assertIn("wifi_manager_on_softap_started(gateway->manager)", process)
        self.assertIn("wifi_manager_on_softap_start_failed(gateway->manager)", process)
        success = process.index("wifi_manager_on_softap_started(gateway->manager)", start)
        failure = process.index(
            "wifi_manager_on_softap_start_failed(gateway->manager)", start
        )
        self.assertLess(start, success)
        self.assertLess(start, failure)
        self.assertIn("if (result == ESP_OK)", process[start:failure])
        self.assertIn("} else {", process[start:failure])

    def test_softap_latency_logs_request_begin_and_ap_start(self):
        source = self.source()
        self.assertIn("provisioning_requested_at", source)
        self.assertIn("softap_begin", source)
        self.assertIn("WIFI_EVENT_AP_START", source)
        self.assertIn("softap_ap_start", source)
        self.assertIn("elapsed_ms=%u", source)

    def test_wifi_callbacks_use_the_shared_runtime_lock(self):
        source = self.source()
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        self.assertIn("gateway->lock.lock(gateway->lock.context)", source)
        self.assertIn("gateway->lock.unlock(gateway->lock.context)", source)
        self.assertIn("xSemaphoreCreateMutex()", main)
        self.assertIn("esp_wifi_gateway_init(&wifi_gateway, &runtime->wifi, &gateway_lock)", main)
        self.assertIn("lock_runtime(NULL)", main)
        self.assertIn("unlock_runtime(NULL)", main)

    def test_intentional_disconnect_releases_the_lock_for_event_delivery(self):
        source = self.source()
        self.assertIn("static esp_err_t disconnect_sta", source)
        block = source.split("static esp_err_t disconnect_sta", 1)[1].split(
            "static void handle_disconnected", 1)[0]
        unlock = block.index("gateway->lock.unlock(gateway->lock.context)")
        disconnect = block.index("esp_wifi_disconnect()")
        lock = block.index("gateway->lock.lock(gateway->lock.context)")
        self.assertLess(unlock, disconnect)
        self.assertLess(disconnect, lock)

    def test_got_ip_requires_the_current_connection_or_an_established_sta(self):
        source = self.source()
        self.assertIn("WIFI_EVENT_STA_CONNECTED", source)
        got_ip = source.split("static void handle_got_ip", 1)[1].split(
            "static void network_event", 1
        )[0]
        self.assertIn("sta_connection_ready", got_ip)
        self.assertIn("sta_attempt_active", got_ip)
        self.assertIn("sta_connected", got_ip)
        disconnected = source.split("static void handle_disconnected", 1)[1].split(
            "static void handle_got_ip", 1
        )[0]
        self.assertIn("sta_connection_ready = false", disconnected)

    def test_scan_requests_use_one_nonblocking_hardware_operation(self):
        source = self.source()
        self.assertIn("esp_wifi_scan_start(NULL, false)", source)
        self.assertIn("WIFI_SCAN_REQUESTED", source)
        self.assertIn("scan_hw_active", source)
        process = source.split("void esp_wifi_gateway_process", 1)[1]
        request = process.index("manager->scan_state == WIFI_SCAN_REQUESTED")
        start = process.index("esp_wifi_scan_start(NULL, false)")
        self.assertIn("!gateway->scan_hw_active", process[request:start])
        self.assertLess(request, start)
        self.assertIn("wifi_manager_on_scan_started", process[start:])

    def test_scan_done_drains_records_and_converts_auth_without_logging_ssids(self):
        source = self.source()
        self.assertIn("WIFI_EVENT_SCAN_DONE", source)
        self.assertIn("static void handle_scan_done", source)
        done = source.split("static void handle_scan_done", 1)[1].split(
            "static void network_event", 1)[0]
        self.assertIn("esp_wifi_scan_get_ap_num", done)
        self.assertIn("esp_wifi_scan_get_ap_records", done)
        self.assertIn("free(records)", done)
        self.assertIn("wifi_manager_on_scan_done", done)
        self.assertIn("WIFI_AUTH_WEP", done)
        self.assertIn("WIFI_AUTH_WPA2_ENTERPRISE", done)
        self.assertIn("WIFI_AUTH_WPA2_PSK", done)
        self.assertIn("WIFI_AUTH_WPA3_PSK", done)
        self.assertIn("WIFI_AUTH_OPEN", done)
        for line in done.splitlines():
            if "ESP_LOG" in line:
                self.assertNotIn("ssid", line.lower())

    def test_stale_hardware_scans_are_drained_without_entering_a_new_session(self):
        source = self.source()
        self.assertIn("static void handle_scan_done", source)
        done = source.split("static void handle_scan_done", 1)[1].split(
            "static void network_event", 1)[0]
        self.assertIn("scan_hw_active = false", done)
        self.assertIn("manager->scan_state == WIFI_SCAN_IN_PROGRESS", done)
        self.assertIn("wifi_manager_on_scan_done", done)
        done_call = done.index("wifi_manager_on_scan_done")
        guard = done.index("manager->scan_state == WIFI_SCAN_IN_PROGRESS")
        self.assertLess(guard, done_call)
        process = source.split("void esp_wifi_gateway_process", 1)[1]
        self.assertIn("!gateway->scan_hw_active", process)

    def test_candidate_connection_waits_for_an_active_hardware_scan(self):
        process = self.source().split("void esp_wifi_gateway_process", 1)[1]
        self.assertIn("if (gateway->scan_hw_active)", process)
        wait = process.index("if (gateway->scan_hw_active)")
        connect = process.rindex("start_connection(gateway, credentials)")
        self.assertLess(wait, connect)

    def test_firmware_initializes_and_processes_the_wifi_adapter(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        cmake = (PROJECT / "main/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('#include "esp_wifi_gateway.h"', main)
        self.assertIn("esp_wifi_gateway_init(&wifi_gateway, &runtime->wifi, &gateway_lock)", main)
        self.assertIn("esp_wifi_gateway_process(&wifi_gateway, now_ms())", main)
        self.assertIn("esp_wifi_gateway", cmake)


if __name__ == "__main__":
    unittest.main()
