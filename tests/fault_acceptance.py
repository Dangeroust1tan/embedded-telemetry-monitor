"""Verify actual simulator fault states, sequence windows, and clearance records."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def main(executable, source):
    config = json.loads((Path(source) / "config/device.json").read_text())
    config["sample_interval_ms"] = 5
    for model in config["sensors"].values():
        model["jitter"] = 0
    schedule = [
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 3, "end_sample": 6, "value": 64},
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 6, "end_sample": 10, "value": 75},
        {"kind": "sensor", "sensor": "voltage_v", "start_sample": 7, "end_sample": 10, "value": 4.7},
        {"kind": "sensor", "sensor": "current_a", "start_sample": 13, "end_sample": 16, "value": 1.45},
        {"kind": "sensor", "sensor": "memory_percent", "start_sample": 20, "end_sample": 23, "value": None},
        {"kind": "sensor", "sensor": "cpu_percent", "start_sample": 25, "end_sample": 27, "value": 101},
    ]
    with tempfile.TemporaryDirectory(prefix="fault-check-") as directory:
        config_path = Path(directory) / "device.json"
        fault_path = Path(directory) / "faults.json"
        config_path.write_text(json.dumps(config))
        fault_path.write_text(json.dumps(schedule))
        run = subprocess.run(
            [executable, "--config", str(config_path), "--fault-schedule", str(fault_path), "--samples", "32"],
            capture_output=True, text=True, timeout=10, check=True,
        )
    assert run.stderr == "", run.stderr
    records = [json.loads(line) for line in run.stdout.splitlines()]
    samples = {r["sequence"]: r for r in records if r["type"] == "telemetry"}
    assert list(samples) == list(range(1, 33))
    for sequence, expected in {
        1: "NORMAL", 3: "WARNING", 6: "FAULT", 10: "RECOVERING", 12: "RECOVERING",
        13: "FAULT", 16: "RECOVERING", 19: "NORMAL", 20: "FAULT",
        23: "RECOVERING", 25: "FAULT", 27: "RECOVERING", 30: "NORMAL",
    }.items():
        assert samples[sequence]["state"] == expected, (sequence, samples[sequence])
    assert samples[20]["readings"]["memory_percent"] is None
    faults = [r for r in records if r["type"] == "fault_event"]
    assert {r["sensor"] for r in faults} == set(config["sensors"]), faults
    assert len([r for r in faults if r["action"] == "activated"]) == 5, faults
    assert len([r for r in faults if r["action"] == "cleared"]) == 5, faults
    assert any(r["sensor"] == "temperature_c" and r["sequence"] == 6 and
               r["action"] == "severity_changed" for r in faults), faults
    assert any(r["reason"] == "invalid_reading" for r in faults), faults
    assert all(r["detected_at"] >= r["timestamp"] for r in faults), faults
    assert records[-1]["state"] == "OFFLINE", records[-1]
    print("Warning, simultaneous critical faults, missing/invalid data, clearance and recovery passed.")


if __name__ == "__main__":
    main(*sys.argv[1:])
