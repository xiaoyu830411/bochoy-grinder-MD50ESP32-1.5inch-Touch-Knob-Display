import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]


def document(name):
    path = PROJECT / name
    return path.read_text(encoding="utf-8") if path.is_file() else ""


MIT_LICENSE = """MIT License

Copyright (c) 2026 Bochoy Grinder

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
"""


class DocumentationTests(unittest.TestCase):
    def test_root_license_is_standard_mit_with_project_copyright(self):
        self.assertMultiLineEqual(MIT_LICENSE, document("LICENSE"))

    def test_readmes_link_mit_and_preserve_third_party_license_boundaries(self):
        for name, heading, original_scope in (
            ("README.md", "## 许可证", "原创代码与文档"),
            ("README.en.md", "## License", "original code and documentation"),
        ):
            with self.subTest(readme=name):
                source = document(name)
                self.assertIn(heading, source)
                section = source.split(heading, 1)[1]
                self.assertIn("[MIT License](LICENSE)", section)
                self.assertIn(original_scope, section)
                for required in (
                    "SIL OFL 1.1",
                    "ISC",
                    "Unlicense OR CC0-1.0",
                    "tools/font_generator/assets/",
                    "components/ui_view/icons/",
                    "components/captive_dns/",
                ):
                    self.assertIn(required, section)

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

    def test_push_tool_usage_and_unverified_network_boundary_are_documented(self):
        for name in ("README.md", "README.en.md"):
            with self.subTest(readme=name):
                source = document(name)
                self.assertIn("tools/push_recipes.py --host", source)
                self.assertIn("bochoy-gw.local", source)
                self.assertIn("recipes.json", source)
        self.assertIn("2026-12-09 已完成一次实板配网", document("README.md"))
        self.assertIn("100 次只读状态请求", document("README.md"))
        self.assertIn("p95 = 288.258 ms", document("README.md"))
        self.assertIn("其余实板网络验收仍未完成", document("README.md"))
        self.assertIn(
            "One on-device provisioning transaction completed on 2026-12-09",
            document("README.en.md"),
        )
        self.assertIn("100 read-only status requests", document("README.en.md"))
        self.assertIn("p95 = 288.258 ms", document("README.en.md"))
        self.assertIn(
            "The remaining on-device network acceptance has not run",
            document("README.en.md"),
        )
        self.assertNotIn("HTTP、Wi-Fi 配网和 OTA 尚未实现", document("README.md"))
        self.assertNotIn(
            "HTTP, Wi-Fi provisioning, and OTA are not implemented",
            document("README.en.md"),
        )
        adr = document("docs/adr/0004-m3-network-provisioning-and-discovery.md")
        for required in (
            "2026-12-09 实板记录",
            "free=84743",
            "free=78499",
            "free=63311",
            "free=60795",
            "elapsed_ms=106",
            "100/100",
            "p95 = 288.258 ms",
            "最大 1224.789 ms",
            "30 分钟联合运行尚未执行",
        ):
            with self.subTest(requirement=required):
                self.assertIn(required, adr)
        api = document("docs/api.md")
        self.assertIn("tools/push_recipes.py --host", api)
        self.assertIn("不自动重试", api)

    def test_four_wifi_layout_fixes_are_recorded_as_user_accepted(self):
        for name in (
            "README.md",
            "README.en.md",
            "docs/adr/0004-m3-network-provisioning-and-discovery.md",
        ):
            with self.subTest(document=name):
                source = document(name)
                if name == "README.en.md":
                    self.assertIn(
                        "the user accepted four Wi-Fi layout fixes on device",
                        source,
                    )
                    self.assertIn("initial-guide last-line clipping", source)
                else:
                    self.assertIn(
                        "2026-12-09 用户已实板验收通过四项 Wi-Fi 布局",
                        source,
                    )
                    for required in (
                        "已连接状态居中",
                        "重新配网确认",
                        "热点信息",
                        "首次配网引导",
                    ):
                        self.assertIn(required, source)

    def test_m3_network_decisions_and_version_are_recorded(self):
        adr = document("docs/adr/0004-m3-network-provisioning-and-discovery.md")
        for required in (
            "192.168.8.1",
            "随机 8 位数字",
            "DNS",
            "302",
            "自动扫描",
            "非阻塞",
            "提交后保持 SoftAP",
            "失败时保留热点",
            "20 行",
            "10 分钟",
            "取得 IP 后才保存",
            "不自动开放 SoftAP",
            "64 KiB",
            "2 个并发",
            "10 秒",
            "413",
            "0xFCB0",
            "ADV_NONCONN_IND",
            "12 MB",
            "NVS",
            "espressif/mdns",
            "0.8",
            "当前发布版本 **0.9**",
            "未经真机验证",
        ):
            with self.subTest(requirement=required):
                self.assertIn(required, adr)
        api = document("docs/api.md")
        self.assertIn("0xFCB0", api)
        self.assertNotIn("随机 10 位数字", adr)
        self.assertIn('"firmware": "0.9"', api)
        self.assertNotIn('"firmware": "0.8"', api)
        self.assertNotIn('"firmware": "0.1.0"', api)
        context = document("CONTEXT.md")
        self.assertIn("**Provisioning Session**", context)
        self.assertIn("**Gateway Discovery**", context)
        plan = document("docs/PLAN.md")
        for required in ("192.168.8.1", "100 次", "p95 < 500 ms", "30 分钟"):
            with self.subTest(requirement=required):
                self.assertIn(required, plan)


if __name__ == "__main__":
    unittest.main()
