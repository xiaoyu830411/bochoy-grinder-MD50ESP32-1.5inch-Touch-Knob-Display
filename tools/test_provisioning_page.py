import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SOURCE_PATH = PROJECT / "components/esp_http_gateway/esp_http_gateway.c"


class ProvisioningPageTest(unittest.TestCase):
    def source(self):
        return SOURCE_PATH.read_text(encoding="utf-8")

    def test_page_automatically_scans_once_and_offers_manual_rescan(self):
        source = self.source()
        self.assertIn("fetch('/scan',{method:method,cache:'no-store'})", source)
        self.assertIn("$('rescan').addEventListener('click',()=>scan('POST'))", source)
        self.assertIn("setTimeout(()=>scan('GET',true),700)", source)
        self.assertIn("scan('GET');", source)

    def test_network_buttons_fill_the_ssid_without_html_injection(self):
        source = self.source()
        self.assertIn("document.createElement('button')", source)
        self.assertIn("button.textContent=network.ssid", source)
        self.assertIn("$('ssid').value=network.ssid", source)
        self.assertIn("list.replaceChildren()", source)
        self.assertNotIn("innerHTML", source)

    def test_open_networks_allow_empty_passwords_and_unsupported_auths_are_marked(self):
        source = self.source()
        self.assertIn("network.auth==='open'", source)
        self.assertIn("$('password').value=''", source)
        self.assertIn("button.disabled=network.auth==='unsupported'", source)
        self.assertIn("labels.unsupported", source)

    def test_all_visible_scan_text_comes_from_runtime_i18n(self):
        source = self.source()
        for key in (
            "wifi.scan.rescan",
            "wifi.scan.scanning",
            "wifi.scan.failed",
            "wifi.scan.unsupported",
            "wifi.scan.open",
            "wifi.scan.empty",
        ):
            self.assertIn(f'"{key}"', source)
        self.assertIn("$('rescan').textContent=labels.rescan", source)
        self.assertIn("$('scan-status').textContent=labels.scanning", source)
        self.assertIn("$('scan-status').textContent=labels.scanFailed", source)


if __name__ == "__main__":
    unittest.main()
