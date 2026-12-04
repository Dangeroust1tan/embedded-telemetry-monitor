# TCP protocol version 1

Every frame consists of a four-byte unsigned big-endian payload length followed by that many UTF-8 JSON bytes. A payload must contain 1–65,536 bytes. A receive deadline covers the entire frame, including header and body. Partial reads and writes are handled in loops. Invalid lengths are rejected before allocating the payload.

JSON nesting beyond 16 levels and duplicate object keys are rejected. UTC timestamps are checked for actual calendar dates, including leap years, and use exactly three fractional digits. Leap-second notation is outside this protocol.

Every message contains `protocol_version` equal to 1, `type`, `device_id`, `session_id`, `message_seq`, a UTC `timestamp` in millisecond ISO 8601 form, and a device-reported `state`. IDs contain 1–64 ASCII letters, digits, underscores, or hyphens.

The first message is `hello` with `message_seq` equal to 1. Following messages increase that counter by exactly one per connection. A reconnect begins a new connection counter and retains the process session ID. A new process has a new session ID. The server rejects identity changes and concurrent connections claiming an already active device ID. The earlier connection must close or expire before the new one can claim that ID.

| Type | Additional fields |
| --- | --- |
| hello | Identifies the connection. |
| telemetry | `sequence` starting at 1 per simulator process, and `readings` with temperature_c, voltage_v, current_a, cpu_percent, memory_percent. Readings are finite JSON numbers or null for unavailable data. Samples increase within a connection and may have gaps across network failures. |
| heartbeat | Carries the latest sender state during gaps in telemetry. |
| state_transition | `previous_state`, `event`, and `reason`. |
| fault_event | `sensor`, `severity`, `previous_severity`, `action`, `sequence`, and `detected_at`. The simulator also supplies `reason` metadata. Actions are activated, severity_changed, or cleared. |
| goodbye | Indicates a graceful sender shutdown. |

The server records `received_at` independently of the sender's capture timestamp. A missing complete, valid message for `heartbeat_timeout_ms` disconnects the session and records a heartbeat timeout. Telemetry and state messages also prove liveness. Transport-level disconnection, timeout, and protocol failure are separate server connectivity events. Device health states retain their device-reported meaning.

The client has a 64-record outgoing queue. It retries connections with exponential delays bounded by the configured minimum and maximum. New records are dropped when that queue is full, and shutdown reports the drop count. Queued records may arrive late after reconnect. A record removed for a failed write is lost. This protocol has no acknowledgements, durable spool, replay guarantees, TLS, or authentication. Bind to loopback for local development.

Configure the device heartbeat interval below the monitor timeout. The example device has networking disabled for standalone simulation. Enable it through its `network.enabled` setting or by supplying `--host` or `--port`.

## Example telemetry payload

```json
{
  "protocol_version": 1,
  "type": "telemetry",
  "device_id": "device-a",
  "session_id": "1234-1796400000000000000",
  "message_seq": 3,
  "timestamp": "2026-12-04T18:00:00.000Z",
  "state": "NORMAL",
  "sequence": 1,
  "readings": {
    "temperature_c": 44.2, "voltage_v": 5.0, "current_a": 0.65,
    "cpu_percent": 35.0, "memory_percent": 48.0
  }
}
```

This is a schema example. Measured sample records are included in `reports/examples/monitor.jsonl`.

## Failure and connectivity records

The monitor adds `received_at` to every structured output record. It emits `connection_error` with a diagnostic detail for invalid input or failed I/O. A claimed device then receives a `connectivity` record with CONNECTED or DISCONNECTED and a reason. Unidentified malformed peers have no device registry entry.

Connectivity reasons include hello, graceful, heartbeat_timeout, unexpected_disconnect, protocol_or_io_error, and server_shutdown. An idle connection must send a complete valid message before its deadline. The same deadline also bounds partially received frames.

Addresses support IPv4 literals and localhost. Device and monitor configuration validate these addresses before networking starts. Unknown message types and protocol versions close the offending connection. Extra JSON fields are permitted within the size and nesting limits.
