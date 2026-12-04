# Embedded Device Telemetry & Fault Monitor

The original schedule used 15 project days in five three-day milestones. The revised planned delivery date was December 2, 2026. On December 4, 2026, the owner authorized autonomous completion of all milestones with local branches, incremental commits, merges, and annotated version tags. Actual implementation dates are recorded separately from planned dates. Remote publication requires the owner's explicit instruction.

| Milestone | Original planned dates | Version | Actual work |
| --- | --- | --- | --- |
| M1 | Nov 16–18, 2026 | v0.1.0 | Simulator implemented Nov 16. Sensor interface added Dec 4. |
| M2 | Nov 19–21, 2026 | v0.2.0 | Completed Dec 4, 2026. |
| M3 | Nov 22–24, 2026 | v0.3.0 | Completed Dec 4, 2026. |
| M4 | Nov 25–27, 2026 | v0.4.0 | Completed Dec 4, 2026. |
| M5 | Nov 28–30, 2026 | v1.0.0 | Local implementation and verification completed Dec 4, 2026. |

| Milestone | Days | Estimated complexity | Status |
| --- | --- | --- | --- |
| 1. Foundation and device simulation | 1–3 | Medium | Complete |
| 2. TCP networking | 4–6 | High | Complete |
| 3. Fault detection and recovery | 7–9 | High | Complete |
| 4. Automated scenarios and reporting | 10–12 | Medium | Complete |
| 5. CI, robustness, and portfolio release | 13–15 | Medium | Complete locally |

## Milestone 1 — Foundation and device simulation

Build a standalone simulator that emits parseable telemetry, uses configurable sensor settings, and cleanly stops its sampling thread. Establish the state model and test it directly.

| Day | Tasks | Files |
| --- | --- | --- |
| 1 | Establish C++17/CMake targets and pin dependencies. Define the telemetry sample and validate device JSON at startup. Add config tests. | `CMakeLists.txt`, `.gitignore`, `config/device.json`, `include/telemetry/`, `include/device/config.hpp`, `src/device/config.cpp`, `tests/unit/` |
| 2 | Implement a seeded sensor simulation, legal state transitions, and a bounded producer/consumer queue. Test repeatability, bounds, queue closure, and the transition table. | `include/device/`, `src/device/`, `include/telemetry/bounded_queue.hpp`, `docs/state_machine.md`, `tests/unit/` |
| 3 | Wire the simulator, timestamps, sequence numbers, error handling, and signal shutdown. Check configuration overrides and logs from the executable. Document the build and record results. | `src/device/main.cpp`, `src/common/`, `tests/simulator_smoke.py`, `README.md`, `CHANGELOG.md`, `docs/architecture.md`, `PROJECT_PLAN.md` |

Use nlohmann/json for parsing and serialization, GoogleTest for C++ unit tests and CTest for both unit and executable checks. The worker owns sensor state and uses a steady clock for pacing. The main thread owns the state machine and JSON Lines output. A finite sample limit makes local runs repeatable. The runtime exercises startup and shutdown transitions, while tests exercise the complete transition table. Threshold evaluation and fault injection arrive in Milestone 3.

- [x] Build and run CTest on Linux or WSL2.
- [x] Verify JSON records contain device ID, UTC timestamps, sequence numbers, state, and all five sensor readings.
- [x] Verify seed, sensor settings, and sample interval affect runtime behavior.
- [x] Verify legal and illegal state transitions and clean shutdown.
- [x] Pass the C++ unit tests and executable smoke test.

Verification completed on Alpine Linux 3.24.4 x86-64 in a local QEMU VM using GCC 15.2 and CMake 4.2.3. A clean Debug build fetched both pinned dependencies and passed 27 of 27 CTest entries. The executable smoke test checked SIGINT and SIGTERM while the sampler waited on a 60-second interval. A separate Windows Release build using MSVC passed 27 of 27 CTest entries with the POSIX signal checks skipped. The Linux run satisfies the platform criterion. WSL2 remains unverified on this host.

A blocked stdout sink can delay shutdown because the simulator flushes diagnostic records synchronously.

## Milestone 2 — TCP networking

| Day | Tasks |
| --- | --- |
| 4 | Specify the protocol envelope, version, message types, and frame limit in `docs/protocol.md`. Implement socket ownership, bounded frame parsing, and exact reads and writes. Exercise fragmented, combined, malformed, and truncated frames. |
| 5 | Add a TCP monitoring service and `config/monitor.json`. Use an accept loop with a bounded number of connection workers, a synchronized latest-device registry, and structured telemetry output. Define ownership when two sessions claim the same device ID. Verify two simultaneous devices. |
| 6 | Add the simulator's network sender with bounded reconnect delays, heartbeat messages, and a server timeout based on the receiver's steady clock. Check peer shutdown, timeout, reconnect, and clean service teardown. |

Accept when two devices exchange valid frames concurrently, peer closure and missing heartbeats are handled safely, reporting resumes after reconnect, and networking tests pass.

Verified on Ubuntu 24.04 with GCC 13.3. All 37 CTest entries passed, including the concurrent-stream and restart/reconnect acceptance test. Socket tests exercised fragmented reception, short writes, frame-size rejection, truncation, deadlines, and cancellation.

## Milestone 3 — Fault detection and recovery

| Day | Tasks |
| --- | --- |
| 7 | Add configurable warning and critical rules for high temperature, low voltage, high current, and missing sensor readings. Validate threshold order and write unit tests for boundaries and severity aggregation. |
| 8 | Implement hysteresis, a healthy-sample recovery window, and timestamped events on fault changes. Connect outcomes to the state machine. Distinguish sensor faults from the server's heartbeat-based availability. |
| 9 | Add JSON fault schedules keyed by device sample sequence and `scripts/inject_faults.py` scenario generation. Run warning, critical, unavailable-sensor, and recovery cases and update state documentation. |

Accept when injected faults select the documented severity and state, hysteresis prevents boundary oscillation, recovery follows the configured rule, and tests cover healthy, warning, critical, and recovery cases.

Verified on Ubuntu with all 45 CTest entries passing. The executable fault scenario checks exact warning, critical, recovering, and normal states for deterministic samples, simultaneous faults, missing/invalid data, activation and clearance. Networking acceptance also checks an injected temporary disconnection and resumed telemetry. Windows standalone checks passed 38 of 38 entries.

## Milestone 4 — Automated scenarios and reporting

| Day | Tasks |
| --- | --- |
| 10 | Build a Python integration harness that allocates loopback ports, waits for readiness with a deadline, captures output to per-run files, and always cleans up processes. Register it with CTest. |
| 11 | Exercise deterministic fault/recovery, concurrent devices, heartbeat loss, and reconnect. Validate JSON records, per-session sequence progression, and state/event ordering. Persist scenario outcomes and run metadata. |
| 12 | Add `scripts/generate_report.py` and `scripts/run_demo.py`. Build a self-contained Plotly HTML report with sensor time series, state transitions, fault markers, and scenario results. Verify chart values against captured telemetry. |

Accept when the harness launches the entire system and verifies scenarios automatically, collects logs, and generates an HTML report whose plotted values match the input records.

Verified all 46 CTest entries, including 24 Pytest scenarios. The demo's three assertions passed, its actual logs and metadata are in `reports/examples`, and its self-contained HTML report was rendered in headless Chrome for visual inspection. Tests compare graph values and embedded input records with monitor-received telemetry. Effective network configuration and the bound ephemeral port are preserved in run metadata.

## Milestone 5 — CI, robustness, and portfolio release

| Day | Tasks |
| --- | --- |
| 13 | Add GitHub Actions and CMake options for ASan/UBSan and a separate TSan job where supported. Exercise repeated shutdowns, invalid inputs, and resource limits. Resolve actionable runtime findings. |
| 14 | Run build, tests, and demo in a clean checkout. Review architecture and protocol docs, finish README commands, and generate an example report from a verified run. Include a project license. |
| 15 | Run the CI-equivalent checks locally, measure benchmarks, record actual outcomes, and review the repository for public sharing. Hosted execution follows authorized publication. Base portfolio claims on demonstrated behavior. |

Accept when a clean checkout builds and demos using the README, unit and integration tests pass, supported sanitizer runs have no known findings, benchmarks execute, and the docs and example report are ready to share. The December 4 instructions authorize local release preparation. Hosted CI execution is recorded separately after publication.

Completed local verification with 50 of 50 CTest entries passing under Release, TSan, and fresh-clone ASan/UBSan. The suites contain 46 C++ cases, three executable acceptance checks, and a Pytest collection of 31 scenarios. Instrumented demos, example regeneration, and an aggregate report succeeded. All five benchmark cases, through 50 devices, passed. The raw measurements, test outcomes, limitations, and publishing commands are in `docs/verification.md` and `docs/benchmark_results.md`. Hosted CI remains pending publication under the owner's instruction.

## Engineering risks

| Risk | Control |
| --- | --- |
| Shutdown hangs under backpressure | Bound queues, wake producers and consumers on close, and join workers. Test idle and active shutdown paths. |
| TCP boundaries are mistaken for message boundaries | Use a four-byte big-endian length prefix, cap frame size, and test fragmented reads and short writes. |
| Slow or disconnected peers consume resources | Bound workers, queues, and deadlines. Use RAII sockets and interruptible reconnect waits. |
| Wall-clock adjustments interfere with timeouts | Use UTC wall time for diagnostics and monotonic time for scheduling and heartbeat expiry. |
| Failure scenarios become timing-dependent | Key sensor faults to sample sequence, use ephemeral ports and readiness signals, and bound all subprocess waits. |
| Toolchain or dependency access delays verification | Pin dependency versions and digests, support CMake source overrides for offline builds, and verify on Linux before recording acceptance. |
| Maximum scope exceeds one developer's capacity | Keep the server thread model small, local-file diagnostics, and a single HTML report. Preserve simulation, networking, fault logic, and tests first. |
