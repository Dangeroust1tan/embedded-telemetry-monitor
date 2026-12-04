"""Measure throughput, capture-to-receive delay, resources, fault processing, and reconnect."""
from __future__ import annotations

import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import time

from harness import Run, records, utc_now, wait_for

SOURCE = Path(__file__).resolve().parents[1]


def seconds(timestamp: str) -> float:
    return datetime.fromisoformat(timestamp.replace("Z", "+00:00")).timestamp()


def percentile(values: list[float], fraction: float) -> float:
    ordered = sorted(values)
    if not ordered:
        raise ValueError("no latency observations")
    position = (len(ordered) - 1) * fraction
    lower = int(position)
    upper = min(lower + 1, len(ordered) - 1)
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (position - lower)


def usage(pid: int) -> tuple[float, int]:
    root = Path("/proc") / str(pid)
    fields = (root / "stat").read_text().rsplit(")", 1)[1].split()
    cpu = (int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK")
    resident = int((root / "statm").read_text().split()[1]) * os.sysconf("SC_PAGE_SIZE")
    return cpu, resident


def stream_case(build: Path, output: Path, count: int, duration: float, interval: int) -> dict:
    with Run(output, build, SOURCE) as run:
        server = run.monitor(heartbeat_timeout_ms=5000)
        models = json.loads((SOURCE / "config/device.json").read_text())["sensors"]
        children = [run.device(f"bench-{i:03}", sample_interval_ms=interval,
                               sensors=models, seed=42 + i)[0] for i in range(count)]
        wait_for(lambda: len({r["device_id"] for r in run.received("telemetry")}) == count,
                 f"{count} admitted streams", timeout=40)
        pids = [server.pid] + [child.pid for child in children]
        cpu_before = [usage(pid)[0] for pid in pids]
        start_time = utc_now()
        start = time.monotonic()
        peak_server_rss = 0
        peak_total_rss = 0
        while time.monotonic() - start < duration:
            samples = [usage(pid)[1] for pid in pids]
            peak_server_rss = max(peak_server_rss, samples[0])
            peak_total_rss = max(peak_total_rss, sum(samples))
            time.sleep(0.05)
        elapsed = time.monotonic() - start
        end_time = utc_now()
        cpu_after = [usage(pid)[0] for pid in pids]
        assert all(child.poll() is None for child in children), "A device exited during the window"
        values = [r for r in run.received("telemetry") if start_time <= r["received_at"] < end_time]
        assert len({r["device_id"] for r in values}) == count, "Some devices sent no window telemetry"
        assert not [e for e in run.received("connectivity") if e["connectivity"] == "DISCONNECTED"], (
            "A connection expired during the measurement")
        latencies = [1000 * (seconds(r["received_at"]) - seconds(r["timestamp"])) for r in values]
        for child in children:
            run.stop(child)
        run.stop(server)
        cpu_delta = [after - before for before, after in zip(cpu_before, cpu_after)]
        return {
            "status": "passed", "devices": count, "sample_interval_ms": interval,
            "heartbeat_timeout_ms": 5000, "window_started_at": start_time,
            "window_finished_at": end_time, "duration_seconds": elapsed,
            "messages": len(values), "telemetry_per_second": len(values) / elapsed,
            "capture_to_receive_median_ms": percentile(latencies, 0.5),
            "capture_to_receive_p95_ms": percentile(latencies, 0.95),
            "server_cpu_percent_one_core": 100 * cpu_delta[0] / elapsed,
            "total_cpu_percent_one_core": 100 * sum(cpu_delta) / elapsed,
            "server_sampled_peak_rss_bytes": peak_server_rss,
            "total_sampled_peak_rss_bytes": peak_total_rss,
        }


def fault_case(build: Path, output: Path) -> dict:
    schedule = [
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 5, "end_sample": 10, "value": 75},
        {"kind": "disconnect", "start_sample": 18, "duration_ms": 300},
    ]
    with Run(output, build, SOURCE) as run:
        run.monitor()
        child, path = run.device("fault-benchmark", samples=45, sample_interval_ms=30, schedule=schedule)
        child.wait(timeout=15)
        run.stop(child)
        wait_for(lambda: any(e["reason"] == "graceful" for e in run.received("connectivity")),
                 "fault benchmark completion")
        local = records(path)
        fault_events = [entry for entry in local if entry["type"] == "fault_event"]
        assert {entry["action"] for entry in fault_events} == {"activated", "cleared"}
        assert [entry for entry in local if entry["type"] == "telemetry"][-1]["state"] == "NORMAL"
        latencies = [1000 * (seconds(e["detected_at"]) - seconds(e["timestamp"])) for e in fault_events]
        injection = next(e for e in local if e["type"] == "injection")
        connections = [e for e in run.received("connectivity") if e["connectivity"] == "CONNECTED"]
        assert len(connections) == 2, connections
        reconnect = 1000 * (seconds(connections[1]["timestamp"]) - seconds(injection["timestamp"]))
        return {
            "status": "passed", "sample_interval_ms": 30, "fault_event_observations": len(latencies),
            "fault_capture_to_detection_median_ms": percentile(latencies, 0.5),
            "fault_capture_to_detection_p95_ms": percentile(latencies, 0.95),
            "injected_disconnect_ms": 300, "disconnect_to_reconnection_ms": reconnect,
            "reconnect_after_injected_pause_ms": max(0.0, reconnect - 300),
        }


def environment(build: Path) -> dict:
    cache = {}
    for line in (build / "CMakeCache.txt").read_text().splitlines():
        if line.startswith(("CMAKE_BUILD_TYPE:", "CMAKE_CXX_FLAGS_RELEASE:")):
            key, value = line.split("=", 1)
            cache[key.split(":")[0]] = value
    return {
        "captured_at": utc_now(), "platform": platform.platform(), "machine": platform.machine(),
        "logical_cpus": os.cpu_count(), "memory": Path("/proc/meminfo").read_text().splitlines()[0],
        "compiler": subprocess.check_output(["c++", "--version"], text=True).splitlines()[0],
        "cmake": subprocess.check_output(["cmake", "--version"], text=True).splitlines()[0],
        "build_configuration": cache,
        "monitor_sha256": hashlib.sha256((build / "telemetry_monitor").read_bytes()).hexdigest(),
        "device_sha256": hashlib.sha256((build / "device_simulator").read_bytes()).hexdigest(),
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=SOURCE / "build/release")
    parser.add_argument("--output-dir", type=Path, default=SOURCE / "reports/benchmark")
    parser.add_argument("--counts", default="1,5,10,25,50")
    parser.add_argument("--duration", type=float, default=5)
    parser.add_argument("--interval-ms", type=int, default=100)
    args = parser.parse_args()
    counts = [int(value) for value in args.counts.split(",")]
    if not counts or any(count < 1 or count > 128 for count in counts):
        parser.error("device counts must be within 1..128")
    if not 1 <= args.duration <= 120 or not 1 <= args.interval_ms <= 60000:
        parser.error("duration must be 1..120 seconds and interval 1..60000 ms")
    build = args.build_dir.resolve()
    args.output_dir.mkdir(parents=True, exist_ok=False)
    result = {"environment": environment(build), "cases": []}
    for count in counts:
        try:
            case = stream_case(build, args.output_dir / f"devices-{count}", count,
                               args.duration, args.interval_ms)
        except Exception as error:
            case = {"status": "failed", "devices": count, "error": str(error)}
        result["cases"].append(case)
        print(json.dumps(case), flush=True)
    try:
        result["fault_and_reconnect"] = fault_case(build, args.output_dir / "fault-and-reconnect")
    except Exception as error:
        result["fault_and_reconnect"] = {"status": "failed", "error": str(error)}
    (args.output_dir / "benchmark.json").write_text(json.dumps(result, indent=2) + "\n")
    if any(case["status"] != "passed" for case in result["cases"]) or (
            result["fault_and_reconnect"]["status"] != "passed"):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
