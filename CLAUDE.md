# Handoff: openui_juce and Sixteen

Read this whole file before doing anything. It is the brief for building an entry in
Burn The Chat, the OpenUI Buildathon (Renderer track). Entries close December 20, 2026.

Owner: Tarik Moody. Written December 10, 2026.

This file is `CLAUDE.md` at the root of the `openui-juce` repository. Companion files:
`docs/PRD.md` (the full product requirements; this file is the working summary and wins
if the two disagree), `docs/mockups/` (four screens as PNG and HTML), `docs/dsp-spec.md`
(template to complete before any DSP code), `docs/KICKOFF.md` (the first prompt), `.mcp.json`
(Context7).

---

## 1. What we are building

1. **`openui_juce`** (the entry): a JUCE module that renders streamed OpenUI Lang as
   native JUCE controls. C++20, no dependency beyond JUCE.
2. **`openui_audio`**: a parameter bridge and tool provider that connect OpenUI Lang
   state variables and tool calls to a JUCE audio processor.
3. **Sixteen** (the required working example): an instrument with one request field and
   an empty panel. A person asks for pads, a synth or effects; the panel streams in and
   every generated control drives real audio. Built as Standalone, VST3 and AU.
4. **Fixture gallery**: a small standalone app that streams every conformance fixture
   and every component through the renderer.

The submission is a renderer. Sixteen is the example that proves it. Keep that order in
the README, the repo description and every piece of copy.

### Principles (from `docs/mission-and-explain.md`, added December 13, 2026)

1. **Sound before settings.** Nothing stands between opening the app and hearing something.
2. **The interface is the answer.** Ask a question and you get controls you can play, never a paragraph to
   read. Each control appears as it is generated and works the moment it lands.
3. **Nothing interrupts the music.** A slow model, a failed build or a bad file never stops playback.
4. **Open all the way down.** The panel is written in OpenUI Lang, an open standard, and the sound code and
   the file format are all readable and editable.
5. **Show the workings.** Every device can explain itself: what each control does, where it sits in the
   signal path, and the code underneath.
6. **The player makes the music.** The model builds instruments, panels and explanations. It may set up a
   pattern you ask for. It never composes a track, performs for you or generates audio.

`docs/mission-and-explain.md` holds the mission, the wording rules for all copy, and the "Explain this" and
"First sound" requirements and tools; decision 015 says which of them are in the entry.

### How it is judged

Renderer entries are scored 1 to 5 on each of: **spec coverage, streaming quality, the
code**. Install steps and a working example are required. Nothing else is scored.

### The bar already set by other entries

- Two entries claim 59 of 59 OpenUI Lang 1.0 conformance fixtures.
- One entry renders all 82 standard components and keeps widget state, focus and typed
  values across every re-parse.

Matching both is the minimum. The audio binding is what makes this entry different.

---

## 2. Rules for how you work

### 2.1 Documentation: look it up, do not guess

Your knowledge of JUCE and OpenUI may be out of date or wrong. Before writing code
against any API you are not certain of, fetch current documentation with **Context7**.

- Tools: `resolve-library-id`, then `query-docs`.
- OpenUI: the library is on Context7 as `/thesysdev/openui`. Resolve it to confirm.
- JUCE: resolve "JUCE" to get its ID; do not assume one.
- Look up, at minimum: OpenUI Lang 1.0 grammar and built-in actions, the tool-call
  (`Query` / `Mutation`) syntax, the action syntax that runs a tool, the shape of
  `openui-spec.json`, JUCE's CMake API (`juce_add_plugin`, `juce_add_module`),
  `AudioProcessorValueTreeState` and its attachments, `ParameterAttachment`,
  `TableListBox`, `Grid`, `FlexBox`, `Slider` styles, and anything in `juce::dsp`.
- If Context7 has no answer, read the source: JUCE headers in the fetched dependency,
  and the OpenUI repository at https://github.com/thesysdev/openui (spec, fixtures,
  `packages/lang-core`).
- If you still cannot confirm something, stop and say so. Never invent a class, method,
  argument order or syntax.

If Context7 is not connected, ask the owner to run one of:

```
/plugin install context7@claude-plugins-official
claude mcp add --scope user context7 -- npx -y @upstash/context7-mcp
```

### 2.2 Process: use the Superpowers skills

The Superpowers plugin (obra) must be installed. If it is not, ask the owner to run:

```
/plugin marketplace add obra/superpowers-marketplace
/plugin install superpowers@superpowers-marketplace
```

Use its skills as the working method for this project:

| When | Skill |
| --- | --- |
| Start of each milestone | `superpowers:brainstorming` to confirm the design for that milestone against this file. The product design is already decided here; use the skill to settle implementation choices, not to reopen scope. |
| Before writing code for a milestone | `superpowers:writing-plans` to produce a step-by-step plan saved under `docs/plans/` |
| Carrying out a plan | `superpowers:subagent-driven-development`, or `superpowers:executing-plans` when working inline |
| Every feature and fix | `superpowers:test-driven-development`: failing test first, then code |
| Any bug or failing test | `superpowers:systematic-debugging` before proposing a fix |
| Independent work that can run side by side (for example chart types, or component families) | `superpowers:dispatching-parallel-agents` |
| Isolating a milestone | `superpowers:using-git-worktrees` |
| End of each milestone | `superpowers:requesting-code-review`, then `superpowers:verification-before-completion` |
| Merging a milestone | `superpowers:finishing-a-development-branch` |

Never claim a milestone is done without running its checks and pasting the output.

### 2.3 Rules for audio code written by an agent

Agents produce plausible but wrong DSP unless a person owns the spec and the tests.

- Write `docs/dsp-spec.md` (signal flow, headroom, latency, bypass behaviour, numeric
  tolerances) before any DSP code. Get the owner's sign-off. After that, do not edit it
  to make a test pass.
- Do not change test thresholds. Do not write your own easy test audio in place of the
  reference signals. If a test looks wrong, stop and ask.
- The vendored OpenUI fixtures under `spec/` are read-only.
- A pass or fail is only accepted with measured output: fixture counts, sweep numbers,
  sanitizer logs. A tool that was skipped is reported as skipped, never as passed.
- Reference manual on this method: https://github.com/georgi/dsp-for-vibecoders
  (read it for method; do not copy its text into the repo).

### 2.4 Real-time safety (non-negotiable)

- The audio thread never allocates, locks, logs, does I/O, or touches the parser, the
  state store or any `juce::Component`.
- Values cross threads only as atomics or through a lock-free FIFO (`AbstractFifo`).
- Samples are decoded and effects prepared off the audio thread, then swapped in with a
  pointer exchange and a short crossfade.
- Parameter changes are smoothed (`SmoothedValue`).

### 2.5 Scope

Everything in this file is in scope. Do not cut features, mark anything optional, or
defer work because of time estimates. If something is blocked, say what blocks it.

### 2.6 Things you must not do

- No web view. Nothing is rendered through `WebBrowserComponent`.
- Do not use the name, logo, styling or advertising of any existing sampler or
  drum machine. Sixteen has its own name and look. "Inspired by" is the only claim.
- Do not commit API keys. Keys come from the environment.
- Do not commit or push unless the owner asks.

---

## 3. Facts already verified (December 10, 2026)

Treat these as starting points and re-confirm through Context7 as you build.

### OpenUI

- OpenUI Lang 1.0 statements have the form `name = Expression`; `root` is the entry.
- Expressions: literals, references, `$variables`, field access, indexing, list and
  object literals, calls, `@builtin` functions, actions, ternary, binary and unary
  operators, `Query` and `Mutation` requests.
- Conformance fixtures: 59 cases under `spec/fixtures/1.0/` in the OpenUI repo, covering
  grammar, entry, streaming, evaluation, state, actions, editing and errors.
- Standard library: 82 components. Layout: Stack, Card, Tabs, TabItem, Accordion,
  AccordionItem, Steps, StepsItem, Carousel, Separator, Modal. It has **no** Grid,
  Progress or Stat. A grid is written as a Stack with row direction and wrap on.
- Each renderer exports its library as `openui-spec.json`; a backend builds the system
  prompt from it with `@openuidev/lang-core`.
- A pull request (thesysdev/openui #1385) proposes Grid, Metric and about twenty more
  components. Target the 82-component set; check whether that PR has shipped.

### JUCE (class names confirmed against docs.juce.com)

- Layout: `FlexBox`, `FlexItem`, `Grid`, `GridItem`, `Viewport`, `GroupComponent`,
  `TabbedComponent`, `ConcertinaPanel`.
- Widgets: `Slider`, `ComboBox`, `TextEditor`, `Label`, `ProgressBar`, `ListBox`,
  `TableListBox`, `TableHeaderComponent`, `TreeView`, `ImageComponent`.
- Buttons: `TextButton`, `ToggleButton`, `DrawableButton`, `ShapeButton`, `ImageButton`.
- Windows: `DialogWindow`, `AlertWindow`, `CallOutBox`, `TooltipWindow`.
- Text and graphics: `AttributedString`, `TextLayout`, `Path`, `Drawable`,
  `CodeEditorComponent`.
- `Slider::SliderStyle`: LinearHorizontal, LinearVertical, LinearBar, LinearBarVertical,
  Rotary, RotaryHorizontalDrag, RotaryVerticalDrag, RotaryHorizontalVerticalDrag,
  IncDecButtons, TwoValueHorizontal, TwoValueVertical, ThreeValueHorizontal,
  ThreeValueVertical. Also `setSkewFactorFromMidPoint`, `setDoubleClickReturnValue`.
- Parameters: `AudioProcessorValueTreeState` with `ParameterLayout`,
  `AudioParameterFloat`, `AudioParameterChoice`, `AudioParameterBool`; attachments
  `SliderAttachment`, `ButtonAttachment`, `ComboBoxAttachment`; lower-level
  `ParameterAttachment`, `SliderParameterAttachment`, `ButtonParameterAttachment`.
- Audio: `Synthesiser`, `SynthesiserVoice`, `SamplerVoice`, `SamplerSound`, `ADSR`,
  `AudioFormatManager`, `AudioPlayHead`, `MidiKeyboardComponent`, `MidiKeyboardState`,
  `AudioThumbnail`, `AudioVisualiserComponent`, `SmoothedValue`, `AbstractFifo`.
- `juce::dsp`: `Oscillator`, `StateVariableTPTFilter`, `LadderFilter`, `IIR::Filter`,
  `Compressor`, `Limiter`, `NoiseGate`, `Chorus`, `Phaser`, `Reverb`, `DelayLine`,
  `WaveShaper`, `Gain`, `Panner`, `DryWetMixer`, `FFT`, `WindowingFunction`,
  `Oversampling`, `ProcessorChain`.
- Standalone wrapper: `StandalonePluginHolder`, `StandaloneFilterWindow`.
- **Not in JUCE, build by hand:** any chart, a date picker, a Markdown renderer, a
  loudness (LUFS) meter.
- Licence: JUCE is dual-licensed AGPLv3 / commercial. This repo is AGPLv3. Decided.

### Hosts

- Audacity supports VST3 effects from 3.2 and runs them as real-time effects. It does
  not support instrument plugins or MIDI. Use it for effect demos only.

---

## 4. Requirements

### 4.1 Renderer (`openui_juce`)

| ID | Requirement | Done when |
| --- | --- | --- |
| R1 | Tokenizer and parser for OpenUI Lang 1.0 | Grammar and entry fixtures pass |
| R2 | Expression evaluation (all forms listed in section 3) | Evaluation fixtures pass |
| R3 | Forward references resolve when the later statement arrives | Streaming fixtures pass |
| R4 | Any prefix of a valid program parses without throwing, including a half-written string | Every fixture fed one character at a time: no crash, final tree equals the one-shot parse |
| R5 | Reactive state store: `$variables`, set, reset, dependent updates | State fixtures pass |
| R6 | Built-in actions and ordered action lists | Action fixtures pass |
| R7 | `Query` and `Mutation` routed through a host-supplied tool provider, with defaults while pending | Related fixtures pass; round trip works in Sixteen |
| R8 | Editing: a follow-up response merges by statement name, in place | Editing fixtures pass; no control loses its value on merge |
| R9 | Errors: unknown components and bad arguments are dropped, the rest renders, diagnostics exposed | Error fixtures pass |
| R10 | Stable identity: one live `juce::Component` per statement name; re-parse updates properties, never rebuilds | Focus, caret, slider position and typed text survive 1,000 re-parses |
| R11 | Component library API: register a name, an argument schema and a factory returning a `juce::Component` | Sixteen's audio components use only this API |
| R12 | Export `openui-spec.json` | A prompt generated from it produces valid output |
| R13 | Streaming HTTP client (server-sent events) for any OpenAI-compatible endpoint or the OpenUI Gateway, off the message thread | A live response renders while tokens arrive |
| R14 | Replay: stream a recorded response file at a chosen rate, no network | Demo and gallery run offline |
| R15 | One `LookAndFeel` controls colour, type and control styles; light and dark | Themes switch at run time |

All 82 standard components must render. Suggested mapping:

| OpenUI | JUCE |
| --- | --- |
| Stack | `FlexBox`; `Grid` when a wrapping stack has equal cells |
| Card, Separator, Callout, TextCallout | painted `Component`, `GroupComponent`, `Label` |
| Tabs / Accordion / Modal | `TabbedComponent` / `ConcertinaPanel` / `DialogWindow` or `CallOutBox` |
| Steps, Carousel | composition; `Viewport` with paging |
| Text family, CardHeader, InlineHeader, Label | `Label` |
| MarkDownRenderer | own parser to `AttributedString`, drawn with `TextLayout` |
| CodeBlock | read-only `CodeEditorComponent` |
| Image family | `ImageComponent`, fetched on a background thread |
| Icon, IconText, IconButton | `Drawable` from a bundled SVG set; `DrawableButton` |
| Table, Col, EditableTable | `TableListBox` + `TableListBoxModel`; editable `Label` cells |
| ListBlock, ListItem, EntityList | `ListBox` |
| Tag, TagBlock, Chips | pill-styled `TextButton` / `ToggleButton` in a wrapping `FlexBox` |
| Form, FormControl, Input, TextArea | container, `Label`, `TextEditor` |
| Select | `ComboBox` |
| Slider | `Slider` (horizontal by default; rotary under the audio theme) |
| CheckBoxGroup, RadioGroup, SwitchGroup, OptionCards | `ToggleButton` variants via `LookAndFeel` |
| DatePicker | own calendar in a `CallOutBox` |
| Button, Buttons | `TextButton`, grouped with `FlexBox` |
| All charts (Bar, Line, Area, Radar, HorizontalBar, Pie, Radial, SingleStackedBar, Scatter and their series parts) | own components on one shared plotting core, drawn with `Path` |
| Composite card families | compositions of the above |

### 4.2 Audio engine (`dsp_core`) and binding (`openui_audio`)

Hosts need the parameter list fixed at load. So: a fixed set of module slots, every
parameter declared up front. The model activates modules and generates controls; it
never creates parameters.

| Module | Slots | Parameters per slot |
| --- | --- | --- |
| Pad voice (sampler) | 16 | level, pan, pitch, start, attack, decay, cutoff, resonance, mute |
| Synth (3 devices) | 2 oscillators each, 8-note polyphony | per oscillator: waveform, octave, detune, level; per device: attack, decay, sustain, release, cutoff, resonance |
| Effect slot | 8 | type (EQ, compressor, delay, reverb, chorus, phaser, drive, limiter), six generic parameters, mix, bypass |
| Step sequencer | 1 | tempo, swing, length, note-repeat rate, play (follows `AudioPlayHead` in a host) |
| Master | 1 | volume, limiter on |
| Analysis | 1 | read-only: peak, RMS, spectrum, BS.1770 loudness |

Extras: a lo-fi option on pad voices (bit-depth and sample-rate reduction); a switch
that caps total loaded sample time at 26 seconds.

**Parameter IDs** follow one pattern: `pad3_cutoff`, `fx2_mix`, `synth1_detune`,
`seq_swing`, `master_volume`.

**Binding rule:** an OpenUI Lang state variable whose name equals a parameter ID is
bound to that parameter. `$pad3_cutoff` is the cutoff of pad 3. A `Slider` whose value
is `$pad3_cutoff` moves the filter. Nothing else is required in the generated program.

- Control to sound: control changes -> state store -> bridge sets the parameter with a
  begin/end gesture (so hosts record automation) -> audio thread reads an atomic.
- Host to control: automation or preset changes the parameter -> bridge updates the
  state store on the message thread -> bound control redraws.
- Sound to meter: audio thread writes to a lock-free FIFO -> read-only variables such as
  `$meter_peak_l` update each display frame.
- Range, unit and skew come from the parameter. A bound control ignores any range the
  model wrote.

**Tools exposed to the model:**

| Tool | Kind | Effect |
| --- | --- | --- |
| `list_modules` | Query | every slot, its type, whether active |
| `list_parameters` | Query | IDs, names, ranges, units for active modules |
| `list_samples` | Query | sample library: name, length, tempo, key |
| `set_effect` | Mutation | set an effect slot's type and activate it, crossfaded |
| `load_sample` | Mutation | load a sample into a pad off the audio thread, then swap |
| `trigger_pad` | Mutation | play a pad at a velocity |
| `set_pattern` | Mutation | write sequencer steps for a pad |
| `capture_loudness` | Query | integrated loudness, true peak, loudest moments so far |

**Audio components** registered through R11: Pad, PadGrid (`Grid`), Knob (rotary
`Slider` + `Label`), Meter, LoudnessMeter, Waveform (`AudioThumbnail`), Spectrum
(`dsp::FFT`), Scope (`AudioVisualiserComponent`), Keyboard (`MidiKeyboardComponent`),
Progress (`ProgressBar`).

**Playing:** click a pad (vertical position = velocity); sixteen computer keys map to
pads in the standalone app; MIDI notes 36 to 51 play pads, other notes play the synth.

**Saved state:** parameter values plus the OpenUI Lang source of the current panel, so a
DAW project reopens with both the sound and the generated interface, with no model call.

### 4.3 Device rack

Sixteen's panel is a rack. Every request adds, changes or removes a device, and the
devices play together: pads, then a bass synth, then a delay.

| Device kind | Slots | Notes |
| --- | --- | --- |
| Drum pads | 1 | the sixteen pad voices and the step sequencer |
| Synth | 3 | the synth module instanced three times |
| Effect | 8 | any of the eight effect types |
| Master | 1 | always last in the chain |

Slot counts are fixed at load. The model fills and empties slots; it never creates one.
Parameter IDs keep the same pattern: `pad3_cutoff`, `synth2_detune`, `fx5_mix`.

All three levels are in scope, built in this order:

| Level | What the person can do | How |
| --- | --- | --- |
| 1. Rack layout | Each request adds a device panel to a vertical stack; later requests edit one device without touching the others | Each device is a Card in the root Stack; responses merge by statement name (R8) |
| 2. Signal order | Reorder, bypass and remove devices; audio follows the order shown | Each device has position and bypass parameters; each effect has an input parameter naming the device it follows; changes are crossfaded |
| 3. Free patching | Connect any device output to any device input; split and merge | Routing on `juce::AudioProcessorGraph`; connections stored in saved state; a custom Patch component (registered through R11) draws devices as nodes with cables |

Rack tools, in addition to the table in 4.2:

| Tool | Kind | Effect |
| --- | --- | --- |
| `list_devices` | Query | every slot, its device, position, bypass state, connections |
| `add_device` | Mutation | put a device kind into a free slot at a position; returns the slot so controls can bind to its parameters |
| `remove_device` | Mutation | empty a slot and remove its panel |
| `move_device` | Mutation | change a device's position in the chain |
| `connect` / `disconnect` | Mutation | add or remove a connection between two devices (level 3) |

Every device panel has a header: position number, name, kind, a bypass switch, move-up
and move-down buttons, a remove button. These are standard Buttons and a SwitchItem.
When no slot of the requested kind is free, `add_device` says so and the model tells the
person which device could be replaced. The rack, its order, its connections and its
generated panels are all part of saved state.

The rack uses Sixteen's own look. Do not imitate the panels, hardware detailing or cable
view of any existing rack software, and do not name any such product in the UI or copy.

### 4.4 Sixteen

Window: the panel (starts empty), one request field at the bottom (a single field, not a
chat log; each request edits the panel in place), and a status strip (streaming
indicator, output meter, tempo, live/replay switch).

Two plugin targets from one codebase, an instrument and an effect, because hosts list
them separately.

Requests that must work live and as recorded replays:

1. "Give me sixteen pads with a drum kit": a four-by-four grid streams in pad by pad,
   each playable the moment it appears.
2. "Add swing and a filter on every pad": merges into the same panel; pads keep state;
   turning swing audibly changes the groove.
3. "Turn on 1988 mode": a switch, a counter of sample seconds remaining out of 26, and
   the lo-fi character.
4. "Show me every sample with its tempo and key": a sortable table with an audition
   button per row.
5. "A bass synth, two detuned oscillators, slow attack": knobs plus an on-screen
   keyboard.
6. "Three-band EQ, a compressor and an output meter": effect panels and a meter.
7. "Is this ready for broadcast?": a pass/fail card against a loudness target, a
   loudness-over-time chart, and a table of the loudest moments.
8. "Add a bass synth and a delay after it": two devices join the rack under the pads
   and play together; nothing already in the rack resets.
9. "Move the delay before the synth's filter" / "bypass the delay" / "remove the
   synth": the rack and the audio both change.

Mockups of the empty panel, the pads, the synth and the rack are in `docs/mockups/`
(`1-empty`, `2-pads`, `3-synth`, `4-rack`, each as `.png` and `.html`). Read the PNGs
before building any Sixteen UI. The HTML files carry the exact sizes, spacing and
colours as inline styles. They are web mockups for reference only: the product is
native JUCE and must not use a web view. Follow their layout and palette: charcoal
ground `#121314`, panels `#1B1D1F`, type `#F3EFE8`, accent `#FF7A45` for whatever is
live or just changed, `#3ED6B5` for meters and waveforms.

> Update, December 12, 2026 (decision 008, Tarik's call): Sixteen's default look and the renderer's
> light theme move to a hardware-minimal light style, as principles only; the rule in 2.6 still
> holds. The mockups above are to be redrawn and approved before Sixteen UI work; the charcoal palette
> above becomes the dark theme. See `docs/decisions/008-hardware-minimal-look.md`.

Factory content: one sixteen-sound drum kit and a few loops, recorded for the project or
CC0, with the licence listed per file. Ask the owner for these; do not download audio.

---

## 5. Architecture

```
openui-juce/
  CLAUDE.md
  CMakeLists.txt
  modules/
    openui_juce/          the entry: a JUCE module
      lang/               tokenizer, parser, evaluator, state store (no GUI code)
      render/             component registry, reconciler, layout
      components/         the 82 standard components
      charts/             chart components
      transport/          streaming client and replay
      theme/              LookAndFeel
    openui_audio/         parameter bridge and tool provider
  dsp_core/               voices, effects, sequencer, loudness (no JUCE GUI)
  apps/
    sixteen/              plugin shell: processor, editor, CMake targets
    gallery/              fixture and component gallery
  spec/                   vendored OpenUI Lang 1.0 fixtures; openui-spec.json
  tests/                  fixture runner, prefix-stream test, snapshots, DSP tests
  recordings/             recorded responses for replay
  samples/                factory kit with licences
  docs/                   dsp-spec.md, plans/, install guide
```

Dependencies run one way: `lang` has no GUI code; `render` depends on `lang`;
`dsp_core` has no JUCE GUI dependency; `openui_audio` joins the state store to the
processor; `apps` join everything. `lang` and `dsp_core` are tested from the command
line.

| Thread | Owns | Never does |
| --- | --- | --- |
| Network | the streaming connection; hands chunks to the message thread | touch components or audio |
| Message | parser, evaluator, state store, all components, the parameter bridge | block on network or sample loading |
| Loader | decoding samples, preparing effects | touch components |
| Audio | `processBlock` | allocate, lock, log, or read anything but atomics and lock-free queues |

Build: CMake, JUCE fetched as a dependency, C++20. macOS first; Windows and Linux built
in CI. The macOS app and plugins are signed and notarised (the owner has an Apple
Developer account; ask for the team ID and signing identity when you reach that step).

---

## 6. Milestones

Work in order. Each milestone ends with its checks run and their output shown.

| # | Target date | Work | Done when |
| --- | --- | --- | --- |
| 0 | Dec 10 | Repo, CMake, JUCE fetched, fixtures vendored, fixture runner skeleton, `docs/dsp-spec.md` drafted for sign-off | Empty Standalone, VST3 and AU targets build; runner reports 0 of 59 |
| 1 | Dec 11 | Tokenizer, parser, forward references, partial input | Grammar, entry and streaming fixtures pass |
| 2 | Dec 12 | Evaluator, state store, actions, tool calls, editing, errors | 59 of 59; prefix-stream test passes on every fixture |
| 3 | Dec 13 | Renderer core: registry, reconciler with stable identity, layout, text, buttons, form controls | A streamed form keeps focus and typed text through re-parses |
| 4 | Dec 14 | Tables, lists, tabs, accordion, modal, steps, carousel, cards, tags, images, icons | Gallery shows each from a fixture |
| 5 | Dec 15 | All chart types, Markdown, date picker, composite cards, theming | 82 of 82 in the gallery; snapshot tests recorded |
| 6 | Dec 16 | `dsp_core`: pad voices, synth, effects, sequencer with swing, meters, loudness; parameter layout | DSP tests pass within `dsp-spec.md` tolerances; plugin makes sound from MIDI with no generated UI |
| 7 | Dec 17 | `openui_audio`: binding, two-way sync, tools; audio components; the device rack at all three levels; Sixteen window, request field, saved state | All nine requests work live and play; devices can be added, reordered, bypassed, removed and patched |
| 8 | Dec 18 | Streaming polish, transport and replay, pluginval, host tests, CI on three platforms, signed and notarised macOS build | pluginval strictness 10; host matrix filled in |
| 9 | Dec 19 | README, install guide, the recorded replays, `openui-spec.json` committed | A clean README-only install on a second machine in under five minutes |
| 10 | Dec 20 | Fixes from review and fresh-machine testing | Owner confirms submission is final |

The owner records the video, writes the public post and submits the build. You prepare
everything they need for that.

---

## 7. Tests and quality bar

| Area | Test | Pass mark |
| --- | --- | --- |
| Language | fixture runner over `spec/fixtures/1.0/` | 59 of 59 |
| Streaming robustness | each fixture fed one character at a time | no crash; final tree equals one-shot parse |
| Stable identity | a form streams in while a test types into a field | focus, caret, text unchanged after 1,000 re-parses |
| Components | one snapshot per component and state | 82 of 82 match |
| Binding | for every parameter: set variable, read parameter; set parameter, read variable | agree both ways |
| DSP | measured sweeps: filter response, envelope times, swing timing in samples, loudness against reference files | within `dsp-spec.md` tolerances |
| Real-time safety | Clang RealtimeSanitizer on `processBlock`; ASan, UBSan, TSan | no violations |
| Plugin validity | pluginval on VST3 and AU; `auval`; the VST3 validator | pluginval strictness 10 |
| Hosts | Standalone; Audacity (effect); Ardour; one commercial DAW | loads, plays, automates, saves and restores the panel |
| Install | fresh machine, README only | running in under five minutes |

CI runs all of it on every push and publishes the fixture count and component count so
the README can link to them.

---

## 8. Open questions (resolve, or ask the owner)

1. Which component set do judges score against: the 82-component library or the reworked
   one in PR #1385? The owner will ask on the OpenUI Discord. Build against the 82 and
   keep the component registry easy to extend.
2. The exact OpenUI Lang syntax for an action that runs a tool. Confirm from the spec
   through Context7 before Milestone 2.
3. The JUCE 8 commercial terms restrict software that generates software containing
   JUCE. We use the AGPLv3 route and generate interfaces at run time, not programs.
   Read JUCE's `LICENSE.md` and flag anything that contradicts this.
4. Which model endpoint Sixteen calls in live mode (OpenUI Gateway or another
   OpenAI-compatible API). Ask the owner; read the key from the environment.

---

## 9. First session

1. Confirm Context7 and Superpowers are available. If either is missing, stop and give
   the owner the install command from section 2.
2. Use Context7 to read the OpenUI Lang 1.0 spec and the JUCE CMake API.
3. Run `superpowers:brainstorming` on Milestone 0 and 1 only, then
   `superpowers:writing-plans`. Save the plan to `docs/plans/`.
4. Do Milestone 0. Show the build output and the fixture runner reporting 0 of 59.
5. Draft `docs/dsp-spec.md` and ask the owner to sign it off before Milestone 6.
