"""Milestone 2 executable acceptance checks. Uses files to avoid pipe backpressure."""
import json
from pathlib import Path
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time


def records(path):
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_text().splitlines(keepends=True)
            if line.endswith("\n") and line.strip()]


def wait_for(predicate, detail, timeout=8):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        result = predicate()
        if result:
            return result
        time.sleep(0.01)
    raise AssertionError("Timed out waiting for " + detail)


class Processes:
    def __init__(self, directory):
        self.directory = Path(directory)
        self.children = []

    def launch(self, name, args):
        path = self.directory / (name + ".jsonl")
        stdout = path.open("w")
        stderr = path.with_suffix(".stderr").open("w")
        child = subprocess.Popen(args, stdout=stdout, stderr=stderr)
        stdout.close()
        stderr.close()
        self.children.append(child)
        return child, path

    def stop(self, child):
        if child.poll() is None:
            child.send_signal(signal.SIGTERM)
            try:
                child.wait(timeout=5)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(timeout=3)
                raise AssertionError("process required SIGKILL")
        assert child.returncode == 0, f"Process exited with {child.returncode}"

    def close(self):
        for child in reversed(self.children):
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait(timeout=3)


def hello(device="raw-device"):
    return {
        "protocol_version": 1, "type": "hello", "device_id": device,
        "session_id": "raw-session", "message_seq": 1,
        "timestamp": "2026-12-04T00:00:00.000Z", "state": "NORMAL",
    }


def send_frame(sock, message):
    payload = json.dumps(message).encode()
    sock.sendall(struct.pack("!I", len(payload)) + payload)


def main(device, monitor, source):
    source = Path(source)
    with tempfile.TemporaryDirectory(prefix="network-check-") as directory:
        processes = Processes(directory)
        try:
            config = {"bind_address": "127.0.0.1", "port": 0, "heartbeat_timeout_ms": 400,
                      "max_clients": 8, "max_devices": 16}
            monitor_config = Path(directory) / "monitor.json"
            monitor_config.write_text(json.dumps(config))

            def server(name):
                child, path = processes.launch(name, [monitor, "--config", str(monitor_config)])
                ready = wait_for(lambda: next((r for r in records(path) if r["type"] == "server_ready"), None),
                                 "server readiness")
                return child, path, ready["port"]

            server1, log1, port = server("monitor-1")
            settings = json.loads((source / "config/device.json").read_text())
            settings["sample_interval_ms"] = 20
            device_config = Path(directory) / "device.json"
            device_config.write_text(json.dumps(settings))
            first, _ = processes.launch("device-a", [device, "--config", str(device_config),
                                        "--device-id", "device-a", "--port", str(port)])
            second, _ = processes.launch("device-b", [device, "--config", str(device_config),
                                         "--device-id", "device-b", "--port", str(port)])
            wait_for(lambda: {r["device_id"] for r in records(log1) if r["type"] == "telemetry"} ==
                             {"device-a", "device-b"}, "two device streams")
            processes.stop(server1)
            config["port"] = port
            monitor_config.write_text(json.dumps(config))
            server2, log2, _ = server("monitor-2")
            wait_for(lambda: {r["device_id"] for r in records(log2) if r["type"] == "telemetry"} ==
                             {"device-a", "device-b"}, "reconnected streams")
            processes.stop(first)
            processes.stop(second)
            wait_for(lambda: len([r for r in records(log2) if r["type"] == "connectivity" and
                                  r["reason"] == "graceful"]) == 2, "graceful disconnects")

            fault_path = Path(directory) / "network-fault.json"
            fault_path.write_text(json.dumps([
                {"kind": "disconnect", "start_sample": 5, "duration_ms": 250}
            ]))
            injected, _ = processes.launch("injected-network", [
                device, "--config", str(device_config), "--device-id", "injected-network",
                "--port", str(port), "--fault-schedule", str(fault_path),
            ])
            wait_for(lambda: len([r for r in records(log2) if r["type"] == "connectivity" and
                                  r["device_id"] == "injected-network" and
                                  r["connectivity"] == "CONNECTED"]) >= 2, "injected network recovery")
            wait_for(lambda: any(r["type"] == "telemetry" and r["device_id"] == "injected-network" and
                                 r["sequence"] >= 20 for r in records(log2)), "post-injection readings")
            processes.stop(injected)

            with socket.create_connection(("127.0.0.1", port), timeout=2) as peer:
                message = hello()
                payload = json.dumps(message).encode()
                frame = struct.pack("!I", len(payload)) + payload
                for byte in frame:
                    peer.sendall(bytes([byte]))
                wait_for(lambda: any(r["type"] == "connectivity" and r["device_id"] == "raw-device" and
                                     r["connectivity"] == "CONNECTED" for r in records(log2)), "fragmented hello")
                wait_for(lambda: any(r["type"] == "connectivity" and r["device_id"] == "raw-device" and
                                     r["reason"] == "heartbeat_timeout" for r in records(log2)), "heartbeat timeout")

            before = len([r for r in records(log2) if r["type"] == "connection_error"])
            for payload in (b"{", struct.pack("!I", 65537)):
                with socket.create_connection(("127.0.0.1", port), timeout=2) as peer:
                    peer.sendall((struct.pack("!I", len(payload)) + payload) if payload == b"{" else payload)
            wait_for(lambda: len([r for r in records(log2) if r["type"] == "connection_error"]) >= before + 2,
                     "malformed peers")
            assert server2.poll() is None
            processes.stop(server2)
        finally:
            processes.close()
    print("Concurrent streams, reconnect, framing, heartbeat timeout, malformed peers and shutdown passed.")


if __name__ == "__main__":
    main(*sys.argv[1:])
