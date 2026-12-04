# Changelog

## 1.0.0 — 2026-12-04

- Completed local implementation and verification of all five milestones.
- Added Linux build presets, separate ASan/UBSan and TSan configurations, and a GitHub Actions matrix with diagnostic artifacts.
- Hardened protocol input with frame and nesting bounds, duplicate-key rejection, calendar checks, early address validation, and malformed UTF-8 isolation.
- Propagated monitor diagnostic failures to a nonzero exit status and tested a real write failure.
- Verified 50 CTest entries per configuration, including 46 C++ cases and 31 Pytest scenarios.
- Measured workloads from 1 to 50 devices, fault-processing delay, reconnect time, CPU, and RSS. Recorded raw measurements and scope limits.
- Verified an isolated local clone, instrumented demos, example regeneration, and aggregate HTML diagnostics.
- Added the final README, MIT license, contribution guide, interview preparation, and three resume-bullet alternatives.
- Prepared annotated milestone tags using actual development history. Hosted CI execution follows authorized publication.

### Milestone 4 — Automated tests and reports

- Added a shared Python process harness, deadline-based readiness checks, log collection, and Pytest result metadata.
- Verified 24 integration scenarios covering sensors, multiple devices, liveness, malformed peers, reconnection, and report data.
- Added a self-contained Plotly report, a verified two-device demo, actual example captures, and a rendered documentation screenshot.
- Corrected the report test to inspect script element attributes rather than matching URLs inside the embedded Plotly runtime.

### Milestone 3 — Fault detection and recovery

- Added configurable high/low fault rules, per-sensor severity, hysteresis, and consecutive healthy recovery.
- Added deterministic sensor override windows, missing data, and timed network outages.
- Added structured fault activation, severity-change, and clearance events and the state-machine Mermaid diagram.
- Verified all 45 Linux CTest entries and 38 Windows standalone entries.

### Milestone 2 — TCP networking

- Added POSIX socket ownership, bounded framing, versioned JSON validation, and a concurrent monitoring service.
- Added a bounded device sender queue with heartbeat generation and exponential reconnect delays.
- Added multi-device, reconnect, heartbeat-timeout, malformed-message, and partial-I/O acceptance checks.
- Added protocol documentation and recorded threading and delivery decisions.

- Added a sensor interface owned by the sampling worker so hardware sources can replace the simulation.
- Added tests for sensor exceptions and interruption of the sampling wait.
- Recorded the original planned dates and the December 4 authorization for autonomous completion.

### Milestone 1 — Foundation and device simulation

- Added a C++17 simulator with validated JSON configuration and seeded temperature, voltage, current, CPU utilization, and memory utilization models.
- Added a bounded sampling queue, device state machine, UTC JSON Lines diagnostics, and graceful shutdown.
- Added CMake, GoogleTest unit suites, and a CTest executable smoke test.
- Documented Linux build and demo commands, component responsibilities, state transitions, and the 15-day roadmap.
- Verified 26 unit cases and the executable smoke test on Linux, including SIGINT and SIGTERM shutdown.
