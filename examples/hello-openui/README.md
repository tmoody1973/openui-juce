# Hello OpenUI

The smallest app that puts a streaming OpenUI panel in a JUCE window. It plays a recorded model reply,
[`hello.openui.txt`](hello.openui.txt), into the renderer at 90 characters a second, so you can watch the panel build
statement by statement: a Card with a heading, a Slider bound to `$volume`, a line of text and a `Gauge` that follow the
slider, and a Reset button. Every control is a native JUCE component; there is no web view, no network and no key.

`Gauge` is not a standard component. It is registered by the app itself, in [`Gauge.h`](Gauge.h), the way
[`docs/custom-components.md`](../../docs/custom-components.md) describes.

## Build and run

From the repository root (the example is on by default; `-DOPENUI_BUILD_EXAMPLES=OFF` leaves it out):

```
cmake --preset dev
cmake --build --preset dev --target HelloOpenUI
open "build/dev/examples/hello-openui/HelloOpenUI_artefacts/Debug/Hello OpenUI.app"
```

On Linux and Windows the program is `Hello OpenUI` (`Hello OpenUI.exe`) in the same artefacts folder.

## The calls that matter

All of them are in [`Main.cpp`](Main.cpp), and all are public API of `modules/openui_juce`:

1. **`render::registerStandardComponents (registry)`** fills a `ComponentRegistry` with the standard components;
   `hello::registerGauge (registry)` adds one of your own. Do this before making the Panel.
2. **`render::Panel panel { registry, {}, tools }`** is the component you put on screen. It owns the parser, the state
   store and the live controls. `tools` answers the program's `Query` and `Mutation` calls; this reply has none.
3. **`transport::parseStoredMessage (text).content`** takes the program out of a recorded reply file.
4. **`render::ReplayPlayer`** feeds that program to `panel.push` at a set rate and calls `panel.end` when it runs out.
   For a live model, wire a `transport::StreamClient`'s `onText` and `onDone` events to the same two methods.

## Use it in your own project

Add the module to your CMake project (C++20, JUCE 9) and link it:

```cmake
juce_add_module(path/to/openui-juce/modules/openui_juce)
target_link_libraries(YourApp PRIVATE openui_juce juce::juce_gui_basics)
# No web view or curl: without these, JUCE on Linux also needs the webkit2gtk and libcurl development packages.
target_compile_definitions(YourApp PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
```

`tests/hello_openui_tests` streams this recording through the same calls, headless, and checks the finished panel.
