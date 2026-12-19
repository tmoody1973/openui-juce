# DSP spec

Status: SIGNED OFF. All 21 decisions below accepted as written.
After sign-off this file is not edited to make a test pass.

Signed off by: Tarik Moody  Date: 2026-12-11

Amendment 1, 2026-12-13, Tarik's decision 016 (approved with `docs/plans/2026-12-13-m6-design.md`):
`fx{n}_type` in 3.3 is a whole number from 0 to 63, so its stored position never shifts as kinds are added.
E16's "every type" means every type with an engine built.

Amendment 2, 2026-12-13, Tarik's decision (keep pad normalisation, decision 4): P13 in 7.2 swaps to the G7
440 Hz sample instead of DC 0.25, because load normalisation makes DC 0.5 and DC 0.25 identical. The test
now tells the voices apart by which sample they play, not by level.

Amendment 3, 2026-12-13, Tarik's decision: the pad and synth envelopes are our own linear envelope, not
`juce::ADSR`. `juce::ADSR` steps its level in single precision and drifts (a 500 ms decay at 192 kHz ends
104 samples early), which cannot meet P5, P6 and S3's ±1 sample. The shape is unchanged: linear segments of
exactly round(t × fs) samples; release runs from the current level to 0. No tolerance changed.

Amendment 4, 2026-12-13, Tarik's decisions after the first synth measurements:
- S2 (aliasing): saw and square use a longer band-limited step (a precomputed windowed-sinc BLEP table,
  about 16 samples wide) instead of 2-sample PolyBLEP, which met −50 dBc only up to about note 63
  (−39.7 dBc at note 84). The S2 pass mark (≤ −50 dBc, every note ≤ 84) is unchanged.
- S5 (ladder): `dsp::LadderFilter` stays (decision 8). It has a 1.2 output gain and keeps a feedback of 0.1
  at resonance 0, so the ideal-ladder numbers in S5 do not apply (measured −7.9 dB at fc, +0.27 dB at fc/8).
  S5 now compares gain at fc/8, gain at fc and the 4fc → 8fc slope against an independent Python model of
  that ladder, with S5's tolerances (±0.3 dB, ±1.5 dB, ±2 dB/oct). The model is written from the filter's
  documented structure, not from our code: four matched-pole one-pole stages (pole a = e^(−2π fc / fs),
  juce_LadderFilter.h:134) each with a two-tap numerator split 0.76923 / 0.23077 (juce_LadderFilter.cpp:136–137);
  resonance 0 maps to 0.1 (h:135), multiplied by 4 in the global feedback loop (cpp:140), fed back from the
  previous sample's output (one-sample delay); LPF24 input compensation 0.5 × that value (cpp:63); output gain
  1.2; LPF24 tap.
  Correction, 2026-12-13, approved by Tarik: the first version of this amendment described the stages as
  "one-pole TPT" with undelayed feedback. That was the controller's error, not JUCE's design; it made the
  model bend near Nyquist where the real filter does not. Tolerances unchanged.

Amendment 5, 2026-12-13, Tarik's decision after the first effect measurements:
- E3 (compressor curve): `dsp::Compressor` stays. Its peak detector (`dsp::BallisticsFilter`) settles below the
  crest of a steady sine (about 0.28 dB for 1 kHz with attack 10 ms, release 1000 ms), so the output sits about
  0.21 dB above the static curve. E3 now compares the output level per step against the static curve evaluated at
  the level an independent Python model of that detector settles to (peak ballistics: one-pole attack/release on
  |x|, coefficients exp(−2π·1000 / (t_ms · fs)), juce_BallisticsFilter.cpp:74 and :129; attack coefficient while |x| rises
  above the held level, release otherwise, :105–109), written from that structure, not from
  our code. Tolerance unchanged: ± 0.2 dB.

Amendment 6, 2026-12-13, Tarik's decision: sine levels are peak, noise levels are RMS (stated at the start of section 7). This records what the generators and measurements already did; nothing changes.

Amendment 7, 2026-12-13, Tarik's decisions after the first Drive measurements:
- Drive runs at 8x (3 stages of `dsp::Oversampling`, same filter type, integer latency on) instead of 4x. At 4x
  the 13th harmonic of a hard-driven 15 kHz tone (195 kHz) lies above the 96 kHz oversampled Nyquist and folds to
  3 kHz inside the shaper (measured −54.2 dBFS; an independent model agrees). E14's pass mark (≤ −60 dBFS) is
  unchanged. L_os at 8x is to be measured and recorded; it replaces the 4x value (6 samples).
- G6 takes an optional top level: −60 to +18 dBFS by default (E3 unchanged), up to +24 dBFS for rows that say
  "G6 up to +24" (E15, M1). The burst is built in the generator file, not in measurement code; the owner reviews
  that diff before the fingerprints are refreshed.

Amendment 8, 2026-12-13, Tarik's decision 017: the build applies a one-line patch to JUCE 9.0.7
(`patches/juce/0001-graph-reuse-output-buffer.patch`) so `AudioProcessorGraph` reuses its output buffer
(`juce_AudioProcessorGraph.cpp:558`) instead of allocating on a block-size change or after a rebuild. The
zero-allocation rule in section 6 is unchanged; this is how the graph meets it. Decision 16's lock exception
is unaffected.

Amendment 9, 2026-12-13, Tarik's decision after reading EBU Tech 3341 (November 2023, V4), Table 1, pp. 8–9:
- A4's five sine cases are confirmed exactly as listed in 7.2, with expected values I (and M, S for cases 1–2)
  = −23.0 LUFS, except case 2 = −33.0 LUFS; tolerance ± 0.1 LU confirmed. Tone levels are per-channel peak
  (consistent with Amendment 6). A4 synthesizes its signals from these definitions.
- A5's true-peak tolerance is confirmed: +0.2 / −0.4 dB (cases 15–23). A5 runs Table 1 cases 1–5 and 7–23
  from the EBU loudness test set v05 (48 kHz). Case 6 (5.0 surround) is excluded: Sixteen's meter is stereo
  (3.6, channel weights L = R = 1.0). The meter is reset before each case, as Tech 3341 requires.
- The EBU files are used for technical testing only and are never committed. A5 reads them from a folder
  named by an environment setting (owner's copy: `~/Documents/ebu-loudness/testset/`); with the setting
  unset or a file missing, A5 reports BLOCKED, never PASS.

Amendment 10, 2026-12-13, Tarik's decisions on the Task 13 results:
- Momentary loudness (3.6) is computed on a 10 ms step: the 400 ms window advances every 10 ms instead of every
  100 ms, so a tone that starts between 100 ms boundaries is still measured whole (Tech 3341 cases 13 and 14). The
  block power used for gating (integrated loudness) stays on the 100 ms grid; `$loudness_momentary` and
  `capture_loudness`'s max momentary use the 10 ms step. Row A5 keeps its cases and tolerance.
- X3 "bounded" means: no NaN or Inf; the last-second RMS after the impulse is not above the first second's; and the
  output peak does not exceed the largest gain the device is designed to apply (for the compressor, +24 dB make-up:
  +24 dBFS on a full-scale impulse) plus 0.1 dB.
- C1 stays as written for now. The code is fixed first (the unexplained rows investigated as possible bugs, finer
  effect-parameter updates, longer and smoother bypass and mute fades); any exemption for behaviour that is by design
  is brought to the owner afterwards as its own amendment.

Amendment 11, 2026-12-13, Tarik's decisions on Task 13 fix round 1 (report sections F1.7 and F1.10):
- C1 exemptions with a guard. Rows whose cause is by design are exempt from the −80 dBFS mark. Each still has a check,
  so a real click fails:
  - Floor-limited rows (the synth's ladder-saturation floor, decision 8; note onsets on retriggered rows) must not
    exceed their own nothing-moving level, measured in the same run, by more than 1 dB.
    The four nothing-moving rows that serve as floors or onset references (`synth`, `synth_osc2`, `pads_retrig`,
    `synth_retrig`) are reported, not graded: a floor cannot be graded against itself (Tarik, 2026-12-14, final
    review).
    For note events, "own nothing-moving level" means the same event with nothing moving: for a note-on parameter,
    the worst nothing-moving render across the values the sweep visits; for a voice steal, the same new note
    started on a free voice (Tarik, 2026-12-13, after fix round 2).
  - Sweep rows (the 20 ms level smoothers; pad pitch and delay-time glides; pads_lofi; the EQ shelf p5/p6 sweeps; the
    three `dsp::Chorus` rows) must not exceed the level recorded on 2026-12-13 by more than 1 dB. The recorded levels
    live beside the C1 measurement, with this amendment named.
  - Every other row keeps ≤ −80 dBFS, including the nothing-moving baseline rows. A row that does not move its
    output is INERT and fails.
- Fades are raised cosine, ½(1 − cos πt/T), at the lengths the spec already gives (mute 5 ms in 3.1; bypass 10 ms,
  type change 20 ms and the filter-mode dip in 4 and 3.2). This replaces "linear" in those places.
- While a parameter glides, effect parameters (EQ coefficients included) update every sample. When nothing moves they
  update every 32 samples. This replaces the fixed 32-sample step. Idle CPU is unchanged; the optimised-build CPU with
  many parameters moving at once is measured in Milestone 8.
- X3: a sustained tone from designed self-oscillation (the synth's ladder at maximum resonance) is allowed. Its
  last-second RMS must stay within 0.5 dB of the first second's (steady, not growing), and the peak bound still applies.
- New generator G2S: the G2 440 Hz sine at −6 dBFS in the left channel, silence in the right, fingerprinted like the
  others. It is used for Delay p5 (ping-pong) in C1.

Amendment 12, 2026-12-13, Tarik's decisions after the Task 13 fix-round-3 review:
- Sample end (3.1): when a pad voice reaches the end of its sample region before its envelope ends, it fades out over
  5 ms (the same 5 ms release used for choke and mute, raised cosine per Amendment 11) instead of stopping at once.
- C1 note-event floor (supersedes Amendment 11's "values the sweep visits"): for a note-on parameter, the floor is the
  worst nothing-moving render across the values at which a note actually starts during the sweep. The voice-steal
  floor is unchanged.
- Ping-pong (3.3.3): switching ping-pong on or off crossfades between each channel's own echo and the crossed echo
  over 10 ms, raised cosine.

Amendment 13, 2026-12-14, Tarik's decision at the Milestone 6 final review:
- Clock (3.4): when the host reports a transport (its playhead reports playing, or gives a ppq position), the host owns
  play and stop: the sequencer follows the host's position and tempo while it plays, and plays no steps while it is
  stopped, whatever `seq_play` says. `seq_play` starts the internal clock at `seq_tempo` only when no host transport
  is reported (the Standalone app, or a host that gives no position). This replaces "Otherwise it runs on an internal
  clock at `seq_tempo`, started by `seq_play`."

Amendment 14, 2026-12-16, Tarik's decision at the Milestone 7 part 0 final review (decision 018):
- Real-time rules (6): a second lock is allowed on the audio thread: the `listenerLock` that JUCE's
  `AudioProcessorParameter::sendValueChangedMessageToListeners` takes on every parameter change, whatever the thread
  (juce_AudioProcessorParameter.cpp:113). A host that automates a parameter reaches it from the audio thread. Nothing
  else is relaxed: no other lock, wait or allocation is allowed, including inside a listener that lock calls.

Amendment 15, 2026-12-18, Tarik's decision for Milestone 7 part 2a (`docs/plans/2026-12-18-m7-part2a-design.md`):
preview player.
- One extra sample voice that is not a pad and has no host parameter. It plays one library sample (kit or loop) once
  from start to end at the file's own pitch (read rate = file rate / fs, the pad voice's 4-point Hermite
  interpolation), at 0 dB gain, centre, with no filter, lo-fi or envelope.
- Start and stop use the pad voice's 5 ms raised-cosine fade (Amendment 11). Starting a new sample fades the current
  one out first. When the sample ends it stops.
- Its output joins the master sum, before master volume and the limiter, so it is heard at the same level as the rack
  and shows in the meters and loudness (Tarik: audition sound counts in the broadcast loudness check).
- Decoding runs on the loader thread; the decoded buffer reaches the audio thread by pointer exchange; the old buffer
  is freed off the audio thread (rule 6). It does not count toward the 26-second limit, is not saved and is not
  affected by MIDI or the sequencer.
- Test: with fs equal to the file rate, output after the fade-in equals the file's samples within 1e-6; idle output
  is exactly 0; process allocates nothing.
- Clarification, 2026-12-18, Tarik's decision after the Task 5 review: "When the sample ends it stops" uses the same
  5 ms raised-cosine fade-out as the pad voice's sample end (Amendment 12), so a sample that does not end on silence
  does not click. The fade covers the last 5 ms of the file. The 1e-6 test applies between the end of the fade-in and
  the start of that final fade-out.

Amendment 16, 2026-12-19, Tarik's decision at the Milestone 7 part 2a final review (a named input beats Auto). Changes
the order rule in 2.4:
- Inputs are resolved in two passes. First, every effect whose `fx{n}_input` names a device (not Auto), in position
  order. The rules in 2.4 apply unchanged among them: two effects that name the same input, the lower position wins and
  the other gets silence and a diagnostic; an input that would make a loop is refused (silence and a diagnostic).
- Then every Auto effect, in position order. Its source is the nearest device above it in position order, as in 2.4.
  If an effect already takes that device's output, the Auto effect instead takes the output at the end of that chain:
  follow the effects that take each output until reaching an output no effect takes. The Auto effect is then in series
  after them, and nothing goes silent. A result that would make a loop is refused (silence and a diagnostic).
- Example: pads at 1, an Auto EQ at 3, a reverb at 7 with input Pads. The reverb takes the pads; the EQ's source, the
  pads, is taken, so the EQ takes the reverb's output: pads → reverb → EQ → master.
- Test: that example gives the chain shown, with no diagnostic and no silent effect; two effects that both name Pads
  still give the lower position the pads and the other silence and a diagnostic.

## Decisions for the owner

Each item is a judgement call made in this draft. Strike through or change any of them
before signing.

1. **Lo-fi values.** When lo-fi is on it uses one fixed setting: 12-bit, 26.04 kHz. There
   are no knobs for bit depth or rate. This is a proposal. No product is named anywhere.
2. **"1988 mode" is two switches.** `pads_lofi` (sound) and `pads_cap` (26-second limit).
   The request turns on both. Option: merge them into one switch.
3. **Broadcast target.** The default is EBU R128: −23.0 LUFS ±0.5 LU, true peak ≤ −1 dBTP.
   ATSC A/85 (−24 LKFS ±2 dB, true peak ≤ −2 dBTP) can be chosen per call of
   `capture_loudness`.
4. **Pad normalisation.** Each sample is scaled at load so its peak is −6 dBFS. Option:
   keep the file's own level.
5. **Master limiter is our own code.** It looks ahead 1.5 ms, has a −1.0 dBFS sample-peak
   ceiling, is on by default and adds latency. The stock `dsp::Limiter` was rejected for
   the master because it adds 3.75 dB minus the threshold of make-up gain and clips hard
   at 0 dBFS (see 3.5).
6. **The effect-slot limiter is the stock `dsp::Limiter`, used as-is.** It works like a
   maximiser: a lower threshold gives a louder output. It has no latency.
7. **Fade times.** Bypass crossfade: 10 ms. Add or remove a device: 20 ms fade.
   Move, re-patch or input change: the master dips 10 ms out and 10 ms back in.
   Effect type change: 20 ms crossfade. Sample swap: no fade, because voices already
   playing finish on the old sample.
8. **One synth filter per device, after the voices are summed (paraphonic).** It is its
   own node in the graph, so request 9 ("delay before the synth's filter") works
   literally. Cost: a chord goes through one filter.
9. **Synth parameter IDs are per oscillator** (`synth1_osc2_detune`). The brief's example
   `synth1_detune` changes to this. `synthN_level` is added because the rack mockup has
   it. Waveforms are saw, square and sine, as in the mockup. Triangle is dropped.
10. **Synth oscillators are our own band-limited-step code (amendment 4), not `dsp::Oscillator`.**
    `dsp::Oscillator` reads a lookup table of a plain function, so its saw and square
    alias. Pass mark: aliasing ≤ −50 dBc.
11. **MIDI routing uses channels.** With a single split, a bass synth could never play
    notes 36–51 (C2 to D#3), so the split applies to channel 1 only (see 2.2).
12. **Drive uses 8x oversampling (amendment 7).** The plugin's reported latency changes when a slot
    becomes, or stops being, a drive. Pass mark for aliasing: −60 dBFS. Option: always
    report the latency, even when no drive is active.
13. **Velocity curve.** Gain in dB = −36 × (1 − velocity/127).
14. **Two voices per pad**, so hitting a pad again does not cut off its tail.
15. **Level 2 also runs on `AudioProcessorGraph`**, with connections derived from the
    position and input parameters. One router serves both levels, and the graph handles
    latency alignment between parallel paths.
16. **RealtimeSanitizer exception for one JUCE call site.** `AudioProcessorGraph` takes
    each node's callback lock around its `processBlock`. We allow that one call site.
    Option: write our own router instead.
17. **Measurement harness in Python 3 + NumPy**, kept separate from JUCE so the code under
    test does not measure itself.
18. **Headroom.** Nothing clips inside the plugin. With the master limiter off, the
    output can go above 0 dBFS.
19. **One pad sample may be at most 60 s long.**
20. **Meter definitions.** RMS uses a 300 ms window, so a full-scale sine reads
    −3.01 dBFS (no AES17 +3 dB). Peak falls back 20 dB in 1.7 s.
21. **The denormal CPU check (silence vs. noise, < 1.2×) is measured on the owner's Mac.**
    On shared CI runners it is reported but does not block a build.

## 0. Sources and method

- Class names, signatures and ranges below come from JUCE 9.0.7, read in
  `build/dev/_deps/juce-src/modules` (cited as file:line where it matters). Context7 gave
  no matching result for most `juce::dsp` classes. It confirmed `AudioPlayHead::PositionInfo`.
- The method follows DSP for Vibecoders: lock the topology, headroom, latency and bypass
  here first. Then test with fixed reference signals, measured numbers and adversarial
  checks (block-size invariance, sample-rate switching, silence and impulse,
  aliasing, clicks while a parameter moves).
- "Unconfirmed" marks anything not read in source or a standard.

## 1. Format

| Item | Value |
| --- | --- |
| Sample rates | 44.1, 48, 88.2, 96, 176.4, 192 kHz. Each change goes through `prepareToPlay`. |
| Block sizes | Any from 0 to 8192 samples, including odd and prime sizes. A block larger than the prepared size is split into sub-blocks. A block of 0 samples returns at once. |
| Parameter update grain | Per sample (`SmoothedValue`). Coefficients that cost more (EQ biquads) are recomputed every 32 samples from the smoothed values. *(Superseded by Amendment 11: every sample while gliding, every 32 samples when still.)* |
| Instrument target "Sixteen" | No audio input, stereo output, MIDI in. Mono output is refused. |
| Effect target "Sixteen FX" | Stereo in and stereo out, or mono in and mono out. Mono input feeds both channels. Mono output is (L+R)/2. No MIDI in. |
| Sample format inside | 32-bit float. `ScopedNoDenormals` at the top of `processBlock`. |
| Headroom | Float throughout. No stage clips unless clipping is its job (drive, effect limiter, master limiter, lo-fi quantiser). Every other stage passes +24 dBFS without changing the signal. |
| Nominal level | A pad at velocity 127, level 0 dB, centre pan: −6 dBFS peak per side before the −3 dB pan law, so −9 dBFS. One synth voice with both oscillators at 0 dB: ≤ −6 dBFS. |
| Reported latency | L = L_lim + the graph's longest path through drive slots. L_lim = round(0.0015 × fs): 66, 72, 132, 144, 265, 288 samples at the six rates. Each drive slot on a path adds L_os, read from `dsp::Oversampling::getLatencyInSamples()` at prepare (see 3.3.7; the value is unconfirmed until measured). Nothing else adds latency. Bypass does not change it. |

## 2. Signal flow

### 2.1 Graph

Every device is one node in one `juce::AudioProcessorGraph`. Master is always the last node.

```
 MIDI in ──► MIDI router ──┬──► [Pads: 16 pad voices x2 + sequencer] ──► pads out
                           ├──► [Synth 1 voices] ──► [Synth 1 filter] ──► synth1 out
                           ├──► [Synth 2 voices] ──► [Synth 2 filter] ──► synth2 out
                           └──► [Synth 3 voices] ──► [Synth 3 filter] ──► synth3 out
 Audio in (FX target only) ──────────────────────────────────────────► input out

 Any out ──► [fx1..fx8, routed by level 2 or level 3 rules] ──► ...

 Every output not taken by an effect ──► Σ ──► [Master: volume ─► limiter]
                                                   │
                                                   ├──► plugin output
                                                   └──► [Analysis tap: peak, RMS,
                                                         spectrum, loudness, true peak]
```

Inside one effect slot:

```
 in ─┬─► [engine of current type] ─► wet ─┐
     │                                    ├─► DryWetMixer (linear, mix) ─► bypass xfade ─► gain(fade) ─► out
     └─► dry (delayed by slot latency) ───┘                ▲
                                     dry ──────────────────┘
```

### 2.2 MIDI routing

| Channel | Notes 36–51 | Other notes |
| --- | --- | --- |
| 1 | Pads 1–16 (note 36 = pad 1) | Every active synth |
| 2, 3, 4 | Synth 1, 2, 3 | Synth 1, 2, 3 |
| 10 | Pads 1–16 | Ignored |
| Others | Pads 1–16 | Every active synth |

The on-screen keyboard sends on its device's channel (2–4). The standalone's 16
computer keys and pad clicks go straight to the pads. A click's vertical position
sets velocity: top 127, bottom 1. MIDI events are applied at their sample offset in
the block.

### 2.3 Level 1: layout only

Audio: every source goes to the master sum. Effects are active only once added.

### 2.4 Level 2: order rule

- Each device has `{dev}_position` (1–12) and `{dev}_bypass`. Devices are `pads`,
  `synth1`–`synth3` and `fx1`–`fx8`. Master has neither parameter and is always last.
- Each effect has `fx{n}_input`, a choice: Auto, Pads, Synth 1–3, Synth 1–3 pre-filter,
  Fx 1–8 (and Input, in the FX target). Auto means the nearest device above it in
  position order. Named inputs are resolved before Auto ones (Amendment 16).
- An effect takes the output of its input device. That output then goes only through the
  effect (insert). Any output that no effect takes goes to the master sum.
- If two effects name the same input, the lower position wins. The other gets silence
  and a diagnostic.
- An input that would make a loop is refused. The effect gets silence and a diagnostic.
- Equal positions are ordered by device index (pads, synth1–3, fx1–8).
- Connections are rebuilt on the message thread from these parameters.

### 2.5 Level 3: free patching

- Same graph. `connect` and `disconnect` add or remove graph connections directly.
  One output may feed many inputs (split). Many outputs into one input are summed (merge).
- Before connecting, the tool refuses any connection where the destination already feeds
  the source (`isAnInputTo`). `AudioProcessorGraph::canConnect` only checks that the
  connection is legal and not a duplicate (juce_AudioProcessorGraph.cpp:235). It does not
  check for loops.
- The graph delays shorter parallel paths so all paths line up (`addDelayChannelOp`,
  juce_AudioProcessorGraph.cpp:1215). It also returns the total latency. The processor
  reports that latency plus L_lim.
- Connections are part of saved state.

## 3. Modules

Shared rules:
- Parameter IDs use 1-based numbers: `pad3_cutoff`, `synth2_osc1_level`, `fx5_mix`.
- Ranges, units and skew in the tables are the ones in the `ParameterLayout`. A bound
  control uses them.
- Smoothing: "lin" means `SmoothedValue<…, Linear>`, "mul" means `Multiplicative`.
  `reset(sampleRate, seconds)` is confirmed (juce_SmoothedValue.h:268).
- "Note-on" means the value is read when a note starts and is not smoothed.
- All tests in section 7 run at 44.1, 48, 96 and 192 kHz unless noted.

### 3.1 Pad voice

Algorithm, per voice. We write our own `SynthesiserVoice`. The stock `SamplerVoice` has
no sample start, no filter and only linear interpolation (juce_Sampler.cpp:139).

```
sample read (4-point 3rd-order Hermite, rate = fileRate/fs × 2^(pitch/12))
 ─► lo-fi (if pads_lofi: 26.04 kHz hold, then 12-bit) ─► SVF low-pass (TPT)
 ─► AD envelope × velocity gain × level ─► constant-power pan ─► mute fade ─► pads bus
```

- Samples are WAV, AIFF or FLAC, decoded on the loader thread and kept at the file's own
  rate. Mono samples are copied to both sides before pan. Peaks are normalised to
  −6 dBFS at load. One sample may be at most 60 s long.
- There are two voices per pad. A third hit steals that pad's oldest voice with a 3 ms
  linear fade.
- The envelope is our own linear envelope (amendment 3): straight-line segments whose lengths
  are exactly round(t × fs) samples, read at note-on, not changed during playback. Attack = `attack`, decay = `decay`,
  sustain = 0, release = 5 ms (used for choke and mute). When `decay` is at its maximum,
  sustain is 1 and the whole sample plays.
- The filter is `dsp::StateVariableTPTFilter`, low-pass type. Its resonance is Q;
  1/√2 gives the standard 12 dB/oct response (header comment). Cutoff is clamped to
  ≤ 0.45 fs.
- Pan uses the constant-power law (−3.01 dB at centre), the same as
  `dsp::PannerRule::squareRoot3dB`.
- The pads device sum is multiplied by `pads_level`, then goes to the pads output.

| ID | Name | Range | Unit | Default | Skew | Smoothing |
| --- | --- | --- | --- | --- | --- | --- |
| `pad{n}_level` | Level | −60 … +6 | dB | 0 | linear in dB | 20 ms mul (on gain) |
| `pad{n}_pan` | Pan | −1 … +1 | – | 0 | – | 20 ms lin |
| `pad{n}_pitch` | Pitch | −24 … +24 | st | 0 | – | 20 ms lin |
| `pad{n}_start` | Start | 0 … 100 | % of sample | 0 | – | note-on |
| `pad{n}_attack` | Attack | 0 … 1000 | ms | 0 | mid 50 ms | note-on |
| `pad{n}_decay` | Decay | 10 … 10000 | ms | 10000 (= whole sample) | mid 500 ms | note-on |
| `pad{n}_cutoff` | Cutoff | 20 … 20000 | Hz | 20000 | mid 1000 Hz | 20 ms mul |
| `pad{n}_resonance` | Reso | 0 … 1 | – | 0 | – | 20 ms lin; Q = 0.7071 × 14.142^r (0.707 … 10) |
| `pad{n}_mute` | Mute | off/on | – | off | – | 5 ms linear fade *(raised cosine: Amendment 11)* |
| `pads_level` | Level | −60 … +6 | dB | 0 | linear in dB | 20 ms mul |
| `pads_lofi` | Lo-fi | off/on | – | off | – | see 5 |
| `pads_cap` | 26 s limit | off/on | – | off | – | see 5 |

Velocity gain in dB = −36 × (1 − v/127). v = 127 gives 0 dB, v = 64 gives −17.86 dB.

### 3.2 Synth

Algorithm, per device:

```
8 voices, each: osc1 + osc2 (BLEP) × level ─► ×0.25 (−12 dB) ─► ADSR amp
 Σ voices ─► [device "pre-filter" output] ─► dsp::LadderFilter (one stereo filter) ─► × synthN_level ─► out
```

- Oscillators: sine is `std::sin` of phase. Saw and square use a ~16-sample windowed-sinc BLEP table (amendment 4). Phase is
  kept in double. Frequency = 440 × 2^((note − 69)/12 + octave + detune/1200).
- Waveform and octave are read at note-on. Detune is smoothed on held notes.
- The amp envelope is our own linear envelope (amendment 3), the same class the pads use. Values are read at note-on (attack, decay, sustain)
  and at note-off (release). A change while a note is held applies to the next note.
- A ninth note steals the oldest voice with a 3 ms linear fade.
- The filter is `dsp::LadderFilter`, enabled, drive 1.0, with modes LPF24, BPF24 and HPF24
  (juce_LadderFilter.h:38). Its resonance runs 0–1 and self-oscillates near 1 (header
  comment). It has its own 50 ms internal smoother (juce_LadderFilter.cpp:171). Each of
  its four stages is a one-pole at a1 = exp(−2π fc/fs) (juce_LadderFilter.cpp:169), so
  LPF24 at resonance 0 is about −12 dB at fc. This comes from reading the code. The first
  measurement confirms it; if it differs, stop and ask.
- A filter mode change dips the device output 5 ms out and 5 ms in.

| ID | Name | Range | Unit | Default | Skew | Smoothing |
| --- | --- | --- | --- | --- | --- | --- |
| `synth{d}_osc{o}_wave` | Waveform | saw, square, sine | – | saw | – | note-on |
| `synth{d}_osc{o}_octave` | Octave | −2 … +2 (integer) | oct | 0 | – | note-on |
| `synth{d}_osc{o}_detune` | Detune | −50 … +50 | ct | 0 | – | 20 ms lin |
| `synth{d}_osc{o}_level` | Level | −60 … 0 | dB | osc1 0, osc2 −60 (off) | linear in dB | 20 ms mul |
| `synth{d}_attack` | Attack | 1 … 10000 | ms | 5 | mid 200 ms | note-on |
| `synth{d}_decay` | Decay | 1 … 10000 | ms | 200 | mid 200 ms | note-on |
| `synth{d}_sustain` | Sustain | 0 … 1 | – | 0.7 | – | note-on |
| `synth{d}_release` | Release | 1 … 10000 | ms | 200 | mid 200 ms | note-off |
| `synth{d}_cutoff` | Cutoff | 20 … 20000 | Hz | 20000 | mid 1000 Hz | 20 ms mul, then the ladder's own 50 ms |
| `synth{d}_resonance` | Reso | 0 … 1 | – | 0 | – | 20 ms lin, then the ladder's own 50 ms |
| `synth{d}_filter` | Filter | low-pass, band, high | – | low-pass | – | 5 + 5 ms dip |
| `synth{d}_level` | Level | −60 … +6 | dB | 0 | linear in dB | 20 ms mul |

### 3.3 Effects (EQ, compressor, delay, reverb, chorus, phaser, drive, limiter)

Every slot holds one engine of each of the eight types, all built and prepared in
`prepareToPlay`. Only the current type runs. A type change crossfades the old engine into
the new one over 20 ms. The new engine is `reset()` first, then the old one stops. No
allocation happens after prepare.

Slot parameters:

| ID | Name | Range | Unit | Default | Smoothing |
| --- | --- | --- | --- | --- | --- |
| `fx{n}_type` | Type | integer 0 … 63; 0–7 = EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive, Limiter; 8–12 reserved for Ducker, Stutter, Tape stop, Bitcrusher, Auto-filter; 13–63 free. A value with no engine passes audio through. | – | 0 (EQ) | 20 ms crossfade |
| `fx{n}_p1` … `fx{n}_p6` | (by type) | 0 … 1 (normalised) | shown in the type's unit | per type | 20 ms lin on the normalised value, then mapped |
| `fx{n}_mix` | Mix | 0 … 100 | % | per type | `DryWetMixer::setRampLength` 20 ms (JUCE default is 50 ms, juce_DryWetMixer.h:134) |
| `fx{n}_bypass` | Bypass | off/on | – | off | 10 ms crossfade |
| `fx{n}_input` | Input | see 2.4 | – | Auto | re-route dip |

The mix rule is `DryWetMixingRule::linear` (dry = 1 − wet). The dry path is delayed by the
slot's latency through `setWetLatency`. Each p-value maps onto its unit with the skew shown
below. The display text shows the unit of the current type. "Unused" means the value has
no effect and the display shows "–".

#### 3.3.1 EQ (three band)
`dsp::IIR::Filter` × 3 per channel, coefficients from
`IIR::Coefficients::makeLowShelf`, `makePeakFilter` and `makeHighShelf`
(juce_IIRFilter.h:220–239). Recomputed every 32 samples from smoothed values *(superseded by Amendment 11: every
sample while gliding)*.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Low shelf gain | −18 … +18 dB | 0 |
| p2 | Low shelf freq (Q 0.707) | 20 … 500 Hz, log | 120 Hz |
| p3 | Mid bell gain | −18 … +18 dB | 0 |
| p4 | Mid bell freq (Q 1.0) | 200 … 8000 Hz, log | 1000 Hz |
| p5 | High shelf gain | −18 … +18 dB | 0 |
| p6 | High shelf freq (Q 0.707) | 2000 … 18000 Hz, log, ≤ 0.45 fs | 8000 Hz |

Mix default: 100%.

#### 3.3.2 Compressor
`dsp::Compressor`: peak detector with ballistics, hard knee. Threshold is in dB, ratio ≥ 1,
attack and release in ms (juce_Compressor.h:53–63, juce_Compressor.cpp:101). Make-up gain is
our own `dsp::Gain` after it.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Threshold | −60 … 0 dB | −18 |
| p2 | Ratio | 1 … 20, mid 4 | 4 |
| p3 | Attack | 0.1 … 100 ms, log | 10 |
| p4 | Release | 10 … 1000 ms, log | 100 |
| p5 | Make-up | 0 … +24 dB | 0 |
| p6 | Unused | – | – |

Static curve (sine peak levels): out = in below T; out = T + (in − T)/R above. Mix default 100%.

#### 3.3.3 Delay
`dsp::DelayLine<float, DelayLineInterpolationTypes::Lagrange3rd>`, maximum
2 s × fs + 4 samples, allocated in prepare (`setMaximumDelayInSamples`,
juce_DelayLine.h:128). The feedback path holds an SVF low-pass. The wet path is the delay
output.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Time (free) | 1 … 2000 ms, log | 375 |
| p2 | Feedback | 0 … 95 % | 35 |
| p3 | Damping (low-pass in loop) | 1 … 20 kHz, log; 20 kHz = filter off | 8 kHz |
| p4 | Sync | free, 1/16, 1/8, dotted 1/8, 1/4 (5 steps) | 1/8 |
| p5 | Ping-pong | off/on (≥ 0.5 = on) | off |
| p6 | Unused | – | – |

Synced time = (60 / BPM) × beats. At 92 BPM, 1/8 = 0.326087 s = 15,652.17 samples at 48 kHz.
Time is smoothed over 50 ms, so a time change glides in pitch and does not click.
Mix default: 30%.

#### 3.3.4 Reverb
`dsp::Reverb` with `Parameters` (juce_Reverb.h:64–69): wetLevel 1, dryLevel 0. The slot
mixer does the dry/wet blend.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Room size | 0 … 1 | 0.5 |
| p2 | Damping | 0 … 1 | 0.5 |
| p3 | Width | 0 … 1 | 1.0 |
| p4 | Freeze | off/on (≥ 0.5) | off |
| p5, p6 | Unused | – | – |

Mix default: 25%. Bypass and removal cut the tail with their fade.

#### 3.3.5 Chorus
`dsp::Chorus`, internal mix fixed at 1 (its own `DryWetMixer` uses the linear rule,
juce_Chorus.cpp:45, so 1 means fully wet).

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Rate | 0.01 … 10 Hz, log (the class requires < 100 Hz) | 1.0 |
| p2 | Depth | 0 … 1 | 0.25 |
| p3 | Centre delay | 1 … 30 ms (the class allows 1 … 100) | 7 |
| p4 | Feedback | −0.95 … +0.95 | 0 |
| p5, p6 | Unused | – | – |

Mix default: 50%.

#### 3.3.6 Phaser
`dsp::Phaser`, 6 all-pass stages (juce_Phaser.h:209), internal mix 1.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Rate | 0.01 … 10 Hz, log | 0.5 |
| p2 | Depth | 0 … 1 | 0.5 |
| p3 | Centre frequency | 100 … 5000 Hz, log | 1000 |
| p4 | Feedback | −0.95 … +0.95 | 0.3 |
| p5, p6 | Unused | – | – |

Mix default: 50%.

#### 3.3.7 Drive
y = tanh(g·x) × trim, run at 8x through `dsp::Oversampling` (3 stages, amendment 7;
`filterHalfBandPolyphaseIIR`, integer latency on; juce_Oversampling.h:66). After it comes an
SVF low-pass for tone. L_os = `getLatencyInSamples()`, read at prepare. Its value is
unconfirmed until measured. The slot reports L_os while its type is Drive, bypassed or not.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Drive (g) | 0 … +36 dB | +12 |
| p2 | Tone (low-pass) | 1 … 20 kHz, log; 20 kHz = off | 12 kHz |
| p3 | Output trim | −24 … +6 dB | −6 |
| p4 … p6 | Unused | – | – |

Mix default: 100%.

#### 3.3.8 Limiter (effect slot)
Stock `dsp::Limiter`. Read in juce_Limiter.cpp:80–98, it is:
1. a compressor at −10 dB, 4:1, 2 ms attack, 200 ms release;
2. a compressor at the threshold, 1000:1, 0.001 ms attack, at the set release;
3. make-up gain of (3.75 − threshold) dB;
4. a hard clip at ±1.0.

| p | Meaning | Range | Default |
| --- | --- | --- | --- |
| p1 | Threshold | −24 … 0 dB | −6 |
| p2 | Release | 1 … 1000 ms, log | 100 |
| p3 … p6 | Unused | – | – |

Mix default: 100%.

### 3.4 Step sequencer and swing

- Steps are 16th notes. Each pad has up to 64 steps. Each step holds a velocity of 0–127,
  where 0 means off. Patterns live in saved state and are written by `set_pattern`.
  They are not host parameters.
- Clock: in a host whose playhead reports `getIsPlaying()` true, the sequencer follows
  `getPpqPosition()` and `getBpm()` (both `Optional`, confirmed in Context7 and
  juce_AudioPlayHead.h:313–376). `seq_tempo` is then ignored. Otherwise it runs on an
  internal clock at `seq_tempo`, started by `seq_play`. *(Superseded by Amendment 13: a host transport owns play and
  stop.)*
- The step index is floor(ppq × 4) mod `seq_length`. Event times come from an absolute
  position (double ppq, or a 64-bit sample counter for the internal clock). Nothing is
  added up step by step, so there is no drift.

**Swing.** Steps are counted from 1. Even-numbered steps (2, 4, 6, …) move later. Odd steps
do not move.

```
T16    = fs × 60 / (BPM × 4)                 samples per 16th
s      = seq_swing / 100                     (0.50 … 0.75)
offset = (2s − 1) × T16                      samples, applied to even steps only
onset(step k, 1-based) = round( (k − 1) × T16 + (k even ? offset : 0) ) + start
```

Rounding is to the nearest sample, with halves rounding up. 50% is straight. 66.67% is a
triplet feel. 75% is a dotted 16th.

Worked example at 92 BPM and 48 kHz: T16 = 2,880,000 / 368 = 7,826.087 samples (163.04 ms).

| Swing | Offset (samples) | Step 2 onset | Step 4 onset |
| --- | --- | --- | --- |
| 50% | 0 | 7,826 | 23,478 |
| 58% (mockup) | 1,252.17 | 9,078 | 24,730 |
| 66.67% | 2,608.70 | 10,435 | 26,087 |
| 75% | 3,913.04 | 11,739 | 27,391 |

Timing tolerance: internal clock exact (0 samples). Host clock: ±1 sample against the
formula computed from the host's ppq.

**Note repeat.** While a pad is held (mouse, key or MIDI), the first hit plays at once.
Repeats fire on every later grid line of the chosen rate, at the held velocity. Swing
applies to 1/16 repeats only. The repeat uses the sequencer clock even when `seq_play` is off.

| ID | Name | Range | Unit | Default | Smoothing |
| --- | --- | --- | --- | --- | --- |
| `seq_tempo` | Tempo | 40 … 240 | BPM | 92 | applied at the next 16th |
| `seq_swing` | Swing | 50 … 75 | % | 50 | applied at the next pair of steps |
| `seq_length` | Length | 1 … 64 (integer) | steps | 16 | applied at the next bar |
| `seq_repeat` | Repeat | off, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 | – | off | immediate |
| `seq_play` | Play | off/on | – | off | starts at step 1 |

### 3.5 Master

```
Σ ─► gain (master_volume) ─► lookahead delay L_lim ─► × limiter gain g[n] ─► out
```

- **Limiter (our own code).** The ceiling C is −1.0 dBFS sample peak.
  r[n] = min(1, C / max|x| over the next L_lim samples, both channels). A sliding-window
  maximum gives O(1) work per sample; there is no scan of the window. g[n] reaches r[n]
  by a linear ramp across the lookahead, so g never rises above r for any sample that is
  output. Release is exponential with a 100 ms time constant. Stereo channels share one
  gain.
- When the limiter is off, the lookahead delay still runs, so latency does not change.
  Switching on or off crossfades over 10 ms.
- The stock `dsp::Limiter` is not used here. Its make-up gain (3.75 − threshold dB) and its
  hard clip at 0 dBFS (juce_Limiter.h process()) would change loudness when switched and
  would distort.

| ID | Name | Range | Unit | Default | Smoothing |
| --- | --- | --- | --- | --- | --- |
| `master_volume` | Volume | −60 … +6 | dB | 0 | 20 ms mul |
| `master_limiter` | Limiter | off/on | – | on | 10 ms crossfade |

Master has no position or bypass parameter.

### 3.6 Analysis: peak, RMS, spectrum, BS.1770 loudness

The analysis taps the final output, after the limiter. The audio thread does only
per-sample work and pushes results into `AbstractFifo` queues. The message thread
reads them.

| Quantity | Definition | Thread | Read-only variable |
| --- | --- | --- | --- |
| Sample peak | max abs value per channel. Attack instant. Release 20 dB in 1.7 s (11.76 dB/s, linear in dB). | audio: block max; message: ballistics | `$meter_peak_l`, `$meter_peak_r` (dBFS) |
| RMS | 300 ms rectangular sliding window per channel. A full-scale sine reads −3.01 dBFS. | audio: running sum of squares | `$meter_rms_l`, `$meter_rms_r` |
| Spectrum | (L+R)/2. FFT order 11 (2048 points), `WindowingFunction::hann`, hop 1024. A 0 dBFS sine on a bin centre reads 0 dB (Hann coherent gain 0.5 corrected). Reduced to 64 log bands, 20 Hz–20 kHz, max per band. | message (`dsp::FFT`) | `$spectrum` (64 values, dB) |
| K-weighting | BS.1770-4 two stages. At 48 kHz: the published coefficients, exactly. At other rates: bilinear transform of the analog prototype (shelf f0 1681.974 Hz, gain +3.99984 dB, Q 0.70718; high-pass f0 38.1355 Hz, Q 0.50033). These constants are the ones used by libebur128 and are unconfirmed; they must reproduce the 48 kHz table (test A3). | audio | – |
| Block power | mean square of the K-weighted signal per channel, every 100 ms. Channel weights L = R = 1.0. | audio → FIFO | – |
| Momentary | 400 ms window, updated every 100 ms *(superseded by Amendment 10: every 10 ms)*. L = −0.691 + 10 log10(Σ zᵢ). | message | `$loudness_momentary` (LUFS) |
| Short-term | 3 s window, updated every 100 ms | message | `$loudness_shortterm` |
| Integrated | 400 ms blocks, 75% overlap. Absolute gate −70 LUFS. Relative gate 10 LU below the absolute-gated loudness. Since `capture_loudness` was last reset. | message | `$loudness_integrated` |
| True peak | 4x oversampled at 44.1/48 kHz, 2x at 88.2/96, 1x at 176.4/192, using `dsp::Oversampling` with `filterHalfBandFIREquiripple`. Latency is irrelevant on this path. Max per 100 ms block. | audio → FIFO | `$true_peak` (dBTP) |
| History | short-term every 100 ms, up to 1 h (36,000 values, allocated at start) | message | for the chart |

`capture_loudness` returns integrated, max true peak, max momentary and max short-term,
plus the five highest short-term peaks at least 3 s apart with their times. It also returns
pass/fail against the chosen standard (EBU R128 by default: integrated −23.0 ±0.5 LU and
true peak ≤ −1.0 dBTP; or ATSC A/85: −24 ±2 dB and ≤ −2.0 dBTP). The suggested gain is
target − integrated, lowered if needed so that true peak + gain ≤ the true-peak limit.
Loudness range (LRA) is not measured.

## 4. Bypass and switching

| Event | Behaviour | Length |
| --- | --- | --- |
| Effect bypass | Linear crossfade *(raised cosine: Amendment 11)* wet ↔ delayed dry. The engine keeps running, so the latency stays the same. | 10 ms |
| Source bypass (pads, synth) | Output fades to silence. Voices keep running. | 10 ms |
| Device added | New node output fades in from 0 | 20 ms |
| Device removed | Output fades to 0, then the message thread disconnects and resets the node | 20 ms |
| Move, input change, connect, disconnect | Master dips: fade out, message thread rebuilds the graph, the audio thread picks up the new render sequence (try-lock swap, juce_AudioProcessorGraph.cpp:1686), fade in. The total gap must be ≤ 50 ms. | 10 ms + 10 ms |
| Effect type change | Linear crossfade *(raised cosine: Amendment 11)* from the old engine to the freshly reset new engine | 20 ms |
| Master limiter on/off | Crossfade between limited and unlimited signals, both delayed by L_lim | 10 ms |
| Synth filter mode | Device output dips | 5 ms + 5 ms |
| Sample loaded while its pad sounds | Voices already playing keep the old buffer until they end. New hits use the new buffer. The swap is an atomic pointer exchange. The old buffer is freed on the message thread through a FIFO of retired pointers. | none |
| Voice steal | Stolen voice fades out linearly | 3 ms |
| Sample-rate change | `prepareToPlay` rebuilds everything. Sequencer position is kept in ppq. | – |

## 5. Lo-fi mode and the 26-second sample cap

**Lo-fi (`pads_lofi`).** It applies to every pad voice after interpolation and before the
filter (2.1).
1. Rate reduction: a zero-order hold at 26,040 Hz, driven by a phase accumulator that
   advances by 26,040/fs each sample. A new input value is taken only when the phase wraps.
   There is no anti-alias filter, on purpose.
2. Bit depth: q = clamp(round(x × 2048) / 2048, −1, 2047/2048). That is 12-bit signed, step
   2⁻¹¹. Values past full scale clip, as a converter would.
3. Switching on or off crossfades over 10 ms.

These values are a proposal. The UI and docs call it "1988 mode" or "lo-fi" and never
name a product.

**Limit (`pads_cap`).**
- used = Σ over loaded pad samples of (frames / file sample rate), in seconds, counted on
  the whole decoded file.
- While the limit is on, `load_sample` refuses any sample that would make used > 26.0 s.
  It returns the needed and remaining seconds. Nothing is ever cut short.
- Switching the limit on never unloads anything. If used is already over 26 s, remaining
  shows 0 until samples are removed.
- Read-only variables: `$pads_seconds_used` (0.1 s resolution) and `$pads_seconds_left` =
  max(0, 26.0 − used). The mockup shows "7.6 of 26 s left".

## 6. Real-time rules

The audio thread runs `processBlock` and everything it calls. It must never:

| Forbidden | How it is checked |
| --- | --- |
| Allocate or free memory (`new`, `delete`, `malloc`, `std::vector` growth, `std::string`, `juce::String`, copying a `std::function`, `ValueTree`, `var`) | RealtimeSanitizer (`-fsanitize=realtime`, `[[clang::nonblocking]]` on our process path). A test build also replaces global `operator new`/`delete` and `malloc`/`free` and counts calls made on the audio thread. The count must be 0 over a full replay of the nine requests. |
| Lock or wait (mutex, `CriticalSection`, `SpinLock` that blocks, condition variable, sleep, join) | RealtimeSanitizer. One allowed exception: the node callback lock inside `AudioProcessorGraph` (juce_AudioProcessorGraph.cpp:922), suppressed by function name only. A second (Amendment 14): JUCE's parameter `listenerLock` (juce_AudioProcessorParameter.cpp:113), taken when a host automates a parameter; the bridge gate (`tests/rt/rtsan_bridge_gate.py`) accepts only that lock and fails on any lock or allocation a listener takes itself. The render-sequence swap is a try-lock and does not block. |
| System calls and I/O (files, network, logging, `DBG`, `printf`, `std::cout`) | RealtimeSanitizer |
| Message-thread calls (`MessageManager`, `AsyncUpdater::triggerAsyncUpdate`, timers, any `Component`) | Code review checklist, plus RealtimeSanitizer catches the system calls these make |
| Touch the parser, evaluator, state store or parameter bridge | Dependency rule: `dsp_core` does not link `openui_juce`, enforced by CMake |
| Look up parameters by string | Raw `std::atomic<float>*` pointers are cached at construction |
| Call `setValueNotifyingHost` or begin/end gestures | grep check in CI on files reachable from `processBlock` |
| Throw exceptions | `noexcept` on the process path |
| Leave NaN, Inf or denormals in state | `ScopedNoDenormals`; chaos test (7, row X3) |
| Race with another thread | ThreadSanitizer over a test that moves parameters, loads samples and re-patches from the message thread while audio renders |
| Memory errors, undefined behaviour | AddressSanitizer and UndefinedBehaviorSanitizer over the whole test suite |

RealtimeSanitizer needs Clang 20 or later. CI runs it on Linux. Support on Apple Clang is
unconfirmed. A skipped sanitizer is reported as skipped.

Values cross threads only as atomics or through `AbstractFifo`. Samples are decoded on the
loader thread. Effect engines are prepared in `prepareToPlay`.

## 7. Reference signals and tolerances

Levels: a sine's level in dBFS is its peak (a −6 dBFS sine peaks at 0.501; AES17 gives the same number). Noise levels are RMS and say so. Measured sine levels in section 7.2 are read the same way.

### 7.1 Generators

The owner reviews this code once. It is then checked in with a SHA-256 of every output
file. The agent may run it but may not change it. The measurement harness is Python 3 +
NumPy and does not use JUCE.

| ID | Signal |
| --- | --- |
| G1 | Exponential (log) sine sweep, 20 Hz–20 kHz, 10 s, −12 dBFS, start phase 0, no fades, at each test rate |
| G2 | Stationary sine: frequency, level and duration as given per test. Stereo with identical channels unless stated. |
| G3 | Unit impulse: one sample of 1.0 (0 dBFS) at index 0, then silence |
| G4 | White noise: PCG32 (seed 0x853c49e6748fea9b, stream 0xda3e39cb94b95bdb), uniform in [−1, 1), scaled to −18 dBFS RMS |
| G5 | Pink noise: G4 through Paul Kellet's "refined" filter, scaled to −18 dBFS RMS |
| G6 | 1 kHz sine bursts, −60 to +18 dBFS in 3 dB steps (to +24 where a row says "up to +24", amendment 7), 1 s each (500 ms settle, measure the last 500 ms) |
| G7 | Pad test samples (mono WAV, 48 kHz unless stated): DC 0.5 for 2 s; linear ramp −1 → +1 over 1 s; click (1.0 at index 0, 1 s long); 1 kHz sine at −6 dBFS for 5 s at 48 kHz and at 44.1 kHz; 440 Hz sine at −6 dBFS for 10 s |
| G8 | EBU Tech 3341 sine cases, built from the document's definitions. The owner supplies the official EBU WAV set for the programme and true-peak cases. |
| G9 | Silence, 10 s. Then G3 followed by 10 s of silence. |
| G10 | Test mix for block invariance: 5 s of G5 + G3 every 500 ms + G1 compressed to 5 s, with a fixed MIDI list (all 16 pads, 9-note chords on channels 2–4) |

### 7.2 Tests

Levels are dBFS. "±" is the pass tolerance. Rates: 44.1, 48, 96 and 192 kHz unless stated.

| # | Module | Input | Measured | Pass |
| --- | --- | --- | --- | --- |
| P1 | Pad pitch | G7 1 kHz (48k file), pitch 0, +12, −12, +7 | output frequency | 1000 × 2^(st/12) ± 0.1 cent |
| P2 | Pad file rate | G7 1 kHz (44.1k file), pitch 0 | output frequency | 1000 Hz ± 0.1 cent |
| P3 | Pad interpolation | G7 1 kHz, pitch +7 | THD+N | ≤ −60 dB |
| P4 | Pad start | G7 ramp, start 50% | first output sample vs file value at frame 24,000 | ±1 frame |
| P5 | Pad attack | G7 DC, attack 100 ms | samples to reach full level | round(0.1 fs) ± 1 |
| P6 | Pad decay | G7 DC, decay 500 ms | samples from peak to 0 | round(0.5 fs) ± 1 |
| P7 | Pad level, velocity, pan | G7 DC: level −6 dB; v = 64; pan 0 and ±1 | gains | −6.00, −17.86, −3.01 dB ± 0.01; far side of a hard pan ≤ −120 dB |
| P8 | Pad filter | G1 sample, Q 0.7071, fc 100 Hz … 0.25 fs | gain at fc; slope fc×4 → fc×8 | −3.01 ± 0.1 dB; −12 ± 0.5 dB/oct |
| P9 | Pad resonance | G1 sample, r = 1 (Q = 10) | gain at fc | +20.0 ± 0.1 dB |
| P10 | Lo-fi quantiser (stage alone) | G7 ramp | output values | all multiples of 2⁻¹¹ exactly; none outside [−1, 2047/2048] |
| P11 | Lo-fi rate (stage alone) | G7 ramp | run lengths of equal values | each run is floor or ceil of fs/26040 |
| P12 | 26 s limit | load samples totalling 25.9 s, then a 0.2 s one | tool result; `$pads_seconds_left` | refused; 0.1 ± 0.05 s |
| P13 | Sample swap while sounding | G7 DC 0.5 playing, swap to G7 440 Hz, hit again | voice outputs | old voice stays at its constant level until it ends; new voice plays the 440 Hz sample; no step on the old voice |
| S1 | Synth pitch | note 69 sine; octave −1; detune +7 | frequency | 440, 220, 440 × 2^(7/1200) ± 0.1 cent |
| S2 | Synth aliasing (48 kHz) | saw and square at every note ≤ 84 | largest non-harmonic spur, 20 Hz–20 kHz | ≤ −50 dBc |
| S3 | Synth envelope (unit) | ADSR 480/210/0.7/350 ms | samples per segment | each round(t × fs) ± 1; sustain 0.700 ± 0.001 |
| S4 | Synth level | one note, sine, osc1 0 dB, osc2 off, filter open | output level | −12.0 ± 0.3 dB |
| S5 | Ladder LPF24 | G1 at −30 dBFS, res 0, fc 100 Hz … fs/20 | gain at fc/8; at fc; slope 4fc → 8fc | −0.3 ± 0.3 dB; −12 ± 1.5 dB; −23.3 ± 2 dB/oct |
| S6 | Voice steal | 9 held notes, sine | step at the steal | none; click test C1 passes |
| E1 | EQ neutral | G4, all gains 0 dB | difference from input | ≤ −120 dBFS |
| E2 | EQ curves | G1, each band at ±18 dB at three frequencies | response vs RBJ analytic formula | ± 0.1 dB, 20 Hz … 0.45 fs |
| E3 | Compressor curve | G6, T −18, R 4, attack 10, release 1000 | output level per step (sine peak) | spec curve ± 0.2 dB |
| E4 | Delay time | G3, free 375 ms, feedback 0 | echo position | round(0.375 fs) ± 1 sample |
| E5 | Delay feedback | G3, feedback 50%, damping off | echoes 1–5 | amplitude 0.5^(k−1) ± 0.1 dB |
| E6 | Delay sync | 92 BPM, 1/8, 48 kHz | echo position | 15,652 ± 1 sample |
| E7 | Reverb decay | G3, room 0.5 | tail level 20 s after the impulse | ≤ −90 dBFS; no NaN or Inf |
| E8 | Reverb width 0 | G4 | L − R | ≤ −120 dBFS |
| E9 | Reverb freeze | G5 for 2 s, then freeze on, input off | wet energy over the next 10 s | constant ± 0.5 dB |
| E10 | Chorus depth 0 | G3, centre 7 ms | output delay | round(0.007 fs) ± 1 sample |
| E11 | Phaser depth 0, feedback 0 | G1 | magnitude | flat ± 0.01 dB |
| E12 | Drive small signal | G2 1 kHz at −40, drive 0 dB, trim 0, tone off | gain; latency | 0 ± 0.05 dB; measured = reported ± 0 samples |
| E13 | Drive curve | G2 100 Hz, −40 … 0 dBFS, drive +12 | output vs tanh(g·x) × trim | ± 0.2 dB |
| E14 | Drive aliasing (48 kHz) | G2 15 kHz at −1 dBFS, drive +12 dB | largest spur below 24 kHz other than 15 kHz | ≤ −60 dBFS |
| E15 | Effect limiter | G6 up to +24, T −6 | output sample peak; gain at −40 dBFS | ≤ 0 dBFS; +9.75 ± 0.1 dB |
| E16 | Effect mix 0 | G4, every type, mix 0 | difference from the dry path | ≤ −120 dBFS after the slot latency |
| Q1 | Swing, internal clock | pad 1 = G7 click on all 16 steps, 92 BPM, 48 kHz, swing 50/58/66.67/75 | onset of each step | formula in 3.4, exact (0 samples) |
| Q2 | Swing, host clock | same, test host supplies ppq and BPM per block, random block sizes | onsets | ± 1 sample |
| Q3 | No drift | Q1 for 10 minutes | last 16 onsets | exact |
| Q4 | Note repeat | hold note 36 for 2 s, 1/16, 92 BPM, swing 58% | onsets | first at the press; the rest on swung grid lines, exact |
| M1 | Master limiter ceiling | G5 +12 dB, G6 up to +24 | output sample peak | ≤ −1.0 dBFS + 0.01 dB |
| M2 | Master limiter transparency | G2 1 kHz at −12 dBFS | gain after 1 s | 0 ± 0.01 dB |
| M3 | Master latency | G3, limiter on and off | impulse position | L_lim exactly, both states |
| M4 | Master volume | G2 at −20, volume −6 | gain | −6.00 ± 0.01 dB |
| A1 | Peak meter | G2 997 Hz at −6 dBFS | `$meter_peak_l` | −6.00 ± 0.01 dB |
| A2 | RMS meter | G2 997 Hz at 0 dBFS | `$meter_rms_l` | −3.01 ± 0.01 dB |
| A3 | K-weighting | coefficients derived at 48 kHz vs BS.1770 table | magnitude difference, 20 Hz–20 kHz | ≤ 0.01 dB |
| A4 | Loudness (EBU Tech 3341, sine cases, from its definitions) | 1: 1 kHz −23 dBFS 20 s; 2: −33 dBFS; 3: −36/−23/−36 dBFS for 10/60/10 s; 4: −72/−36/−23/−36/−72 for 10/10/60/10/10 s; 5: −26/−20/−26 for 20/20.1/20 s | M, S, I (1, 2); I (3–5) | expected value ± 0.1 LU (the requirement in Tech 3341). The case list is recalled from memory and must be checked against the document before coding. |
| A5 | Loudness, programme and true-peak cases | official EBU WAV set (owner supplies) | I, M, S, true peak | ± 0.1 LU; true peak +0.2 / −0.4 dB (Tech 3341). Case numbers and the true-peak tolerance are unconfirmed until the document is read. |
| A6 | Spectrum | G2 at a bin centre, 0 dBFS | bin level | 0 ± 0.1 dB |
| X1 | Block-size invariance (48 kHz) | G10, once as 4096-sample blocks, once as random primes (1, 3, 7, 13, 37, 113, 257, 512) | max difference | ≤ 1e-6 (−120 dBFS) |
| X2 | Rate switch | G10 at 48 → 96 → 44.1 kHz mid-stream | P8, E4, M3 rerun after each switch | same passes; no NaN or Inf |
| X3 | Chaos | G9 through every device type, every parameter at min and max | NaN/Inf count; tail; CPU silence vs. G5 | 0; bounded; < 1.2× (decision 21) |
| C1 | Click detector | G7 440 Hz (pads), sine osc (synth), G2 440 Hz at −6 dBFS (linear effects). Each continuous parameter, bypass, mix, add, remove, move and type change swept in 100 ms. | peak of the output after an 8th-order Butterworth high-pass at 4 kHz | ≤ −80 dBFS. Drive, compressor and both limiters are exempt (they make harmonics). E3, E13 and E15 cover them. |
| R1 | Re-patch gap | G2 440 Hz through a delay, move the delay | gap length | ≤ 50 ms; the fade shapes match section 4 ± 1 sample |
| R2 | State round trip | render G10, save state, restore into a new instance, render again | difference | ≤ −120 dBFS |
| R3 | Binding | every parameter: set it, read the state variable; set the variable, read the parameter | values | equal both ways |

Real-time safety and plugin validity (CLAUDE.md section 7) are gated as stated there:
RealtimeSanitizer, ASan, UBSan and TSan clean; zero audio-thread allocations;
pluginval strictness 10; `auval`; the VST3 validator.
