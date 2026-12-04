# Device state machine

Each simulator process starts in `INITIALIZING`. Its main thread evaluates faults after applying sequence-based sensor overrides and before emitting telemetry.

```mermaid
stateDiagram-v2
    [*] --> INITIALIZING
    INITIALIZING --> NORMAL: first healthy sample
    INITIALIZING --> WARNING: warning
    INITIALIZING --> FAULT: critical
    NORMAL --> WARNING: warning
    NORMAL --> FAULT: critical
    WARNING --> FAULT: critical
    WARNING --> RECOVERING: all faults clear
    FAULT --> RECOVERING: all faults clear
    RECOVERING --> WARNING: warning returns
    RECOVERING --> FAULT: critical returns
    RECOVERING --> NORMAL: consecutive healthy samples
    INITIALIZING --> OFFLINE: shutdown
    NORMAL --> OFFLINE: shutdown
    WARNING --> OFFLINE: shutdown
    FAULT --> OFFLINE: shutdown
    RECOVERING --> OFFLINE: shutdown
    OFFLINE --> [*]
```

| From | Event | To | Trigger |
| --- | --- | --- | --- |
| INITIALIZING | `valid_sample` | NORMAL | First valid, healthy sample. |
| INITIALIZING, NORMAL, RECOVERING | `warning_detected` | WARNING | At least one reading enters a warning range and no critical condition is active. |
| INITIALIZING, NORMAL, WARNING, RECOVERING | `critical_detected` | FAULT | A critical condition is active. |
| WARNING, FAULT | `conditions_cleared` | RECOVERING | All active conditions clear their hysteresis thresholds. |
| RECOVERING | `recovery_confirmed` | NORMAL | The required consecutive healthy samples have arrived. |
| Any active state | `shutdown` | OFFLINE | Sampling reaches the configured CLI limit or the process handles SIGINT or SIGTERM. |

Events absent from the table leave the state unchanged. A latched `FAULT` holds through warning-only conditions and enters `RECOVERING` once all conditions clear. `OFFLINE` is terminal for the process. Starting a new simulator process creates a fresh state machine and sample sequence. The planned server heartbeat timeout will track device availability from the monitor's perspective.

## Thresholds and recovery

The `faults` object in the device configuration defines warning and critical thresholds, direction, hysteresis, and recovery sample count. Each sensor has an independent severity, and the device uses the maximum severity across all sensors.

| Sensor | Example warning | Example critical | Example hysteresis |
| --- | --- | --- | --- |
| Temperature | >= 60 C | >= 70 C | 3 C |
| Voltage | <= 4.9 V | <= 4.8 V | 0.04 V |
| Current | >= 1.1 A | >= 1.3 A | 0.05 A |
| CPU utilization | >= 85% | >= 95% | 5 percentage points |
| Memory utilization | >= 85% | >= 95% | 5 percentage points |

These values come from `config/device.json`. Hysteresis is positive and less than the warning-to-critical gap. A high warning remains active until the reading is at or below `warning - hysteresis`. A high critical condition remains critical until the reading is at or below `critical - hysteresis`, where it may downgrade to warning. Low-threshold rules use mirrored comparisons. Activation includes equality.

Nonfinite readings are unavailable and produce a critical event. Physical representation errors, including negative voltage/current, temperature below absolute zero, or utilization outside 0–100%, also produce critical events. Internally, unavailable readings use NaN and serialize as JSON null.

Once all faults clear, the device enters `RECOVERING`. It then requires `recovery_samples` additional consecutive healthy samples before returning to `NORMAL`. A returning fault resets this count. Fault events are emitted on activation, severity/reason changes, and clearance, with capture time, detection time, and sample sequence.

## Deterministic injection

Supply `--fault-schedule path.json` to the simulator. A sensor entry replaces its reading on `start_sample <= sequence < end_sample`. Other sensors continue simulating. Overlapping windows for the same sensor are rejected. Up to 64 entries are accepted.

```json
[
  {"kind":"sensor","sensor":"temperature_c","start_sample":5,"end_sample":10,"value":75},
  {"kind":"sensor","sensor":"memory_percent","start_sample":8,"end_sample":12,"value":null},
  {"kind":"disconnect","start_sample":20,"duration_ms":600}
]
```

A disconnect requires networking to be enabled. It closes the sender socket and suppresses reconnect until its monotonic deadline. Sensor overrides are tied to sample sequence. The Python harness uses process termination to test device termination.

## Connectivity

`CONNECTED` and `DISCONNECTED` belong to the monitor's view of a TCP session. They remain separate from device-reported health. A missing heartbeat or abrupt termination cannot update the disconnected device's own state. The monitor retains its last reported state and emits a connectivity event with the observed reason.
