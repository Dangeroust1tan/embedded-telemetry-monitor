# Changelog

## Unreleased

### Milestone 1 — Foundation and device simulation

- Added a C++17 simulator with validated JSON configuration and seeded temperature, voltage, current, CPU utilization, and memory utilization models.
- Added a bounded sampling queue, device state machine, UTC JSON Lines diagnostics, and graceful shutdown.
- Added CMake, GoogleTest unit suites, and a CTest executable smoke test.
- Documented Linux build and demo commands, component responsibilities, state transitions, and the 15-day roadmap.
- Verified 26 unit cases and the executable smoke test on Linux, including SIGINT and SIGTERM shutdown.
