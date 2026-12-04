from html.parser import HTMLParser
import json

from generate_report import build_figure, generate_report, load_data
from harness import records


class EmbeddedData(HTMLParser):
    def __init__(self):
        super().__init__()
        self.inside = False
        self.raw = ""

    def handle_starttag(self, tag, attrs):
        self.inside = tag == "script" and dict(attrs).get("id") == "run-data"

    def handle_endtag(self, tag):
        if tag == "script":
            self.inside = False

    def handle_data(self, data):
        if self.inside:
            self.raw += data


def test_report_contains_the_recorded_samples_and_events(run):
    run.monitor()
    child, _ = run.device(samples=16, schedule=[
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 4, "end_sample": 9, "value": 75}
    ])
    child.wait(timeout=10)
    run.stop(child)
    destination = run.directory / "diagnostics.html"
    data = generate_report(run.directory, destination)
    parser = EmbeddedData()
    document = destination.read_text(encoding="utf-8")
    parser.feed(document)
    assert json.loads(parser.raw) == data
    samples = run.received("telemetry")
    assert len(data["telemetry"]) == len(samples) == 16
    assert [sample["readings"] for sample in data["telemetry"]] == [sample["readings"] for sample in samples]
    figure = build_figure(data)
    assert list(figure.data[0].y) == [sample["readings"]["temperature_c"] for sample in samples]
    assert len(figure.data) == 6
    assert 'src="http' not in document
    assert "plotly.js" in document
    assert "fault_event" in document
