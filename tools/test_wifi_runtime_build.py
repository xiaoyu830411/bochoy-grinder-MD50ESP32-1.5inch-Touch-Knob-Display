import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]


class WifiRuntimeBuildTest(unittest.TestCase):
    def test_main_derives_identity_from_mac_and_uses_hardware_random(self):
        source = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        self.assertIn("esp_read_mac", source)
        self.assertIn("ESP_MAC_WIFI_STA", source)
        self.assertIn("esp_random()", source)
        self.assertIn("app_runtime_init_network", source)

    def test_wifi_modules_are_target_dependencies(self):
        runtime_cmake = (PROJECT / "components/app_runtime/CMakeLists.txt").read_text()
        ui_cmake = (PROJECT / "components/ui_controller/CMakeLists.txt").read_text()
        self.assertIn("wifi_manager", runtime_cmake)
        self.assertIn("wifi_manager", ui_cmake)


if __name__ == "__main__":
    unittest.main()
