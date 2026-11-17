# Device state machine

Each simulator process starts in `INITIALIZING`. The state machine accepts events from the sampling and shutdown paths. Fault and recovery events have defined transitions for direct unit testing. Milestone 3 supplies the threshold evaluator that emits those events at runtime.

| From | Event | To | Trigger |
| --- | --- | --- | --- |
| INITIALIZING | `valid_sample` | NORMAL | First valid, healthy sample. |
| INITIALIZING, NORMAL, RECOVERING | `warning_detected` | WARNING | At least one reading enters a warning range and no critical condition is active. |
| INITIALIZING, NORMAL, WARNING, RECOVERING | `critical_detected` | FAULT | A critical condition is active. |
| WARNING, FAULT | `conditions_cleared` | RECOVERING | All active conditions clear their hysteresis thresholds. |
| RECOVERING | `recovery_confirmed` | NORMAL | The required consecutive healthy samples have arrived. |
| Any active state | `shutdown` | OFFLINE | Sampling reaches the configured CLI limit or the process handles SIGINT or SIGTERM. |

Events absent from the table leave the state unchanged. A latched `FAULT` holds through warning-only conditions and enters `RECOVERING` once all conditions clear. `OFFLINE` is terminal for the process. Starting a new simulator process creates a fresh state machine and sample sequence. The planned server heartbeat timeout will track device availability from the monitor's perspective.
