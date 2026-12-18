# Reference generator review (Tarik, once, by hand)

Until `tests/dsp/gen/SHA256SUMS` exists, every measurement is `PROVISIONAL (generator unreviewed)`.
Run: `build/dev/dsp-venv/bin/python tests/dsp/gen/generators.py` (self-checks), `make_all.py <outdir> <rate>` (writes files).
Files are float32 WAV. G1-G6, G9, G10: stereo, identical channels. G7: mono (48 kHz, except `G7_1k_44k1.wav` at 44.1 kHz).
G2 is the function `sine(freq, dbfs, seconds, rate)` (mono; callers duplicate to stereo). **G8 is not built** (waits for the EBU Tech 3341 document and the owner's EBU WAV set).

Spec 7.1 text is quoted verbatim; "Chosen" lists what the spec leaves open, for you to confirm or change.

| ID | Spec 7.1, verbatim | Chosen (spec silent) |
| --- | --- | --- |
| G1 | Exponential (log) sine sweep, 20 Hz–20 kHz, 10 s, −12 dBFS, start phase 0, no fades, at each test rate | Phase = 2π·f0·T/ln(K)·(K^(t/T) − 1), K = 1000; 10·rate frames, so the last sample is at t = T − 1/rate. Level is the sine peak. |
| G2 | Stationary sine: frequency, level and duration as given per test. Stereo with identical channels unless stated. | Level is the peak. Phase 0. |
| G3 | Unit impulse: one sample of 1.0 (0 dBFS) at index 0, then silence | File length 1 s (E7 needs a longer tail: ask for a longer file via `impulse(seconds, rate)`). |
| G4 | White noise: PCG32 (seed 0x853c49e6748fea9b, stream 0xda3e39cb94b95bdb), uniform in [−1, 1), scaled to −18 dBFS RMS | 10 s. **Seed/stream reading:** implemented literally as `pcg32_srandom_r(seed, stream)`. The same two numbers are also pcg_basic.h's `PCG32_INITIALIZER` raw `{state, inc}`, which gives a *different* sequence. Please confirm which you meant. Uniform: `u / 2^31 − 1` from each 32-bit output (exact, half-open). Scaled by the measured RMS of the whole file. PCG32 itself is checked against O'Neill's published pcg32-demo vector (42, 54). |
| G5 | Pink noise: G4 through Paul Kellet's "refined" filter, scaled to −18 dBFS RMS | 10 s. Filter start-up transient is kept (nothing discarded). Rescaled after filtering, whole file. |
| G6 | 1 kHz sine bursts, −60 to +18 dBFS in 3 dB steps, 1 s each (500 ms settle, measure the last 500 ms) | 27 bursts. Level is the sine peak (so +18 dBFS reaches amplitude 7.94). Each burst restarts at phase 0, no fades (steps are abrupt; the 500 ms settle covers it). |
| G7 | Pad test samples (mono WAV, 48 kHz unless stated): DC 0.5 for 2 s; linear ramp −1 → +1 over 1 s; click (1.0 at index 0, 1 s long); 1 kHz sine at −6 dBFS for 5 s at 48 kHz and at 44.1 kHz; 440 Hz sine at −6 dBFS for 10 s | Ramp = 48,000 frames from −1.0 to +1.0 inclusive (`linspace`). 440 Hz file at 48 kHz. Sines are peak −6 dBFS, phase 0. |
| G8 | EBU Tech 3341 sine cases, built from the document's definitions. The owner supplies the official EBU WAV set for the programme and true-peak cases. | Not built. |
| G9 | Silence, 10 s. Then G3 followed by 10 s of silence. | `G9_silence.wav` 10 s. `G9_impulse_tail.wav` = 1 impulse sample + 10 s of silence (10·rate + 1 frames). |
| G10 | Test mix for block invariance: 5 s of G5 + G3 every 500 ms + G1 compressed to 5 s, with a fixed MIDI list (all 16 pads, 9-note chords on channels 2–4) | Components summed at their own levels (G5 −18 RMS, impulse 1.0, sweep −12 peak), so the mix peaks above 1.0 where an impulse lands (float file, no clipping). The pink noise is regenerated for 5 s, so it is not the first 5 s of `G5_pink.wav` (different RMS scaling). Impulses at 0, 0.5, … 4.5 s. MIDI (`G10_midi.json`, `{"sampleRate","lengthSamples","midi":[...]}`, event shape = `tests/dsp/render/Scenario.cpp`: sample/channel/note/velocity/on): pads notes 36–51 on channel 1, one every 250 ms from 0.1 s, held 200 ms, velocity 100. Chords of 9 notes (root + 0,4,7,12,16,19,24,28,31) on channel 2 (root 48, 1.0 s), 3 (root 55, 2.0 s), 4 (root 60, 3.0 s), held 1.5 s, velocities 80–88. All inside 5 s. |

Self-checks cover: PCG32 vector, G4/G5 RMS −18 ± 0.01, G1 f(0) and f(T) and phase derivative, G1 level, G7 ramp ends, DC, click, G3, G6 range, G2 level.
Not independently checked (by eye or by your own script): the Kellet filter coefficients (typed from the published refined filter), and the G10 MIDI musical content.

**Approved by Tarik, 2026-12-13.** All choices above accepted as implemented, including the G4 seed/stream reading (`pcg32_srandom_r(seed, stream)`). SHA256SUMS written after approval; editing a generator file breaks its fingerprint and needs a fresh review.

**Amendment 7 change approved by Tarik, 2026-12-13.** G6 gains an optional top level (`bursts(rate, top=18)`, `burst_levels(top)`): default +18 dBFS is byte-identical to the approved G6; +24 for rows that say "G6 up to +24" (E15, M1). One self-check added. Fingerprints refreshed after approval.
