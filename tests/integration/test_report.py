import json
from html.parser import HTMLParser
import pytest

from generate_report import build_figure, generate_report


class ScriptSources(HTMLParser):
    def __init__(self):
        super().__init__()
        self.sources = []

    def handle_starttag(self, tag, attrs):
        if tag == "script" and "src" in dict(attrs):
            self.sources.append(dict(attrs)["src"])


def test_report_contains_the_recorded_samples_and_events(run):
    run.monitor()
    child, _ = run.device(samples=16, schedule=[
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 4, "end_sample": 9, "value": 75}
    ])
    child.wait(timeout=10)
    run.stop(child)
    destination = run.directory / "diagnostics.html"
    data = generate_report(run.directory, destination)
    document = destination.read_text(encoding="utf-8")
    marker = '<script type="application/json" id="run-data">'
    embedded = document.split(marker, 1)[1].split("</script>", 1)[0]
    assert json.loads(embedded) == data
    samples = run.received("telemetry")
    assert len(data["telemetry"]) == len(samples) == 16
    assert [sample["readings"] for sample in data["telemetry"]] == [sample["readings"] for sample in samples]
    figure = build_figure(data)
    assert list(figure.data[0].y) == [sample["readings"]["temperature_c"] for sample in samples]
    assert len(figure.data) == 6
    parser = ScriptSources()
    parser.feed(document)
    assert parser.sources == [], "The report must embed every script"
    assert document.find("plotly.js") >= 0
    assert any(event["type"] == "fault_event" for event in data["events"])


def test_report_rejects_corrupted_log_input(tmp_path):
    path = tmp_path / "corrupted.jsonl"
    path.write_text('{"type":"telemetry"\n')
    with pytest.raises(ValueError, match="corrupted.jsonl:1"):
        generate_report(tmp_path, tmp_path / "report.html")
    assert not (tmp_path / "report.html").exists()
