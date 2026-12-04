import struct
import json
import resource
import sys

import pytest

from harness import hello, records, send_frame, validate_telemetry, wait_for


def finish(run, child):
    child.wait(timeout=10)
    run.stop(child)
    wait_for(lambda: any(r.get("reason") == "graceful" for r in run.received("connectivity")),
             "graceful device disconnect")


def test_single_device_and_deterministic_samples(run):
    run.monitor()
    first, first_log = run.device("seed-a", samples=12)
    finish(run, first)
    second, second_log = run.device("seed-b", samples=12)
    finish(run, second)
    first_values = [r["readings"] for r in records(first_log) if r["type"] == "telemetry"]
    second_values = [r["readings"] for r in records(second_log) if r["type"] == "telemetry"]
    assert first_values == second_values and len(first_values) == 12
    for name in ("seed-a", "seed-b"):
        values = run.received("telemetry", name)
        assert [r["sequence"] for r in values] == list(range(1, 13))
        for value in values:
            validate_telemetry(value)


def test_concurrent_devices(run):
    run.monitor()
    children = [run.device(f"concurrent-{i}", samples=20)[0] for i in range(5)]
    wait_for(lambda: len({r["device_id"] for r in run.received("telemetry")}) == 5, "five streams")
    for child in children:
        child.wait(timeout=10)
        run.stop(child)
    wait_for(lambda: len([r for r in run.received("connectivity") if r["reason"] == "graceful"]) == 5,
             "all graceful disconnects")
    connected = set()
    maximum = 0
    for event in run.received("connectivity"):
        if event["connectivity"] == "CONNECTED":
            connected.add(event["device_id"])
        else:
            connected.discard(event["device_id"])
        maximum = max(maximum, len(connected))
    assert maximum >= 2


@pytest.mark.parametrize("sensor,value,severity,state", [
    ("temperature_c", 64, "warning", "WARNING"),
    ("temperature_c", 75, "critical", "FAULT"),
    ("voltage_v", 4.7, "critical", "FAULT"),
    ("current_a", 1.45, "critical", "FAULT"),
    ("memory_percent", None, "critical", "FAULT"),
    ("cpu_percent", 101, "critical", "FAULT"),
])
def test_sensor_fault_and_recovery(run, sensor, value, severity, state):
    run.monitor()
    schedule = [{"kind": "sensor", "sensor": sensor, "start_sample": 4, "end_sample": 9, "value": value}]
    child, _ = run.device(samples=16, schedule=schedule)
    finish(run, child)
    samples = {r["sequence"]: r for r in run.received("telemetry", "device-1")}
    assert samples[3]["state"] == "NORMAL"
    assert samples[4]["state"] == state
    assert samples[9]["state"] == "RECOVERING"
    assert samples[12]["state"] == "NORMAL"
    events = run.received("fault_event")
    assert [(e["action"], e["severity"]) for e in events] == [("activated", severity), ("cleared", "none")]
    assert events[0]["sensor"] == sensor and events[0]["sequence"] == 4


def test_simultaneous_faults(run):
    run.monitor()
    schedule = [
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 4, "end_sample": 8, "value": 75},
        {"kind": "sensor", "sensor": "voltage_v", "start_sample": 5, "end_sample": 11, "value": 4.7},
    ]
    child, _ = run.device(samples=18, schedule=schedule)
    finish(run, child)
    samples = {r["sequence"]: r for r in run.received("telemetry")}
    assert samples[8]["state"] == "FAULT"
    assert samples[11]["state"] == "RECOVERING"
    assert samples[14]["state"] == "NORMAL"
    assert len(run.received("fault_event")) == 4


def test_heartbeat_keeps_slow_sampling_device_connected(run):
    run.monitor(heartbeat_timeout_ms=700)
    child, _ = run.device(sample_interval_ms=3000)
    wait_for(lambda: len(run.received("heartbeat")) >= 3, "three idle heartbeats")
    assert not [r for r in run.received("connectivity") if r["connectivity"] == "DISCONNECTED"]
    run.stop(child)


def test_missing_heartbeat(run):
    run.monitor(heartbeat_timeout_ms=150)
    with run.peer() as peer:
        send_frame(peer, hello())
        wait_for(lambda: any(r["reason"] == "heartbeat_timeout" for r in run.received("connectivity")),
                 "heartbeat loss")
    assert run.received("hello")[0]["state"] == "NORMAL"


def test_termination_and_device_restart(run):
    run.monitor()
    child, _ = run.device("restart-device")
    wait_for(lambda: len(run.received("telemetry")) >= 3, "initial stream")
    first_session = run.received("hello")[0]["session_id"]
    child.kill()
    child.wait(timeout=3)
    wait_for(lambda: any(r["reason"] == "unexpected_disconnect" for r in run.received("connectivity")),
             "abrupt device loss")
    restarted, _ = run.device("restart-process", samples=10, device_id="restart-device")
    finish(run, restarted)
    sessions = {r["session_id"] for r in run.received("hello")}
    assert len(sessions) == 2 and first_session in sessions


def test_temporary_network_disconnect(run):
    run.monitor()
    schedule = [{"kind": "disconnect", "start_sample": 5, "duration_ms": 300}]
    child, _ = run.device(samples=35, schedule=schedule)
    finish(run, child)
    events = run.received("connectivity")
    assert len([e for e in events if e["connectivity"] == "CONNECTED"]) == 2
    samples = run.received("telemetry")
    assert samples[-1]["sequence"] == 35
    assert samples[0]["session_id"] == samples[-1]["session_id"]


def test_server_restart(run):
    server = run.monitor()
    port = run.port
    child, _ = run.device()
    wait_for(lambda: len(run.received("telemetry")) >= 3, "initial stream")
    run.stop(server)
    run.monitor("monitor-restarted", port=port)
    wait_for(lambda: len(run.received("telemetry")) >= 3, "stream after server restart")
    run.stop(child)


@pytest.mark.parametrize("mutation", ["version", "sequence", "identity", "type"])
def test_invalid_protocol_disconnects_only_the_offending_peer(run, mutation):
    run.monitor()
    with run.peer() as peer:
        message = hello()
        send_frame(peer, message)
        wait_for(lambda: run.received("hello"), "raw hello")
        message["type"] = "heartbeat"
        message["message_seq"] = 2
        if mutation == "version":
            message["protocol_version"] = 99
        elif mutation == "sequence":
            message["message_seq"] = 4
        elif mutation == "identity":
            message["device_id"] = "different"
        else:
            message["type"] = "unknown"
        send_frame(peer, message)
        wait_for(lambda: run.received("connection_error"), "protocol rejection")
    child, _ = run.device("healthy-after-rejection", samples=5)
    finish(run, child)
    assert len(run.received("telemetry")) == 5


@pytest.mark.parametrize("frame", [b"\0\0\0\0", struct.pack("!I", 65537), b"\0\0\0\x02{}"])
def test_malformed_frames(run, frame):
    run.monitor()
    with run.peer() as peer:
        peer.sendall(frame)
        wait_for(lambda: run.received("connection_error"), "invalid frame rejection")


def test_duplicate_active_device_id(run):
    run.monitor()
    with run.peer() as first, run.peer() as second:
        send_frame(first, hello())
        wait_for(lambda: run.received("hello"), "first identity")
        send_frame(second, hello())
        wait_for(lambda: run.received("connection_error"), "duplicate identity rejection")
        assert len([e for e in run.received("connectivity") if e["connectivity"] == "CONNECTED"]) == 1


def test_connection_limit(run):
    run.monitor(max_clients=1)
    with run.peer() as first:
        send_frame(first, hello())
        wait_for(lambda: run.received("hello"), "first connection")
        with run.peer():
            wait_for(lambda: run.received("connection_rejected"), "connection capacity rejection")


def test_registry_capacity_is_bounded(run):
    run.monitor(max_devices=1)
    first, _ = run.device("registered", samples=5)
    finish(run, first)
    with run.peer() as peer:
        send_frame(peer, hello("another-id"))
        wait_for(lambda: any("registry capacity" in r["detail"] for r in run.received("connection_error")),
                 "registry capacity rejection")


@pytest.mark.parametrize("payload", [
    b'{"type":"hello","type":"heartbeat"}',
    b"[" * 30 + b"0" + b"]" * 30,
])
def test_duplicate_keys_and_deep_json(run, payload):
    run.monitor()
    with run.peer() as peer:
        peer.sendall(struct.pack("!I", len(payload)) + payload)
        wait_for(lambda: run.received("connection_error"), "bounded JSON parsing")


def test_partial_body_has_an_overall_deadline(run):
    run.monitor(heartbeat_timeout_ms=150)
    with run.peer() as peer:
        peer.sendall(struct.pack("!I", 100) + b"{")
        wait_for(lambda: run.received("connection_error"), "partial body timeout")
        assert run.received("connection_error")[0]["detail"] == "socket timeout"


def test_monitor_output_failure_returns_nonzero(run):
    config = run.directory / "limited-monitor-config.json"
    config.write_text(json.dumps(run.server_config))
    launcher = (
        "import os,signal,sys; signal.signal(signal.SIGXFSZ,signal.SIG_IGN);"
        "os.execv(sys.argv[1],sys.argv[1:])"
    )
    child, path = run.launch("limited-monitor", [
        sys.executable, "-c", launcher, str(run.build_dir / "telemetry_monitor"),
        "--config", str(config),
    ])
    ready = wait_for(lambda: next((r for r in records(path) if r["type"] == "server_ready"), None),
                     "limited monitor readiness")
    run.port = ready["port"]
    limit = path.stat().st_size + 1
    resource.prlimit(child.pid, resource.RLIMIT_FSIZE, (limit, limit))
    with run.peer() as peer:
        send_frame(peer, hello())
        child.wait(timeout=5)
    assert child.returncode == 1
    path.rename(path.with_suffix(".truncated"))


def test_invalid_utf8_peer_does_not_stop_monitor(run):
    server = run.monitor()
    payload = b'{"type":"\xff"}'
    with run.peer() as peer:
        peer.sendall(struct.pack("!I", len(payload)) + payload)
        wait_for(lambda: run.received("connection_error"), "invalid UTF-8 rejection")
    assert server.poll() is None
    child, _ = run.device("after-invalid-utf8", samples=5)
    finish(run, child)
    assert len(run.received("telemetry")) == 5
