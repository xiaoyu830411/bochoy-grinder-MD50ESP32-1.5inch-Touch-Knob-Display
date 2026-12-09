import argparse
import http.client
import json
from pathlib import Path
import sys


API_PORT = 8080
REQUEST_TIMEOUT_SECONDS = 10


def exchange(host, method, path, body=None):
    connection = http.client.HTTPConnection(
        host, API_PORT, timeout=REQUEST_TIMEOUT_SECONDS
    )
    try:
        headers = {"Connection": "close"}
        if body is not None:
            headers["Content-Type"] = "application/json; charset=utf-8"
        connection.request(method, path, body=body, headers=headers)
        response = connection.getresponse()
        return response.status, response.read()
    finally:
        connection.close()


def response_text(body):
    return body.decode("utf-8", errors="replace")


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Validate a Bochoy gateway and replace its persistent recipe group."
    )
    parser.add_argument("--host", required=True, help="gateway IP or bochoy-gw.local")
    parser.add_argument("json_file", help='UTF-8 JSON object containing "recipes"')
    args = parser.parse_args(argv)

    try:
        document = json.loads(Path(args.json_file).read_text(encoding="utf-8"))
    except (json.JSONDecodeError, UnicodeError) as error:
        print(f"invalid JSON: {error}", file=sys.stderr)
        return 2
    except OSError as error:
        print(f"cannot read input: {error}", file=sys.stderr)
        return 2
    if not isinstance(document, dict) or not isinstance(document.get("recipes"), list):
        print('input must be an object containing a "recipes" array', file=sys.stderr)
        return 2
    encoded = json.dumps(
        document, ensure_ascii=False, separators=(",", ":")
    ).encode("utf-8")

    try:
        status_code, status_body = exchange(args.host, "GET", "/api/v1/status")
    except (OSError, http.client.HTTPException) as error:
        print(f"gateway status request failed: {error}", file=sys.stderr)
        return 1
    if status_code != 200:
        print(
            f"gateway status returned HTTP {status_code}: {response_text(status_body)}",
            file=sys.stderr,
        )
        return 1
    try:
        status = json.loads(status_body.decode("utf-8"))
    except (json.JSONDecodeError, UnicodeError) as error:
        print(f"invalid gateway status JSON: {error}", file=sys.stderr)
        return 1
    if not isinstance(status, dict):
        print("invalid gateway status: expected an object", file=sys.stderr)
        return 1
    if status.get("device") != "bochoy-gw":
        print("unexpected gateway device; recipes were not sent", file=sys.stderr)
        return 1
    protocol_version = status.get("protocolVersion")
    if type(protocol_version) is not int or protocol_version != 1:
        print("unsupported gateway protocolVersion; recipes were not sent", file=sys.stderr)
        return 1

    try:
        result_code, result_body = exchange(
            args.host, "PUT", "/api/v1/recipes", encoded
        )
    except (OSError, http.client.HTTPException) as error:
        print(f"recipe push failed: {error}", file=sys.stderr)
        return 1
    if result_code != 200:
        print(
            f"recipe push returned HTTP {result_code}: {response_text(result_body)}",
            file=sys.stderr,
        )
        return 1
    print(response_text(result_body))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
