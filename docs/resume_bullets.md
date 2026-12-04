# Resume bullet alternatives

**Embedded Device Telemetry & Fault Monitor | C++, Python, Linux, TCP/IP, CMake**

## Firmware and Embedded Software Engineering

- Implemented a multithreaded C++17 device simulator with five sensor models, configurable warning/critical thresholds, hysteresis, and state-based fault recovery.
- Built a Python fault-injection harness to verify sensor failures, device-state transitions, heartbeat loss, and recovery using timestamped diagnostics.
- Validated concurrent monitoring of 50 simulated devices at a 100 ms sampling interval in a Linux VM.

## Systems Software and C++ Engineering

- Developed a POSIX TCP telemetry client and concurrent monitoring service with RAII socket ownership, bounded JSON framing, operation deadlines, and automatic reconnection.
- Designed thread ownership and bounded queues for sampling, fault evaluation, and network delivery, with synchronized device tracking and graceful shutdown.
- Built reproducible measurements for throughput, median/p95 capture-to-receive delay, process CPU/RSS, fault processing, and reconnect time across 1–50 simulated devices.

## General Software Engineering

- Built an end-to-end C++ and Python monitoring system with deterministic fault injection, concurrent device telemetry, recovery validation, and self-contained HTML diagnostics.
- Automated process lifecycle, structured-log validation, and graph-data checks with Pytest and CMake/CTest, and configured Linux CI with separate sanitizer builds.

## Evidence and interpretation

The 50-device observation comes from a short controlled VM workload at 100 ms sampling. Environment, raw data, and limits are documented in [benchmark_results.md](benchmark_results.md). Use those conditions when discussing capacity or performance.

Test and sanitizer outcomes are listed in [verification.md](verification.md). Hosted CI execution remains a separate publication step. Choose the bullets that match what you can independently explain and demonstrate in an interview.
