# Verification and local release preparation

Verification performed December 4, 2026, on Ubuntu 24.04 x86-64 under QEMU TCG, with four virtual CPUs, 6 GiB configured memory, GCC 13.3.0, CMake 3.28.3, and Python 3.12.3.

## Executed checks

| Configuration | Actual result |
| --- | --- |
| Clean Release build | Built successfully with the release preset. |
| Release CTest | 50 of 50 entries passed. |
| ThreadSanitizer CTest | 50 of 50 entries passed with halt-on-error enabled. |
| ASan/UBSan CTest in a fresh local clone | 50 of 50 entries passed with leak detection and halt-on-error enabled. |
| Sampling cadence after test correction | Passed under Release, TSan, and ASan/UBSan. |
| Instrumented demonstrations | TSan and fresh-clone ASan/UBSan demos passed their three checks and generated HTML. |
| Aggregate integration report | Generated from all 31 Pytest outcomes, with 351 received samples and 162 state/fault/connectivity events. |
| Example regeneration | Regenerated from the committed capture files. |
| Benchmark workloads | 1, 5, 10, 25, and 50 devices passed the defined workloads. |

Each full CTest run contains 46 GoogleTest cases, three executable Python acceptance entries, and one Pytest entry containing 31 scenarios. These are overlapping verification layers. The Pytest outcomes are preserved in [measurements/integration-results.json](measurements/integration-results.json).

The scenarios cover telemetry and seeds, concurrency, warning/critical/simultaneous faults, missing and invalid readings, recovery, idle heartbeats, heartbeat loss, process termination and restart, network outage/reconnect, server restart, malformed frames and versions, duplicate identities, registry/client limits, partial-frame deadlines, invalid UTF-8, failed diagnostic writes, and report-data integrity.

## Sanitizer environment

ASan and UBSan ran together with leak detection. TSan ran in its own build. The Ubuntu development VM used `vm.mmap_rnd_bits=28` for TSan shadow mapping, matching the CI job setting. This setting applies to the disposable development guest.

The original whole-process cadence assertion failed under ASan startup overhead. It was corrected to use captured sample timestamps, then rerun under all three configurations. The implementation and test issues found during development are recorded in [engineering_decisions.md](engineering_decisions.md).

No sanitizer diagnostics were observed in the exercised runs. Ownership and synchronization were also reviewed, including source confinement, queue predicates, exception propagation after join, socket ownership, registry/output locking, and worker teardown.

## Fresh-clone verification

A local Git bundle was cloned into a separate Ubuntu directory. It used its own virtual environment and clean ASan build directory. Configuration downloaded the pinned C++ dependencies, built both applications and the tests, ran the complete suite, executed the demo, regenerated the example, and left the clone's tracked working tree clean.

The final application sources match that verified checkout. Subsequent release edits record documentation, measurements, and Git metadata.

## Reproduce

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
cmake --preset release
cmake --build --preset release
ctest --preset release
cmake --preset asan
cmake --build --preset asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --preset asan
cmake --preset tsan
cmake --build --preset tsan
TSAN_OPTIONS=halt_on_error=1 ctest --preset tsan
.venv/bin/python scripts/run_demo.py --build-dir build/release
.venv/bin/python scripts/generate_report.py reports/examples --output reports/regenerated.html
```

Use the documented TSan-compatible development environment when the host cannot reserve the required shadow mapping.

## Limits and remaining external verification

Hosted GitHub Actions execution is pending publication. The workflow and badge are configured, and equivalent build/test steps ran locally. No hosted CI success is claimed.

WSL2 was unavailable on the Windows host, so Linux verification used an Ubuntu VM. Native hardware performance and a long-duration saturation study were outside these runs. Benchmark scope, clock resolution, CPU accounting, and RSS limits are described in [benchmark_results.md](benchmark_results.md).

The application uses local unencrypted IPv4 TCP and best-effort delivery with a bounded outgoing queue. A blocked synchronous log destination can delay shutdown. The registry remembers a bounded number of IDs for the service lifetime. These behaviors are documented design limits.

MIT was selected for project source during release preparation. External dependencies retain their upstream licenses.

## Publish the local release

After reviewing the local release, publish main and its annotated milestone tags.

```sh
git push origin main --follow-tags
```

Then inspect the GitHub Actions run and its diagnostic artifacts. The repository contains annotated tags v0.1.0, v0.2.0, v0.3.0, v0.4.0, and v1.0.0 when local release preparation is complete.
