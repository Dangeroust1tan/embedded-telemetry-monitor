# Measured benchmark results

Measured December 4, 2026, using actual simulated-device processes. All five workload cases and the fault/reconnect case passed. Raw measurements and executable SHA-256 digests are in [measurements/benchmark.json](measurements/benchmark.json).

## Environment and workload

- Host processor observed through the Windows registry was an Intel Core i7-12700H with 20 logical processors.
- Ubuntu 24.04 x86-64 guest under QEMU 11.1.0 TCG emulation, configured with four virtual CPUs and 6 GiB RAM. Linux reported 6,066,384 kB usable memory.
- Kernel 6.8.0-147-generic, glibc 2.39, Ubuntu GCC 13.3.0, and CMake 3.28.3.
- Release preset with -O3 -DNDEBUG and no sanitizer instrumentation.
- Devices sampled every 100 ms with individual seeds and the configured sensor models. Monitor heartbeat timeout was 5,000 ms.
- Measurement started after every device produced telemetry. Every device stayed running and contributed during its window, with no observed connection losses.
- No other project build ran during these windows. Normal host background activity was not controlled.

## Observations

CPU percentages use one guest CPU as 100%. Total CPU and RSS include the monitor and all device processes. RSS is a sampled peak.

| Devices | Window (s) | Received samples | Samples/s | Median delay (ms) | p95 delay (ms) | Server CPU | Total CPU | Server RSS (MiB) | Summed RSS (MiB) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 5.027 | 49 | 9.75 | 2.000 | 5.600 | 2.19% | 5.77% | 3.93 | 8.07 |
| 5 | 5.006 | 248 | 49.54 | 2.000 | 4.000 | 7.59% | 24.57% | 4.07 | 24.93 |
| 10 | 5.023 | 496 | 98.75 | 3.000 | 8.000 | 15.13% | 49.77% | 4.21 | 45.92 |
| 25 | 5.116 | 1260 | 246.27 | 2.000 | 6.000 | 33.23% | 102.22% | 4.66 | 108.89 |
| 50 | 5.246 | 2578 | 491.44 | 3.000 | 10.000 | 70.91% | 198.25% | 5.21 | 213.74 |

The largest tested workload used 50 simultaneous devices and received 2,578 samples in 5.246 seconds. This establishes behavior under the listed conditions. A maximum-capacity or long-duration saturation study was not performed.

## Fault and reconnect measurements

A separate case used a 30 ms sampling interval, temperature fault and recovery, and a 300 ms injected network outage.

| Observation | Measured value |
| --- | --- |
| Capture-to-fault detection median | 1.000 ms |
| Capture-to-fault detection p95 | 1.000 ms |
| Fault-event observations | 2 |
| Disconnect trigger to accepted reconnect hello | 313.000 ms |
| Reconnect beyond the configured 300 ms pause | 13.000 ms |

The two fault observations are activation and clearance in one controlled run. This is a functional measurement with a small sample count. Physical sensor response and waiting until the next sample are outside this interval.

## Definitions and limits

Capture-to-receive delay subtracts the device capture timestamp from the monitor's reception timestamp. It includes device queuing, serialization, transport, parsing, and entry into the logger. Both processes used the same guest clock. Timestamps have millisecond resolution. Percentile interpolation can produce fractional values.

Throughput counts received telemetry within the UTC window and divides by its monotonic elapsed duration. It excludes heartbeats and diagnostic event frames.

CPU comes from /proc process counters. RSS is sampled every approximately 50 ms and can miss shorter peaks. Summed RSS counts shared pages in each process. Host CPU used by QEMU and the Python measurement process is outside these totals, while their scheduling effects can influence the result.

The highest-load case shows increasing delay and CPU use. Per-connection threads, JSON allocation and validation, and serialized log output are plausible scaling costs. No profiler was used to attribute an exact share to each operation.

## Reproduce

~~~sh
cmake --preset release
cmake --build --preset release
.venv/bin/python scripts/benchmark.py --build-dir build/release --output-dir reports/my-benchmark --counts 1,5,10,25,50 --duration 5 --interval-ms 100
~~~

Use a fresh output directory. Preserve its benchmark.json, process logs, configuration, and environment metadata when comparing runs.
