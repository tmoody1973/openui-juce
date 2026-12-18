# openui_juce

> The OpenUI renderer for JUCE. Streams model-written interfaces into native JUCE controls, inside standalone apps and VST3/AU plugins. No web view.

An entry in **Burn The Chat**, the OpenUI Buildathon, Renderer track. Entries close December 20, 2026.

**Status: in progress (December 12, 2026).** Milestone 4 of 10. The language core is complete; the component library is being built. Numbers below come from the test suite, not estimates.

## What it is

[OpenUI Lang](https://github.com/thesysdev/openui) is a small language a model writes to describe an interface: `name = Component(args)`, one statement per line, streamed as the model types. A renderer turns that text into real controls.

`openui_juce` is a renderer for [JUCE](https://juce.com), the C++ framework behind most audio plugins. As each line arrives, it builds or updates a native JUCE control: a `Slider`, a `TableListBox`, a `TextEditor`. Nothing runs in a browser.

Three parts live in this repository:

1. **`openui_juce`** (the entry): a JUCE module that parses, evaluates and renders OpenUI Lang. C++20, no dependency beyond JUCE.
2. **OpenUI Gallery**: a desktop app that streams every component sample and every conformance fixture through the renderer at an adjustable speed.
3. **Sixteen** (the working example, in progress): an instrument with one request field and an empty panel. You ask for pads, a synth or an effect; the panel streams in, and every generated knob drives a real plugin parameter that a DAW can record and automate.

## Why OpenUI for instrument interfaces

An instrument's interface has two jobs: look like what you asked for, and stay safe to play. OpenUI splits them. The model writes the layout, in a few dozen short lines. The renderer and the audio engine supply every control and every sound, built and tested before any model touches them. The model picks and arranges controls; it never writes them.

What that gives a musician or producer:

- **The panel appears while you watch.** Each line of OpenUI Lang is a complete statement, so a pad or knob appears the moment its line arrives, not after the whole reply.
- **Asking again edits; it does not rebuild.** A follow-up request ("add swing") merges into the panel by statement name. Every control keeps its value, position and focus (measured: 1,000+ re-parses, see Status).
- **A bad reply cannot break the panel.** The worst a model can do is a poor layout: a malformed reply renders what is valid and drops the rest (requirement R9, measured by the error fixtures and the prefix-stream test). The sound side follows the same rule (Sixteen, in progress): the model only arranges controls for parameters the plugin declared at load, and no model-written code runs on the audio thread.
- **Your DAW sees ordinary parameters** (Sixteen, in progress). Every parameter is declared when the plugin loads. A control bound to `$pad3_cutoff` moves the real `pad3_cutoff` parameter, so automation, presets and saved projects always point at the right knob.
- **Range comes from combination.** A fixed set of tested devices (drum pads, synths, effects) can be chained and patched into far more sounds than the slot count suggests, the way a modular rig makes thousands of patches from a few dozen circuits.

## Status

| Area | Result | How it is measured |
| --- | --- | --- |
| OpenUI Lang 1.0 conformance | **59 of 59** program fixtures, **12 of 12** replay fixtures | `ctest --preset dev -R fixtures -V` over the vendored fixtures in `spec/fixtures/1.0/` |
| Streaming robustness | every fixture fed one character at a time: no crash, final result equals the one-shot parse | `ctest --preset dev -R prefix_stream` |
| Stable identity | one live control per statement name; focus, caret and typed text survive 1,000+ re-parses | `render_tests`, groups "Forms" and "Container stillness" |
| Standard components | **82 of 82** built and reviewed | `render_tests --test "Gallery sweep"` |
| Component snapshots | **82 components in 50 pictures per theme** (light, dark, high contrast); some components are checked inside another's picture | `ctest --preset snapshots` (macOS), see `tests/snapshots/README.md` |
| Readability | every text in every built sample measured against what is painted behind it, WCAG 4.5:1 | `render_tests --test "Contrast"` |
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

### Run the gallery

```bash
open "build/dev/apps/gallery/OpenUIGallery_artefacts/Debug/OpenUI Gallery.app"
```

Pick a sample on the left. The top slider sets characters per second, so you can watch a panel assemble itself as the text streams in. **Open .oui...** loads your own OpenUI Lang file.

### Sixteen

<img src="apps/sixteen/brand/sixteen-lockup.svg" alt="Sixteen: a four by four pad grid with one pad lit orange, beside the word Sixteen" width="360">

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
    gallery/             OpenUI Gallery and its component samples (samples/*.oui)
    sixteen/             the example instrument and effect plugins
  spec/                  vendored OpenUI Lang 1.0 spec and conformance fixtures (read-only)
  tests/                 fixture runner, prefix-stream test, render tests
  docs/                  product requirements, DSP spec, plans, decision records
```

## Adding your own components

The component library uses the same registration API any host app can use: a name, an argument schema, and a factory that returns a `juce::Component`. Sixteen's audio controls (pads, knobs, meters, a keyboard) will be registered this way, which is the proof that a JUCE plugin developer can give their own plugin a generated interface.

Instruments are one use. Anything built with JUCE can register its own controls and its own engine behind them: a lighting desk, a guitar-pedal designer, a mixing console, a lab instrument. The registered library is described in `openui-spec.json`, which a backend turns into the model's instructions with `@openuidev/lang-core`, so a model can use a new control as soon as it is registered.

## Design decisions

Each decision a reasonable person could have made differently is written up in `docs/decisions/`, with the options, the cost of each, and what we gave up. Start with `001-juce-9.md`.

## Demo

Video: to be added before submission.

## License

GNU AGPLv3. JUCE is dual-licensed under the AGPLv3 and a commercial licence; using JUCE in closed-source software may require a commercial JUCE licence (see JUCE's `LICENSE.md`). The vendored OpenUI spec keeps its own licence, in `spec/LICENSE.upstream`.

You are free to build on `openui_juce`. Under the AGPLv3, a tool you distribute or offer over a network that is built on it must also publish its source under the same licence. A closed-source product needs a commercial JUCE licence and separate permission from the author.

Built by Tarik Moody.
