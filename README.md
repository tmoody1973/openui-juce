# openui_juce

> The OpenUI renderer for JUCE. Streams model-written interfaces into native JUCE controls, inside standalone apps and VST3/AU plugins. No web view.

An entry in **Burn The Chat**, the OpenUI Buildathon, Renderer track. Entries close December 20, 2026.

**Status: in progress (December 12, 2026).** This branch holds Milestones 0 to 3 of 10: the language core is complete and the renderer core renders forms, text and layout. Milestone 4 (tables, lists, cards and the component gallery) is in progress and not yet merged. Numbers below come from the test suite, not estimates.

## What it is

[OpenUI Lang](https://github.com/thesysdev/openui) is a small language a model writes to describe an interface: `name = Component(args)`, one statement per line, streamed as the model types. A renderer turns that text into real controls.

`openui_juce` is a renderer for [JUCE](https://juce.com), the C++ framework behind most audio plugins. As each line arrives, it builds or updates a native JUCE control: a `Slider`, a `TableListBox`, a `TextEditor`. Nothing runs in a browser.

Three parts live in this repository:

1. **`openui_juce`** (the entry): a JUCE module that parses, evaluates and renders OpenUI Lang. C++20, no dependency beyond JUCE.
2. **OpenUI Preview**: a small desktop app that streams a sample form through the renderer. A full gallery of every component and fixture arrives with Milestone 4.
3. **Sixteen** (the working example, in progress): an instrument with one request field and an empty panel. You ask for pads, a synth or an effect; the panel streams in, and every generated knob drives a real plugin parameter that a DAW can record and automate.

## Status

| Area | Result | How it is measured |
| --- | --- | --- |
| OpenUI Lang 1.0 conformance | **59 of 59** program fixtures, **12 of 12** replay fixtures | `ctest --preset dev -R fixtures -V` over the vendored fixtures in `spec/fixtures/1.0/` |
| Streaming robustness | every fixture fed one character at a time: no crash, final result equals the one-shot parse | `ctest --preset dev -R prefix_stream` |
| Stable identity | one live control per statement name; focus, caret and typed text survive 1,000+ re-parses | `render_tests`, groups "Forms" and "Stillness" |
| Standard components | **27 of 82** built and reviewed (layout, text, buttons, form controls); Milestones 4 and 5 cover the rest. All 82 signatures already match the vendored spec | built: `standardComponent (...)` registrations in `modules/openui_juce/components/`; signatures: `render_tests --test "Registry"` |
| Sixteen audio engine | not started (Milestone 6) | |
| Windows and Linux builds | not yet built (Milestone 8) | |

## Quick start (macOS)

### Prerequisites

- macOS with Xcode command-line tools
- CMake 3.22 or newer
- Ninja

```bash
brew install cmake ninja
```

JUCE 9.0.7 is fetched by CMake on the first configure, so that step needs a network connection.

### Build

```bash
git clone https://github.com/tmoody1973/openui-juce.git
cd openui-juce
cmake --preset dev
cmake --build --preset dev
```

### Test

```bash
ctest --preset dev
```

Seven test groups run: `spec_integrity`, `vendor_integrity`, `lang_gui_free`, `lang_tests`, `fixtures`, `prefix_stream`, `render_tests`. `render_tests` opens test windows briefly; that is expected.

### Run the preview

```bash
open "build/dev/apps/preview/OpenUIPreview_artefacts/Debug/OpenUI Preview.app"
```

It streams a sample form (name, email, a volume slider, checkboxes and a plan choice) into a native JUCE panel. Try typing in a field while it streams.

### Sixteen

Sixteen builds as two plugins, because hosts list instruments and effects separately:

| Target | Kind | Formats |
| --- | --- | --- |
| `Sixteen` | instrument (takes MIDI) | AU, VST3, Standalone |
| `SixteenFX` | effect | AU, VST3, Standalone |

Build output is under `build/dev/apps/sixteen/`. Today it is a shell: it loads, but makes no sound until the audio engine lands.

## How it works

Text arrives a few characters at a time. For each chunk:

1. The **parser** reads whatever statements are complete so far. A half-written line, even one cut off inside a string, is held back rather than rejected.
2. The **evaluator** works out each statement's value, resolving references to statements that have not arrived yet once they do, and reading `$variables` from a reactive state store.
3. The **reconciler** matches each statement name to the control it built last time and updates that control's properties in place. It never rebuilds a control, so a field you are typing in keeps its text, caret and focus while the rest of the panel streams in around it.
4. **Actions and tool calls** (`Query`, `Mutation`) go to a tool provider the host app supplies. Sixteen's provider will connect them to its audio engine.

A follow-up response merges by statement name, so a second request edits the panel instead of replacing it.

### Binding to audio (Sixteen, in progress)

A state variable named after a plugin parameter is bound to it. `$pad3_cutoff` is pad 3's filter cutoff, so a `Slider` whose value is `$pad3_cutoff` moves that filter, and host automation moves the slider back. The model never creates parameters; hosts need the full list fixed when the plugin loads. It turns on modules that already exist and generates the controls for them.

### Threads

| Thread | Owns | Never does |
| --- | --- | --- |
| Network | the streaming connection | touch controls or audio |
| Message | parser, evaluator, state store, all controls | block on network or file loading |
| Loader | decoding samples and images | touch controls |
| Audio | `processBlock` | allocate, lock, log, or read anything but atomics and lock-free queues |

## Project structure

```
openui-juce/
  modules/openui_juce/   the renderer (a JUCE module)
    lang/                tokenizer, parser, evaluator, state store (no GUI code; enforced by a test)
    render/              component registry, reconciler, panel
    components/          the standard component library
  apps/
    preview/             OpenUI Preview, a sample form streamed through the renderer
    sixteen/             the example instrument and effect plugins
  spec/                  vendored OpenUI Lang 1.0 spec and conformance fixtures (read-only)
  tests/                 fixture runner, prefix-stream test, render tests
  docs/                  product requirements, DSP spec, plans, decision records
```

## Adding your own components

The component library uses the same registration API any host app can use: a name, an argument schema, and a factory that returns a `juce::Component`. Sixteen's audio controls (pads, knobs, meters, a keyboard) will be registered this way, which is the proof that a JUCE plugin developer can give their own plugin a generated interface.

## Design decisions

Each decision a reasonable person could have made differently is written up in `docs/decisions/`, with the options, the cost of each, and what we gave up. Start with `001-juce-9.md`.

## Demo

Video: to be added before submission.

## License

GNU AGPLv3. JUCE is dual-licensed under the AGPLv3 and a commercial licence; using JUCE in closed-source software may require a commercial JUCE licence (see JUCE's `LICENSE.md`). The vendored OpenUI spec keeps its own licence, in `spec/LICENSE.upstream`.

Built by Tarik Moody.
