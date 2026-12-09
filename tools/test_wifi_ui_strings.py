import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
REQUIRED_KEYS = {
    "wifi.unconfigured",
    "wifi.guide.start",
    "wifi.guide.connect",
    "wifi.guide.open",
    "wifi.softap.starting",
    "wifi.softap.failed",
    "wifi.action.provision",
    "wifi.password",
    "wifi.provisioning.hint",
    "wifi.station.ssid",
    "wifi.setup.title",
    "wifi.station.password",
    "wifi.connected",
    "wifi.action.reprovision",
    "wifi.connecting",
    "wifi.failed",
    "wifi.reprovision.title",
    "wifi.reprovision.subtitle",
    "wifi.reprovision.hint",
    "info.ip.unavailable",
    "wifi.scan.rescan",
    "wifi.scan.scanning",
    "wifi.scan.failed",
    "wifi.scan.unsupported",
    "wifi.scan.open",
    "wifi.scan.empty",
}


class WifiUiStringsTest(unittest.TestCase):
    def test_runtime_language_packs_contain_all_wifi_states_in_both_languages(self):
        for language in ("zh", "en"):
            pack = (PROJECT / f"components/i18n/lang/{language}.txt").read_text(
                encoding="utf-8"
            )
            keys = {
                line.split("=", 1)[0]
                for line in pack.splitlines()
                if line and not line.startswith("#")
            }
            self.assertEqual(set(), REQUIRED_KEYS - keys, language)

    def test_wifi_controller_uses_fixed_setup_url_and_no_demo_addresses(self):
        source = (PROJECT / "components/ui_controller/ui_controller.c").read_text(
            encoding="utf-8"
        )
        self.assertIn("http://192.168.8.1", source)
        self.assertNotIn("192.168.4.1", source)
        self.assertNotIn("192.168.1.86", source)


if __name__ == "__main__":
    unittest.main()
