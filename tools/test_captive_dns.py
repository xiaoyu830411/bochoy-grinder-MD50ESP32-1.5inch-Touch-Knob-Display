import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SERVER_PATH = PROJECT / "components/captive_dns/captive_dns_server.c"
HTTP_PATH = PROJECT / "components/esp_http_gateway/esp_http_gateway.c"


class CaptiveDnsContractTests(unittest.TestCase):
    def server(self):
        self.assertTrue(SERVER_PATH.exists(), "captive DNS server is missing")
        return SERVER_PATH.read_text(encoding="utf-8")

    def test_packet_parser_is_in_the_host_regression(self):
        runner = (PROJECT / "tests/host/run_tests.sh").read_text(encoding="utf-8")
        self.assertIn("test_captive_dns.c", runner)
        self.assertIn("captive_dns.c", runner)

    def test_server_uses_bounded_replies_and_cooperative_task_shutdown(self):
        source = self.server()
        self.assertIn("captive_dns_build_reply(", source)
        self.assertIn("shutdown(", source)
        self.assertIn("close(", source)
        self.assertIn("vTaskDelay(", source)
        self.assertNotIn("vTaskDelete(server", source)
        self.assertNotIn("vTaskDelete(handle", source)
        self.assertIn("vTaskDelete(NULL)", source)

    def test_unknown_provisioning_probes_redirect_to_the_local_page(self):
        source = HTTP_PATH.read_text(encoding="utf-8")
        start = source.split("static esp_err_t start_provisioning_server", 1)[1].split(
            "static esp_err_t start_api_server", 1
        )[0]
        api = source.split("static esp_err_t start_api_server", 1)[1].split(
            "static void stop_server_task", 1
        )[0]
        self.assertIn('uri = "/*"', start)
        self.assertIn('"302 Found"', source)
        self.assertIn('"Location", "/"', source)
        self.assertIn('i18n_translate(gateway->i18n, "wifi.setup.title")', source)
        self.assertNotIn('uri = "/*"', api)

    def test_dns_starts_and_stops_with_the_provisioning_http_server(self):
        source = HTTP_PATH.read_text(encoding="utf-8")
        header = (
            PROJECT / "components/esp_http_gateway/include/esp_http_gateway.h"
        ).read_text(encoding="utf-8")
        start = source.split("static esp_err_t start_provisioning_server", 1)[1].split(
            "static esp_err_t start_api_server", 1
        )[0]
        stop = source.split("static void stop_server_task", 1)[1].split(
            "static void finish_server_stop", 1
        )[0]
        self.assertIn("captive_dns_server_t dns", header)
        self.assertIn("captive_dns_start(&gateway->dns)", start)
        self.assertIn("request->provisioning", stop)
        self.assertIn("captive_dns_stop(&gateway->dns)", stop)
        self.assertLess(stop.index("httpd_stop("), stop.index("captive_dns_stop("))


if __name__ == "__main__":
    unittest.main()
