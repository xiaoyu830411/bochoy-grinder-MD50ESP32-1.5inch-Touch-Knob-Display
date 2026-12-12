import argparse
from datetime import datetime, timezone
import http.client
import json
import math
import statistics
import sys
import time


API_PORT = 8080
REQUEST_TIMEOUT_SECONDS = 10
STATUS_PATH = "/api/v1/status"


def _decode_status(body):
    try:
        document = json.loads(body.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        return None, f"invalid status JSON: {error}"
    if not isinstance(document, dict):
        return None, "invalid status: expected a JSON object"
    return document, None


def _read_status(host, connection_factory):
    connection = connection_factory(host, API_PORT, timeout=REQUEST_TIMEOUT_SECONDS)
    try:
        connection.request("GET", STATUS_PATH, headers={"Connection": "close"})
        response = connection.getresponse()
        body = response.read()
    finally:
        connection.close()
    if response.status != 200:
        return None, f"unexpected HTTP status {response.status}"
    document, error = _decode_status(body)
    if error is not None:
        return None, error
    if document.get("device") != "bochoy-gw":
        return None, f"unexpected device: {document.get('device')!r}"
    version = document.get("protocolVersion")
    if type(version) is not int or version != 1:
        return None, f"unsupported protocolVersion: {version!r}"
    return document, None


def _safe_read_status(host, connection_factory):
    try:
        return _read_status(host, connection_factory)
    except (OSError, http.client.HTTPException) as error:
        return None, f"{type(error).__name__}: {error}"


def fetch_status(host, connection_factory=http.client.HTTPConnection, clock=time.monotonic):
    started = clock()
    document, error = _safe_read_status(host, connection_factory)
    elapsed_ms = round((clock() - started) * 1000, 3)
    if error is not None:
        return {"error": error, "elapsed_ms": elapsed_ms}
    grinder = document.get("grinder")
    return {
        "status": "ok",
        "busy": document.get("busy"),
        "grinder_connected": grinder.get("connected") if isinstance(grinder, dict) else None,
        "elapsed_ms": elapsed_ms,
    }


def _utc_timestamp():
    return datetime.now(timezone.utc).isoformat().replace("+00:00", "Z")


def iter_samples(host, count=None, interval=None, duration=None,
                 connection_factory=http.client.HTTPConnection,
                 clock=time.monotonic, sleep=time.sleep):
    if count is not None:
        for sequence in range(1, count + 1):
            sample = fetch_status(host, connection_factory, clock)
            sample["timestamp"] = _utc_timestamp()
            sample["sequence"] = sequence
            yield sample
        return

    if interval is None or duration is None:
        return

    started = clock()
    deadline = started + duration
    index = 0
    while True:
        target = started + index * interval
        if index > 0 and (target >= deadline or clock() >= deadline):
            break
        sleep(max(0.0, target - clock()))
        index += 1
        sample = fetch_status(host, connection_factory, clock)
        sample["timestamp"] = _utc_timestamp()
        sample["sequence"] = index
        yield sample


def summarize(samples):
    errors = [
        {
            "sequence": sample["sequence"],
            "timestamp": sample["timestamp"],
            "error": sample["error"],
        }
        for sample in samples
        if "error" in sample
    ]
    successes = sum(1 for sample in samples if "error" not in sample)
    latencies = sorted(
        sample["elapsed_ms"] for sample in samples if "error" not in sample
    )
    summary = {
        "requests": len(samples),
        "successes": successes,
        "errors": errors,
        "min_ms": None,
        "median_ms": None,
        "p95_nearest_rank_ms": None,
        "max_ms": None,
        "mean_ms": None,
    }
    if latencies:
        summary.update(
            {
                "min_ms": latencies[0],
                "median_ms": float(statistics.median(latencies)),
                "p95_nearest_rank_ms": latencies[math.ceil(0.95 * len(latencies)) - 1],
                "max_ms": latencies[-1],
                "mean_ms": float(statistics.mean(latencies)),
            }
        )
    return summary


def _positive_int(value):
    parsed = int(value)
    if parsed <= 0:
        raise argparse.ArgumentTypeError("must be a positive integer")
    return parsed


def _positive_float(value):
    parsed = float(value)
    if not math.isfinite(parsed) or parsed <= 0:
        raise argparse.ArgumentTypeError("must be a positive number")
    return parsed


def main(argv=None, connection_factory=http.client.HTTPConnection,
         clock=time.monotonic, sleep=time.sleep, stdout=None):
    parser = argparse.ArgumentParser(
        description="Poll Bochoy Gateway GET /api/v1/status and emit JSON Lines samples."
    )
    parser.add_argument("--host", required=True, help="gateway IP or bochoy-gw.local")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--count", type=_positive_int, help="number of sequential status requests")
    mode.add_argument("--interval", type=_positive_float, help="seconds between periodic requests")
    parser.add_argument("--duration", type=_positive_float, help="total seconds for periodic polling")
    args = parser.parse_args(argv)
    if args.interval is None and args.duration is not None:
        parser.error("--duration requires --interval")
    if args.interval is not None and args.duration is None:
        parser.error("--interval requires --duration")

    out = sys.stdout if stdout is None else stdout
    samples = []
    for sample in iter_samples(
        args.host,
        count=args.count,
        interval=args.interval,
        duration=args.duration,
        connection_factory=connection_factory,
        clock=clock,
        sleep=sleep,
    ):
        print(json.dumps(sample, ensure_ascii=False), file=out, flush=True)
        samples.append(sample)
    summary = summarize(samples)
    print(json.dumps({"summary": summary}, ensure_ascii=False), file=out, flush=True)
    return 1 if summary["errors"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
