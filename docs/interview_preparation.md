# Interview preparation

## Study order

1. Run the demo, open its report, and trace one sample through the captured logs.
2. Read `include/telemetry/sample.hpp`, `src/device/sensors.cpp`, and `src/device/config.cpp`.
3. Read `src/device/state_machine.cpp`, `src/device/faults.cpp`, and the state-machine tests.
4. Trace `src/device/main.cpp`, `src/device/sampling_worker.cpp`, and `include/telemetry/bounded_queue.hpp`.
5. Read `src/networking/socket.cpp`, `src/common/protocol.cpp`, and `src/networking/client.cpp`.
6. Trace `src/monitoring/server.cpp` through connection admission, parsing, registry updates, and shutdown.
7. Read `scripts/harness.py`, the Pytest scenarios, `scripts/generate_report.py`, and `scripts/benchmark.py`.

Be able to modify and debug each component you discuss. Describe the development process, including AI assistance, accurately when asked. Ground ownership and technical claims in what you can independently explain and demonstrate.

## Thirty-second explanation

I built a Linux device telemetry simulator and TCP monitor in C++17. The simulator generates five sensor readings on a worker thread, evaluates configurable faults and recovery, and sends framed JSON to a concurrent server. I added deterministic fault schedules, automatic reconnect, and Python tests that collect logs and generate an offline diagnostic report. The repository includes unit tests, integration scenarios, sanitizer presets, and measured benchmarks.

## Two-minute explanation

The project models a device that samples temperature, voltage, current, CPU utilization, and memory utilization. Its source is behind an interface so a hardware driver could replace the simulator. A sampling thread owns the PRNG and passes timestamped samples through a bounded queue. The main thread applies deterministic sensor overrides, evaluates per-sensor severity with hysteresis, and updates a state machine.

A separate sender thread owns a POSIX socket. It sends length-prefixed JSON, inserts heartbeats during gaps in telemetry, and reconnects with bounded delays. The monitor admits a configured number of connection workers. Each validates its stream and updates a synchronized latest-device registry. Device health and server-observed connectivity are tracked independently.

The Python harness launches the actual binaries, discovers an ephemeral server port from a readiness record, waits for observed outcomes, and cleans up processes on failure. It tests warnings, critical and simultaneous faults, missing data, recovery, heartbeat loss, restarts, and malformed peers. The report embeds the real logs and plots all five sensor series, state changes, faults, connectivity, and scenario results. Benchmarks record their environment, workload, delay distributions, and resource measurements.

## Five-minute source walkthrough

Spend roughly a minute at each stop.

1. Start at `config/device.json` and `SensorSimulator::sample`. Show the seeded engine, bounded mean reversion, CPU-load coupling, and units. Explain that coefficients operate per sample and that the simulation does not model calibrated hardware dynamics.
2. Follow `SamplingWorker::run` into the sample queue and `main.cpp`. Show who owns each object, how queue closure wakes waiters, and how a worker exception reaches the main thread after join. Trace a scheduled null reading into a critical event and subsequent recovery.
3. Open `socket.cpp`. Walk through connect returning EINPROGRESS, poll, SO_ERROR, and the exact read/write loops. Explain the four-byte prefix, frame-size cap, overall deadline, EINTR/EAGAIN handling, and MSG_NOSIGNAL.
4. Follow a hello message in `server.cpp`. Show ID claims, per-connection sequence validation, mutex-protected latest telemetry, serialized output, worker completion flags, and shutdown. Explain why the service bounds both clients and remembered IDs.
5. Run a Pytest scenario or demo. Inspect the captured configuration and logs, then open the report. Show the report-data test and explain how benchmark windows, latency clocks, CPU counters, and sampled RSS limit the interpretation of results.

## Component and lifecycle notes

The sampling queue provides backpressure to its producer. The outgoing queue rejects new records when full so a server outage does not indefinitely stop simulation. These policies serve different stages of the pipeline. The sender reports drops, and sample numbers expose gaps.

The main thread owns the state machine and fault latches. Each connection worker owns its accepted socket and parser state. Registry and output locks protect separate operations and are released between calls. The sender's shutdown and injected-disconnect controls are atomic.

The sampler is interrupted through a mutex-protected predicate and condition variable. Its destructor closes the queue and joins. A successful finite run drains accepted samples, emits OFFLINE, and lets the sender send goodbye. The monitor's socket waits observe a stop flag at bounded intervals. Synchronous output remains a shutdown limitation if the destination blocks.

A TCP connection starts with hello. The sender's message counter starts at one for each connection, while its sample sequence spans reconnects and its process session ID spans that process lifetime. The server rejects duplicate active IDs and identity changes within a connection.

The fault evaluator normalizes high and low comparisons, keeps one severity per sensor, and emits changes. The state machine holds FAULT through warning-only conditions. It enters RECOVERING after all faults clear and requires additional consecutive healthy samples before NORMAL.

The harness captures stdout and stderr in files, which avoids waiting on undrained subprocess pipes. Its context manager performs cleanup. Tests that require graceful behavior check process return codes rather than treating cleanup as proof.

## Technical questions and answers

### New-grad fundamentals

1. **What does this project monitor?** Five simulated readings per device, device-reported health, and the monitor's view of connection availability. The server retains the latest telemetry and streams history into logs.

2. **How do sensor values change?** A seeded Mersenne Twister drives bounded noise and mean reversion. CPU variation influences current, voltage, and temperature, with a slower temperature response.

3. **What makes a run deterministic?** The seed and sensor settings determine the reading sequence. Sensor fault windows use sample numbers. Timestamps, scheduling, and transport delivery timing still vary.

4. **Where does RAII appear?** Socket closes its descriptor in its destructor and transfers ownership through moves. SamplingWorker and Client join their threads. Standard containers own their stored samples and JSON values.

5. **Why use unique_ptr for SensorSource?** One worker exclusively owns one polymorphic source. The interface has a virtual destructor so the concrete driver's resources are released correctly.

6. **How many threads does a simulator use?** Main, sampler, and an optional sender. Each has a specific ownership boundary.

7. **What prevents a data race on sensor state?** Only the sampling thread calls the source and mutates its PRNG and previous readings. Completed samples cross the queue by value.

8. **Why does the queue use a condition variable?** Producers and consumers need to wait on state predicates involving capacity, emptiness, and closure. Predicate waits also handle spurious wakeups.

9. **How are illegal state transitions handled?** StateMachine::apply returns false and leaves the state unchanged. The unit test enumerates all state/event combinations.

10. **What do CMake and CTest contribute?** CMake defines build targets and dependencies. GoogleTest discovers unit cases, and CTest runs both those cases and executable/Pytest acceptance checks.

### Intermediate systems programming

11. **Why is message framing needed with TCP?** TCP exposes an ordered byte stream. A read can contain part of a message or several messages. The length prefix establishes document boundaries.

12. **How are partial writes handled?** write_frame tracks an offset and retries the remaining bytes after poll indicates readiness. EINTR and EAGAIN are retried within the same deadline.

13. **How does nonblocking connect work?** connect may return EINPROGRESS. The code waits for writability and checks SO_ERROR to determine whether connection establishment succeeded.

14. **Why use a deadline for the entire frame?** A peer could otherwise send small pieces forever. The same deadline applies to the header and body.

15. **What counts as a heartbeat?** A heartbeat message is sent when the sender has no recent outgoing record. Any complete valid message refreshes the server's liveness deadline.

16. **What delivery guarantees does reconnect provide?** It resumes the connection and transmits queued records when possible. There is no acknowledgment or durable replay. A failed write or full queue can lose records.

17. **Why have message sequence, sample sequence, and session ID?** The message counter detects connection ordering errors. The sample counter identifies measurements and gaps across reconnects. The session distinguishes a restarted process.

18. **What happens when two clients use the same device ID?** The registry admits the first active claim and rejects the other. The old connection must close or expire before another can claim it.

19. **How does hysteresis suppress oscillation?** A warning or critical latch clears at a different boundary from activation. A high warning activated at 60 with hysteresis 3 clears at or below 57.

20. **How does recovery work?** All fault latches must clear before entering RECOVERING. A configured number of additional consecutive healthy samples is required. Returning faults reset the count.

### Firmware, concurrency, and failure analysis

21. **Can shutdown still block?** Socket and sampling waits are bounded and interruptible. A synchronous log write to a stalled destination can block, which can delay joins. A hardware source would also need bounded I/O.

22. **How do worker failures reach main?** The sampler stores an exception pointer and rethrows after join. The monitor uses an atomic failure indicator so fatal worker or output errors cause a nonzero service exit.

23. **Where could lock-order deadlock occur?** It could arise if registry and output locks were held in opposite orders. Current registry methods release their lock before output calls, and queue waits release the queue mutex.

24. **How does a slow partial sender affect the service?** It occupies one bounded worker until the overall frame deadline, then that connection is closed. Client and registry limits constrain the resource cost.

25. **Why reject duplicate keys and deep JSON?** Duplicate keys can make interpretation ambiguous. A depth limit bounds recursive JSON structure and destruction. The frame limit separately bounds document size.

26. **Why use two clocks?** System time gives readable UTC diagnostics. Steady time controls sampling, operation deadlines, and reconnect delays so wall-clock adjustments do not change those waits.

27. **What does benchmark latency mean?** Capture-to-receive delay includes device queuing, serialization, transport, parsing, and reception logging time. Fault capture-to-detection delay covers processing after a sample exists. Neither measures physical sensor response.

28. **What do sanitizers establish?** ASan and UBSan identify exercised memory and undefined-behavior errors. TSan identifies exercised data races. Passing runs do not prove all interleavings safe, so ownership and synchronization review still matter.

29. **What changes for real hardware?** Implement SensorSource with a deadline-aware driver, return unavailable data on failed reads, calibrate units, budget execution time and memory, and integrate watchdog, transport security, and storage policies.

30. **What would limit larger deployments?** Per-client threads, JSON parsing and allocation, serialized log output, socket scheduling, queue policy, and the configured registry limits. An event loop and a separate bounded log writer are possible changes that require their own failure and backpressure tests.

## Memory, races, and bottlenecks

The registry holds one latest JSON sample per remembered device, bounded by configuration. Queues and frames are also bounded. JSON logs grow on disk, so production use would need rotation or retention. The benchmark's summed RSS counts shared pages in each process and should not be interpreted as unique physical allocation.

A hypothetical concurrent call into SensorSource would race its RNG and previous values. The ownership model prevents that call pattern. Removing the registry lock or reading the sampler's exception pointer before join would introduce other risks. Closing another thread's descriptor could race descriptor reuse, so accepted sockets remain worker-owned.

Serialization and parsing allocate JSON objects. Output uses a shared mutex and synchronous flushes. The benchmark reports the observed combined behavior, and a profiler would be needed to assign a precise fraction of cost to each operation.

## Ten practical coding exercises

1. Add a humidity sensor through the reading model, configuration parser, protocol, detector, tests, and report.
2. Add a configurable sensor failure mode that returns unavailable data from a SensorSource implementation.
3. Change the outgoing queue to drop the oldest record and expose a verified drop counter.
4. Add jitter to reconnect delays using a separately seeded generator and deterministic tests.
5. Add a bounded rolling average fault rule while keeping sequence-based tests repeatable.
6. Expose a read-only snapshot of the monitor registry and test concurrent snapshot/update behavior.
7. Add a configurable maximum frame length below the hard safety cap.
8. Add an acknowledgment and bounded replay buffer, defining duplicate handling and reconnect semantics.
9. Add local log rotation with clear failure and shutdown behavior.
10. Replace the server connection workers with a poll-based event loop while preserving protocol and integration tests.

Start by implementing one exercise without assistance, explain its ownership and error paths, and run the relevant tests before reviewing the result.
