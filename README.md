# Embedded Device Telemetry & Fault Monitor

A C++17 device simulator that generates temperature, voltage, current, CPU utilization, and memory utilization readings and writes timestamped JSON Lines diagnostics. The project plan adds TCP monitoring, fault detection and recovery, and automated reports in later milestones.

## Build and run

On Ubuntu 22.04 or newer, including Ubuntu under WSL2, install the build tools from the project root.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build python3
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

On Alpine Linux, install the toolchain with `apk add cmake ninja g++ python3` and run the same CMake and CTest commands.

CMake downloads pinned versions of nlohmann/json and GoogleTest during the first configure. For an offline configure, add `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=/path/to/json-3.11.3` and `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/path/to/googletest-1.15.2` with the corresponding extracted sources. Use `-DBUILD_TESTING=OFF` for a simulator-only build without GoogleTest or Python.

```sh
./build/device_simulator --config config/device.json --samples 8
./build/device_simulator --config config/device.json > device.jsonl
```

The first command exits after eight readings. Stop the continuous run with Ctrl+C or SIGTERM. The simulator records startup, first sample, and shutdown in the same output stream as its measurements.

## Device configuration

Edit [`config/device.json`](config/device.json) or supply a different file with `--config`. The device ID supports 1–64 ASCII letters, digits, underscores, or hyphens. The simulator takes its first sample immediately, then waits the configured interval of 1–60,000 ms between samples.

Each sensor model contains a minimum, a nominal value, a maximum, and a jitter amplitude in the sensor's units. A fixed unsigned 32-bit seed and sensor model reproduce the readings for a given sample sequence on the same build. The simulator rejects invalid settings before starting its worker.

- [15-day plan and status](PROJECT_PLAN.md)
- [Architecture](docs/architecture.md)
- [Device state machine](docs/state_machine.md)
- [Changelog](CHANGELOG.md)
