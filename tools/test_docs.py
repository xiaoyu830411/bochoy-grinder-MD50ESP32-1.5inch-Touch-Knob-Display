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

    def test_readmes_link_hardware_requirements_and_preserve_demo_boundary(self):
        for name, boundary in (
            ("README.md", "不能控制真实磨豆机"),
            ("README.en.md", "cannot control a real grinder"),
        ):
            with self.subTest(readme=name):
                source = document(name)
                self.assertIn("docs/hardware.md", source)
                self.assertIn("demo_device", source)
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

    def test_hardware_guide_does_not_claim_real_grinder_or_unverified_support(self):
        source = document("docs/hardware.md")
        for required in (
            "模拟磨豆机",
            "不能控制真实磨豆机",
            "不支持真实 BLE 控机",
            "未经真机验证",
            "供电电流",
            "无 OTA",
        ):
            with self.subTest(boundary=required):
                self.assertIn(required, source)


if __name__ == "__main__":
    unittest.main()
