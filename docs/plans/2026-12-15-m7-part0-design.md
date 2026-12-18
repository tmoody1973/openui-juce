# Milestone 7, part 0: laptop keys and the parameter binding (design)

Written 2026-12-15. Approved in conversation by Tarik Moody the same day (approach, key layout).
Branch `milestone-7` (merge commit f1eaced: Milestones 4, 5 and 6 joined).

Milestone 7 is built in four parts, each with its own design, plan, build and review, in this order
(Tarik, 2026-12-15): **0** laptop keys and the binding (this document); **1** one request working live
("give me sixteen pads with a drum kit" against Claude: streaming client, request field, Pad, PadGrid,
the pad tools); **2** widen to every tool, component and request, the window, versions and undo;
**3** rack levels 2 and 3. Part 0 has no generated UI on screen; part 1 is the first time a person
hears a bound control.

## 1. Intent

Two things a person needs before any generated panel is useful:

1. **Play without a MIDI keyboard.** CLAUDE.md 4.2: "sixteen computer keys map to pads in the standalone
   app." Today no key input exists anywhere; MidiKeys (a third-party app) is the stopgap.
2. **Controls that drive sound, both ways.** CLAUDE.md 4.2, binding rule: an OpenUI Lang state variable
   whose name equals a parameter ID is bound to that parameter. `$pad3_cutoff` is pad 3's cutoff.
   Control to sound with a begin/end gesture (so hosts record automation); host to control (automation
   or a preset moves the control); sound to meter (read-only variables update each display frame).
   Range, unit and skew come from the parameter; a bound control ignores any range the model wrote.

Part 0 also closes Milestone 7 must-dos 1 and 2 (`docs/plans/m7-entry-criteria.md`): wire `pads_cap`,
and drain the analysis tap from the processor.

## 2. What exists today (and why it matters)

- `modules/openui_audio` does not exist. `apps/sixteen` is a processor that plays `dsp_core` from MIDI
  and an editor that paints the word "Sixteen".
- The renderer's state store (`lang/Store.h`) holds `$variables` as `juce::var`. `Runtime` reports
  changes only as a bare `onChange()`, with no name.
- **The standard Slider follows the reference renderer** (`components/SliderComponent.cpp`): it writes
  its value only at the end of a drag (`onDragEnd` → `commit()`), and a continuous slider never steps
  finer than 1 (`Math.max(1, step ?? 1)`). Binding only at the store would make a filter jump on
  release and make 0–1 parameters (resonance, mix) unsettable, and would use the model's range. So the
  binding has to reach into the value controls themselves.
- JUCE 9.0.7 `ParameterAttachment` (`juce_audio_processors/utilities/juce_ParameterAttachments.h`,
  read from the pinned source): takes a `RangedAudioParameter&` and a callback that runs **on the
  message thread** when the parameter changes (it is an `AsyncUpdater`); offers
  `setValueAsCompleteGesture`, `beginGesture` / `setValueAsPartOfGesture` / `endGesture`, and
  `sendInitialUpdate`. Values are denormalised (real units).
- `Engine::process (AudioBuffer&, MidiBuffer&, const AudioPlayHead*)` is the audio thread's only entry.
  `dsp_core/analysis/SpscQueue.h` is an existing single-producer, single-consumer lock-free queue.
  `AnalysisTap::read()` returns an `AnalysisReadout`; nothing in the plugin calls it yet.
- The light pads mockup (`docs/mockups/light/2-pads.html`) numbers pads 13–16 on the top row and
  1–4 on the bottom row.

## 3. Goals, non-goals, anti-goals

**Goals**

- G1. Sixteen laptop keys play pads 1–16 in the Standalone, layout in section 5.1.
- G2. A renderer value control whose value is a bare `$name`, where the host says `name` is bound,
  takes its range, step, skew, value text and (for choices) its options from the parameter, moves the
  parameter live while dragged, and wraps the drag in one host gesture.
- G3. Host to control: a parameter change from automation, a preset or the host's generic editor
  updates the store and every control bound to it, on the message thread.
- G4. Every parameter agrees both ways (CLAUDE.md 7, Binding row): set the variable, read the
  parameter; set the parameter, read the variable.
- G5. Read-only analysis variables (`$meter_peak_l`, `$meter_peak_r`, `$meter_rms_l`, `$meter_rms_r`,
  `$loudness_momentary`, `$loudness_shortterm`, `$loudness_integrated`, `$true_peak`, `$spectrum`;
  dsp-spec 3.6) update once per display frame from the processor's tap readout.
- G6. `pads_cap` has a production consumer; the processor drains the tap whether or not an editor is open.

**Non-goals (later parts)**

- The Sixteen window, request field, streaming client, tools, audio components (Pad, Knob, Meter…),
  versions and undo, rack levels 2–3. Part 0 adds no generated panel to Sixteen's editor.
- On-screen keyboard (`MidiKeyboardComponent`); it comes with the Keyboard component in part 2.

**Anti-goals (a failure even if it "works")**

- Any lock, allocation, log or I/O on the audio thread; key notes through `MidiKeyboardState` (it locks
  in `processNextMidiBuffer`).
- `openui_juce` gaining a dependency on `juce_audio_processors` or `dsp_core`. The renderer's hook is
  audio-agnostic; `openui_audio` is the only module that knows both sides.
- A bound control being rebuilt when it binds or unbinds (R10: one live component per statement name;
  focus, caret and slider position survive re-parses).
- A model-written default or range overriding the sound. For a bound name, the parameter wins.
- Changing `docs/dsp-spec.md`, a test threshold, or the vendored `spec/` fixtures.

## 4. Approaches considered

1. **Bind at the store only** (watch `$variables`, set parameters). Smallest change, renderer untouched.
   Rejected: the standard Slider writes only at drag end and steps by 1, and the model's range would
   stay in force, so it cannot meet CLAUDE.md 4.2.
2. **An audio-agnostic binding hook in the renderer, answered by `openui_audio` with
   `ParameterAttachment` (chosen).** Controls ask the host about a bound name; the host supplies range,
   text and gesture calls. Costs a renderer interface and changes in each value control.
3. **Special audio controls only** (Knob etc. via R11) and leave standard controls unbound. Rejected:
   the binding rule names any control ("A `Slider` whose value is `$pad3_cutoff` moves the filter").

Approach 2: Claude's proposal, approved by Tarik on 2026-12-15 as the one sensible way.

## 5. The design

### 5.1 Laptop keys

```
1 2 3 4   -> pads 13-16   (top row, as drawn)
Q W E R   -> pads  9-12
A S D F   -> pads  5-8
Z X C V   -> pads  1-4    (bottom row)
```

- Key down plays the pad's note (MIDI 36 + pad − 1, the existing pad note range 36–51), velocity 100;
  key up sends its note-off. Auto-repeat is ignored (a held key is one note). Keys are matched by the
  character JUCE's `KeyPress` reports, case-insensitive, so the grid is a grid on a QWERTY layout only
  (on AZERTY or Dvorak the same letters play, in other places). Key-up is found with
  `keyStateChanged` and `KeyPress::isKeyCurrentlyDown`. (Claude's call after the builder check: a
  platform scancode path is not worth its cost for the entry.)
- Active only when the processor runs as the Standalone (`wrapperType == wrapperType_Standalone`).
  In a plugin the host owns the keyboard.
- Ignored while a text-entry control (a `TextEditor`, including the future request field) has keyboard
  focus. If the window loses focus with keys held, every held key sends its note-off.
- Path: the editor (message thread) posts note events into a fixed-capacity `SpscQueue` owned by the
  engine; `Engine::process` drains it at the start of each call and places the events at sample 0 of
  that block, through the same routing as incoming MIDI. No allocation, no lock. A full queue drops the
  newest event (counted, readable from the message thread for tests).
- The same inbox is the path `trigger_pad` (part 1) will use; it is named for notes, not for keys.
  It has one producer: the message thread (keys and tools both run there).

### 5.2 The renderer's binding hook (`openui_juce`)

- A small interface the host may give a `Panel`: for a variable name it answers "not bound" or a
  binding description: kind (number, toggle, choice), a `juce::NormalisableRange<double>` (range,
  interval, skew), a value-to-text function, the choice names for a choice, and the parameter's
  default. It also opens a **per-control connection** that the control uses to send begin / value /
  end (or one complete change) and through which it is told the parameter's new value.
- Which controls: those whose value can be a bare `$name` reference: Slider (single value),
  Select, the switch / checkbox family for a toggle. A bound control's model-written `min`, `max`,
  `step` and options are ignored; for an unbound name nothing changes from today's behaviour.
- A bound Slider sends values **while dragging** (begin on drag start, value on each move, end on
  release); a key, wheel or typed value is one complete change. Select and toggles send one complete
  change per pick.
- Binding is decided when the control is reconciled. If a re-parse changes a control's value
  reference, its connection is replaced; the component itself is kept.
- With no host binding hook set, the renderer behaves exactly as now (all existing tests unchanged).

### 5.3 The bridge (`modules/openui_audio`, new JUCE module)

- Depends on `openui_juce` and `juce_audio_processors`, nothing from `dsp_core`. Takes an
  `AudioProcessor` and binds by parameter ID: every `RangedAudioParameter` whose ID is a legal variable
  name is a bound name.
- Each control connection wraps one `juce::ParameterAttachment`. Its message-thread callback updates the
  control and writes the store through `Runtime::setState`.
- **Store values are in real units:** numbers for float parameters (1200 for 1.2 kHz) and for int
  parameters (kind number, interval 1, e.g. octave −2..2), `true` / `false` for bool parameters, and for
  choice parameters the parameter's exact choice text (`"Saw"`, `"Square"`, `"Sine"` as declared in
  `dsp_core/params/Parameters.cpp`). A write is matched case-insensitively and stored as the exact text,
  so `@Set($synth1_osc1_wave, "saw")` stores `"Saw"`. (Claude's call: names read better in generated
  programs and survive a reordering of choices.)
- **Write sources.** The `Runtime` gains a named write notification (name, new value, source) beside
  the existing `onChange`. Sources: *control* (a bound control's connection already moved the parameter,
  so the bridge does nothing more), *action* (`@Set`, `Reset`: becomes one complete gesture on the
  parameter), *default* (never reaches a bound name, see below), *host* (the bridge mirroring the
  parameter: never echoed back). Only *action* writes create gestures, so a re-parse never produces
  automation. (Claude's call after the builder check.)
- **`Reset` on a bound name** sets the parameter to its own default (`getDefaultValue`), as one complete
  gesture. The model's declared default is not used.
- **Declared defaults:** bound names are host-owned. The Store gains a set of host-owned names that
  `applyDefaults` skips, so a model-declared default never moves the parameter or the variable, on the
  first parse or any re-parse (fits decision 009: defaults are shown, never saved). The bridge fills the
  set and writes each bound variable from the parameter's current value when it attaches.
- Values outside the parameter's range are clamped by the parameter; a value of the wrong kind
  (text for a number parameter, an unknown choice name) is ignored and reported as a diagnostic.
- **Read-only variables:** the bridge offers "publish this value under this name", used for the analysis
  variables. A write by the program or a control to a read-only name has no effect on the audio and is
  replaced at the next publish. Values are published as the readout gives them: peak and RMS in dBFS,
  loudness in LUFS, true peak in dBTP, `$spectrum` as a `juce::var` array of 64 band levels in dB. A
  value is published only when it changed since the last frame. Building the array allocates on the
  message thread, which is allowed.

### 5.4 Sixteen wiring (`apps/sixteen`)

- The processor's existing message-thread timer drains `AnalysisTap::read()` on every tick whether or
  not an editor exists, and keeps the latest readout (closes must-do 2). The editor's frame timer (part
  1 onward) publishes that readout to the G5 names through the bridge. In part 0 the publish path is
  proved by a test with a headless `Panel` or `Runtime`.
- `pads_cap` drives `SampleStore::setCapEnabled` from the message thread when it changes (host
  automation included), never from the audio thread (closes must-do 1).

## 6. Tests that prove it (TDD; each fails first)

- **Keys:** a key press with no other input yields that pad's note-on at sample 0 of the next processed
  block, and the release its note-off; every one of the 16 keys maps as in 5.1; auto-repeat makes one
  note; keys do nothing while a `TextEditor` has focus and nothing when not Standalone; focus loss
  releases held notes; processing with posted notes allocates 0 bytes (the existing `dsp_alloc`
  counter).
- **Both ways, every parameter** (CLAUDE.md 7): for every parameter of `SixteenProcessor`, set the
  variable and read the parameter; set the parameter and read the variable after the message thread
  runs. Floats agree within the parameter's interval, bools and choices exactly.
- **Gestures:** a bound Slider dragged in a test produces exactly one gesture begin, at least one value
  change, one gesture end, seen by an `AudioProcessorListener`; a Select pick is one complete gesture.
- **Range from the parameter:** a Slider bound to `$pad1_cutoff` with model-written `min: 0, max: 10`
  shows the parameter's range and value text, and can reach fractional values of a 0–1 parameter.
- **Identity:** binding, re-binding and unbinding keep the same `juce::Component` (R10 test pattern).
- **Unbound unchanged:** the full existing renderer suite passes with no binding hook set.
- **Read-only:** a published value appears in the store; a program write to it does not reach audio.
- **Must-dos:** integrated loudness advances with no editor open; toggling `pads_cap` from the host
  changes the store's cap.
- Real-time gates as in Milestone 6: RTSan on `processBlock` with notes posted, ASan, UBSan, TSan on the
  key path and the bridge.

## 7. Constraints carried in

- C++20, JUCE 9.0.7 (patched copy per decision 017), CMake presets as in Milestones 0–6.
- CLAUDE.md 2.4 real-time rules; decision 16's AudioProcessorGraph callback lock is the only lock.
- Context7 or the pinned JUCE source before any JUCE API not yet used in the repo.
- Every commit needs Tarik's approval; nothing is pushed.

## 8. Test placement (Claude's call after the builder check)

`openui_audio`'s own tests use a small stub `AudioProcessor` with one float, one int, one bool and one
choice parameter, so the module is tested without `dsp_core`. The every-parameter both-ways test and the
key tests build `SixteenProcessor`'s sources. Gesture and identity tests use a headless `Panel`; reuse a
fixture if `tests/` has one, otherwise create it.

## 9. Left to the builder

- Class and file names, the exact interface shape of the binding hook, queue capacity (sized for a fast
  two-hand roll, at least 64 events), how the Slider's live mode is structured internally, the frame
  rate of the publish (at least 30 per second), and how change detection avoids needless reconciles.
