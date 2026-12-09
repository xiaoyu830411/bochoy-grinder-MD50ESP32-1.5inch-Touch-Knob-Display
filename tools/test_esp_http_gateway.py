import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SOURCE_PATH = PROJECT / "components/esp_http_gateway/esp_http_gateway.c"


class EspHttpGatewayTest(unittest.TestCase):
    def source(self):
        self.assertTrue(SOURCE_PATH.exists(), "ESP HTTP gateway is missing")
        return SOURCE_PATH.read_text(encoding="utf-8")

    def test_provisioning_server_has_a_manual_form_and_json_routes(self):
        source = self.source()
        self.assertIn("server_config(80)", source)
        self.assertIn('uri = "/"', source)
        self.assertIn('uri = "/provision"', source)
        self.assertIn("<form", source)
        self.assertIn('name=\\"ssid\\"', source)
        self.assertIn('name=\\"password\\"', source)
        self.assertIn("HTTP_GET", source)
        self.assertIn("HTTP_POST", source)
        self.assertIn("HTTP_DELETE", source)

    def test_api_server_enforces_the_approved_connection_limits(self):
        source = self.source()
        self.assertIn("server_config(8080)", source)
        self.assertIn("config.server_port = port", source)
        self.assertIn(".max_open_sockets = 2", source)
        self.assertIn(".recv_wait_timeout = 10", source)
        self.assertIn(".send_wait_timeout = 10", source)
        self.assertIn("HTTP_CONTROLLER_BODY_LIMIT", source)
        self.assertIn('"413 Content Too Large"', source)
        self.assertIn('"Connection", "close"', source)

    def test_process_separates_provisioning_and_lan_api_lifetimes(self):
        source = self.source()
        self.assertIn("provisioning_active", source)
        self.assertIn("WIFI_STATE_CONNECTED", source)
        self.assertIn("httpd_start", source)
        self.assertIn("httpd_stop", source)
        self.assertIn("provisioning_controller_handle", source)
        self.assertIn("http_controller_handle", source)

    def test_provisioning_server_waits_until_softap_start_succeeds(self):
        process = self.source().split("void esp_http_gateway_process", 1)[1]
        self.assertRegex(
            process,
            r"provisioning\s*=\s*gateway->wifi->manager->provisioning_active\s*&&\s*"
            r"gateway->wifi->manager->provisioning_ready",
        )

    def test_handlers_serialize_access_to_the_shared_models(self):
        source = self.source()
        self.assertIn("gateway->lock.lock(gateway->lock.context)", source)
        self.assertIn("gateway->lock.unlock(gateway->lock.context)", source)

    def test_api_oversize_response_matches_the_documented_error_schema(self):
        source = self.source()
        handler = source.split("static esp_err_t handle_api", 1)[1].split(
            "static esp_err_t api_get", 1
        )[0]
        self.assertIn('\\"error\\":\\"too_large\\"', handler)
        self.assertIn('\\"maxBytes\\":65536', handler)
        self.assertNotIn("body_too_large", handler)

    def test_json_content_type_declares_utf8(self):
        source = self.source()
        self.assertIn('"application/json; charset=utf-8"', source)

    def test_process_offloads_blocking_server_stops_from_the_main_loop(self):
        source = self.source()
        process = source.split("void esp_http_gateway_process", 1)[1]
        self.assertNotIn("httpd_stop(", process)
        self.assertIn("request_server_stop", process)
        self.assertIn("provisioning_stopping", process)
        self.assertIn("api_stopping", process)

    def test_stop_completion_is_serialized_and_failures_retain_the_handle(self):
        source = self.source()
        self.assertIn("static void stop_server_task", source)
        task = source.split("static void stop_server_task", 1)[1].split(
            "void esp_http_gateway_init", 1
        )[0]
        stop = task.index("httpd_stop(")
        lock = task.index("lock_models(")
        self.assertLess(stop, lock)
        self.assertIn("vTaskDelete(NULL)", task)
        self.assertIn("request->result", task)
        self.assertIn("finish_server_stop", source)

    def test_scan_routes_precede_the_captive_portal_wildcard(self):
        source = self.source()
        routes = source.split("const httpd_uri_t routes[] = {", 1)[1].split("};", 1)[0]
        self.assertIn('.uri = "/scan", .method = HTTP_GET', routes)
        self.assertIn('.uri = "/scan", .method = HTTP_POST', routes)
        wildcard = routes.index('.uri = "/*"')
        self.assertLess(routes.index('.uri = "/scan", .method = HTTP_GET'), wildcard)
        self.assertLess(routes.index('.uri = "/scan", .method = HTTP_POST'), wildcard)

    def test_large_provisioning_responses_do_not_consume_the_http_task_stack(self):
        source = self.source()
        handler = source.split("static esp_err_t provisioning_json", 1)[1].split(
            "static esp_err_t provisioning_get", 1)[0]
        self.assertNotIn("provisioning_controller_response_t response;", handler)
        self.assertIn("heap_caps_malloc(", handler)
        self.assertIn("sizeof(*response)", handler)
        self.assertIn("MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT", handler)
        self.assertIn("heap_caps_free(response)", handler)

    def test_firmware_initializes_and_processes_both_http_servers(self):
        main = (PROJECT / "main/main.c").read_text(encoding="utf-8")
        cmake = (PROJECT / "main/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('#include "esp_http_gateway.h"', main)
        self.assertIn("http_controller_init(", main)
        self.assertIn("esp_http_gateway_init(&http_gateway", main)
        self.assertIn("esp_http_gateway_process(&http_gateway, now_ms())", main)
        self.assertIn("esp_http_gateway", cmake)


if __name__ == "__main__":
    unittest.main()
