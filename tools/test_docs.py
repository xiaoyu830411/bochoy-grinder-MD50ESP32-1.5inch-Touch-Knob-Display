import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]


def document(name):
    path = PROJECT / name
    return path.read_text(encoding="utf-8") if path.is_file() else ""


class DocumentationTests(unittest.TestCase):
    def test_readme_has_linked_simplified_chinese_and_english_editions(self):
        chinese = document("README.md")
        english = document("README.en.md")
        self.assertIn("[English](README.en.md)", chinese)
        self.assertIn("[简体中文](README.md)", english)

    def test_readmes_include_a_copyable_ai_development_prompt(self):
        for name, heading, red_rule in (
            ("README.md", "## AI 开发辅助", "编译失败不算红"),
            ("README.en.md", "## AI-assisted development", "A compilation failure is not red"),
        ):
            with self.subTest(readme=name):
                source = document(name)
                self.assertIn(heading, source)
                self.assertIn("CLAUDE.md", source)
                self.assertIn("TDD", source)
                self.assertIn(red_rule, source)
                self.assertIn("docs/adr/", source)
                self.assertIn("NVS", source)
                self.assertIn("push", source)

    def test_readmes_describe_the_real_backend_and_explicit_demo_opt_in(self):
        for name, boundary in (
            ("README.md", "未经真机验证"),
            ("README.en.md", "not been verified on a real grinder"),
        ):
            with self.subTest(readme=name):
                source = document(name)
                self.assertIn("docs/hardware.md", source)
                self.assertIn("demo_device", source)
                self.assertIn("CONFIG_APP_USE_DEMO_DEVICE", source)
                self.assertIn(boundary, source)
                self.assertIn("NimBLE", source)

    def test_readmes_include_tested_build_commands_and_flash_backup_safety(self):
        for name in ("README.md", "README.en.md"):
            with self.subTest(readme=name):
                source = document(name)
                for required in (
                    "tests/host/run_tests.sh",
                    "idf.py build",
                    "read_flash",
                    "0x1000000",
                    "16,777,216",
                    "NVS",
                ):
                    self.assertIn(required, source)

    def test_hardware_guide_documents_the_reference_hardware_and_locked_stack(self):
        source = document("docs/hardware.md")
        for required in (
            "UEDX46460015-MD50ET",
            "ESP32-S3-R8",
            "16 MB",
            "8 MB",
            "CO5300",
            "CST820",
            "ESP-IDF 5.5.4",
            "BSP 1.0.3",
            "LVGL 8.4.0",
            "472×466",
            "466×466",
        ):
            with self.subTest(requirement=required):
                self.assertIn(required, source)

    def test_hardware_guide_uses_bsp_and_schematic_backed_pin_assignments(self):
        source = document("docs/hardware.md")
        for required in (
            "GPIO3",
            "GPIO1",
            "GPIO2",
            "GPIO4",
            "GPIO6",
            "GPIO5",
            "GPIO0",
            "bsp_knob_15_md50et_board.h",
            "UEDX46460015-MD50ET SCH.V2.0_00.png",
            "厂商顶层 README",
        ):
            with self.subTest(requirement=required):
                self.assertIn(required, source)

    def test_hardware_guide_maps_hardware_changes_to_source_modules(self):
        source = document("docs/hardware.md")
        for required in (
            "main/idf_component.yml",
            "main/main.c",
            "components/ui_view/",
            "components/input_mapper/",
            "sdkconfig.defaults.esp32s3",
            "partitions.csv",
            "components/grinder_device/include/grinder_device.h",
            "components/demo_device/",
            "components/app_runtime/",
            "components/actions/",
            "components/ui_controller/",
            "components/crystal_proto/",
        ):
            with self.subTest(module=required):
                self.assertIn(required, source)

    def test_hardware_guide_marks_real_ble_as_unverified_without_denying_it_exists(self):
        source = document("docs/hardware.md")
        for required in (
            "NimBLE Central",
            "真实 BLE",
            "未经真机验证",
            "网络永远不能",
            "无 OTA",
        ):
            with self.subTest(boundary=required):
                self.assertIn(required, source)
        self.assertNotIn("当前没有真实 NimBLE Central", source)
        self.assertNotIn("不支持真实 BLE 控机", source)
    def test_ble_docs_record_idle_gated_final_readback_and_reconnect_presentation(self):
        adr = document("docs/adr/0002-inherit-ios-ble-safety.md")
        for required in (
            "真实回 0 后",
            "3 秒回读窗口从此时开始",
            "6 秒",
            "每秒主动读取一次",
            "不设置刀盘调整总超时",
            "配对成功后自动返回主页",
            "正在自动重连",
            "退避等待",
            "独立 10 秒计时",
            "不重复计次",
            "GATT Server",
            "不开启广播",
            "已于 2026-12-08 完成模拟器对照验收",
            "连续 200 秒",
            "一次人为断开",
        ):
            with self.subTest(requirement=required):
                self.assertIn(required, adr)
        self.assertIn("**Parameter Adjustment**", document("CONTEXT.md"))
        plan = document("docs/PLAN.md")
        self.assertIn("模拟器联合验收已通过", plan)
        self.assertIn("回 0 后重新读取三项参数", plan)
        self.assertIn("连续 3 分钟", plan)
        self.assertIn("两次参数同步", plan)


if __name__ == "__main__":
    unittest.main()
