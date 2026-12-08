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


if __name__ == "__main__":
    unittest.main()
