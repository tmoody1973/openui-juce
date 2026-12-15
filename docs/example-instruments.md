# Example instruments for Sixteen

Add this file to the repo as `docs/example-instruments.md`. It defines a catalogue of
instruments a producer or electronic artist would ask for, the engine additions they
need, and how each one becomes a repeatable test.

Read `CLAUDE.md` first. Everything there still applies: look up any JUCE or OpenUI API
with Context7 before using it, follow the Superpowers skills, do not cut scope, and keep
the audio thread free of allocation, locks and logging.

Class names and behaviours named below come from general JUCE knowledge, not from a
fresh docs check. Confirm each with Context7 or the JUCE headers before relying on it.

---

## 1. How an instrument works in this product

The model never writes DSP. An instrument is a **recipe** made of three things:

1. **Devices**: which rack slots are filled (`add_device`, `set_effect`).
2. **Preset**: the parameter values that make the sound (bound `$variables`).
3. **Panel**: the OpenUI Lang that draws the controls worth showing for that sound.

JUCE runs the sound; OpenUI Lang describes the panel; the binding rule in `CLAUDE.md`
section 4.2 joins them. So "make me an acid bass" means: add a synth device, set about
fifteen parameters, and stream a panel with the six knobs that matter for that sound.

Because parameters are fixed at plugin load, every capability below is added as
**fixed parameters on existing device kinds**, never as parameters created at run time.

---

## 2. Engine additions

These go into `dsp_core`. Each one must be written into `docs/dsp-spec.md` and signed
off by the owner before its code is written. All are in scope. Build them in this
order, because each group unlocks the most examples for the work involved.

### Group A: modulation (unlocks movement in every synth sound)

| Addition | Parameters per synth device | JUCE basis |
| --- | --- | --- |
| LFO 1 and LFO 2 | shape (sine, triangle, saw, square, sample-and-hold), rate, tempo sync on/off, sync division, fade-in | `dsp::Oscillator` at control rate, or a hand-written phase accumulator |
| Modulation envelope | attack, decay, sustain, release | `juce::ADSR` |
| Filter envelope amount | amount (bipolar), key tracking | applied to `dsp::LadderFilter` cutoff |
| Pitch envelope | amount in semitones, decay time | applied to oscillator frequency |
| Mod matrix, 6 slots | per slot: source (LFO 1, LFO 2, mod env, velocity, mod wheel, macro 1 to 4), destination (pitch, osc mix, detune, cutoff, resonance, level, pan, FM amount, wavetable position), amount | own code; smoothed per block |
| Glide and voice mode | glide time, mode (poly, mono, legato) | own code in the voice allocator |

### Group B: oscillator section (unlocks new timbres)

| Addition | Parameters | JUCE basis |
| --- | --- | --- |
| Noise source | level, colour (white to pink) | `juce::Random` plus a one-pole filter |
| Sub oscillator | level, octave (-1, -2), shape (sine, square) | `dsp::Oscillator` |
| Unison | voices (1 to 7), detune spread, stereo width | multiple phase accumulators per voice |
| Two-operator FM | FM amount (osc 2 modulates osc 1), ratio for osc 2 | phase modulation in the oscillator loop |
| Extra oscillator types | add `wavetable` and `pluck` to the waveform choice; wavetable position; pluck damping | wavetable: band-limited tables with interpolation; pluck: Karplus-Strong on `dsp::DelayLine` |
| Band-limiting | none (quality) | PolyBLEP or `dsp::Oversampling` so saws and squares do not alias |

### Group C: drum and sample tools

| Addition | Parameters / tools | JUCE basis |
| --- | --- | --- |
| Drum synth mode per pad | per pad: source (sample, synth kick, synth snare, synth hat, synth clap), tune, decay, tone, snap | sine with pitch envelope (kick); noise through `dsp::StateVariableTPTFilter` (snare, hat) |
| Slice a loop across pads | tool `slice_sample(file, mode, count)` with mode `equal` or `transient`; sets each pad's start and length | `AudioFormatManager` to load; transient detection by spectral flux with `dsp::FFT` |
| Pad choke groups | per pad: choke group (off, 1 to 4) | voice allocator |
| Reverse and time | per pad: reverse on/off | read the buffer backwards |

### Group D: note tools (work on MIDI before it reaches a synth)

| Addition | Parameters / tools | JUCE basis |
| --- | --- | --- |
| Note sequencer per synth | 16 steps: note, gate, accent, slide; tool `set_note_pattern` | own code, locked to `AudioPlayHead` |
| Arpeggiator | on/off, mode (up, down, up-down, random, as played), rate, octaves, gate | own code on the MIDI buffer |
| Scale lock | root, scale (major, minor, dorian, pentatonic and others) | own code: snap incoming notes |
| Chord memory | on/off, chord type, voicing | own code: one key plays a chord |

### Group E: new effect types (extend the effect-type choice from 8)

| Effect | The six generic parameters mean | JUCE basis |
| --- | --- | --- |
| Ducker (sidechain pump) | source (pad 1 trigger or tempo), depth, attack, release, shape, mix | envelope follower or tempo-synced gain curve |
| Stutter / beat repeat | division, repeats, decay, pitch, gate, mix | circular buffer capture |
| Tape stop | time, curve, trigger, - , - , mix | variable-rate read from a `dsp::DelayLine` |
| Bitcrusher | bits, sample-rate reduction, jitter, tone, - , mix | own code |
| Filter with LFO (auto-filter) | type, cutoff, resonance, LFO rate, LFO depth, mix | `dsp::StateVariableTPTFilter` |
| Tempo delay modes | add ping-pong and dotted/triplet divisions to the existing delay | `dsp::DelayLine` |

### Group F: performance

| Addition | What it is |
| --- | --- |
| Macros 1 to 4 per device | Four parameters with no sound of their own; they are mod-matrix sources. One knob can sweep cutoff, add delay feedback and open reverb at once |
| XYPad component | Custom component registered through R11: one touch surface bound to two `$variables` |

Macros matter for the renderer too. A panel can also derive one value from another
with an OpenUI Lang expression, which exercises the reactive state store (R5).

---

## 3. The catalogue

Each row is one example. "Needs" lists the groups from section 2. Use generic names in
the UI and in copy: never the name of a hardware or software product.

### Drums and samples

| Slug | Request to type | Devices | Needs | Controls the panel shows |
| --- | --- | --- | --- | --- |
| `boom-bap-kit` | "Give me sixteen pads with a dusty drum kit and some swing" | pads | none | pad grid, swing, per-pad level and filter, lo-fi switch |
| `synth-drum-kit` | "A synthesized drum kit: deep kick, snappy snare, tight hats" | pads | C | pad grid, per-pad tune, decay, tone, snap |
| `chop-a-loop` | "Load this loop and chop it across the pads" | pads | C | waveform with slice markers, pad grid, per-pad start, reverse, choke |
| `trap-hats` | "Fast rolling hats with a pitch ramp" | pads | C, D | note-repeat rate, roll pitch ramp, velocity ramp, hat decay |

### Bass

| Slug | Request | Devices | Needs | Controls |
| --- | --- | --- | --- | --- |
| `sub-kick-bass` | "A long sub bass with a pitch drop and a bit of drive" | synth, drive | A | pitch-drop amount and time, decay, drive, glide |
| `acid-line` | "A squelchy acid bassline I can program" | synth, delay | A, D | 16-step grid with accent and slide, cutoff, resonance, envelope amount, decay |
| `reese-bass` | "A wide, growling detuned bass" | synth, chorus | B | detune, unison spread, cutoff, LFO-to-cutoff, width |
| `fm-bass` | "A punchy, metallic FM bass" | synth | A, B | FM amount, ratio, mod-envelope decay, drive |

### Leads, keys and pads

| Slug | Request | Devices | Needs | Controls |
| --- | --- | --- | --- | --- |
| `supersaw-lead` | "A big stacked saw lead for a festival drop" | synth, reverb | B | unison voices, spread, cutoff, attack, release, reverb mix |
| `lofi-keys` | "Warm, wobbly lo-fi keys" | synth, chorus, bitcrusher | A, E | wobble depth and rate, tone, crush amount, chorus mix |
| `fm-bell-keys` | "A glassy electric piano" | synth, chorus | A, B | FM amount, ratio, decay, velocity sensitivity, tremolo |
| `pluck` | "A short plucked string sound" | synth, delay | B | damping, decay, pick brightness, delay time and feedback |
| `dub-chord` | "A dub techno chord stab with long echoes" | synth, delay, reverb | A, D | chord type, cutoff, envelope amount, delay feedback, reverb size |
| `evolving-pad` | "A slow evolving pad that never sits still" | synth, phaser, reverb | A, B | wavetable position, two LFO rates, attack, release, movement macro |
| `arp-sequence` | "A bubbling arpeggio locked to D minor" | synth, delay | D | arp mode, rate, octaves, gate, scale and root, cutoff |

### Effects and performance

| Slug | Request | Devices | Needs | Controls |
| --- | --- | --- | --- | --- |
| `pump` | "Make the bass duck every time the kick hits" | ducker on an existing synth | E | depth, release, shape, a gain-reduction meter |
| `dj-filter-strip` | "A DJ-style strip: one filter knob, an echo throw and a tape stop" | auto-filter, delay, tape stop | E, F | one bipolar filter knob, echo-throw button, tape-stop button |
| `stutter-pad` | "A touch pad that stutters and filters whatever is playing" | stutter, auto-filter | E, F | XYPad (x = division, y = cutoff), mix |
| `dub-siren` | "A dub siren with an echo" | synth, delay | A | pitch, LFO rate, LFO shape, trigger button, echo feedback |
| `one-knob-build` | "One knob that builds tension into a drop" | acts on existing devices | F | a single macro knob that raises cutoff, delay feedback, reverb and a noise sweep |

### Full racks (these test the rack, not one device)

| Slug | Requests, in order | Result |
| --- | --- | --- |
| `beat-in-four-asks` | "sixteen pads with a dusty kit" → "add a sub bass" → "add lo-fi keys" → "make the bass duck with the kick" | four devices, one sidechain, all playing from one pattern |
| `acid-jam` | "a synthesized drum kit" → "add an acid bassline" → "put a delay on the bass" → "one knob that builds tension" | a performable loop with a macro across devices |
| `dub-session` | "a dub chord stab" → "add a dub siren" → "a DJ-style strip on the master" | performance effects on the master bus |

---

## 4. How each example is stored and tested

Create one folder per example:

```
examples/<slug>/
  request.txt        the request text exactly as typed (one per line for a rack)
  response.oui       the recorded OpenUI Lang response, used for replay mode
  preset.json        expected parameter values after the response has been applied
  phrase.mid         a short MIDI phrase that plays the instrument
  expect.json        the checks below, with tolerances
  README.md          two lines: what it should sound like, what to listen for
```

`tests/examples/` runs every folder headless, with no model call:

1. **Parse and render.** Stream `response.oui` one character at a time through the
   renderer. No crash; every control named in the catalogue row exists.
2. **Binding.** Every control in the panel is bound to a real parameter. No unbound
   `$variable`. Parameter values equal `preset.json`.
3. **Sound.** Render `phrase.mid` offline for a fixed length. Then check:
   - not silent: RMS above the floor in `expect.json`
   - no clipping: true peak below 0 dBFS
   - no NaN or infinity in the buffer
   - pitched examples: measured fundamental within tolerance of the played note
   - character: spectral centroid inside the band in `expect.json` (a sub bass is low,
     a supersaw is bright)
   - timing examples (swing, arp, stutter, ducker): event times within tolerance
4. **Control effect.** For each control in the panel, move it from minimum to maximum
   and confirm the rendered audio changes by more than a threshold. A control that
   changes nothing fails the example.
5. **Real time.** The render runs under RealtimeSanitizer with no violations.
6. **Save and restore.** Save state, reload, re-render: output matches within tolerance.

The tolerances in `expect.json` are written by the owner or reviewed by them. Do not
tune a tolerance to make an example pass.

The gallery app gets an "Examples" tab listing every slug, so a person can load one,
play it from the keyboard, and hear it.

`response.oui` files are recorded from a live model run once the engine supports the
example, then committed. If the model's response for a request does not pass the
checks, fix the system prompt or the tool descriptions, not the test.

---

## 5. Order of work

1. Amend `docs/dsp-spec.md` with groups A to F and get sign-off.
2. Build the example test harness against the four examples that need no engine
   changes or only existing parts: `boom-bap-kit`, `reese-bass` (without unison until
   B lands), `dub-chord` (without chord memory until D lands), and the first rack.
3. Group A, then its examples. Group B, then its examples. Then C, D, E, F.
4. After each group: update the system prompt's module and parameter list, regenerate
   `openui-spec.json` if components were added, record `response.oui` files, run the
   whole example suite.
5. Re-run pluginval after every group. New parameters change the plugin's parameter
   list, so bump the plugin version and check that saved states from before the change
   still load.

The conformance fixtures and the 82 standard components remain the judged part of the
entry. If they are not yet passing, finish them before starting this file's work.

---

## 6. Kickoff prompt for this work

```
Read CLAUDE.md, then docs/example-instruments.md in full.

1. Tell me which milestone the repo is on and whether the conformance fixtures and
   the 82 components pass. If they do not, say so and stop.
2. Use Context7 to confirm every JUCE class and behaviour named in
   docs/example-instruments.md section 2. List anything that is wrong or missing.
3. Draft the additions to docs/dsp-spec.md for groups A to F and show me for sign-off.
   Write no DSP code before I approve.
4. Use superpowers:writing-plans to plan the example test harness (section 4) and
   group A. Save the plan to docs/plans/ and wait for my go-ahead.

Build with superpowers:test-driven-development. Each example's tests are written
before the engine change that makes them pass. Do not change a tolerance to make a
test pass, and do not cut any group or example.
```
