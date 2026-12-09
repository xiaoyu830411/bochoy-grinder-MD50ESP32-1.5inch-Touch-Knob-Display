import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SOURCE_PATH = PROJECT / "components/esp_mdns_gateway/esp_mdns_gateway.c"


class EspMdnsGatewayTest(unittest.TestCase):
    def source(self):
        self.assertTrue(SOURCE_PATH.exists(), "ESP mDNS gateway is missing")
        return SOURCE_PATH.read_text(encoding="utf-8")

    def test_mdns_dependency_is_pinned_to_an_idf_compatible_release(self):
        manifest = (PROJECT / "main/idf_component.yml").read_text(encoding="utf-8")
        lock = PROJECT / "dependencies.lock"
        self.assertIn("espressif/mdns: \"1.15.1\"", manifest)
        self.assertTrue(lock.exists())
        self.assertIn("espressif/mdns", lock.read_text(encoding="utf-8"))

    def test_service_uses_the_fixed_single_gateway_name_and_api_port(self):
        source = self.source()
        self.assertIn("mdns_init", source)
        self.assertIn('mdns_hostname_set("bochoy-gw")', source)
        self.assertIn("mdns_instance_name_set", source)
        self.assertIn('"_http", "_tcp", 8080', source)
        self.assertIn("ESP_LOG", source)

    def test_a_name_conflict_is_logged_without_accepting_a_rename(self):
        source = self.source()
        self.assertIn("mdns_register_hostname_changed_callback", source)
        self.assertIn('strcmp(hostname, "bochoy-gw")', source)
        self.assertIn("conflicted", source)
        self.assertIn("mDNS name conflict", source)

    def test_service_lifetime_follows_connected_non_provisioning_state(self):
        source = self.source()
        self.assertIn("WIFI_STATE_CONNECTED", source)
        self.assertIn("provisioning_active", source)
        self.assertIn("mdns_free", source)

    def test_firmware_processes_mdns_with_the_shared_model_lock(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        cmake = (PROJECT / "main/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('#include "esp_mdns_gateway.h"', main)
        self.assertIn("esp_mdns_gateway_init", main)
        self.assertIn("esp_mdns_gateway_process(&mdns_gateway, now_ms())", main)
        self.assertIn("esp_mdns_gateway", cmake)


if __name__ == "__main__":
    unittest.main()
