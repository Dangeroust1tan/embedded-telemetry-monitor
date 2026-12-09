# Embedded Device Telemetry & Fault Monitor

[![Linux verification](https://github.com/Dangeroust1tan/embedded-telemetry-monitor/actions/workflows/ci.yml/badge.svg)](https://github.com/Dangeroust1tan/embedded-telemetry-monitor/actions/workflows/ci.yml)

A Linux C++17 system that simulates embedded sensors, streams telemetry over TCP, detects configurable faults, and records recovery and connectivity events. Python drives repeatable scenarios and builds offline HTML diagnostic reports from the captured data.

The project brings together firmware-style state handling and software diagnostics in a system that runs entirely on a development machine. Sensor sources can be replaced through a small interface.

Hosted CI status becomes available after the workflow is published and run. Local verification results and environment limits are recorded in [verification.md](docs/verification.md).

## System

```mermaid
flowchart LR
    Config[JSON configuration] --> Sampler[Sensor source and sampling thread]
    Sampler --> Samples[Bounded sample queue]
    Samples --> Device[Device state and fault evaluator]
    Schedule[Sequence-based fault schedule] --> Device
    Device --> Local[Device JSON Lines]
    Device --> Queue[Bounded outgoing queue]
    Queue --> Client[TCP sender and heartbeats]
    Client --> Server[Monitor connection workers]
    Server --> Registry[Latest-device registry]
    Server --> Logs[Received telemetry and connectivity logs]
    Logs --> Python[Python verification and Plotly report]
```

- Five changing, seeded sensor models with configurable ranges and sampling intervals.
- Device health states, warning/critical severity, per-sensor hysteresis, and consecutive healthy recovery.
- POSIX TCP with bounded length-prefixed JSON frames, partial-I/O handling, heartbeats, and reconnect.
- Concurrent device connections with limits on clients, remembered device IDs, frames, and queues.
- Timestamped telemetry, fault activation and clearance, state transitions, and server-observed connectivity.
- GoogleTest and Pytest, CMake/CTest, sanitizer presets, and a Linux GitHub Actions workflow.

```mermaid
stateDiagram-v2
    [*] --> INITIALIZING
    INITIALIZING --> NORMAL: healthy sample
    INITIALIZING --> WARNING: warning
    INITIALIZING --> FAULT: critical
    NORMAL --> WARNING: warning
    NORMAL --> FAULT: critical
    WARNING --> FAULT: critical
    WARNING --> RECOVERING: all clear
    FAULT --> RECOVERING: all clear
    RECOVERING --> WARNING: warning returns
    RECOVERING --> FAULT: critical returns
    RECOVERING --> NORMAL: healthy window
    NORMAL --> OFFLINE: shutdown
    WARNING --> OFFLINE: shutdown
    FAULT --> OFFLINE: shutdown
    RECOVERING --> OFFLINE: shutdown
    INITIALIZING --> OFFLINE: shutdown
```

The monitor's `CONNECTED` and `DISCONNECTED` events describe the transport session. Device-reported health remains separate. Full transition and hysteresis rules are in [state_machine.md](docs/state_machine.md).

## Build and test

Use Ubuntu 24.04 or a comparable Linux distribution, including Ubuntu under WSL2. Required tools are a C++17 compiler, CMake 3.22+, Ninja, and Python 3.10+ with virtual-environment support.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build python3-venv
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

CMake downloads nlohmann/json 3.11.3 and GoogleTest 1.15.2 using pinned SHA-256 digests. Pytest and Plotly versions are in `requirements.txt`. For an offline configure, supply extracted sources through `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` and `FETCHCONTENT_SOURCE_DIR_GOOGLETEST`.

Run the Python scenarios directly or use the CTest entry above.

```sh
.venv/bin/python -m pytest tests/integration --build-dir build/debug --artifacts-dir reports/tests -q
```

The `release`, `asan`, and `tsan` presets use separate build directories.

```sh
cmake --preset asan
cmake --build --preset asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --preset asan
cmake --preset tsan
cmake --build --preset tsan
TSAN_OPTIONS=halt_on_error=1 ctest --preset tsan
```

The address preset combines AddressSanitizer and UndefinedBehaviorSanitizer. ThreadSanitizer runs separately. Linux shadow-memory restrictions and the tested settings are documented in [verification.md](docs/verification.md). A simulator-only build can use `-DBUILD_TESTING=OFF` with ordinary CMake commands.

## Run the system

The demo launches two devices, applies sensor faults and a network outage, verifies recovery, and prints the report path. Each run preserves its logs, effective configuration, metadata, and results in a new directory.

```sh
.venv/bin/python scripts/run_demo.py --build-dir build/debug
```

Start the monitor and devices manually in separate terminals.

```sh
./build/debug/telemetry_monitor --config config/monitor.json > monitor.jsonl
./build/debug/device_simulator --config config/device.json --device-id device-a --host 127.0.0.1 --port 9000
./build/debug/device_simulator --config config/device.json --device-id device-b --host 127.0.0.1 --port 9000
```

For a finite standalone run, use `./build/debug/device_simulator --samples 8`. Stop continuous processes with Ctrl+C or SIGTERM.

The device JSON defines the ID, sample cadence, PRNG seed, sensor models, networking, and fault rules. Its default networking setting is disabled for standalone use. Supplying `--host` or `--port` enables TCP. The monitor configuration controls bind address, port, heartbeat timeout, client limit, and registry capacity. Port zero requests an ephemeral server port, reported in its `server_ready` record.

Example sensor and threshold settings are shown below. The supplied configuration contains all five models and rules.

```json
{
  "temperature_c": {"minimum": 30, "nominal": 44, "maximum": 75, "jitter": 0.5}
}
```

```json
{
  "sensor": "temperature_c", "direction": "high",
  "warning": 60, "critical": 70, "hysteresis": 3
}
```

Generate and apply a deterministic schedule.

```sh
.venv/bin/python scripts/inject_faults.py --output reports/fault-schedule.json
./build/debug/device_simulator --host 127.0.0.1 --port 9000 --fault-schedule reports/fault-schedule.json --samples 65
```

A schedule can replace sensor readings, mark them unavailable with null, or close the client connection temporarily. The integration harness also tests abrupt device termination and process restart.

An event excerpt from the included capture shows fault activation.

```json
{
  "type": "fault_event",
  "device_id": "demo-faulty",
  "timestamp": "2026-12-04T19:09:28.695Z",
  "sequence": 5,
  "sensor": "temperature_c",
  "severity": "warning",
  "action": "activated",
  "state": "WARNING"
}
```

## Reports and measurements

Download and open the [example HTML report](reports/examples/diagnostics.html) locally. The [actual capture files](reports/examples) include its configurations, source logs, metadata, and three demo assertions. The report embeds Plotly, all five sensor graphs, device states, fault markers, connectivity events, and test outcomes.

![Example telemetry diagnostic report](docs/diagnostic-report.png)

Regenerate the example from its captured data.

```sh
.venv/bin/python scripts/generate_report.py reports/examples --output reports/regenerated.html
```

Build the optimized applications and measure defined workloads.

```sh
cmake --preset release
cmake --build --preset release
.venv/bin/python scripts/benchmark.py --build-dir build/release --output-dir reports/my-benchmark --counts 1,5,10,25,50 --duration 5 --interval-ms 100
```

The verified 50-device workload at 100 ms sampling received 2,578 samples in 5.246 seconds, about 491.44 samples/s. Median capture-to-receive delay was 3.0 ms and p95 was 10.0 ms in the four-vCPU Ubuntu VM. The measured windows were approximately five seconds.

The benchmark records accepted telemetry per second, capture-to-receive median/p95 delay, sampled RSS, process CPU, fault processing delay, and reconnect time. Use a new output directory for every run. Results, environment details, and measurement limits are in [benchmark_results.md](docs/benchmark_results.md).

## Source and design

```text
config/                 Device and monitor settings
include/                Device, telemetry, networking, monitoring, and common interfaces
src/device/             Sensors, sampling, faults, schedules, state machine, and CLI
src/networking/         Socket ownership, framing, sender, and reconnect loop
src/monitoring/         Concurrent TCP service and synchronized registry
src/common/             JSON logging, protocol, timestamps, and network settings
tests/unit/             GoogleTest cases
tests/integration/      Pytest process and report scenarios
scripts/                Shared harness, demo, fault schedules, reports, and benchmarks
docs/                   Architecture, protocol, verification, and interview guide
reports/examples/       Verified example and its source capture
```

The device has separate sampling, state/logging, and network-sending owners. A connection worker owns one server socket. Mutexes protect queue predicates, the registry, and log writes. Socket waits use monotonic deadlines and observe shutdown. The bounded network queue preserves sampling progress during outages, with an explicit drop policy. The monitor retains the latest sample per remembered device and streams history to files.

Current limits include IPv4 literal addresses or localhost, unencrypted local TCP, per-connection worker threads, synchronous diagnostic output, and best-effort delivery without acknowledgment or durable replay. A blocked log sink can delay shutdown. The simulator models sensor behavior per sample rather than physical thermal time constants. These limits and the tested capacity bounds are documented in the [architecture](docs/architecture.md) and [protocol](docs/protocol.md).

Possible extensions include a deadline-aware hardware sensor source, authenticated transport, durable spooling, and an event loop for much larger connection counts.

- [Original roadmap and actual progress](PROJECT_PLAN.md)
- [Engineering decisions and discovered issues](docs/engineering_decisions.md)
- [Interview preparation and coding exercises](docs/interview_preparation.md)
- [Resume bullet alternatives](docs/resume_bullets.md)
- [Contribution and local verification](CONTRIBUTING.md)

Project source is available under the [MIT License](LICENSE). External dependencies retain their upstream licenses.
