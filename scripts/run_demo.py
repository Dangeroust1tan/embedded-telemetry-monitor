"""Run two devices, validate injected faults and reconnection, and generate an offline report."""
from __future__ import annotations
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import time

from generate_report import generate_report
from harness import Run, validate_telemetry, wait_for
from inject_faults import demonstration_schedule

SOURCE = Path(__file__).resolve().parents[1]


def run_demo(build_dir: Path, output: Path) -> Path:
    results = []
    started = time.monotonic()

    def check(name, assertion):
        before = time.monotonic()
        try:
            assertion()
        except Exception as error:
            results.append({"name": name, "status": "failed",
                            "duration_seconds": time.monotonic() - before, "error": str(error)})
            raise
        else:
            results.append({"name": name, "status": "passed",
                            "duration_seconds": time.monotonic() - before})

    try:
        with Run(output, build_dir, SOURCE) as run:
            run.monitor()
            models = json.loads((SOURCE / "config/device.json").read_text(encoding="utf-8"))["sensors"]
            faulty, _ = run.device("demo-faulty", samples=65, sample_interval_ms=50,
                                   schedule=demonstration_schedule(), sensors=models)
            healthy, _ = run.device("demo-healthy", samples=65, sample_interval_ms=50,
                                    sensors=models, seed=43)
            for child in (faulty, healthy):
                child.wait(timeout=15)
                run.stop(child)
            wait_for(lambda: len([e for e in run.received("connectivity") if e["reason"] == "graceful"]) == 2,
                     "two graceful device shutdowns")
            samples = run.received("telemetry")

            def assert_streams():
                assert {sample["device_id"] for sample in samples} == {"demo-faulty", "demo-healthy"}
                for sample in samples:
                    validate_telemetry(sample)
            check("two device streams with valid telemetry", assert_streams)

            def assert_faults():
                states = {sample["state"] for sample in samples if sample["device_id"] == "demo-faulty"}
                assert {"NORMAL", "WARNING", "FAULT", "RECOVERING"} <= states, states
                faulted = [sample for sample in samples if sample["device_id"] == "demo-faulty"]
                assert faulted[-1]["state"] == "NORMAL"
                assert any(event["action"] == "cleared" for event in run.received("fault_event"))
            check("fault activation and healthy recovery", assert_faults)

            def assert_reconnect():
                connected = [event for event in run.received("connectivity", "demo-faulty")
                             if event["connectivity"] == "CONNECTED"]
                assert len(connected) == 2, connected
                assert any(sample["device_id"] == "demo-faulty" and sample["sequence"] > 45 for sample in samples)
            check("network disconnection and resumed telemetry", assert_reconnect)
    finally:
        output.mkdir(parents=True, exist_ok=True)
        (output / "results.json").write_text(json.dumps(
            {"duration_seconds": time.monotonic() - started, "tests": results}, indent=2) + "\n")
    destination = output / "diagnostics.html"
    generate_report(output, destination)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=SOURCE / "build")
    parser.add_argument("--output-dir", type=Path)
    args = parser.parse_args()
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S")
    output = args.output_dir or SOURCE / "reports" / ("demo-" + stamp)
    print(run_demo(args.build_dir, output))


if __name__ == "__main__":
    main()
