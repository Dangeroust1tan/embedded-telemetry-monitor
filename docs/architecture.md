# Architecture

## Components and data flow

```mermaid
flowchart TD
    Config[Validated JSON configuration] --> Sensor[SensorSource owned by SamplingWorker]
    Sensor --> Queue[32-sample bounded FIFO]
    Queue --> Main[Main thread applies schedule and evaluates health]
    Main --> State[StateMachine]
    Main --> Diagnostics[JSON Lines diagnostic sink]
    Diagnostics --> SenderQueue[64-record nonblocking FIFO]
    SenderQueue --> Client[Network sender owns client socket]
    Client --> Frames[Length-prefixed JSON over TCP]
    Frames --> Workers[Bounded monitor connection workers]
    Workers --> Registry[Mutex-protected latest-device registry]
    Workers --> Output[Mutex-protected JSON Lines output]
    Output --> Python[Pytest, demo, benchmark, and report tools]
```

| Component | Responsibility |
| --- | --- |
| Config parser | Validate IDs, sensor models, cadence, network settings, and thresholds before starting threads. Optional network/fault sections preserve standalone legacy configurations. |
| SensorSource | Interface returning one reading set. A source is exclusively owned by the sampling thread. |
| SensorSimulator | Seeded, bounded, mean-reverting simulation. CPU variation affects current, voltage, and the slower thermal response. |
| SamplingWorker | Stamp samples, increment sequences, pace with a steady clock, and deliver into a bounded queue. |
| FaultSchedule | Apply sequence-window overrides to completed samples and trigger timed disconnections. |
| FaultDetector | Maintain per-sensor severity with hysteresis and drive consecutive healthy recovery. |
| StateMachine | Enforce the six-state transition table. |
| JsonLog | Serialize lifecycle, telemetry, fault, injection, and state records. A sink copies network-eligible records into the sender queue. |
| TCP client | Own the outgoing connection, construct versioned envelopes, send heartbeats, and reconnect with bounded delays. |
| Monitor | Admit a bounded number of connection workers, validate framed messages, track latest device records, and record connectivity. |
| Python harness | Own subprocesses, capture each stream to a file, observe readiness, apply scenarios, and collect results. |
| Report generator | Read actual captures and embed charts, events, configuration, and results in an offline HTML file. |

## Threading and ownership

A simulator has a main thread, a sampling thread, and an optional network thread. The main thread owns device state, fault latches, schedule application, and local output. The sampling thread owns the source and PRNG. The network thread owns its socket and connection message counter. Shared mutable state crosses these boundaries through queues and atomic control fields.

The sampling queue has capacity 32 and blocks its producer when full. Closing wakes producers and consumers while preserving already accepted samples for draining. The network queue has capacity 64 and rejects new records when full. This bounds memory and avoids coupling an unavailable server to the sampling cadence. Drop counts are printed during sender completion.

The monitor has an accept thread and up to `max_clients` connection threads. Each owns its socket and parsing state. An atomic completion flag lets the accept thread join and remove finished workers. The registry mutex protects claims, connection flags, last reported states, and latest telemetry. It remembers at most `max_devices` unique IDs for the monitor process lifetime. A second active connection claiming the same device ID is rejected.

The output mutex serializes complete JSON records and readable status changes. Registry methods release their mutex before logging. No path holds the registry and output mutexes simultaneously. Signal handlers only set a lock-free atomic flag.

## Lifecycle and error handling

The sampler produces its first sample immediately and waits until the next steady-clock deadline. If work overruns, it produces the next sample after the work completes and avoids catch-up bursts. Model response coefficients are defined per sample.

On SIGINT or SIGTERM, the main thread closes the sample queue, interrupts the sampling wait, drains accepted samples, and joins the sampler. Worker exceptions propagate through an exception pointer after joining. It emits OFFLINE and lets the network sender drain and send goodbye. Sender socket operations have a deadline, and failed completion ends without an unbounded reconnect loop.

The monitor polls its stop flag during socket waits and joins every worker before destroying the registry or output. Malformed peers affect their connection. Fatal worker or structured-output failures stop the service and cause a nonzero exit status. The regression suite forces a real log-write failure using a Linux file-size limit.

Network operations use nonblocking POSIX sockets, poll, and an overall operation deadline. Socket ownership moves through RAII. No thread closes another thread's accepted descriptor. This prevents descriptor reuse races during shutdown.

Diagnostic output is synchronous. A blocked destination can delay a thread while it holds the output lock, and therefore delay shutdown. Logs should be directed to a writable local file or a consumer that keeps reading.

## Resource and protocol bounds

The frame limit is 65,536 bytes, including bounded JSON fields. Parsing rejects duplicate keys and nesting beyond 16 levels. The server validates IDs, states, version, sequences, UTC calendar syntax, and required type-specific data. A frame deadline covers both header and body to prevent a peer from extending a partial frame forever.

Connection and registry limits are configurable. The registry stores one current telemetry record per device rather than retaining sample history in memory. The client retries with exponential delays bounded by its configured minimum and maximum. Socket connect/write deadlines and queue limits also constrain outage behavior.

The transport has no acknowledgments or durable spool. A failed write may lose a removed record, a full queue drops new records, and queued readings can arrive late after reconnect. Capture timestamps and sequences expose those effects. See [protocol.md](protocol.md).

## Python lifecycle and diagnostics

`scripts/harness.py` owns process handles and captures stdout/stderr in per-process files, avoiding pipe-buffer deadlocks. Tests discover an OS-assigned server port through a readiness record and wait on predicates with deadlines. Each run stores effective device configuration, the bound port, fault schedules, environment metadata, and outcomes.

Pytest records setup, call, and teardown results. Cleanup terminates remaining children and escalates to kill if they fail to stop. Scenarios that require graceful behavior assert exit status explicitly.

The report reads completed JSON Lines captures and selects monitor-received data when available to avoid local/server duplicates. It groups records by source log, device, and process session, preserving gaps and null readings. Graph values and embedded data are checked against the source capture.

## Tradeoffs and hardware adaptation

A thread per admitted connection keeps ownership and parser state understandable for this workload. Larger deployments could replace the server workers with an event loop while retaining the framing and validation rules.

A physical device source can implement SensorSource and own its bus or driver handle. It must use bounded hardware operations so stop and error propagation remain effective. Production adaptation would also require calibrated units, watchdog integration, storage policy, authentication, and a hardware-specific resource and timing analysis.
