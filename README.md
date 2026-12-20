# openui_juce

A JUCE module that renders streamed OpenUI Lang as native JUCE controls, while the reply is still arriving. No web view.

[![CI](https://github.com/tmoody1973/openui-juce/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/tmoody1973/openui-juce/actions/workflows/ci.yml)
[![Licence: AGPL v3](https://img.shields.io/badge/licence-AGPL%20v3-blue.svg)](LICENSE)

**Demo video: [YouTube](https://youtu.be/t1Im6go8K2A) · Project page: [openui-juce.vercel.app](https://openui-juce.vercel.app)**

An entry in Burn The Chat, the OpenUI Buildathon, Renderer track. The renderer is the entry. Sixteen, an instrument
built on it, is the working example that proves it.

## What it is

[OpenUI Lang](https://github.com/thesysdev/openui) is a small language a model writes to describe an interface: one
statement per line, `name = Component(args)`, streamed as the model types. A renderer turns that text into controls.

`openui_juce` is a renderer for [JUCE](https://juce.com), the C++ framework most audio plugins are built with. As each
statement arrives it builds or updates a real JUCE component: a `juce::Slider`, a `juce::TableListBox`, a
`juce::TextEditor`. Nothing runs in a browser. C++20, and no dependency beyond JUCE.

This reply, from [`examples/hello-openui`](examples/hello-openui/):

```
root = Stack([card])
card = Card([header, body], "sunk")
header = CardHeader("Hello, OpenUI", "A recorded reply, streamed into native JUCE controls")
body = Stack([volume, readout, gauge, buttons], "column", "m")
$volume = [40]
volume = Slider("volume", "continuous", 0, 100, 1, [40], "Volume", {}, $volume)
readout = TextContent("Volume is " + $volume[0])
gauge = Gauge($volume[0], 100, "Volume")
buttons = Buttons([reset])
reset = Button("Reset", @Reset($volume), "secondary")
```

becomes a card with a heading, a JUCE slider, a line of text and a gauge that follow the slider, and a Reset button.
`root` names `card` before `card` exists; the card appears as soon as its line arrives. `Gauge` is not a standard
component: the example registers it itself, through the same API the standard library uses.

[![Demo video: text streams in as native JUCE controls, then Sixteen is played live](https://openui-juce.vercel.app/assets/og.jpg)](https://youtu.be/t1Im6go8K2A)

Watch the 72-second demo [on YouTube](https://youtu.be/t1Im6go8K2A) or on the [project page](https://openui-juce.vercel.app). Its soundtrack was played live in Sixteen.

## Status, measured

Every number below comes from a command in this repository. CI runs the test programs on every push; the badge above
shows the latest result.

| Area | Result | How it is measured |
| --- | --- | --- |
| OpenUI Lang 1.0 conformance | **59 of 59** program fixtures (actions 10, editing 5, entry 7, errors 12, evaluation 9, grammar 7, state 5, streaming 4); **12 of 12** replay fixtures | `fixture_runner --require 59` over the vendored fixtures in `spec/fixtures/1.0/` |
| Streaming robustness | every fixture fed one character at a time: no crash, and the final result equals the one-shot parse | ctest `prefix_stream` |
| Standard components | **82 of 82** in the library and in the exported `openui-spec.json`; **82 of 82** have a real JUCE factory | ctest `lang_tests` and `spec_export_tests`; `render_tests` test "factoryCount" logs `factories: 82 of 82` |
| Component snapshots | 82 baselines in each of three themes (light, dark, high contrast), 246 in all | `ctest --preset snapshots` (macOS; opens windows) |
| Stable identity | a table page, a cell being typed in and a background tab survive 1,000 re-parses | `render_tests`, "Container stillness" |
| ctest tests | 80 tests, none failed; 2 of them skipped (they need the EBU loudness reference set, which is not in the repository) | `ctest --preset dev -E "render_tests\|snapshots"`, December 19, 2026 |
| Plugin validity | pluginval 1.0.4 at strictness 10 passed on Sixteen and Sixteen FX, as VST3 and as AU (25 test groups each); `auval` passed on both AUs | run by hand on macOS, December 19, 2026 |
| Platforms | macOS: signed, notarised download. Linux and Windows: CI builds seven test programs (`lang_tests`, `fixture_runner`, `render_tests`, `openui_audio_tests`, `dsp_tests`, `transport_tests`, `spec_export_tests`) and runs all but `render_tests`, whose layout checks are calibrated on macOS system fonts; Sixteen's and the example's test programs, `dsp_alloc` and `dsp_render` are built and run on macOS only; no download | `.github/workflows/ci.yml` |

`render_tests` and the snapshots open real windows, so the 80 above leave them out; CI runs `render_tests` on macOS.

## Install

### Download (macOS)

Get the `.dmg` from the [latest release](https://github.com/tmoody1973/openui-juce/releases/latest). It is signed with
a Developer ID and notarised by Apple, so it opens without a Gatekeeper warning. The apps and plugins are universal
(Apple Silicon and Intel) and run on macOS 12 or later.

Inside:

| Item | What it is | Where it goes |
| --- | --- | --- |
| `Sixteen.app` | the instrument, as a standalone app | Applications |
| `Sixteen FX.app` | the effect version, as a standalone app | Applications |
| `OpenUI Gallery.app` | streams every conformance fixture and every component through the renderer | Applications |
| `Plugins/Sixteen.vst3`, `Plugins/Sixteen FX.vst3` | VST3 plugins | `~/Library/Audio/Plug-Ins/VST3` |
| `Plugins/Sixteen.component`, `Plugins/Sixteen FX.component` | Audio Unit plugins | `~/Library/Audio/Plug-Ins/Components` |

Sixteen starts in Replay mode, which needs no key and no network. See [docs/install.md](docs/install.md) for details.

### Build from source (macOS)

You need CMake 3.22 or later, Ninja, and the Xcode command line tools. CMake fetches JUCE 9.0.7 itself.

```bash
git clone https://github.com/tmoody1973/openui-juce.git
cd openui-juce
cmake --preset dev
cmake --build --preset dev
ctest --preset dev -E render_tests          # the headless test programs
open "build/dev/apps/gallery/OpenUIGallery_artefacts/Debug/OpenUI Gallery.app"
```

Sixteen builds to `build/dev/apps/sixteen/Sixteen_artefacts/Debug/` (Standalone, VST3, AU). For Linux and Windows, and
for the optional DSP measurement tests, see [docs/install.md](docs/install.md).

## Use it in your own JUCE app

Add the module to your CMake project and link it:

```cmake
juce_add_module(path/to/openui-juce/modules/openui_juce)
target_link_libraries(YourApp PRIVATE openui_juce juce::juce_gui_basics)
# No web view or curl: without these, JUCE on Linux also needs the webkit2gtk and libcurl development packages.
target_compile_definitions(YourApp PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
```

[`examples/hello-openui`](examples/hello-openui/) is the whole thing in one file of 74 lines. The full walkthrough, from a
live model to binding your plugin's parameters, is the [developer guide](docs/developer-guide.md). The calls that matter:

1. `render::registerStandardComponents (registry)` fills a `ComponentRegistry` with the 82 standard components.
2. `render::Panel panel { registry, {}, tools }` is the `juce::Component` you put on screen. It owns the parser, the
   state store and the live controls. `tools` answers the program's `Query` and `Mutation` calls.
3. Feed it text with `panel.push (chunk)` and finish with `panel.end()`. `render::ReplayPlayer` does this from a
   recorded reply; for a live model, wire a `transport::StreamClient`'s text and done events to the same two calls.

To add a control of your own, register a name, a JSON schema for its arguments and a factory that returns a
`juce::Component`. [docs/custom-components.md](docs/custom-components.md) walks through `Gauge` line by line, and a test
checks that the page quotes the compiled code exactly. Your component then appears in the `openui-spec.json` you
export, which a backend turns into the model's system prompt.

Everything in the module runs on the message thread except the network reads and web image fetches, which hand their
results back to it. Themes (light, dark, high contrast) switch at run time with `Panel::setTheme`.

## How streaming works

```mermaid
flowchart TD
    IN["StreamClient, network thread<br/>or ReplayPlayer, a recorded reply"] -- "text chunks" --> SP["StreamParser<br/>accepts any prefix"]
    SP --> EV["Evaluator + Store<br/>$variables, actions, merge by name"]
    EV --> RC["Reconciler<br/>one live component per name"]
    RC --> UI["Native JUCE controls<br/>Slider, TableListBox, TextEditor"]
    REG["ComponentRegistry<br/>82 standard + your own"] -.-> RC
    TP["ToolProvider<br/>Query and Mutation"] <-.-> EV
    UI -. "typing, dragging" .-> EV
```

1. **Chunks arrive on the network thread.** `StreamClient` reads server-sent events (a stream of small text messages
   over one HTTP response) and hands each piece of text to the message thread. It never touches a control.
2. **The parser accepts any prefix.** A statement cut off halfway, even inside a string, is held back, not rejected
   (R4). The `prefix_stream` test checks this on every fixture, one character at a time.
3. **Forward references resolve late.** A statement may name one that has not arrived yet; it fills in when the later
   statement lands (R3).
4. **One live component per statement name.** The reconciler matches each name to the control it built last time and
   calls `update` with the new properties. It never rebuilds, so focus, the caret, typed text and a slider's position
   survive while the rest of the panel streams in around them (R10).
5. **Follow-up replies merge by statement name.** A second request sends only the statements it changes; the panel is
   edited in place, and every control it did not mention keeps its value (R8).

A malformed reply renders what is valid and drops the rest, with diagnostics the host can read (R9).

## Sixteen, the example instrument

Sixteen is an instrument with one request field and an empty panel. You type a request ("give me sixteen pads with a
drum kit"), and a rack of devices streams in: drum pads, synths, effects. Every control the model writes drives real
audio, and the host sees ordinary plugin parameters it can automate and save. It builds as an instrument (`Sixteen`)
and an effect (`Sixteen FX`), each as Standalone, VST3 and AU. MIDI notes 36 to 51 play the pads, and in the standalone
app the keys `z x c v`, `a s d f`, `q w e r` and `1 2 3 4` do too.

**The binding rule.** A state variable named after a parameter is bound to it. `$pad3_cutoff` is the parameter
`pad3_cutoff`, so a slider whose value is `$pad3_cutoff` moves pad 3's filter, and host automation moves the slider
back. Range, unit and skew come from the parameter, not from the model. All 298 parameters are declared when the plugin
loads; the model turns on devices that already exist and arranges controls for them. It never creates a parameter and
never writes sound code.

```mermaid
flowchart LR
    K["Knob bound to<br/>$synth1_attack"] <--> ST["Store<br/>message thread"]
    ST <--> PB["ParameterBridge"]
    PB <--> P["Plugin parameter<br/>synth1_attack"]
    P -- "atomic read" --> AU["Audio thread<br/>processBlock"]
    H["Host automation<br/>and presets"] --> P
```

The bridge wraps each change in a begin and end gesture, so hosts record it as automation. The audio thread only reads
atomics; it never touches the parser, the store or a component.

**What to ask:** [docs/what-to-ask.md](docs/what-to-ask.md) covers both modes.

**Replay mode** streams real recorded replies at the pace they first arrived: no key, no network. The empty panel lists
the requests as suggestions. A typed request must match a recording's wording (case does not matter; punctuation
does). They build on each other, so play them in this order:

1. Give me sixteen pads with a drum kit
2. Add swing and a filter on every pad
3. Turn on 1988 mode
4. Show me every sample with its tempo and key
5. A bass synth, two detuned oscillators, slow attack.
6. Three-band EQ, a compressor and an output meter
7. Is this ready for broadcast?
8. Add a bass synth and a delay after it,
9. Move the delay before the synth's filter
10. Bypass the delay
11. Remove the synth
12. Add reverb to the drums
13. Remove Bass 2

Request 11 is kept because the model asks which synth to remove rather than guessing. What each recording does is in
[recordings/README.md](recordings/README.md).

**Live mode** sends your own request to a model. Click **Key** in the status strip and paste your Anthropic API key,
then click Save. Live mode is available at once, in the app and in the plugins, with no restart. Sixteen shows only the
key's last four characters. It keeps the key in one file, `~/Library/Sixteen/api-key` on macOS
(`%APPDATA%\Sixteen\api-key` on Windows, `~/.config/Sixteen/api-key` on Linux). On macOS and Linux only your account
can read that file. The app and the plugins share it. Remove deletes it.

Advanced: Sixteen also reads these environment variables at start-up. A key set here wins over the saved one.

| Variable | Meaning | Default |
| --- | --- | --- |
| `SIXTEEN_API_KEY` | the key, sent only in the request header | unset: the key saved with Key |
| `SIXTEEN_ENDPOINT` | base URL of an OpenAI-compatible API; Sixteen posts to `<base>/chat/completions` | unset: Anthropic's Messages API |
| `SIXTEEN_MODEL` | model name | `claude-sonnet-5-5` |

Apps opened from the Finder, and plugins inside a host, do not see variables set in a shell, so the variables only reach
Sixteen when you start it (or your host) from Terminal.

### Use your own AI

Sixteen works with a local server that offers the OpenAI chat-completions API with streaming. Point
`SIXTEEN_ENDPOINT` at its base URL (for example `http://localhost:8080/v1`) and set `SIXTEEN_MODEL` to a model it
serves. A key is currently required even for a local server: save any non-empty text with Key, or set `SIXTEEN_API_KEY`
to it, if your server ignores it. The OpenAI format is tested against a loopback server in `transport_tests`; no particular local server
product has been tried. The recordings were made with Claude, and other models have not been measured against the
nine requests.

## Project layout

```
openui-juce/
  modules/openui_juce/     the entry: a JUCE module
    lang/                  tokenizer, parser, evaluator, state store (juce_core only; a test enforces it)
    render/                component registry, reconciler, Panel
    components/            the 82 standard components, charts and Markdown included
    theme/                 light, dark and high-contrast themes
    transport/             streaming client (server-sent events) and replay
  modules/openui_audio/    binds $variables to plugin parameters; Sixteen's audio components
  dsp_core/                voices, effects, sequencer, loudness (no JUCE GUI code)
  apps/sixteen/            the example instrument and effect
  apps/gallery/            OpenUI Gallery: every fixture and component, streamed
  examples/hello-openui/   the smallest app that uses the module
  spec/                    vendored OpenUI Lang 1.0 spec and fixtures (read-only)
  recordings/              the recorded replies Replay mode plays
  tests/                   fixture runner, prefix-stream test, render, DSP and plugin tests
```

| Thread | Owns | Never does |
| --- | --- | --- |
| Network | the streaming connection | touch controls or audio |
| Message | parser, evaluator, state store, every control, the parameter bridge | block on the network or on file loading |
| Loader | decoding samples, preparing effects | touch controls |
| Audio | `processBlock` | allocate, lock, log, or read anything but atomics and lock-free queues |

**Design decisions.** Each choice a reasonable person could have made differently is written up in
[docs/decisions/](docs/decisions/), with the options, what each cost, and what we gave up.

**Parameter IDs are only ever added, never renamed**, so saved projects and host automation keep pointing at the right
control. `dsp_tests` checks every one of the 298 IDs against a fixed table.

## Licence

GNU AGPLv3 ([LICENSE](LICENSE)). JUCE is dual-licensed under the AGPLv3 and a commercial licence; using JUCE in
closed-source software may require a commercial JUCE licence (see JUCE's `LICENSE.md`). The vendored OpenUI spec keeps
its own licence, in `spec/LICENSE.upstream`; the other vendored files keep theirs, listed under `vendor/`. Sixteen's
factory sounds were synthesized for this project ([samples/factory/LICENSE.md](samples/factory/LICENSE.md)).

You are free to build on `openui_juce`. Under the AGPLv3, a tool you distribute or offer over a network that is built on
it must also publish its source under the same licence. A closed-source product needs a commercial JUCE licence and
separate permission from the author.

Built by Tarik Moody.
