# Contributing

Use Linux with GCC or Clang, CMake 3.22+, Ninja, and Python 3.10+. Install the Python dependencies in a project virtual environment before configuring.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Keep changes focused, preserve the protocol and existing configuration behavior, and add tests for changed behavior. Format C++ with `clang-format -i` using the repository configuration. Register C++ tests with GoogleTest and process-level scenarios with Pytest.

Use the `asan` preset for AddressSanitizer and UndefinedBehaviorSanitizer, and the separate `tsan` preset for ThreadSanitizer. These instrumentations use separate build directories. Set `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`, and `TSAN_OPTIONS=halt_on_error=1` for local checks. On Linux hosts where TSan cannot reserve its shadow mapping, a development VM with `vm.mmap_rnd_bits=28` can be used. See the verification results for the tested environment.

Generate a fresh demo capture with `.venv/bin/python scripts/run_demo.py --build-dir build/debug`. Keep generated local runs out of Git. Update the committed example only from a verified run and preserve its source logs, configuration, and results.

Record actual issues and test outcomes in the changelog or engineering decisions. Use current commit timestamps. Explain measured benchmarks with their environment and configuration.
