import contextlib
import http.client
import io
import json
import unittest

import poll_status


class FakeClock:
    def __init__(self, start=1000.0):
        self.now = start
        self.sleeps = []

    def __call__(self):
        return self.now

    def sleep(self, seconds):
        self.sleeps.append(seconds)
        self.now += seconds


class FakeResponse:
    def __init__(self, status, document):
        self.status = status
        if isinstance(document, bytes):
            self.body = document
        else:
            self.body = json.dumps(document).encode("utf-8")

    def read(self):
        return self.body


class FakeConnection:
    responses = []
    requests = []
    instances = []
    failure = None
    clock = None
    delay = 0.0
    delays = []

    @classmethod
    def reset(cls, responses=(), failure=None, clock=None, delay=0.0, delays=()):
        cls.responses = list(responses)
        cls.requests = []
        cls.instances = []
        cls.failure = failure
        cls.clock = clock
        cls.delay = delay
        cls.delays = list(delays)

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
        delay = self.__class__.delays.pop(0) if self.__class__.delays else self.__class__.delay
        if self.__class__.clock is not None:
            self.__class__.clock.now += delay
        response = self.__class__.responses.pop(0)
        if isinstance(response, BaseException):
            raise response
        return FakeResponse(*response)

    def close(self):
        self.closed = True


class FetchStatusTest(unittest.TestCase):
    def test_fetch_status_sends_one_short_get_and_captures_busy_and_grinder_state(self):
        clock = FakeClock()
        FakeConnection.reset(
            [
                (
                    200,
                    {
                        "device": "bochoy-gw",
                        "protocolVersion": 1,
                        "busy": True,
                        "grinder": {"connected": True},
                    },
                )
            ],
            clock=clock,
            delay=0.0125,
        )

        sample = poll_status.fetch_status("bochoy-gw.local", FakeConnection, clock)

        self.assertEqual("ok", sample.get("status"))
        self.assertIs(True, sample.get("busy"))
        self.assertIs(True, sample.get("grinder_connected"))
        self.assertAlmostEqual(12.5, sample.get("elapsed_ms", 0), places=6)
        self.assertEqual(1, len(FakeConnection.instances))
        connection = FakeConnection.instances[0]
        self.assertEqual(
            ("bochoy-gw.local", 8080, 10),
            (connection.host, connection.port, connection.timeout),
        )
        self.assertTrue(connection.closed)
        self.assertEqual(
            [("GET", "/api/v1/status", None, {"Connection": "close"})],
            [
                (item["method"], item["path"], item["body"], item["headers"])
                for item in FakeConnection.requests
            ],
        )

    def test_fetch_status_turns_non_200_http_response_into_sample_error(self):
        FakeConnection.reset([(503, {"error": "gateway_busy"})])

        sample = poll_status.fetch_status("bochoy-gw.local", FakeConnection, FakeClock())

        self.assertIn("error", sample)
        self.assertIn("503", sample["error"])
        self.assertNotIn("status", sample)
        self.assertTrue(FakeConnection.instances[0].closed)

    def test_fetch_status_rejects_wrong_device_or_protocol_version(self):
        invalid_identities = [
            {"device": "other", "protocolVersion": 1},
            {"protocolVersion": 1},
            {"device": "bochoy-gw", "protocolVersion": 2},
            {"device": "bochoy-gw", "protocolVersion": True},
            {"device": "bochoy-gw", "protocolVersion": 1.0},
            {"device": "bochoy-gw", "protocolVersion": "1"},
            {"device": "bochoy-gw"},
        ]
        for document in invalid_identities:
            with self.subTest(document=document):
                FakeConnection.reset([(200, document)])

                sample = poll_status.fetch_status("bochoy-gw.local", FakeConnection, FakeClock())

                self.assertIn("error", sample)
                self.assertNotIn("status", sample)

    def test_decode_status_rejects_malformed_utf8_json_and_non_object_json(self):
        for body in (b'{"device":', b"\xff\xfe", b"[1, 2]", b'"text"', b"null"):
            with self.subTest(body=body):
                document, error = poll_status._decode_status(body)

                self.assertIsNone(document)
                self.assertIsInstance(error, str)
                self.assertTrue(error)

    def test_safe_read_status_turns_network_and_http_exceptions_into_errors(self):
        for failure in (OSError("connection refused"), http.client.RemoteDisconnected("gone")):
            with self.subTest(failure=failure):
                FakeConnection.reset([], failure=failure)

                document, error = poll_status._safe_read_status("bochoy-gw.local", FakeConnection)

                self.assertIsNone(document)
                self.assertIsInstance(error, str)
                self.assertTrue(FakeConnection.instances[0].closed)

        def broken_factory(host, port, timeout):
            raise OSError("name resolution failed")

        document, error = poll_status._safe_read_status("bochoy-gw.local", broken_factory)
        self.assertIsNone(document)
        self.assertIn("name resolution failed", error or "")


class IterSamplesTest(unittest.TestCase):
    def setUp(self):
        self.status = {
            "device": "bochoy-gw",
            "protocolVersion": 1,
            "busy": False,
            "grinder": {"connected": False},
        }

    def test_count_mode_runs_n_sequential_requests_without_sleeping(self):
        clock = FakeClock()
        FakeConnection.reset([(200, self.status)] * 3, clock=clock)

        samples = list(
            poll_status.iter_samples(
                "bochoy-gw.local",
                count=3,
                connection_factory=FakeConnection,
                clock=clock,
                sleep=clock.sleep,
            )
        )

        self.assertEqual([1, 2, 3], [sample["sequence"] for sample in samples])
        self.assertEqual(3, len(FakeConnection.requests))
        self.assertEqual([], clock.sleeps)
        for sample in samples:
            self.assertEqual("ok", sample["status"])
            self.assertIs(False, sample["busy"])
            self.assertIs(False, sample["grinder_connected"])
            self.assertTrue(sample["timestamp"].endswith("Z"))

    def test_periodic_mode_sleeps_until_monotonic_target_and_stops_at_duration(self):
        clock = FakeClock(start=500.0)
        FakeConnection.reset([(200, self.status)] * 4, clock=clock, delay=0.25)

        samples = list(
            poll_status.iter_samples(
                "bochoy-gw.local",
                interval=5,
                duration=20,
                connection_factory=FakeConnection,
                clock=clock,
                sleep=clock.sleep,
            )
        )

        self.assertEqual([1, 2, 3, 4], [sample["sequence"] for sample in samples])
        self.assertEqual([0.0, 4.75, 4.75, 4.75], clock.sleeps)
        self.assertEqual(515.25, clock.now)
        self.assertEqual(4, len(FakeConnection.instances))
        self.assertTrue(all(connection.closed for connection in FakeConnection.instances))

    def test_periodic_mode_continues_after_errors_and_clamps_overrun_sleep_to_zero(self):
        clock = FakeClock(start=0.0)
        FakeConnection.reset(
            [
                OSError("connection refused"),
                (503, {"error": "gateway_busy"}),
                (200, self.status),
                (200, self.status),
            ],
            clock=clock,
            delays=[6.0, 0.0, 0.0, 0.0],
        )

        samples = list(
            poll_status.iter_samples(
                "bochoy-gw.local",
                interval=5,
                duration=20,
                connection_factory=FakeConnection,
                clock=clock,
                sleep=clock.sleep,
            )
        )

        self.assertEqual([1, 2, 3, 4], [sample["sequence"] for sample in samples])
        self.assertIn("connection refused", samples[0].get("error", ""))
        self.assertIn("503", samples[1].get("error", ""))
        self.assertEqual(["ok", "ok"], [samples[2].get("status"), samples[3].get("status")])
        self.assertEqual([0.0, 0.0, 4.0, 5.0], clock.sleeps)
        self.assertEqual(15.0, clock.now)

    def test_periodic_mode_stops_when_a_request_finishes_after_the_duration(self):
        clock = FakeClock(start=0.0)
        FakeConnection.reset(
            [(200, self.status)] * 4,
            clock=clock,
            delays=[21.0, 0.0, 0.0, 0.0],
        )

        samples = list(
            poll_status.iter_samples(
                "bochoy-gw.local",
                interval=5,
                duration=20,
                connection_factory=FakeConnection,
                clock=clock,
                sleep=clock.sleep,
            )
        )

        self.assertEqual(1, len(samples))
        self.assertEqual(21.0, clock.now)


class FlushingStringIO(io.StringIO):
    def __init__(self):
        super().__init__()
        self.flush_count = 0

    def flush(self):
        self.flush_count += 1
        super().flush()


class MainTest(unittest.TestCase):
    def setUp(self):
        self.status = {
            "device": "bochoy-gw",
            "protocolVersion": 1,
            "busy": False,
            "grinder": {"connected": True},
        }

    def test_main_count_mode_emits_flushed_jsonl_samples_and_summary_and_returns_zero(self):
        FakeConnection.reset([(200, self.status), (200, self.status)])
        stdout = FlushingStringIO()

        result = poll_status.main(
            ["--host", "bochoy-gw.local", "--count", "2"],
            connection_factory=FakeConnection,
            clock=FakeClock(),
            stdout=stdout,
        )

        self.assertEqual(0, result)
        lines = [json.loads(line) for line in stdout.getvalue().splitlines()]
        self.assertEqual(3, len(lines))
        self.assertEqual(["ok", "ok"], [lines[0]["status"], lines[1]["status"]])
        self.assertEqual([1, 2], [lines[0]["sequence"], lines[1]["sequence"]])
        self.assertEqual(
            {
                "requests": 2,
                "successes": 2,
                "errors": [],
                "min_ms": 0.0,
                "median_ms": 0.0,
                "p95_nearest_rank_ms": 0.0,
                "max_ms": 0.0,
                "mean_ms": 0.0,
            },
            lines[2]["summary"],
        )
        self.assertEqual(3, stdout.flush_count)

    def test_main_returns_one_and_records_error_when_a_request_fails(self):
        FakeConnection.reset([(200, self.status), (503, {"error": "gateway_busy"})])
        stdout = FlushingStringIO()

        result = poll_status.main(
            ["--host", "bochoy-gw.local", "--count", "2"],
            connection_factory=FakeConnection,
            clock=FakeClock(),
            stdout=stdout,
        )

        self.assertEqual(1, result)
        lines = [json.loads(line) for line in stdout.getvalue().splitlines()]
        self.assertIn("503", lines[1]["error"])
        summary = lines[2]["summary"]
        self.assertEqual(2, summary["requests"])
        self.assertEqual(1, summary["successes"])
        self.assertEqual(1, len(summary["errors"]))

    def test_main_periodic_flags_drive_fake_clock_and_emit_null_stats_when_all_fail(self):
        clock = FakeClock(start=10.0)
        FakeConnection.reset([OSError("refused"), OSError("refused")], clock=clock)
        stdout = FlushingStringIO()

        result = poll_status.main(
            ["--host", "192.168.1.50", "--interval", "5", "--duration", "10"],
            connection_factory=FakeConnection,
            clock=clock,
            sleep=clock.sleep,
            stdout=stdout,
        )

        self.assertEqual(1, result)
        self.assertEqual([0.0, 5.0], clock.sleeps)
        lines = [json.loads(line) for line in stdout.getvalue().splitlines()]
        self.assertEqual(3, len(lines))
        self.assertIn("refused", lines[0]["error"])
        summary = lines[2]["summary"]
        self.assertEqual(2, summary["requests"])
        self.assertEqual(0, summary["successes"])
        self.assertIsNone(summary["p95_nearest_rank_ms"])

    def test_main_rejects_non_positive_or_non_integer_count_without_network(self):
        for count in ("0", "-2", "1.5"):
            with self.subTest(count=count):
                FakeConnection.reset([])
                with contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit) as caught:
                        poll_status.main(
                            ["--host", "bochoy-gw.local", "--count", count],
                            connection_factory=FakeConnection,
                            clock=FakeClock(),
                            stdout=FlushingStringIO(),
                        )
                self.assertEqual(2, caught.exception.code)
                self.assertEqual([], FakeConnection.instances)

    def test_main_rejects_non_positive_or_non_finite_interval_and_duration(self):
        invalid_pairs = [
            ("0", "0"),
            ("-5", "0"),
            ("5", "0"),
            ("5", "-1"),
            ("nan", "0"),
            ("inf", "10"),
        ]
        for interval, duration in invalid_pairs:
            with self.subTest(interval=interval, duration=duration):
                FakeConnection.reset([(200, self.status)] * 4)
                with contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit) as caught:
                        poll_status.main(
                            ["--host", "bochoy-gw.local", "--interval", interval, "--duration", duration],
                            connection_factory=FakeConnection,
                            clock=FakeClock(),
                            sleep=lambda seconds: None,
                            stdout=FlushingStringIO(),
                        )
                self.assertEqual(2, caught.exception.code)
                self.assertEqual([], FakeConnection.instances)

    def test_main_rejects_missing_or_conflicting_mode_arguments_without_network(self):
        invalid_argv = [
            [],
            ["--host", "bochoy-gw.local"],
            ["--count", "1"],
            ["--host", "bochoy-gw.local", "--interval", "5"],
            ["--host", "bochoy-gw.local", "--duration", "10"],
            ["--host", "bochoy-gw.local", "--count", "1", "--duration", "10"],
            ["--host", "bochoy-gw.local", "--count", "1", "--interval", "5", "--duration", "10"],
        ]
        for argv in invalid_argv:
            with self.subTest(argv=argv):
                FakeConnection.reset([(200, self.status)])
                with contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit) as caught:
                        poll_status.main(
                            argv,
                            connection_factory=FakeConnection,
                            clock=FakeClock(),
                            stdout=FlushingStringIO(),
                        )
                self.assertEqual(2, caught.exception.code)
                self.assertEqual([], FakeConnection.instances)


class SummarizeTest(unittest.TestCase):
    def test_summarize_reports_counts_errors_and_null_stats_when_all_requests_fail(self):
        samples = [
            {
                "sequence": 1,
                "timestamp": "2026-12-10T00:00:00Z",
                "error": "OSError: connection refused",
                "elapsed_ms": 0.5,
            },
            {
                "sequence": 2,
                "timestamp": "2026-12-10T00:00:05Z",
                "error": "unexpected HTTP status 503",
                "elapsed_ms": 12.0,
            },
        ]

        summary = poll_status.summarize(samples)

        self.assertEqual(2, summary.get("requests"))
        self.assertEqual(0, summary.get("successes"))
        self.assertEqual(
            [
                {"sequence": 1, "timestamp": "2026-12-10T00:00:00Z", "error": "OSError: connection refused"},
                {"sequence": 2, "timestamp": "2026-12-10T00:00:05Z", "error": "unexpected HTTP status 503"},
            ],
            summary.get("errors"),
        )
        for field in ("min_ms", "median_ms", "p95_nearest_rank_ms", "max_ms", "mean_ms"):
            self.assertIn(field, summary)
            self.assertIsNone(summary[field], field)

    def test_summarize_computes_min_median_nearest_rank_p95_max_and_mean(self):
        samples = [
            {
                "sequence": index,
                "timestamp": "2026-12-10T00:00:00Z",
                "status": "ok",
                "elapsed_ms": index * 5,
            }
            for index in range(1, 21)
        ]
        samples.insert(
            7,
            {
                "sequence": 99,
                "timestamp": "2026-12-10T00:00:07Z",
                "error": "unexpected HTTP status 503",
                "elapsed_ms": 9999,
            },
        )

        summary = poll_status.summarize(samples)

        self.assertEqual(21, summary["requests"])
        self.assertEqual(20, summary["successes"])
        self.assertEqual([99], [item["sequence"] for item in summary["errors"]])
        self.assertEqual(5, summary["min_ms"])
        self.assertEqual(52.5, summary["median_ms"])
        self.assertEqual(95, summary["p95_nearest_rank_ms"])
        self.assertEqual(100, summary["max_ms"])
        self.assertEqual(52.5, summary["mean_ms"])


if __name__ == "__main__":
    unittest.main()
