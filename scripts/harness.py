"""Process ownership, readiness polling, and structured-log access shared by tests and tools."""
from __future__ import annotations

from datetime import datetime, timezone
import json
from pathlib import Path
import platform
import signal
import socket
import struct
import subprocess
import time
from typing import Callable, Any


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


def records(path: Path) -> list[dict]:
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines(keepends=True)
            if line.endswith("\n") and line.strip()]


def wait_for(predicate: Callable[[], Any], detail: str, timeout: float = 10) -> Any:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = predicate()
        if result:
            return result
        time.sleep(0.01)
    raise AssertionError("Timed out waiting for " + detail)


class Processes:
    def __init__(self, directory: Path | str):
        self.directory = Path(directory)
        self.directory.mkdir(parents=True, exist_ok=True)
        self.children: list[subprocess.Popen] = []
        self.logs: dict[int, Path] = {}

    def launch(self, name: str, args: list[str]) -> tuple[subprocess.Popen, Path]:
        path = self.directory / (name + ".jsonl")
        with path.open("x", encoding="utf-8") as stdout, path.with_suffix(".stderr").open(
                "x", encoding="utf-8") as stderr:
            child = subprocess.Popen(args, stdout=stdout, stderr=stderr)
        self.children.append(child)
        self.logs[child.pid] = path
        return child, path

    def stop(self, child: subprocess.Popen) -> None:
        if child.poll() is None:
            child.send_signal(signal.SIGTERM)
            try:
                child.wait(timeout=5)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(timeout=3)
                raise AssertionError("process required SIGKILL")
        if child.returncode != 0:
            stderr = self.logs[child.pid].with_suffix(".stderr").read_text(encoding="utf-8")
            raise AssertionError(f"Process exited with {child.returncode}: {stderr}")

    def close(self) -> None:
        for child in reversed(self.children):
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait(timeout=3)


class Run(Processes):
    def __init__(self, directory: Path, build_dir: Path, source: Path):
        super().__init__(directory)
        self.build_dir = build_dir.resolve()
        self.source = source.resolve()
        self.server_config = json.loads((source / "config/monitor.json").read_text(encoding="utf-8"))
        self.server_config["port"] = 0
        self.device_config = json.loads((source / "config/device.json").read_text(encoding="utf-8"))
        self.device_config["sample_interval_ms"] = 25
        for model in self.device_config["sensors"].values():
            model["jitter"] = 0
        self.server_log: Path | None = None
        self.port: int | None = None
        self.started = time.monotonic()
        self.metadata = {"started_at": utc_now(), "platform": platform.platform(),
                         "python": platform.python_version(), "devices": {}}
        self.write_metadata()

    def __enter__(self) -> Run:
        return self

    def __exit__(self, *_exc) -> None:
        self.close()
        self.metadata["finished_at"] = utc_now()
        self.metadata["duration_seconds"] = time.monotonic() - self.started
        self.write_metadata()

    def write_metadata(self) -> None:
        (self.directory / "metadata.json").write_text(
            json.dumps(self.metadata, indent=2) + "\n", encoding="utf-8")

    def monitor(self, name: str = "monitor", **overrides) -> subprocess.Popen:
        self.server_config.update(overrides)
        config = self.directory / (name + "-config.json")
        config.write_text(json.dumps(self.server_config, indent=2), encoding="utf-8")
        child, self.server_log = self.launch(
            name, [str(self.build_dir / "telemetry_monitor"), "--config", str(config)])
        ready = wait_for(
            lambda: next((r for r in records(self.server_log) if r["type"] == "server_ready"), None),
            f"{name} readiness", timeout=15,
        )
        self.port = ready["port"]
        self.metadata["server_config"] = dict(self.server_config)
        self.metadata["bound_port"] = self.port
        self.write_metadata()
        return child

    def device(self, name: str = "device-1", samples: int | None = None,
               schedule: list[dict] | None = None, **overrides) -> tuple[subprocess.Popen, Path]:
        if self.port is None:
            raise RuntimeError("start the monitor before a network device")
        config = json.loads(json.dumps(self.device_config))
        config.update(overrides)
        config["device_id"] = overrides.get("device_id", name)
        config["network"]["enabled"] = True
        config["network"]["port"] = self.port
        config_path = self.directory / (name + "-config.json")
        config_path.write_text(json.dumps(config, indent=2), encoding="utf-8")
        args = [str(self.build_dir / "device_simulator"), "--config", str(config_path)]
        if samples is not None:
            args += ["--samples", str(samples)]
        if schedule is not None:
            fault_path = self.directory / (name + "-faults.json")
            fault_path.write_text(json.dumps(schedule, indent=2), encoding="utf-8")
            args += ["--fault-schedule", str(fault_path)]
        self.metadata["devices"][name] = {"config": config, "schedule": schedule or [], "samples": samples}
        self.write_metadata()
        return self.launch(name, args)

    def received(self, kind: str | None = None, device_id: str | None = None) -> list[dict]:
        values = records(self.server_log) if self.server_log else []
        return [r for r in values if (kind is None or r["type"] == kind) and
                (device_id is None or r.get("device_id") == device_id)]

    def peer(self) -> socket.socket:
        return socket.create_connection(("127.0.0.1", self.port), timeout=3)


def hello(device: str = "raw-device") -> dict:
    return {"protocol_version": 1, "type": "hello", "device_id": device,
            "session_id": "raw-session", "message_seq": 1, "timestamp": utc_now(), "state": "NORMAL"}


def send_frame(sock: socket.socket, message: dict) -> None:
    payload = json.dumps(message).encode()
    sock.sendall(struct.pack("!I", len(payload)) + payload)


def validate_telemetry(record: dict) -> None:
    assert record["type"] == "telemetry"
    assert record["protocol_version"] == 1
    assert record["state"] in {"INITIALIZING", "NORMAL", "WARNING", "FAULT", "RECOVERING", "OFFLINE"}
    assert type(record["sequence"]) is int and record["sequence"] > 0
    assert set(record["readings"]) == {
        "temperature_c", "voltage_v", "current_a", "cpu_percent", "memory_percent",
    }
    import math
    for value in record["readings"].values():
        assert value is None or (type(value) in (int, float) and math.isfinite(value))
    for field in ("timestamp", "received_at"):
        assert record[field].endswith("Z")
        datetime.fromisoformat(record[field].replace("Z", "+00:00"))
