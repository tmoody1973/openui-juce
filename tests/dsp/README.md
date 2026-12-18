# DSP measurements

Python 3 + NumPy, independent of JUCE (spec decision 17): the code under test never measures itself.

- `render/` builds `dsp_render`, a CLI that renders one scenario JSON through one device and writes a
  32-bit float WAV plus a report JSON. Add a device kind with one `if` in `makeDevice` (`Scenario.cpp`).
- `run.py <ID>` runs one measurement from `lib/measure.py` (`MEASUREMENTS` dict: add one entry).
  Exit 0 PASS, 1 FAIL, 77 SKIPPED. Output is labelled PROVISIONAL until `gen/SHA256SUMS` exists.
- ctest tests `dsp_measure_<ID>` come from the CMake list `DSP_MEASURE_IDS` in `tests/CMakeLists.txt`.

One-time setup (needs the network once; tests never do):

    python3 -m venv build/dev/dsp-venv && build/dev/dsp-venv/bin/pip install -r tests/dsp/requirements.txt

Without the venv the measurement tests report SKIPPED, not FAIL.

Scenario keys: sampleRate, blockSizes (cycled), lengthSamples, device, deviceIndex, params (plain
values), paramChanges, midi, samples, input, output, report, active, hostClock ({bpm, ppqStart, playing}: the
test host gives the pads sequencer ppq and BPM per block), patterns ({"<pad>": [velocity per step]}),
outputFrom (write the WAV from this sample on), maxBlock (prepare's block size; default the largest block).

Master and analysis kinds (task 11): `master` (volume and the lookahead limiter, `master_volume`,
`master_limiter`), `analysis` (the analysis tap on the input, audio unchanged; the CLI reads its meters after
every block, as the UI timer would, and writes them into the report's `meters`: `meter_peak_l/r`,
`meter_rms_l/r`, `loudness_momentary/shortterm/integrated` and `true_peak` (null for silence), `spectrum`
(64 bands)), `kweighting` (the K-weighting the tap uses at this rate) and `kweighting_derived` (the
bilinear-transform path at any rate, for A3).

## RealtimeSanitizer gate (`tests/rt/`)

Configure a build with LLVM clang (Apple clang has no RTSan) and `-fsanitize=realtime`, build `dsp_tests` and
`dsp_render`, then run the gate (registered as ctest `dsp_rtsan_gate` in that build only):

    cmake -S . -B build/rtsan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_C_COMPILER=$(brew --prefix llvm)/bin/clang -DCMAKE_CXX_COMPILER=$(brew --prefix llvm)/bin/clang++ \
      -DCMAKE_CXX_FLAGS=-fsanitize=realtime -DDSP_PYTHON=$PWD/build/dev/dsp-venv/bin/python
    cmake --build build/rtsan -j4 --target dsp_tests dsp_render
    ctest --test-dir build/rtsan -R dsp_rtsan_gate -V

The gate runs both programs with no suppressions (`RTSAN_OPTIONS=halt_on_error=false:print_stats_on_exit=true`)
and passes only if every unique report is the AudioProcessorGraph node callback lock
(`juce_AudioProcessorGraph.cpp:922` lock, `:924` unlock, reached through `juce::CriticalSection` and
`GenericScopedLock` frames only). Any other site fails it. `tests/rt/rtsan.supp` is a convenience for reading
other output: it hides every `CriticalSection` lock, so it is never the gate.
