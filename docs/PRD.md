# OpenUI for JUCE: product requirements

Dec 10, 2026 · @Tarik Moody

## Summary

We are building `openui_juce`, a JUCE module that renders streamed OpenUI Lang as native JUCE controls, and Sixteen, a playable instrument that proves it. Sixteen ships as a standalone app and a VST3/AU plugin. A person types a request, the interface streams in control by control, and every generated control drives a real audio engine.

The entry is for the Renderer track of Burn The Chat, the OpenUI Buildathon, which closes December 20, 2026. Working names `openui_juce` and Sixteen can change.

Why this entry can win:

- **It is the only audio entry on the Renderer board.** Of 18 Renderer entries on December 10, five are terminals and none targets an audio platform.
- **Its claim to native UI is hard to contest.** JUCE draws real desktop controls with no browser or web view.
- **The demo is audible.** A generated knob that changes the sound shows streaming, state and actions working in one shot.
- **The story has a date.** Entries opened on December 8, 2026, 38 years to the day after the sampler that made sixteen pads the standard layout for beat-making.

## Background

Burn The Chat scores Renderer entries on spec coverage, streaming quality and the code, each from 1 to 5. Audience size and usefulness are not criteria for this track.

| Fact | Detail | Source |
| --- | --- | --- |
| Entries open | December 8, 2026, 9:00 AM PT | [burnthechat.com](https://www.burnthechat.com/) |
| Entries close | December 20, 2026 | [burnthechat.com](https://www.burnthechat.com/) |
| Voting closes, winners announced | December 21 and December 22, 2026 | [burnthechat.com](https://www.burnthechat.com/) |
| Renderer prize | Mac Studio M5 Max | [burnthechat.com](https://www.burnthechat.com/) |
| Hottest Build prize | PS5 Pro bundle for the most valid upvotes, on top of any track prize | [burnthechat.com](https://www.burnthechat.com/) |
| Eligibility rule | The stack must not already have a renderer, official or community | [Rules](https://www.burnthechat.com/leaderboard/) |
| Required for Renderer | Install steps and a working example; repo or package link; demo video of about a minute | [Rules](https://www.burnthechat.com/leaderboard/) |
| Track reassignment | Judges may move a build to the track that fits it best | [Rules](https://www.burnthechat.com/leaderboard/) |

### The field on December 10

The [leaderboard](https://www.burnthechat.com/leaderboard/) shows 18 Renderer entries. The leader has 17 upvotes.

| Territory | Entries |
| --- | --- |
| Terminal | openui-vi, openui-go, openui-terminal, openui-tui, textual-openui |
| Native desktop | openui-gpui, openui-qt, OpenUI-native-rs |
| Creative and game tools | OpenUI Blender Renderer, openui-love2d |
| Other named stacks | harmony-openui, effect-ui-openui |
| Not identifiable by name | Storixa Dashboard AI, melvin, nexus ai, kuclux, Blood bank, test |

### The bar set by current entries

- [openui-vi](https://github.com/Nirikshak01/openui-vi) and [openui-qt](https://github.com/itsolaph/openui-qt) each claim 59 of 59 OpenUI Lang 1.0 conformance fixtures.
- [openui-gpui](https://github.com/haowjy/openui-gpui) covers all 82 standard components and keeps widget state, focus and typed values across every re-parse.

Matching both is the minimum for a competitive entry.

## Goals and non-goals

### Goals

1. **Full language conformance.** Pass all 59 OpenUI Lang 1.0 conformance fixtures.
2. **Full component coverage.** Render all 82 standard-library components as native JUCE components.
3. **Streaming that holds state.** Partial interfaces render on every chunk. Controls keep their value, focus and typed text while later statements arrive.
4. **Playable audio.** Every generated control that names an engine parameter changes the sound, and host automation moves the control.
5. **Five-minute install.** A judge runs the example from a downloaded binary, or builds it from source with two CMake commands.
6. **A one-minute demo** that shows streaming, state and sound without narration having to explain them.

### Non-goals

- The model does not write DSP code. It chooses and wires engine modules that ship with the plugin.
- No web view. Nothing is rendered through `WebBrowserComponent`.
- No AAX build, no mobile build, no commercial release.
- No recreation of any existing hardware or its branding. The example instrument has its own name and look.

## Users

| User | What they need | How we meet it |
| --- | --- | --- |
| Hackathon judge | Proof of spec coverage, visible streaming quality, readable code, an example that runs | Fixture report in CI, the fixture gallery app, a signed binary, a short README |
| JUCE plugin developer | A module to add to an existing plugin so a model can generate its panels | `openui_juce` as a standard JUCE module with a small public API and a custom-component hook |
| Producer or radio engineer | An instrument or effect they can ask for and play straight away | Sixteen, as a standalone app and a VST3/AU plugin |
| OpenUI maintainers | A renderer that follows the shared library spec so one backend prompt serves it | The module exports `openui-spec.json` for its component library |

## Product overview

The entry is one repository with four deliverables. The first is what is judged; the others prove it.

| Deliverable | What it is | Role |
| --- | --- | --- |
| `openui_juce` | JUCE module: streaming parser, evaluator, state store, component library, renderer | The Renderer-track entry |
| `openui_audio` | Parameter bridge and tool provider that connect OpenUI Lang state and tool calls to a JUCE audio processor | Makes generated controls playable |
| Sixteen | Example instrument: sampler, synth and effects, built as Standalone, VST3 and AU | The required working example and the demo |
| Fixture gallery | Small standalone app that streams every conformance fixture and every component through the renderer | Evidence for the spec and code scores |

The submission title and README lead with the renderer. Sixteen is presented as the example, so the build stays in the Renderer track.

## Renderer requirements

The renderer is written in C++ with no dependency beyond JUCE. Each requirement has a test that decides whether it is done.

| ID | Requirement | Done when |
| --- | --- | --- |
| R1 | Tokenizer and parser for OpenUI Lang 1.0: statements of the form `name = Expression`, with `root` as the entry point | Grammar and entry fixtures pass |
| R2 | Expression evaluation: literals, references, `$variables`, field access, indexing, list and object literals, calls, `@builtin` functions, ternary, binary and unary operators | Evaluation fixtures pass |
| R3 | Forward references: a statement may use a name defined later, and resolves when that statement arrives | Streaming fixtures pass |
| R4 | Partial input: the parser accepts any prefix of a valid program, including a half-written string, and never throws | Every fixture streamed prefix by prefix, character by character, without a crash |
| R5 | Reactive state store: `$variables`, set and reset, with dependent components updating when a value changes | State fixtures pass |
| R6 | Actions: built-in actions including the send-to-assistant action, and ordered action lists | Action fixtures pass |
| R7 | Tool calls: `Query` and `Mutation` routed through a tool provider the host app supplies, with default values while a query is pending | Tool round trip shown in the example; related fixtures pass |
| R8 | Editing: a follow-up response merges into the current program by statement name, so the interface updates in place | Editing fixtures pass; no control loses its value on merge |
| R9 | Errors: unknown components and invalid arguments are dropped, the valid remainder renders, and diagnostics are available to the host | Error fixtures pass |
| R10 | Stable identity: each statement name maps to one live JUCE component for the life of the response, so re-parsing updates properties and never rebuilds | Focus, slider position and typed text survive 1,000 re-parses in a test |
| R11 | Component library API: a developer registers a component with a name, an argument schema and a factory that returns a `juce::Component` | The audio components in the example are registered only through this API |
| R12 | Spec export: the library writes `openui-spec.json` so a backend can generate the system prompt with `@openuidev/lang-core` | Generated prompt produces valid output from the OpenUI Gateway |
| R13 | Transport: a streaming HTTP client for server-sent events, pointed at any OpenAI-compatible endpoint or the OpenUI Gateway, run off the message thread | Live response renders while tokens arrive |
| R14 | Replay: a recorded response file can be streamed at a chosen rate, with no network | The demo and the fixture gallery run offline |
| R15 | Theming: one `LookAndFeel` class controls colours, type and control styles | Light and dark themes switch at run time |

The conformance fixtures live under `spec/fixtures/1.0/` in the [OpenUI repository](https://github.com/thesysdev/openui) and cover grammar, entry, streaming, evaluation, state, actions, editing and errors. The exact syntax for run-a-tool actions should be taken from the [language spec](https://www.openui.com/docs/openui-lang/overview) before R6 and R7 are built.

## Component mapping

All 82 standard components map to JUCE classes or to compositions of them. Every JUCE class named here was checked against the [JUCE class index](https://docs.juce.com/master/classes.html) and the [juce\_gui\_basics module page](https://docs.juce.com/master/group__juce__gui__basics.html) on December 10, 2026.

### Standard library

| OpenUI components | JUCE implementation | Effort |
| --- | --- | --- |
| Stack | `FlexBox` and `FlexItem`; `Grid` and `GridItem` when the stack wraps into equal cells | Low |
| Card, Separator | A painted `Component`; `GroupComponent` for a titled frame | Low |
| Tabs, TabItem | `TabbedComponent` | Low |
| Accordion, AccordionItem | `ConcertinaPanel` | Medium |
| Steps, StepsItem | Composition of `Label` and painted markers | Medium |
| Carousel | `Viewport` with paging buttons | Medium |
| Modal | `DialogWindow`, or `CallOutBox` for small popovers | Medium |
| CardHeader, TextContent, Text, BoldText, InlineHeader, Label | `Label` | Low |
| MarkDownRenderer | Own Markdown parser producing `AttributedString`, drawn with `TextLayout` | High |
| Callout, TextCallout | Painted `Component` with `Label` | Low |
| CodeBlock | `CodeEditorComponent` in read-only mode | Low |
| Image, ImageBlock, ImageGallery, ImageText, ImageTextLarge | `ImageComponent`, images fetched on a background thread | Medium |
| Icon, IconText, IconButton | `Drawable` created from a bundled SVG icon set; `DrawableButton` | Medium |
| Table, Col | `TableListBox` with a `TableListBoxModel` | Medium |
| EditableTable | `TableListBox` with editable `Label` cells | Medium |
| ListBlock, ListItem, EntityList | `ListBox` with a `ListBoxModel` | Medium |
| Tag, TagBlock, Chips, ChipItem | `TextButton` and `ToggleButton` with a pill style, laid out by a wrapping `FlexBox` | Medium |
| MetricIndicatorInline, MetricIndicatorWithStrikethrough | Composition of `Label` | Low |
| Form, FormControl | Container `Component` with `Label` | Low |
| Input, TextArea | `TextEditor`, single-line and multi-line | Low |
| Select, SelectItem | `ComboBox` | Low |
| Slider | `Slider` | Low |
| CheckBoxGroup, CheckBoxItem | `ToggleButton` | Low |
| RadioGroup, RadioItem | `ToggleButton` with a radio group ID | Low |
| SwitchGroup, SwitchItem | `ToggleButton` drawn as a switch by the `LookAndFeel` | Low |
| OptionCards, OptionCard | `ToggleButton` drawn as a card | Medium |
| DatePicker | Own calendar component in a `CallOutBox`; JUCE has no date picker | High |
| Button, Buttons | `TextButton`, grouped by `FlexBox` | Low |
| BarChart, LineChart, AreaChart, RadarChart, HorizontalBarChart, Series, PieChart, RadialChart, SingleStackedBarChart, Slice, ScatterChart, ScatterSeries, Point | Own chart components drawn with `Path` and `Graphics`; JUCE has no chart classes | High |
| The five composite card families (Snippet, Overview, Context, Composite, Visual) | Compositions of the rows above | Medium |

The standard library has no Grid, Progress or Stat component. A grid is written as a Stack with row direction and wrap on, which the renderer lays out with `juce::Grid` when the cells are equal. A [pull request](https://github.com/thesysdev/openui/pull/1385) proposes Grid, Metric and about twenty more components; the renderer targets the 82-component set and adds the new ones when they ship.

### How Slider becomes a knob

`juce::Slider` has thirteen styles, including `LinearHorizontal`, `LinearVertical`, `Rotary` and `RotaryHorizontalVerticalDrag`. The renderer draws a standard OpenUI `Slider` as a horizontal slider by default and as a rotary knob when the host sets the audio theme. A model that writes a plain `Slider` therefore gets a real knob in a plugin, with skew via `setSkewFactorFromMidPoint` for frequency ranges and double-click reset via `setDoubleClickReturnValue`.

### Audio components added by the example library

These are registered through the public component API (R11), which demonstrates that the renderer can be extended.

| Component | JUCE implementation |
| --- | --- |
| Pad, PadGrid | Painted `Component` with velocity from click position, laid out by `Grid` |
| Knob | `Slider` in a rotary style with a `Label` |
| Meter | Painted peak and RMS bars, refreshed by `VBlankAttachment` |
| LoudnessMeter | Own ITU-R BS.1770 loudness measurement; JUCE has no loudness class |
| Waveform | `AudioThumbnail` |
| Spectrum | `dsp::FFT` with `dsp::WindowingFunction` |
| Scope | `AudioVisualiserComponent` |
| Keyboard | `MidiKeyboardComponent` with `MidiKeyboardState` |
| Progress | `ProgressBar` |

## Audio engine and parameter binding

The engine is a fixed set of JUCE DSP modules with every parameter declared when the plugin loads. The model activates modules and generates controls for them; it never creates parameters at run time. Plugin hosts require the parameter list to be fixed at load, and this design satisfies that.

### Engine modules

| Module | Slots | JUCE classes | Parameters per slot |
| --- | --- | --- | --- |
| Pad voice (sampler) | 16 | `Synthesiser`, `SamplerVoice`, `SamplerSound`, `ADSR`, `dsp::StateVariableTPTFilter` | level, pan, pitch, start, attack, decay, filter cutoff, filter resonance, mute |
| Synth voice | 3 devices, each with 2 oscillators and 8-note polyphony | `dsp::Oscillator`, `ADSR`, `dsp::LadderFilter` | waveform, octave, detune, level, attack, decay, sustain, release, cutoff, resonance |
| Effect slot | 8 | `dsp::IIR::Filter` (three-band EQ), `dsp::Compressor`, `dsp::DelayLine`, `dsp::Reverb`, `dsp::Chorus`, `dsp::Phaser`, `dsp::WaveShaper`, `dsp::Limiter` | type, six generic parameters whose meaning depends on type, mix (`dsp::DryWetMixer`), bypass |
| Step sequencer | 1 | Own code, locked to `AudioPlayHead` in a host or an internal clock in the standalone app | tempo, swing, pattern length, note repeat rate, play |
| Master | 1 | `dsp::Gain`, `dsp::Limiter` | volume, limiter on |
| Analysis | 1 | `dsp::FFT`, own BS.1770 loudness code, peak and RMS followers | none; read-only values for meters |

A lo-fi option on the pad voices reduces bit depth and sample rate for a vintage character. A sample memory cap can be switched on to limit total loaded sample time to 26 seconds.

### Parameter model

All parameters live in one `AudioProcessorValueTreeState`, built from a `ParameterLayout` of `AudioParameterFloat`, `AudioParameterChoice` and `AudioParameterBool`. Parameter IDs follow one pattern: `pad3_cutoff`, `fx2_mix`, `synth1_detune`, `seq_swing`, `master_volume`.

### Binding rule

A state variable in OpenUI Lang whose name matches a parameter ID is bound to that parameter. `$pad3_cutoff` is the cutoff of pad 3. Nothing else is needed in the generated program: a `Slider` whose value is `$pad3_cutoff` moves the filter.

| Direction | Path |
| --- | --- |
| Control to sound | Control changes, the state store sets `$pad3_cutoff`, the bridge calls the parameter with a begin and end gesture so the host records automation, and the audio thread reads the new value as an atomic |
| Host to control | Host automation or a preset changes the parameter, the bridge's `ParameterAttachment` callback updates the state store on the message thread, and the bound control redraws |
| Sound to meter | The audio thread writes meter and spectrum values into a lock-free FIFO (`AbstractFifo`); read-only state variables such as `$meter_peak_l` update each display frame |

Ranges, units and skew come from the parameter, so a generated control never needs to state them. A control bound to a parameter ignores any range the model wrote and uses the parameter's own.

### Tools the model can call

| Tool | Kind | Effect |
| --- | --- | --- |
| `list_modules` | Query | Returns every module slot, its type and whether it is active |
| `list_parameters` | Query | Returns parameter IDs, names, ranges and units for active modules |
| `list_samples` | Query | Returns the sample library with name, length, tempo and key |
| `set_effect` | Mutation | Sets an effect slot to a type and activates it, with a short crossfade |
| `load_sample` | Mutation | Loads a sample into a pad, off the audio thread, then swaps it in |
| `trigger_pad` | Mutation | Plays a pad at a given velocity |
| `set_pattern` | Mutation | Writes steps into the sequencer for one pad |
| `capture_loudness` | Query | Returns integrated loudness, true peak and the loudest moments of the audio heard so far |

The system prompt gives the model the module list and the binding rule. A request such as "a bass synth with two detuned oscillators and a slow attack" becomes: activate the synth, set values through bound variables, and emit knobs bound to `$synth1_detune`, `$synth1_attack` and the rest.

### Playing it

- **Mouse or touch:** clicking a pad plays it; vertical position sets velocity.
- **Computer keyboard:** sixteen keys map to the sixteen pads in the standalone app.
- **MIDI:** notes 36 to 51 play the pads; all other notes play the synth. The on-screen `MidiKeyboardComponent` does the same.
- **Host transport:** the sequencer follows host tempo and position when the plugin runs in a DAW.

### Real-time safety rules

- The audio thread never allocates, locks, logs or touches the parser, the state store or any component.
- Values cross threads only as atomics or through a lock-free FIFO.
- Samples load and effects are prepared off the audio thread, then swapped in with a pointer exchange and a crossfade.
- Parameter changes are smoothed with `SmoothedValue` so generated knobs do not click.

### Saved state

The plugin state holds the parameter values and the OpenUI Lang source of the current interface. Reopening a DAW project restores both the sound and the generated panel, with no model call.

## Example app: Sixteen

Sixteen is an instrument with one text field and an empty panel. The person asks for what they want, the panel builds itself, and they play it. It is built once and ships in three formats through JUCE's CMake `juce_add_plugin`: Standalone, VST3 and AU.

### Window layout

- **Panel:** the area `openui_juce` renders into. It starts empty.
- **Request field:** one line at the bottom. It is a single field, not a chat log; each request edits the panel in place.
- **Status strip:** streaming indicator, output meter, tempo, and a switch between live model and recorded replay.

### What a person can ask for

| Request | What streams in | What they can do with it |
| --- | --- | --- |
| "Give me sixteen pads with a drum kit" | A four-by-four pad grid, one pad at a time, each loaded with a sample | Play pads by click, keys or MIDI as soon as each appears |
| "Add swing and a filter on every pad" | A swing knob and a row of filter knobs merge into the same panel; the pads do not reset | Turn swing while the pattern plays and hear the groove change |
| "Turn on 1988 mode" | A switch, a counter of sample seconds remaining out of 26, and the lo-fi character on the pads | Load samples until the counter runs out |
| "Show me every sample with its tempo and key" | A sortable table with an audition button on each row | Sort, audition, and send a row to a pad |
| "A bass synth, two detuned oscillators, slow attack" | Oscillator, envelope and filter knobs with an on-screen keyboard | Play it from the keyboard or MIDI |
| "Three-band EQ, a compressor and an output meter" | Three effect panels and a meter | Shape audio passing through the plugin in any host |
| "Is this ready for broadcast?" | A pass or fail card against a loudness target, a loudness-over-time chart, and a table of the loudest moments | Jump to a moment, apply the suggested gain |

The first three requests use only standard components plus the Pad. The table and chart requests exist to show the data components working in an audio context.

### Factory content

- One drum kit of sixteen one-shots and a small set of loops, recorded for this project or taken from CC0 sources, with the licence listed per file.
- Six recorded responses, one per request above, for replay mode.

### Where each format is used

| Format | Use | Notes |
| --- | --- | --- |
| Standalone | The install path for judges; pads and synth | No host needed; audio and MIDI device settings come from JUCE's standalone wrapper |
| VST3 effect in Audacity | The open-source host shot in the video; EQ, compressor and the broadcast check | Audacity supports VST3 effects from version 3.2 and runs them as real-time effects. It does not support instrument plugins or MIDI ([Audacity plugin directory](https://plugins.audacityteam.org/)) |
| VST3 or AU instrument in a DAW | Pads and synth inside a full host such as Ardour, Ableton Live or Logic | Proves the same panel works as an instrument plugin |

Sixteen is built as two plugin targets from the same code, an instrument and an effect, because hosts list the two kinds separately.

## Device rack

Sixteen's panel is a rack: every request adds, changes or removes a device, and the devices play together. A person can ask for pads, then a bass synth, then a delay, and end up with a small studio they built by asking.

### What the rack holds

| Device kind | Slots | Notes |
| --- | --- | --- |
| Drum pads | 1 | The sixteen pad voices and the step sequencer |
| Synth | 3 | The synth module, instanced three times; each has its own two oscillators, envelope and filter |
| Effect | 8 | Any of the eight effect types |
| Master | 1 | Always present at the end of the chain |

The slot counts are fixed when the plugin loads, because hosts need the full parameter list up front. The model fills and empties slots; it does not create new ones. Parameter IDs keep one pattern: `pad3_cutoff`, `synth2_detune`, `fx5_mix`.

### Three levels, all in scope, built in this order

| Level | What the person can do | How it is built |
| --- | --- | --- |
| 1. Rack layout | Each request adds a device panel to a vertical stack; a later request edits one device without touching the others | Each device is a Card in the root Stack. The response merges by statement name (R8), so existing devices keep their state |
| 2. Signal order | Reorder, bypass and remove devices; the audio follows the order shown | Each device has a position and a bypass parameter. Each effect has an input parameter naming the device it follows. Changes are crossfaded |
| 3. Free patching | Connect any device output to any device input; split and merge signals | Routing runs on `juce::AudioProcessorGraph`. Connections are stored in the saved state. A Patch component, registered through the component API (R11), draws devices as nodes with cables between them |

Levels 1 and 2 use only standard OpenUI components plus the audio components already listed. Level 3 adds one custom component, because OpenUI has no component for connections.

### Tools added for the rack

| Tool | Kind | Effect |
| --- | --- | --- |
| `list_devices` | Query | Every slot, the device in it, its position, bypass state and connections |
| `add_device` | Mutation | Puts a device kind into a free slot at a position; returns the slot so the model can bind controls to its parameters |
| `remove_device` | Mutation | Empties a slot and removes its panel |
| `move_device` | Mutation | Changes a device's position in the chain |
| `connect` and `disconnect` | Mutation | Adds or removes a connection between two devices (level 3) |

### Rack behaviour

- **Device header:** every device panel has its position number, name, kind, a bypass switch, move up and move down buttons, and a remove button. These are standard Buttons and a SwitchItem bound to the device's parameters and tools.
- **Full rack:** when no slot of the requested kind is free, the model is told so by `add_device` and says which device could be replaced.
- **Saved state:** the rack, its order, its connections and its generated panels are all restored with the DAW project.
- **Visual design:** the rack uses Sixteen's own look. It does not imitate the panels, hardware detailing or cable view of any existing rack software.

## Demo plan

The video is about one minute, recorded with audio, in replay mode so no network delay can spoil a take. The README says the responses are recorded and shows how to run the same requests live.

### The line

"In 1988, sixteen pads changed how music was made, and the interface was fixed in plastic. Thirty-eight years later to the day, you ask for the instrument and the interface builds itself while you play."

### Shot list

| Time | On screen | What it proves |
| --- | --- | --- |
| 0:00 to 0:06 | The date and the line above over an empty panel | The story |
| 0:06 to 0:22 | "Give me sixteen pads." Pads stream in one by one; the first pads are played while the rest are still arriving | Streaming, and controls that work mid-stream |
| 0:22 to 0:34 | "Add swing and a filter on every pad." The panel grows in place; swing is turned and the groove audibly shifts | In-place editing, state binding, real audio |
| 0:34 to 0:42 | "Turn on 1988 mode." The 26-second counter appears and the sound changes character. Then "Add a bass synth and a delay": two devices join the rack under the pads and play together | State, read-only values, and the rack growing in place |
| 0:42 to 0:50 | The same plugin as an effect in Audacity: "Is this ready for broadcast?" A pass or fail card, a chart and a table arrive | Data components, tool calls, an open-source host |
| 0:50 to 0:56 | Fixture gallery: 59 of 59 passing, then a fast scroll through all 82 components | Spec coverage |
| 0:56 to 1:00 | The install command and the repository address | Others can run it |

### Where the story is told

- **Video:** opens on the date and the line.
- **Required public post on X or LinkedIn:** leads with the anniversary and twenty years of hosting a beat-driven radio show, then the renderer, tagging OpenUI with the project link.
- **README:** one short dedication paragraph, then install steps.

### Guardrails

- The example has its own name and visual design. It does not use the name, logo, styling or print advertising of any existing sampler, and does not imply any company or designer is involved. "Inspired by" is the only claim made.
- The submission title names the renderer first: "openui\_juce: OpenUI Lang rendered as native JUCE controls".

## Architecture

The code is split into four zones with one-way dependencies: a pure C++ language core, the JUCE renderer, a pure C++ DSP core, and the plugin shell that joins them. The language core and the DSP core have no JUCE GUI dependency, so both are tested from the command line.

&#91;embedded content: signal path · request to sound, 6 parts\]

A generated control never talks to the audio engine directly. It changes a state variable, the bridge maps that variable to a plugin parameter, and meter values return the same way.

### Threads

| Thread | Owns | Never does |
| --- | --- | --- |
| Network thread | The streaming HTTP connection; hands text chunks to the message thread | Touch components or audio |
| Message thread | Parser, evaluator, state store, every `juce::Component`, the parameter bridge | Block on the network or on sample loading |
| Loader thread | Decoding samples, preparing effects | Touch components |
| Audio thread | `processBlock`: voices, effects, sequencer, meters | Allocate, lock, log, or read anything except atomics and lock-free queues |

### Repository layout

```
openui-juce/
  modules/
    openui_juce/          the entry: a JUCE module
      lang/               tokenizer, parser, evaluator, state store (no GUI code)
      render/             component registry, reconciler, layout
      components/         the 82 standard components
      charts/             chart components
      transport/          streaming client and replay
      theme/              LookAndFeel
    openui_audio/         parameter bridge and tool provider
  dsp_core/               pad voice, synth voice, effects, sequencer, loudness (no JUCE GUI)
  apps/
    sixteen/              plugin shell: processor, editor, CMake targets
    gallery/              fixture and component gallery
  spec/                   vendored OpenUI Lang 1.0 fixtures and openui-spec.json
  tests/                  fixture runner, prefix-stream test, snapshot tests, DSP tests
  recordings/             recorded responses for replay
  samples/                factory kit with licences
  docs/                   dsp-spec.md, install guide
```

### Build and licence

- CMake with JUCE fetched as a dependency; targets for Standalone, VST3 and AU.
- JUCE is dual-licensed under AGPLv3 and a commercial licence ([JUCE README](https://github.com/juce-framework/JUCE)). The repository is released under AGPLv3 so it can use JUCE without a commercial licence. AGPLv3 is accepted for any later reuse of this code: a product built on it is also released under AGPLv3 unless a commercial JUCE licence is bought.
- C++20, macOS first, with Windows and Linux built in CI. The macOS standalone app and plugins are signed and notarised with the project's Apple Developer account, so the download opens without a security warning.

## Build plan

The conformance fixtures come first because they remove the largest scoring risk. Everything in this plan is in scope; nothing is optional.

| Date | Work | Done when |
| --- | --- | --- |
| Thu Dec 10 | Repository, CMake, JUCE fetched, fixtures vendored, fixture runner skeleton, `dsp-spec.md` written and locked | An empty Standalone, VST3 and AU build; the runner reports 0 of 59 |
| Fri Dec 11 | Tokenizer, parser, forward references, partial input | Grammar, entry and streaming fixtures pass |
| Sat Dec 12 | Evaluator, state store, actions, tool calls, editing, errors | 59 of 59; prefix-stream test passes on every fixture |
| Sun Dec 13 | Renderer core: registry, reconciler with stable identity, layout, text, buttons, form controls | A streamed form keeps focus and typed text through re-parses |
| Mon Dec 14 | Tables, lists, tabs, accordion, modal, steps, carousel, cards, tags, images, icons | Gallery shows each of these from a fixture |
| Tue Dec 15 | All chart types, Markdown, date picker, composite cards, theming | 82 of 82 components in the gallery; snapshot tests recorded |
| Wed Dec 16 | `dsp_core`: pad voices, synth, effects, sequencer with swing, meters, loudness; parameter layout | DSP tests pass; the plugin makes sound from MIDI with no generated UI |
| Thu Dec 17 | `openui_audio`: binding rule, two-way parameter sync, tools; audio components; the device rack at all three levels; Sixteen window, request field, saved state | Every request in the example table works live and plays; devices can be added, reordered, bypassed, removed and patched in the rack |
| Fri Dec 18 | Streaming polish, transport and replay, pluginval, host tests in Audacity, Ardour and one commercial DAW, CI on three platforms, signed macOS binary | pluginval passes at strictness 10; the host matrix is filled in |
| Sat Dec 19 | README and install guide, record the six replays, record and edit the video, publish the post, submit the build | Submission accepted on the page with the post live |
| Sun Dec 20 | Respond to review, fix anything a fresh-machine install turns up, final edits before entries close | A clean install on a second machine in under five minutes |

A change to the repository link or the demo after submission needs a new public post and another review, so the repository name and the video are final before the December 19 submission.

## Testing and quality bar

Every claim in the README is backed by a test that runs in CI, and a tool that was skipped is reported as skipped.

| Area | Test | Pass mark |
| --- | --- | --- |
| Language | Fixture runner over `spec/fixtures/1.0/` | 59 of 59 |
| Streaming robustness | Each fixture fed one character at a time | No crash, no exception, final tree equals the one-shot parse |
| Stable identity | A form streamed in while a test types into a field | Focus, caret and text unchanged after 1,000 re-parses |
| Components | One snapshot image per component and state | 82 of 82 match their recorded image |
| Binding | For every parameter: set the state variable and read the parameter; set the parameter and read the state variable | Values agree in both directions |
| DSP correctness | Measured sweeps: filter response, envelope times, swing timing in samples, loudness against reference files | Within the tolerances written in `dsp-spec.md` |
| Real-time safety | Clang RealtimeSanitizer on `processBlock`, plus address, undefined-behaviour and thread sanitizers | No violations |
| Plugin validity | pluginval on VST3 and AU; `auval` on AU; the VST3 validator | pluginval strictness 10 |
| Hosts | Standalone, Audacity (effect), Ardour, one commercial DAW | Loads, plays, automates, saves and restores the panel |
| Install | Fresh machine, README only | Running in under five minutes |

### Working rules for building with a coding agent

These follow [DSP for Vibecoders](https://github.com/georgi/dsp-for-vibecoders), an engineering manual on building real-time audio with coding agents. Its argument is that agents produce plausible but wrong DSP unless a person owns the spec and the tests.

- `docs/dsp-spec.md` states signal flow, headroom, latency and bypass behaviour before any DSP code is written, and is not edited to make a test pass.
- The agent does not change test thresholds or write its own test audio. The OpenUI fixtures are vendored and read-only.
- A pass or fail is accepted only with measured output: fixture counts, sweep numbers, sanitizer logs.
- DSP lives in `dsp_core/` with no GUI dependency, behind a thin plugin shell.

## Submission checklist

- [ ] Public repository under AGPLv3 with a README that leads with the renderer
- [ ] Install steps: download-and-run for the signed binary, and two CMake commands for a source build
- [ ] Working example: Sixteen in Standalone, VST3 and AU, with replay mode on by default
- [ ] Fixture report showing 59 of 59 and the gallery showing 82 of 82, both linked from the README
- [ ] `openui-spec.json` exported and committed
- [ ] Demo video of about one minute on YouTube or Loom
- [ ] Build saved on burnthechat.com with name, one-line description, Renderer track, repository link and video
- [ ] Public post on X or LinkedIn tagging OpenUI with the project link, left live through judging
- [ ] Sample licences listed in `samples/`
- [ ] Third-party notices for JUCE and the VST3 SDK

## Risks and open questions

### Risks

| Risk | Effect | Response |
| --- | --- | --- |
| The C++ parser falls short of full conformance | Spec coverage is a third of the score | Fixtures are the first three days of the plan and gate everything after |
| Charts and Markdown take longer than a day | Coverage below 82 | They are drawn with one shared plotting core; snapshot tests show exactly what is missing |
| Judges read the entry as an app and move it to another track | Competes outside the Renderer prize | Title, README and video name the renderer first; Sixteen is labelled the example |
| A similar entry appears before December 20 | Less distinct | Check the leaderboard daily; the audio binding and conformance numbers are the differentiators |
| VST3 behaviour in Audacity is inconsistent across plugins | The open-source host shot fails | Host test on December 18; Ardour is the open-source fallback |
| The model writes variable names that match no parameter | A generated control does nothing | The prompt lists valid IDs; unbound variables are flagged in diagnostics; the demo runs from recorded responses |
| Clicks or dropouts when modules switch | The demo sounds broken | Crossfaded swaps, smoothed parameters, RealtimeSanitizer in CI |

### Open questions

- Which component set do judges score against: the 82-component library or the reworked one in the open pull request? Ask on the OpenUI Discord.
- What do the six Renderer entries with unclear names target? Open each on the leaderboard.
- What is the exact OpenUI Lang syntax for an action that runs a tool? Confirm in the language spec before building R6 and R7.
- The JUCE 8 commercial terms restrict software that generates software containing JUCE. This project uses the AGPLv3 route and generates interfaces at run time, not new programs; confirm that reading against [JUCE's licence file](https://github.com/juce-framework/JUCE).
- The December 8, 1988 release date comes from the manufacturer's anniversary post. Verify it against a second source before it goes in the video.
