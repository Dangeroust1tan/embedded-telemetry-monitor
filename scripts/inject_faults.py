"""Write deterministic, sample-based fault schedules for the simulator."""
import argparse
import json
from pathlib import Path


def demonstration_schedule() -> list[dict]:
    return [
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 5, "end_sample": 9, "value": 64.0},
        {"kind": "sensor", "sensor": "temperature_c", "start_sample": 9, "end_sample": 14, "value": 75.0},
        {"kind": "sensor", "sensor": "voltage_v", "start_sample": 10, "end_sample": 14, "value": 4.7},
        {"kind": "sensor", "sensor": "current_a", "start_sample": 18, "end_sample": 21, "value": 1.45},
        {"kind": "sensor", "sensor": "memory_percent", "start_sample": 24, "end_sample": 27, "value": None},
        {"kind": "disconnect", "start_sample": 32, "duration_ms": 600},
    ]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path("reports/fault-schedule.json"))
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(demonstration_schedule(), indent=2) + "\n", encoding="utf-8")
    print(args.output)


if __name__ == "__main__":
    main()
