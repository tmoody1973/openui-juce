# Add your own component

Every control a `Panel` shows comes from a `render::ComponentRegistry`. `registerStandardComponents` fills it with the
82 standard OpenUI components; yours go into the same registry through the same call, `ComponentRegistry::add` (R11).
Once registered, a model can write your component in OpenUI Lang like any standard one, and it is listed in the
library you export as `openui-spec.json`.

The `Gauge` on this page is real code. [`examples/hello-openui`](../examples/hello-openui/) registers it and its
recording uses it, and `tests/hello_openui_tests` checks that this page quotes
[`Gauge.h`](../examples/hello-openui/Gauge.h) exactly as it is compiled.

## What you register

`ComponentRegistry::add` takes a `render::ComponentDef`. Its members, in order:

| Member | What it is |
| --- | --- |
| `name` | What the program writes: `Gauge(...)`. A name already registered is replaced. |
| `propsSchema` | A JSON Schema object for the props. The order of `properties` is the order of the positional arguments; `required` lists the ones a program must give. |
| `description` | The line the model's system prompt shows for the component. Write it for the model: what it shows, what each argument means. |
| `slots` | Props that hold child components (`Stack`'s `children`, `PadGrid`'s `pads`). The reconciler mounts those children through `setSlotChildren`. Empty for a leaf. |
| `create` | A factory that returns a new, unparented `RenderedComponent`. It must be pure: no globals, no I/O, no registry access. The reconciler calls it whenever a new instance is needed. |
| `bindable` (optional) | Props the signature prints as `$binding<T>`: the program passes a `$variable` that the control writes back. See [Binding a state variable](#binding-a-state-variable). |

## The component

```cpp
namespace hello
{
    /** `Gauge(value, max, label?)`: an arc filled `value / max` of the way round, the label and percentage under it. */
    class Gauge final : public openui::render::RenderedComponent
    {
    public:
        /** Runs on the message thread on every re-parse that changes a prop: change what is shown, never rebuild. */
        void update (const openui::render::ComponentProps& p, const openui::render::RenderContext&) override
        {
            const double max = p.props["max"];
            fraction = max > 0.0 ? juce::jlimit (0.0, 1.0, (double) p.props["value"] / max) : 0.0;
            label = p.props["label"].toString();
            repaint();
        }

        int getPreferredHeight (int) override  { return 140; }

        void paint (juce::Graphics& g) override
        {
            const auto& t = openui::theme::themeOf (*this);   // the Panel's theme, read at paint time
            auto area = getLocalBounds().toFloat().reduced (8.0f);
            const auto text = area.removeFromBottom (20.0f);
            const auto r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 6.0f;
            const auto arc = [&] (double to) { juce::Path p; p.addCentredArc (area.getCentreX(), area.getCentreY(), r, r, 0.0f,
                                                                               -2.36f, -2.36f + 4.72f * (float) to, true); return p; };
            g.setColour (t.hairline);
            g.strokePath (arc (1.0), juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (t.accent);
            g.strokePath (arc (fraction), juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (t.ink);
            g.drawText (label + "  " + juce::String (juce::roundToInt (fraction * 100.0)) + "%", text, juce::Justification::centred);
        }

        double fraction = 0.0;   // what the arc shows, 0 to 1 (public so a test can read it)
        juce::String label;
    };

    /** Adds `Gauge` to a registry: a name, a JSON schema for its props (their order is the positional order), the text the
        model's system prompt shows for it, no slots, and a factory that returns a fresh component. */
    inline void registerGauge (openui::render::ComponentRegistry& registry)
    {
        registry.add ({ "Gauge",
                        juce::JSON::parse (R"({"type":"object","properties":{"value":{"type":"number"},"max":{"type":"number"},)"
                                           R"("label":{"type":"string"}},"required":["value","max"],"additionalProperties":false})"),
                        "An arc showing value out of max, with an optional label and the percentage under it.",
                        {},
                        [] { return std::make_unique<Gauge>(); } });
    }
}
```

A `RenderedComponent` is a `juce::Component` with one more duty, `update`. The reconciler keeps one instance per
statement name for the statement's whole life and calls `update` with new props on every re-parse that changes them, so
`update` changes what is shown and nothing else: it never rebuilds children, moves focus or writes state. Colours come
from `theme::themeOf (*this)` at paint time, so a `Panel::setTheme` reaches the component without rebuilding it.
`getPreferredHeight` tells the layout how tall to make it.

The full contract (five rules: no state writes in `update`, half-written statements, accessible titles, reading bound
values, and destruction) is the comment at the top of
[`modules/openui_juce/render/RenderedComponent.h`](../modules/openui_juce/render/RenderedComponent.h). Read it before
writing anything that writes state, starts a timer or keeps a pointer.

## Register it before the Panel exists

```cpp
render::ComponentRegistry registry;
render::registerStandardComponents (registry);   // the standard library
hello::registerGauge (registry);                 // and yours

render::Panel panel { registry, {}, tools };     // reads the registry's library once, here
```

A Panel takes the registry's library when it is constructed, so add every component first; one added later is not seen
by that Panel. The registry must outlive the Panel. In `examples/hello-openui/Main.cpp` the registry is a member built by
a function and declared before the Panel member, which guarantees both.

Now a program can use it:

```
gauge = Gauge($volume[0], 100, "Volume")
```

Arguments are checked against your schema as the OpenUI Lang spec (section 8) says. A mistake, such as an argument too
many, is reported in `Panel::diagnostics()` and never stops the rest of the panel from rendering.

## How it appears in `openui-spec.json`

`registry.librarySpec()` is the LibrarySpec a backend builds the model's system prompt from. Writing it out gives
`openui-spec.json`:

```cpp
juce::File::getCurrentWorkingDirectory().getChildFile ("openui-spec.json")
    .replaceWithText (juce::JSON::toString (registry.librarySpec()));
```

`Gauge` adds three entries to it:

- `components.Gauge`: the generated signature and your description.
  ```json
  { "signature": "Gauge(value: number, max: number, label?: string)",
    "description": "An arc showing value out of max, with an optional label and the percentage under it." }
  ```
- `schema.properties.Gauge`: `{ "$ref": "#/$defs/Gauge" }`.
- `schema.$defs.Gauge`: the schema you registered, as given.

The system prompt comes from that file through `generateSystemPrompt` in `@openuidev/lang-core`, or in C++ through
`lang::generateSystemPrompt (registry.librarySpec(), options)`, which matches the reference byte for byte. The
`openui-spec.json` at the repository root is the standard library alone; `apps/sixteen/openui-spec.json` adds Sixteen's
own components. `spec_export_tests` fails when either file is out of date.

## Binding a state variable

**Reading.** Any prop can be an expression over `$variables`, as `Gauge($volume[0], 100)` is. When `$volume` changes
(the Slider is dragged, a button runs `@Set` or `@Reset`, or the host calls `Panel::setState ("$volume", ...)`), the
program is evaluated again and `update` is called on the same Gauge with the new value. A display needs nothing more.

**Writing.** A control that changes a variable, such as a knob, does three things:

1. Lists the prop in `bindable` (the sixth member of `ComponentDef`), so the signature reads `value: $binding<number>`
   and the model knows to pass a `$variable`.
2. In `update`, keeps `ctx.runtime` and the variable's name from `p.bindings["value"]` (the name keeps its `$`).
3. On a person's gesture, never from `update`, calls `runtime->setState (name, newValue)`, and writes nothing while
   `ctx.statementOpen` is true (the statement is still arriving).

**Host values.** `Panel::setValueBindings` connects variables to values the host owns. A control whose `$variable` the
host describes takes its range and text from the host and reports changes as gestures
([`render/ValueBindings.h`](../modules/openui_juce/render/ValueBindings.h)). `openui_audio`'s `ParameterBridge` implements
it for an `AudioProcessor`, which is why `$pad3_cutoff` is the cutoff of pad 3 in Sixteen.

## Larger examples

Sixteen's audio components in [`modules/openui_audio/components/`](../modules/openui_audio/components/) are registered
through this same API, and each file ends with its registration:

- [`Progress.cpp`](../modules/openui_audio/components/Progress.cpp): a read-only bar, the closest to `Gauge`.
- [`Knob.cpp`](../modules/openui_audio/components/Knob.cpp): a writable control. `bindable = { "value" }`; `update`
  reads the binding; `writeUnbound` writes the variable; a bound knob talks to the host through `ValueBindings`.
- [`Pads.cpp`](../modules/openui_audio/components/Pads.cpp): `PadGrid` has a slot (`pads`) of `Pad` children, and both
  factories capture a host services object, the way to hand a component something it needs from the host.
