import argparse
import json
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request


def wait_for_health(base_url: str, timeout_seconds: float) -> None:
    deadline = time.time() + timeout_seconds
    while time.time() < deadline:
        try:
            with urllib.request.urlopen(f"{base_url}/health", timeout=1.0) as response:
                if response.status == 200:
                    return
        except Exception:
            time.sleep(0.1)
    raise RuntimeError("server did not become healthy in time")


def get_json(base_url: str, path: str) -> dict:
    with urllib.request.urlopen(f"{base_url}{path}", timeout=2.0) as response:
        return json.loads(response.read().decode("utf-8"))


def post_json(base_url: str, path: str, payload: dict) -> dict:
    request = urllib.request.Request(
        f"{base_url}{path}",
        data=json.dumps(payload).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=2.0) as response:
        return json.loads(response.read().decode("utf-8"))


def run_process(args: list[str], timeout: float) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        args,
        check=True,
        capture_output=True,
        text=True,
        timeout=timeout,
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True)
    parser.add_argument("--simulator", required=True)
    parser.add_argument("--desktop", required=True)
    args = parser.parse_args()

    base_url = "http://127.0.0.1:18080"
    server = subprocess.Popen(
        [args.server, "--duration-seconds", "8"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )

    try:
        wait_for_health(base_url, timeout_seconds=3.0)
        config_response = post_json(
            base_url,
            "/config",
            {
                "vibration_warning": 0.5,
                "vibration_critical": 0.8,
                "energy_warning": 8.0,
                "energy_critical": 16.0,
                "cooldown_ms": 10,
            },
        )
        if config_response.get("status") != "ok":
            raise RuntimeError("config update failed")

        simulator = run_process([args.simulator, "--frames", "12"], timeout=8.0)
        if simulator.returncode != 0:
            raise RuntimeError("simulator failed")

        desktop = run_process([args.desktop, "--rounds", "1"], timeout=5.0)
        if "Health" not in desktop.stdout and "HEALTH" not in desktop.stdout:
            raise RuntimeError("desktop shell output is missing")

        health = get_json(base_url, "/health")
        devices = get_json(base_url, "/devices")
        events = get_json(base_url, "/events")
        alarms = get_json(base_url, "/alarms")
        waveform = get_json(
            base_url,
            "/waveform?"
            + urllib.parse.urlencode(
                {"device_id": devices["devices"][0]["device_id"], "channel": 1, "limit": 128}
            ),
        )

        assert health["frames_received"] >= 12, health
        assert health["frames_processed"] >= 12, health
        assert health["invalid_frames"] == 0, health
        assert health["device_count"] >= 1, health
        assert len(devices["devices"]) >= 1, devices
        assert len(events["events"]) >= 1, events
        assert len(alarms["alarms"]) >= 1, alarms
        assert waveform["status"] == "ok", waveform
        assert len(waveform["samples"]) >= 1, waveform
        return 0
    finally:
        try:
            server.wait(timeout=10.0)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait(timeout=5.0)

        if server.returncode not in (0, None):
            stdout = server.stdout.read() if server.stdout else ""
            stderr = server.stderr.read() if server.stderr else ""
            print("server stdout:")
            print(stdout)
            print("server stderr:")
            print(stderr, file=sys.stderr)


if __name__ == "__main__":
    raise SystemExit(main())
