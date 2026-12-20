# Developer guide: openui_juce in your own JUCE app or plugin

This guide takes you from an empty JUCE project to a panel a model writes, streamed live, bound to your plugin's
parameters. Each step names the real types and calls. The complete, compiling reference is
[`examples/hello-openui`](../examples/hello-openui/) (one file, 74 lines), and Sixteen (`apps/sixteen`) uses every step.

Two modules, both C++20, no dependency beyond JUCE:

| Module | What it gives you |
| --- | --- |
| `openui_juce` | the OpenUI Lang parser, evaluator and state store, the 82 standard components as JUCE controls, the streaming client, replay, themes |
| `openui_audio` | `ParameterBridge`, which binds generated controls to an `AudioProcessor`'s parameters, plus audio components (Knob, Meter, Pads, Keyboard, Scope, Spectrum, Waveform and more) |

## 1. Add it to your build

```cmake
juce_add_module(path/to/openui-juce/modules/openui_juce)
juce_add_module(path/to/openui-juce/modules/openui_audio)   # plugins only
target_link_libraries(YourTarget PRIVATE openui_juce openui_audio juce::juce_gui_basics)
# No web view or curl: without these, JUCE on Linux also needs the webkit2gtk and libcurl development packages.
target_compile_definitions(YourTarget PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
```

Include `<openui_juce/openui_juce.h>` (and `<openui_audio/openui_audio.h>` for the bridge).

## 2. Put a panel on screen

Three objects, declared in this order so each exists before the next needs it:

```cpp
render::ComponentRegistry registry = makeRegistry();   // registerStandardComponents (registry) inside
MyTools tools;                                         // a lang::ToolProvider, step 4
render::Panel panel { registry, {}, tools };           // a juce::Component: addAndMakeVisible (panel)
```

- `render::registerStandardComponents (registry)` fills the registry with the 82 standard components.
- `render::Panel` owns the parser, the state store and the live controls. The registry and the tools must outlive it.
- Feed it text: `panel.push (chunk)` as text arrives, `panel.end()` when the reply is complete. A chunk may stop
  anywhere, even inside a string. Controls appear at the next display frame, one live component per statement name.

To play a recorded reply with no network, as the example does:

```cpp
render::ReplayPlayer replay { [this] (const juce::String& t) { panel.push (t); }, [this] { panel.end(); } };
replay.play (replyText, 90.0);   // characters per second
```

## 3. Stream from a live model

`transport::StreamClient` streams one reply at a time from Anthropic's Messages API or any OpenAI-compatible
`/chat/completions` endpoint. It reads on its own thread and hands every event to the message thread through a
function you supply:

```cpp
juce::String whyNot;
auto config = transport::configFromEnvironment (whyNot);   // SIXTEEN_API_KEY, SIXTEEN_MODEL, SIXTEEN_ENDPOINT
// or fill a transport::TransportConfig yourself: { Format::claude or Format::openAi, endpoint, model, key }
if (! config)  { showError (whyNot); return; }   // no key found

transport::StreamClient client { *config,
    { [this] (const juce::String& text) { panel.push (text); },     // onText
      [this] { panel.end(); },                                    // onDone
      [this] (const juce::String& plain) { showError (plain); } },  // onError: safe to show, never contains the key
    [] (auto f) { juce::MessageManager::callAsync (std::move (f)); } };

client.send (systemPrompt, "Give me a filter with cutoff and resonance");
```

**The system prompt comes from your registry.** `lang::generateSystemPrompt (registry.librarySpec(), options)` returns,
byte for byte, what OpenUI's reference `generateSystemPrompt` in `@openuidev/lang-core` 1.3.0 returns for the same
library, so you need no JavaScript backend. Options: `preamble`, `tools`, `toolCalls`, `bindings`,
`builtinFunctions`, `editMode`, `inlineMode`, `additionalRules`. The exported library (`openui-spec.json` in this
repository) is `registry.librarySpec()` written as JSON, for a backend that prefers to build the prompt itself.

**Follow-up requests edit in place.** With `editMode` on, the model sends only the statements it changes. Stream that
reply with `panel.beginPatch()`, `panel.pushPatch (text)`, `panel.endPatch()`: every control it does not mention keeps
its value.

## 4. Give the model tools

`Query` and `Mutation` calls in a program go to your `lang::ToolProvider`:

```cpp
struct MyTools final : lang::ToolProvider
{
    juce::StringArray toolNames() const override  { return { "list_presets" }; }
    void call (const juce::String& tool, const juce::var& args, std::function<void (lang::ToolResult)> done) override
    {
        if (tool == "list_presets")  { done ({ true, presetsAsVar(), {}, {} }); return; }
        done ({ false, {}, "tool-not-found", "No tool named " + tool });
    }
};
```

`done` may be called at once or later, on the message thread. Until it is, the program shows its declared defaults.
Describe your tools to the model with the `tools` and `toolCalls` prompt options.

## 5. Bind controls to your plugin's parameters

This is what makes a generated panel a plugin editor. In your editor, after the Panel and with the processor alive:

```cpp
openui::audio::ParameterBridge bridge { processor, panel };   // declare after `panel`, so it is destroyed first
```

- **The rule:** every `juce::RangedAudioParameter` whose ID is a legal variable name is bound to the `$variable` of the
  same name. A Slider whose value is `$cutoff` moves the parameter `cutoff`. Nothing else is needed in the program.
- **Both ways:** a drag becomes a host gesture (begin, move, end), so hosts record automation. Automation, presets and
  the host's own editor move the control back. Range, unit and skew come from the parameter, not from the model.
- **Read-only values** such as meters: `bridge.addReadOnly ({ "meter_peak" })`, then `bridge.publish ("meter_peak", v)`
  from the message thread. Publish changed values together with the vector overload for one evaluation.
- **Fixed parameter list:** hosts need every parameter at load. Declare them all up front; the model arranges controls
  for parameters that exist and never creates one. Sixteen declares 298.

## 6. Save and restore

The program is text. Store `panel.runtime().programText()` in your plugin state next to the parameter values, push it
again on load, and the panel comes back with no model call. `panel.applyPersisted (saved)` restores saved
`$variable` values (an object of `"$name": value` pairs) over the program's defaults. Bound parameters restore through
the host as usual.

## 7. Your own components

Register a name, a JSON schema for its arguments and a factory that returns a `juce::Component`.
[custom-components.md](custom-components.md) walks through `Gauge` line by line; a test checks that the page quotes the
compiled code exactly. Your component then appears in `registry.librarySpec()`, so the system prompt teaches the model
to use it. `openui_audio` registers its components the same way (`registerKnob`, `registerMeter`, `registerScope`, ...).

## 8. Threads

| Thread | What runs there |
| --- | --- |
| Message | the Panel, parser, evaluator, store, every control, the bridge, every `StreamClient` event, tool calls |
| Network | `StreamClient` reads only; it hands text over through your poster and never touches a control |
| Audio | your `processBlock`. It reads parameters as usual; a parameter changed there only sets an atomic flag the bridge reads at 60 Hz |

Never call the Panel or the bridge from the audio thread.

## 9. Look and safety

- Themes: `panel.setTheme (theme::Theme::light)`, `dark` or `highContrast`, switched at run time.
- Web images are fetched over https only, on two worker threads. For untrusted programs turn them off with
  `panel.setWebImagesEnabled (false)` before loading.
- A malformed reply renders what is valid; `panel.diagnostics()` lists what was dropped and why.
