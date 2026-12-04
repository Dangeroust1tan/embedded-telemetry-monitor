"""Exercise the device executable through its CLI and JSON Lines output."""

import json
import math
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path


def records_from(output):
    records = [json.loads(line) for line in output.splitlines()]
    for record in records:
        timestamp = record["timestamp"]
        assert re.fullmatch(r"\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3}Z", timestamp), record
        datetime.fromisoformat(timestamp.replace("Z", "+00:00"))
    return records


def check_run(records, config, reason, count=None):
    assert all(record["device_id"] == config["device_id"] for record in records), records
    assert [(r["type"], r["state"]) for r in records[:2]] == [
        ("lifecycle", "INITIALIZING"),
        ("state_transition", "NORMAL"),
    ], records[:2]
    assert records[0]["event"] == "started", records[0]
    assert records[1]["previous_state"] == "INITIALIZING", records[1]
    assert records[1]["event"] == "valid_sample", records[1]
    assert records[1]["reason"] == "first_sample", records[1]
    assert records[1]["timestamp"] == records[2]["timestamp"], records[:3]
    final = records[-1]
    assert final["type"] == "state_transition" and final["state"] == "OFFLINE", final
    assert final["previous_state"] == "NORMAL" and final["event"] == "shutdown", final
    assert final["reason"] == reason, final

    samples = records[2:-1]
    assert samples, records
    if count is not None:
        assert len(samples) == count, records
    for sequence, sample in enumerate(samples, start=1):
        assert sample["type"] == "telemetry" and sample["state"] == "NORMAL", sample
        assert type(sample["sequence"]) is int and sample["sequence"] == sequence, sample
        assert sample["readings"].keys() == config["sensors"].keys(), sample
        for name, reading in sample["readings"].items():
            model = config["sensors"][name]
            assert type(reading) in (int, float) and math.isfinite(reading), sample
            assert model["minimum"] <= reading <= model["maximum"], (name, reading, model)
    return samples


def run_finite(executable, path, config, interval, count=5):
    config["sample_interval_ms"] = interval
    path.write_text(json.dumps(config), encoding="utf-8")
    result = subprocess.run(
        [executable, "--config", str(path), "--samples", str(count)],
        text=True,
        capture_output=True,
        check=True,
        timeout=5,
    )
    assert result.stderr == "", result.stderr
    samples = check_run(records_from(result.stdout), config, "sample_limit", count)
    return samples


def capture_span(samples):
    first = datetime.fromisoformat(samples[0]["timestamp"].replace("Z", "+00:00"))
    last = datetime.fromisoformat(samples[-1]["timestamp"].replace("Z", "+00:00"))
    return (last - first).total_seconds()


def check_signal(executable, path, config, signum):
    config["sample_interval_ms"] = 60000
    path.write_text(json.dumps(config), encoding="utf-8")
    log_path = path.with_name("signal-output.jsonl")
    with log_path.open("w", encoding="utf-8") as log, subprocess.Popen(
        [executable, "--config", str(path)], stdout=log, stderr=subprocess.PIPE, text=True
    ) as process:
        try:
            deadline = time.monotonic() + 5
            while '"type":"telemetry"' not in log_path.read_text(encoding="utf-8"):
                assert process.poll() is None and time.monotonic() < deadline, "No initial telemetry"
                time.sleep(0.01)
            process.send_signal(signum)
            _, error = process.communicate(timeout=3)
            assert process.returncode == 0 and error == "", (process.returncode, error)
        finally:
            if process.poll() is None:
                process.kill()
                process.communicate(timeout=3)
    check_run(records_from(log_path.read_text(encoding="utf-8")), config, "signal", count=1)


def main(executable, example_config):
    config = json.loads(Path(example_config).read_text(encoding="utf-8"))
    config["device_id"] = "smoke-device"
    config["sensors"]["temperature_c"] = {
        "minimum": 12.0, "nominal": 13.0, "maximum": 14.0, "jitter": 0.2
    }
    config["sensors"]["cpu_percent"]["jitter"] = 0.0

    with tempfile.TemporaryDirectory(prefix="device-smoke-") as directory:
        path = Path(directory) / "device.json"
        fast = run_finite(executable, path, config, interval=10)
        slow = run_finite(executable, path, config, interval=125)
        fast_span, slow_span = capture_span(fast), capture_span(slow)
        assert slow_span >= 0.47, f"Expected four 125 ms intervals, captured span {slow_span:.3f} s"
        assert slow_span - fast_span >= 0.25, (fast_span, slow_span)
        assert [row["readings"] for row in fast] == [row["readings"] for row in slow]
        assert all(row["readings"]["cpu_percent"] == 35.0 for row in fast)
        config["seed"] += 1
        changed = run_finite(executable, path, config, interval=10)
        assert [row["readings"] for row in fast] != [row["readings"] for row in changed]

        if os.name == "posix":
            check_signal(executable, path, config, signal.SIGINT)
            check_signal(executable, path, config, signal.SIGTERM)
        else:
            print("POSIX SIGINT/SIGTERM process checks require a POSIX host.")

        path.write_text('{"device_id": false}', encoding="utf-8")
        invalid = subprocess.run(
            [executable, "--config", str(path), "--samples", "1"],
            text=True, capture_output=True, timeout=5,
        )
        assert invalid.returncode != 0 and invalid.stdout == "", invalid
        assert "device_id" in invalid.stderr, invalid.stderr

        for raw_limit in ("0", "-1", "1x", "18446744073709551616"):
            invalid = subprocess.run(
                [executable, "--samples", raw_limit],
                text=True, capture_output=True, timeout=5,
            )
            assert invalid.returncode != 0 and invalid.stdout == "", invalid
            assert "--samples" in invalid.stderr, invalid.stderr


if __name__ == "__main__":
    main(*sys.argv[1:])
