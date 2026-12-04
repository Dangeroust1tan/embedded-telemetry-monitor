"""Generate an offline HTML diagnostic report from captured JSON Lines and test results."""
from __future__ import annotations

import argparse
import html
import json
from pathlib import Path

import plotly.graph_objects as go
from plotly.subplots import make_subplots

SENSORS = [
    ("temperature_c", "Temperature (C)"),
    ("voltage_v", "Voltage (V)"),
    ("current_a", "Current (A)"),
    ("cpu_percent", "CPU utilization (%)"),
    ("memory_percent", "Memory utilization (%)"),
]
STATES = ["INITIALIZING", "NORMAL", "WARNING", "FAULT", "RECOVERING", "OFFLINE"]


def load_data(directory: Path) -> dict:
    entries = []
    for path in sorted(directory.rglob("*.jsonl")):
        for line_number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if not line.strip():
                continue
            try:
                value = json.loads(line)
                if not isinstance(value, dict) or "type" not in value:
                    raise ValueError("expected a typed JSON object")
                value["source_log"] = str(path.relative_to(directory))
                entries.append(value)
            except (ValueError, TypeError) as error:
                raise ValueError(f"{path}:{line_number}: {error}") from error
    server_entries = [entry for entry in entries if "received_at" in entry]
    if server_entries:
        entries = server_entries
    telemetry = [entry for entry in entries if entry["type"] == "telemetry"]
    if not telemetry:
        raise ValueError("No telemetry records found in " + str(directory))
    metadata = [{"run": str(path.parent.relative_to(directory)),
                 "metadata": json.loads(path.read_text(encoding="utf-8"))}
                for path in sorted(directory.rglob("metadata.json"))]
    tests = []
    for path in sorted(directory.rglob("results.json")):
        tests.extend(json.loads(path.read_text(encoding="utf-8")).get("tests", []))
    return {"telemetry": telemetry,
            "events": [entry for entry in entries if entry["type"] in
                       {"state_transition", "fault_event", "connectivity"}],
            "runs": metadata, "tests": tests}


def build_figure(data: dict) -> go.Figure:
    figure = make_subplots(rows=6, cols=1, shared_xaxes=True,
                           subplot_titles=[label for _, label in SENSORS] + ["Device state"],
                           vertical_spacing=0.035)
    groups = {}
    for sample in data["telemetry"]:
        # Keep separate sessions and scenarios separate even when a device ID is reused.
        key = (sample["source_log"], sample["device_id"], sample.get("session_id", "local"))
        groups.setdefault(key, []).append(sample)
    colors = ("#175cd3", "#c4320a", "#067647", "#7a5af8", "#0e7090", "#b54708")
    for index, ((source, device, session), samples) in enumerate(groups.items()):
        samples.sort(key=lambda sample: sample["sequence"])
        group = f"{source}-{device}-{session}"
        label = device if len(groups) <= 5 else f"{device} ({source})"
        for row, (sensor, _) in enumerate(SENSORS, 1):
            figure.add_trace(go.Scatter(
                x=[sample["timestamp"] for sample in samples],
                y=[sample["readings"][sensor] for sample in samples],
                mode="lines", name=label, legendgroup=group, showlegend=row == 1,
                connectgaps=False, line=dict(color=colors[index % len(colors)]),
            ), row=row, col=1)
        figure.add_trace(go.Scatter(
            x=[sample["timestamp"] for sample in samples],
            y=[STATES.index(sample["state"]) for sample in samples],
            text=[sample["state"] for sample in samples],
            hovertemplate="%{x}<br>%{text}<extra></extra>",
            mode="lines", line=dict(shape="hv", color=colors[index % len(colors)]),
            name=label, legendgroup=group, showlegend=False,
        ), row=6, col=1)
    for event in data["events"]:
        if event["type"] == "fault_event":
            color = {"critical": "#b42318", "warning": "#b77900", "none": "#16804a"}[event["severity"]]
            sensor_rows = {sensor: row for row, (sensor, _) in enumerate(SENSORS, 1)}
            row = sensor_rows[event["sensor"]]
            figure.add_vline(x=event["timestamp"], row=row, col=1, line_width=1,
                             line_dash="dot", line_color=color)
        elif event["type"] == "connectivity":
            figure.add_vline(x=event["timestamp"], row=6, col=1, line_width=1,
                             line_dash="dash", line_color="#667085")
    figure.update_yaxes(tickvals=list(range(len(STATES))), ticktext=STATES,
                        range=[-0.3, 5.3], row=6, col=1)
    figure.update_layout(height=1500, template="plotly_white", hovermode="x unified",
                         margin=dict(l=110, r=35, t=55, b=55), font=dict(family="Inter, Arial"))
    figure.update_xaxes(title_text="UTC capture time", row=6, col=1)
    return figure


def generate_report(directory: Path, destination: Path) -> dict:
    data = load_data(directory)
    figure = build_figure(data)
    passed = sum(test["status"] == "passed" for test in data["tests"])
    failed = sum(test["status"] == "failed" for test in data["tests"])
    test_rows = "".join(
        f"<tr><td>{html.escape(test['name'])}</td><td>{html.escape(test['status'])}</td>"
        f"<td>{test.get('duration_seconds', 0):.3f} s</td></tr>" for test in data["tests"]
    )
    event_rows = "".join(
        "<tr>" + "".join(f"<td>{html.escape(str(value))}</td>" for value in (
            event["timestamp"], event["device_id"], event["type"],
            event.get("action", event.get("connectivity", event.get("event", ""))),
            event.get("state", ""), event.get("sensor", ""),
            event.get("severity", ""), event.get("reason", ""),
        )) + "</tr>" for event in data["events"]
    )
    metadata = html.escape(json.dumps(data["runs"], indent=2))
    timestamps = [sample["timestamp"] for sample in data["telemetry"]]
    devices = sorted({sample["device_id"] for sample in data["telemetry"]})
    durations = sum(run["metadata"].get("duration_seconds", 0) for run in data["runs"])
    # Escaping '<' prevents supplied metadata from closing this embedded JSON script element.
    embedded = json.dumps(data).replace("<", "\\u003c")
    document = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Telemetry diagnostics</title><style>
body {{font:15px/1.5 Inter,Arial,sans-serif;color:#182230;background:#f5f7fa;margin:0}}
main {{max-width:1240px;margin:36px auto;padding:28px;background:white}}
h1 {{font-size:30px;margin-top:0}} h2 {{margin-top:30px;font-size:21px}}
.summary {{display:flex;flex-wrap:wrap;gap:28px;padding:18px;background:#eef3f8}}
table {{border-collapse:collapse;width:100%;font-size:13px}} th,td {{padding:8px;text-align:left;border-bottom:1px solid #dde3eb}}
.scroll {{overflow:auto;max-height:500px}} pre {{white-space:pre-wrap;word-break:break-word;font-size:12px}}
</style></head><body><main><h1>Telemetry diagnostics</h1>
<p>{html.escape(min(timestamps))} through {html.escape(max(timestamps))}</p>
<div class="summary"><span>{len(devices)} devices</span><span>{len(data['telemetry'])} received samples</span>
<span>{passed} passed / {failed} failed tests</span><span>{durations:.3f} s recorded run duration</span></div>
<p>Devices {html.escape(', '.join(devices))}. Fault lines mark warning, critical, and clearance events.
Dashed gray lines mark connectivity events. Missing readings remain gaps in the traces.</p>
{figure.to_html(include_plotlyjs=True, full_html=False, div_id="telemetry-figure")}
<h2>Test results</h2><div class="scroll"><table><thead><tr><th>Case</th><th>Result</th><th>Duration</th></tr></thead>
<tbody>{test_rows}</tbody></table></div>
<h2>State, fault, and connectivity events</h2><div class="scroll"><table>
<thead><tr><th>UTC time</th><th>Device</th><th>Type</th><th>Event</th><th>State</th><th>Sensor</th><th>Severity</th><th>Reason</th></tr></thead>
<tbody>{event_rows}</tbody></table></div>
<details><summary>Run configuration and metadata</summary><pre>{metadata}</pre></details>
<script type="application/json" id="run-data">{embedded}</script>
</main></body></html>"""
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(document, encoding="utf-8")
    return data


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--output", type=Path, default=Path("reports/diagnostics.html"))
    args = parser.parse_args()
    data = generate_report(args.input, args.output)
    print(f"{args.output}: {len(data['telemetry'])} samples, {len(data['events'])} events")


if __name__ == "__main__":
    main()
