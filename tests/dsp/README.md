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
