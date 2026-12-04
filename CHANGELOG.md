# Changelog

## Unreleased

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
