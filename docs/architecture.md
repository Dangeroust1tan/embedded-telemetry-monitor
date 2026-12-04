# Architecture

## Milestone 1

```text
config/device.json
        |
        v
validated Config ---> SamplingWorker (background thread)
                              |
                       bounded FIFO<Sample>
                              |
                              v
                      device_simulator (main thread)
                          |               |
                     StateMachine      JsonLog ---> stdout
```

| Component | Responsibility |
| --- | --- |
| `device::Config` | Load and validate the device ID, cadence, seed, and per-sensor ranges at startup. |
| `device::SensorSimulator` | Generate bounded readings using a seeded PRNG and a mean-reverting model. CPU load raises current and temperature and lowers voltage. The thermal response is slower than the electrical response. |
| `device::SamplingWorker` | Own the sensor model, assign a sequence number and wall-clock capture time, and schedule samples with a steady clock. Start with an immediate sample and skip catch-up bursts after delays. |
| `telemetry::BoundedQueue` | Buffer up to 32 samples per simulator. When the queue fills, the worker waits for space. Closing the queue wakes waiters and leaves accepted samples available to drain. |
| `device::StateMachine` | Enforce the legal transitions. The main thread owns this instance and emits a transition record when it changes state. |
| `telemetry::JsonLog` | Serialize lifecycle, state transition, and sample records to JSON Lines and flush each line. Surface write failures to the main thread. |

The worker uses a condition variable for its interval wait. A signal handler sets a lock-free flag, which the main thread checks between records and during 25 ms queue waits. On shutdown the main thread closes the queue, wakes the sampler, drains the accepted records, joins the worker, then emits the final `OFFLINE` transition. An internal exception is propagated to the main thread on join. Wall-clock adjustments can affect logged timestamps. Sequence numbers preserve sample order within each process run.

The main thread writes to stdout synchronously. A blocked output sink can delay log delivery and shutdown.

A sample contains a per-process sequence starting at 1, its UTC capture time, and the five readings. Its destination is currently the local diagnostic log. Each JSON line also contains `type`, `device_id`, `timestamp` and `state`. Telemetry records have `sequence` and `readings`. State transitions have `previous_state`, `event`, and `reason`. Lifecycle records identify the process start.

## TCP monitoring

On Linux, `device_simulator` adds a network sender thread when networking is enabled. The main thread copies each completed diagnostic record into a bounded outgoing queue. The sender owns the client socket, adds the versioned connection envelope, sends heartbeats between records, and reconnects after errors. A reconnect uses the same process session ID and a fresh connection message counter.

`telemetry_monitor` owns a listening socket and admits up to `max_clients` connection workers. Each worker owns its accepted socket, validates its message stream, and updates a synchronized registry with the latest telemetry and device-reported state. The registry retains up to `max_devices` unique IDs for the monitor process lifetime. Finished workers are joined by the accept loop. Shutdown polls the shared lock-free stop flag and joins all workers before destroying the registry and logger.

The monitor writes structured records to stdout and human-readable connectivity changes to stderr. It timestamps reception independently and emits connectivity events for graceful close, heartbeat timeout, unexpected disconnection, or protocol/I/O failure. The protocol is documented in [protocol.md](protocol.md).

## Remaining components

Fault evaluation runs on the device's main thread. It receives each sample after schedule overrides, updates independent per-sensor severity, then drives the state machine. Fault events and telemetry pass through the same diagnostic sink and network queue. Sensor simulation state remains confined to the sampling thread. The schedule does not mutate the PRNG or sensor model.

## Integration tests and diagnostics

`scripts/harness.py` owns child processes, captures stdout and stderr to per-process files, waits on structured readiness records, and uses bounded polling for assertions. Its context manager terminates remaining children on failure. Pytest records each case outcome and duration, including setup and teardown failures, into the run's `results.json`.

The demo launches two concurrent devices. One follows a sensor and network fault schedule, and the other provides a healthy stream. After verifying the captured streams, health recovery, and reconnect, it writes test results and invokes the report generator.

`scripts/generate_report.py` reads the logs after collection, selects monitor-received telemetry to avoid counting device-local duplicates, groups samples by source log, device, and process session, and plots all five sensor series and device state. It embeds Plotly and the input records in the HTML output. Fault and connectivity markers come from the recorded events. The report test compares plotted values and embedded records against the captured monitor log.

| Milestone | Component | Responsibility |
| --- | --- | --- |
| 2 | Framing and device TCP sender | Serialize versioned JSON messages behind a four-byte network-order length prefix. Cap the accepted frame size, handle short reads and writes, and reconnect with bounded delays. |
| 2 | TCP monitor | Accept multiple connections with bounded worker count. Own the latest-device registry, event output, and heartbeat expiration based on the server's steady clock. |
| 3 | Fault evaluator and schedule | Evaluate configurable severity thresholds before logging each sample, track hysteresis and recovery, and apply deterministic sequence-keyed sensor overrides. The monitor records heartbeat loss separately as an availability event. |
| 4 | Integration and reports | Drive simulator/monitor subprocesses, validate structured output and state changes, and write HTML diagnostics from collected records and scenario results. |
| 5 | CI and release | Build and run CTest on Linux, exercise sanitizers, verify the demo from a clean checkout, and publish reproducible instructions. |

See the [state transition table](state_machine.md) and the [15-day plan](../PROJECT_PLAN.md).
