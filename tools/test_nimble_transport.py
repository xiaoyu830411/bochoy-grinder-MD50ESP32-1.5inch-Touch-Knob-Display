import re
import unittest
from pathlib import Path


class NimbleTransportDiagnosticsTest(unittest.TestCase):
    def test_central_build_can_answer_att_server_requests(self):
        project_dir = Path(__file__).resolve().parents[1]
        for name in ("sdkconfig.defaults", "sdkconfig"):
            with self.subTest(config=name):
                config = (project_dir / name).read_text()
                self.assertIn("CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y", config)
                self.assertIn("CONFIG_BT_NIMBLE_GATT_SERVER=y", config)

    def test_disconnect_diagnostics_include_the_handle_and_gap_reason(self):
        project_dir = Path(__file__).resolve().parents[1]
        source = (project_dir / "components/nimble_transport/nimble_transport.c").read_text()
        disconnect = re.search(
            r"case BLE_GAP_EVENT_DISCONNECT:(?P<body>.*?)\bbreak;",
            source,
            re.DOTALL,
        )

        self.assertIsNotNone(disconnect)
        self.assertIn("ESP_LOGW", disconnect.group("body"))
        self.assertIn("event->disconnect.conn.conn_handle", disconnect.group("body"))
        self.assertIn("event->disconnect.reason", disconnect.group("body"))


class GatewayDiscoveryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.project_dir = Path(__file__).resolve().parents[1]
        cls.source = (
            cls.project_dir / "components/nimble_transport/nimble_transport.c"
        ).read_text()
        cls.header = (
            cls.project_dir / "components/nimble_transport/include/nimble_transport.h"
        ).read_text()

    def function_body(self, name):
        match = re.search(
            rf"\b{name}\([^;]*?\)\s*\{{(?P<body>.*?)\n\}}", self.source, re.DOTALL
        )
        self.assertIsNotNone(match, name)
        return match.group("body")

    def test_broadcaster_role_is_enabled_in_defaults_and_generated_config(self):
        for name in ("sdkconfig.defaults", "sdkconfig"):
            with self.subTest(config=name):
                config = (self.project_dir / name).read_text()
                self.assertIn("CONFIG_BT_NIMBLE_ROLE_BROADCASTER=y", config)
                self.assertNotIn("CONFIG_BT_NIMBLE_ROLE_BROADCASTER=n", config)

    def test_advertising_is_nonconnectable_nonscannable_and_one_second(self):
        body = self.function_body("update_discovery")
        self.assertIn(".conn_mode = BLE_GAP_CONN_MODE_NON", body)
        self.assertIn(".disc_mode = BLE_GAP_DISC_MODE_NON", body)
        self.assertRegex(body, r"\.itvl_min\s*=\s*1600")
        self.assertRegex(body, r"\.itvl_max\s*=\s*1600")

    def test_one_legacy_pdu_is_used_without_a_scan_response(self):
        self.assertIn("gateway_discovery_encode", self.source)
        self.assertIn("ble_gap_adv_set_data", self.source)
        self.assertNotIn("ble_gap_adv_rsp_set_data", self.source)
        self.assertNotIn("ble_gap_adv_set_fields", self.source)

    def test_changed_payloads_stop_and_restart_in_separate_process_passes(self):
        body = self.function_body("update_discovery")
        active = re.search(
            r"if \(transport->discovery_active\) \{(?P<body>.*?)\n    \}",
            body,
            re.DOTALL,
        )
        self.assertIsNotNone(active)
        self.assertIn("ble_gap_adv_stop", active.group("body"))
        self.assertIn("return;", active.group("body"))
        self.assertIn("ble_gap_adv_set_data", body)
        self.assertIn("ble_gap_adv_start", body)

    def test_unchanged_payloads_do_not_restart_advertising(self):
        body = self.function_body("nimble_transport_set_discovery")
        self.assertIn("memcmp", body)
        self.assertIn("discovery_payload_length", body)
        self.assertIn("discovery_pending = true", body)

    def test_sync_and_reset_schedule_discovery_recovery(self):
        for name in ("transport_sync", "transport_reset"):
            with self.subTest(callback=name):
                body = self.function_body(name)
                self.assertIn("discovery_pending = true", body)
        self.assertIn("transport->own_address_type", self.function_body("update_discovery"))

    def test_central_connection_state_does_not_gate_gateway_advertising(self):
        body = self.function_body("update_discovery")
        self.assertNotIn("connection_handle", body)
        self.assertNotIn("connecting", body)
        self.assertNotIn("scanning", body)
        self.assertNotIn("ble_gatts", self.source)
        self.assertNotIn("ble_gatts_add_svcs", self.source)

    def test_advertising_failures_retry_once_per_second(self):
        body = self.function_body("update_discovery")
        self.assertIn("discovery_retry_at", body)
        self.assertRegex(body, r"now_ms\s*\+\s*1000")

    def test_main_supplies_ip_only_for_connected_non_provisioning_wifi(self):
        main = (self.project_dir / "main/main.c").read_text()
        self.assertIn("nimble_transport_set_discovery", main)
        self.assertIn("runtime->wifi.ap_name", main)
        self.assertIn("runtime->wifi.state == WIFI_STATE_CONNECTED", main)
        self.assertIn("!runtime->wifi.provisioning_active", main)

    def test_discovery_encoder_is_an_idf_component_and_transport_dependency(self):
        cmake_path = self.project_dir / "components/gateway_discovery/CMakeLists.txt"
        self.assertTrue(cmake_path.is_file())
        self.assertIn("gateway_discovery.c", cmake_path.read_text())
        transport_cmake = (
            self.project_dir / "components/nimble_transport/CMakeLists.txt"
        ).read_text()
        self.assertIn("gateway_discovery", transport_cmake)


if __name__ == "__main__":
    unittest.main()
