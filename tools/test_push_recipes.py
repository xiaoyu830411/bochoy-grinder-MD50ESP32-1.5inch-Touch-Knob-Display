import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import push_recipes


class FakeResponse:
    def __init__(self, status, document):
        self.status = status
        self.body = json.dumps(document, ensure_ascii=False).encode("utf-8")

    def read(self):
        return self.body


class FakeConnection:
    responses = []
    requests = []
    instances = []
    failure = None

    @classmethod
    def reset(cls, responses, failure=None):
        cls.responses = list(responses)
        cls.requests = []
        cls.instances = []
        cls.failure = failure

    def __init__(self, host, port, timeout):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.closed = False
        self.__class__.instances.append(self)

    def request(self, method, path, body=None, headers=None):
        if self.__class__.failure is not None:
            raise self.__class__.failure
        self.__class__.requests.append(
            {
                "method": method,
                "path": path,
                "body": body,
                "headers": headers or {},
            }
        )

    def getresponse(self):
        response = self.__class__.responses.pop(0)
        return FakeResponse(*response)

    def close(self):
        self.closed = True


class PushRecipesTest(unittest.TestCase):
    def setUp(self):
        self.tempdir = tempfile.TemporaryDirectory()
        self.addCleanup(self.tempdir.cleanup)
        self.body = {
            "recipes": [
                {
                    "id": "recipe-1",
                    "name": "三明治",
                    "steps": [
                        {"grindSetting": 420, "motorValue": 260, "feedValue": 8}
                    ],
                }
            ]
        }
        self.input_path = Path(self.tempdir.name) / "recipes.json"
        self.input_path.write_text(
            json.dumps(self.body, ensure_ascii=False), encoding="utf-8"
        )
        self.status = {"device": "bochoy-gw", "protocolVersion": 1}

    def run_tool(self, responses, failure=None):
        FakeConnection.reset(responses, failure)
        stdout = io.StringIO()
        stderr = io.StringIO()
        with mock.patch.object(push_recipes.http.client, "HTTPConnection", FakeConnection):
            with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                result = push_recipes.main(
                    ["--host", "bochoy-gw.local", str(self.input_path)]
                )
        return result, stdout.getvalue(), stderr.getvalue()

    def test_valid_recipes_are_checked_then_pushed_as_utf8_over_short_connections(self):
        result, stdout, stderr = self.run_tool(
            [(200, self.status), (200, {"ok": True, "count": 1})]
        )

        self.assertEqual(0, result, stderr)
        self.assertEqual(2, len(FakeConnection.requests))
        status, put = FakeConnection.requests
        self.assertEqual(("GET", "/api/v1/status"), (status["method"], status["path"]))
        self.assertEqual(("PUT", "/api/v1/recipes"), (put["method"], put["path"]))
        self.assertEqual(self.body, json.loads(put["body"].decode("utf-8")))
        self.assertEqual(
            "application/json; charset=utf-8", put["headers"]["Content-Type"]
        )
        self.assertEqual("close", put["headers"]["Connection"])
        self.assertTrue(all(connection.closed for connection in FakeConnection.instances))
        self.assertEqual({"ok": True, "count": 1}, json.loads(stdout))

    def test_a_different_device_is_not_sent_recipes(self):
        result, _, _ = self.run_tool(
            [(200, {"device": "other", "protocolVersion": 1})]
        )

        self.assertNotEqual(0, result)
        self.assertEqual(1, len(FakeConnection.requests))
        self.assertEqual("GET", FakeConnection.requests[0]["method"])

    def test_an_unsupported_protocol_version_is_not_sent_recipes(self):
        result, _, _ = self.run_tool(
            [(200, {"device": "bochoy-gw", "protocolVersion": 2})]
        )

        self.assertNotEqual(0, result)
        self.assertEqual(1, len(FakeConnection.requests))

    def test_gateway_busy_is_reported_without_an_automatic_retry(self):
        result, _, stderr = self.run_tool(
            [
                (200, self.status),
                (503, {"error": "gateway_busy", "activity": "playback"}),
            ]
        )

        self.assertNotEqual(0, result)
        self.assertEqual(2, len(FakeConnection.requests))
        self.assertIn("gateway_busy", stderr)

    def test_a_network_failure_is_reported_without_a_traceback(self):
        result, _, stderr = self.run_tool([], failure=OSError("connection refused"))

        self.assertNotEqual(0, result)
        self.assertIn("connection refused", stderr)

    def test_malformed_input_json_is_rejected_before_network_access(self):
        self.input_path.write_text('{"recipes": [}', encoding="utf-8")

        result, _, stderr = self.run_tool([])

        self.assertNotEqual(0, result)
        self.assertIn("invalid JSON", stderr)
        self.assertEqual([], FakeConnection.instances)

    def test_a_non_recipe_group_is_rejected_before_network_access(self):
        self.input_path.write_text('{"name":"not-a-group"}', encoding="utf-8")

        result, _, stderr = self.run_tool([])

        self.assertNotEqual(0, result)
        self.assertIn("recipes", stderr)
        self.assertEqual([], FakeConnection.instances)


if __name__ == "__main__":
    unittest.main()
