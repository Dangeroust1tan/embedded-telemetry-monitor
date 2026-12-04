from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import sys
import time

import pytest

SOURCE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(SOURCE / "scripts"))
from harness import Run


def pytest_addoption(parser):
    parser.addoption("--build-dir", default=str(SOURCE / "build"))
    parser.addoption("--artifacts-dir", default=str(SOURCE / "reports/tests"))


def pytest_sessionstart(session):
    session.config.run_started = time.monotonic()
    session.config.run_results = {}
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S") + f"-{os.getpid()}"
    session.config.run_artifacts = Path(session.config.getoption("--artifacts-dir")).resolve() / stamp
    session.config.run_artifacts.mkdir(parents=True)


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    outcome = yield
    report = outcome.get_result()
    result = item.config.run_results.setdefault(item.nodeid, {
        "name": item.nodeid, "status": "passed", "duration_seconds": 0,
    })
    result["duration_seconds"] += report.duration
    if report.failed:
        result["status"] = "failed"
        result["error"] = str(report.longrepr)
    elif report.skipped and result["status"] != "failed":
        result["status"] = "skipped"


def pytest_sessionfinish(session, exitstatus):
    data = {"exit_status": int(exitstatus),
            "duration_seconds": time.monotonic() - session.config.run_started,
            "tests": list(session.config.run_results.values())}
    (session.config.run_artifacts / "results.json").write_text(json.dumps(data, indent=2) + "\n")


@pytest.fixture
def run(request):
    name = re.sub(r"[^a-zA-Z0-9_-]", "_", request.node.name)
    with Run(request.config.run_artifacts / name,
             Path(request.config.getoption("--build-dir")), SOURCE) as context:
        yield context
