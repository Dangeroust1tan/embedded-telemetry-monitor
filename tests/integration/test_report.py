import json

from generate_report import build_figure, generate_report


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
    assert 'src="http' not in document
    assert "plotly.js" in document
    assert "fault_event" in document
