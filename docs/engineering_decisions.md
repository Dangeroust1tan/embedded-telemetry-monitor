# Engineering decisions

## Sensor ownership

The sampling worker owns a `SensorSource` through `std::unique_ptr`. The simulated source holds its PRNG and changing sensor values on that thread. A future hardware source can own its bus connection and return the same readings structure. Tests supply a failing source to verify exception propagation.

## TCP and framing

TCP supplies ordered bytes and connection failure signals for this local monitoring system. Each JSON document has a four-byte network-order length prefix because TCP reads may split or combine messages. Frames have a 64 KiB limit and an overall deadline, including their bodies. Socket ownership moves through a small RAII type. Closing an owner closes its descriptor exactly once.

## Concurrency and bounded resources

The device uses a sampler, a main thread for state and diagnostics, and a network sender. The sampler's FIFO blocks when full. The network FIFO rejects new records when full so network outages do not block simulation indefinitely. These queues use mutexes and condition variables because their predicates combine queue state and shutdown state.

The monitor uses one accept loop and one worker per admitted connection, with a configured upper bound. Finished workers are joined and removed. Each worker owns its socket, and shared registry access and log writes use mutexes. This model keeps connection parsing and teardown local to a worker. An event loop would reduce the number of threads at much larger connection counts.

## Liveness and device health

The monitor uses its steady clock to measure the interval without a complete valid message. Telemetry also proves liveness, while heartbeat frames cover gaps in sampling. Wall-clock timestamps remain diagnostic metadata. A device's `FAULT` state represents its sensor health. A server's `DISCONNECTED` event represents what the server observed about a transport session.

## Delivery behavior

The sender's memory is bounded through a 64-record queue. A failed write can lose one record, and a full queue drops new records. No acknowledgment or durable replay is implemented. Capture timestamps and sample sequences allow a consumer to identify delayed readings and gaps. These limits should be revisited for safety-critical use or reliable archival.

## Verification environment

The Windows host has no WSL installation. The initial simulator was tested in Alpine Linux under QEMU. The expanded system uses a workspace-local Ubuntu VM for POSIX networking and sanitizer checks. The VM's package sources required HTTPS because its initial HTTP downloads stalled. This setup is local verification infrastructure and is excluded from Git.

## Hysteresis and recovery

Each sensor keeps its own severity latch. High and low comparisons are normalized into the same hysteresis calculation so boundary behavior stays consistent. The overall severity is their maximum. A critical device state remains latched through warning-only conditions and requires all faults to clear before entering recovery. Recovery counts consecutive healthy samples.

Schedules replace a reading after sampling, so injected values do not contaminate the PRNG's subsequent simulation. Missing data uses an internal NaN which JSON serializes to null. Fault records identify the sample and include a separate detection timestamp.

The executable fault acceptance test initially expected six activations. Its logs showed five activations and a temperature severity change. The assertion was corrected to match the defined event semantics.

## Reproducible integration scenarios

Tests launch the server on port zero and discover the OS-assigned port from its readiness record. They wait for log predicates with deadlines instead of assuming startup completes after a fixed sleep. Fault windows are tied to sample sequence, seeded sensor settings are copied into the run directory, and every child has its own stdout/stderr files.

The HTML report includes the Plotly runtime so it can be opened offline. Its embedded input data and plotted traces are compared to the actual monitor records by an integration test. Demo assertions and Pytest outcomes supply the pass/fail summary.

The first report test searched the entire document for the text `src="http`. It matched an optional icon URL inside Plotly's embedded JavaScript, and Pytest spent excessive CPU formatting a diff of the multi-megabyte document. The test now checks actual script element attributes with an HTML parser and reads the dedicated JSON data block directly.

The forced log-write failure intentionally leaves a truncated output record. Its capture is retained with a `.truncated` suffix. Aggregate reports read completed JSON Lines captures and include the negative scenario's actual Pytest outcome.

## Input limits and diagnostics

Release review tightened UTC validation to reject invalid calendar dates and added duplicate-key and JSON-depth rejection. These checks make the network input rules explicit and bound parser recursion. Invalid address settings now fail at startup rather than entering an endless reconnect loop.

Review also found that a log failure inside a monitor worker could stop the service with a successful main-thread exit. A shared atomic failure indicator now propagates that failure after all workers are joined. A regression test uses a real file-size limit to force the failed write and verifies exit status 1.

An invalid UTF-8 frame exposed a diagnostic-path failure. The JSON parser's exception text contained the invalid byte, and strict JSON serialization of that error failed. The monitor now replaces invalid UTF-8 when serializing diagnostics, so the offending connection is rejected while the service continues. A regression scenario verifies a healthy device can stream afterward.

The ASan/UBSan run exposed a timing assumption in the original smoke test. It compared whole-process runtimes for two sampling configurations, which included variable sanitizer startup overhead. Cadence assertions now compare captured sample spans and preserve the check that changing the configured interval changes observed sampling behavior.

## CI action versions

The workflow uses the major versions documented by the upstream action repositories at release preparation. Hosted execution remains pending publication. The upstream usage references are [checkout](https://github.com/actions/checkout), [setup-python](https://github.com/actions/setup-python), and [upload-artifact](https://github.com/actions/upload-artifact).
