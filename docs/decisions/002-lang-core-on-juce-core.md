# 002: The language core uses JUCE's own value and JSON types

**Decision** — The part that reads OpenUI Lang (the "language core") stores values with `juce::var` and reads and writes JSON with `juce::JSON`, both from JUCE's non-graphical core library, instead of our own value type and JSON code.

**Why this came up** — The language core must run without any interface code so it can be tested from the command line. It still needs a way to hold values (numbers, text, lists, objects) and to read the conformance test files, which are JSON (a plain-text data format). Whatever type it uses travels into the renderer and the audio bridge later, so a mismatch would mean conversion code at every boundary.

**Options**
- **JUCE's `var` and `JSON`.** Already in the one dependency we are allowed, and the same type the renderer and parameter bridge use. Cost: `var` does not cleanly separate "whole number" from "decimal" or "missing" from "null", so the test adapter has to normalise those on purpose.
- **Our own value type plus a hand-written JSON reader and writer.** Full control over those distinctions. Cost: a JSON parser to write and test, and a conversion layer where the core meets the renderer.

**What we chose and why** — JUCE's types. Claude recommended it; Tarik approved. It is less code, keeps "no dependency beyond JUCE" true, and the two distinctions it blurs are handled in one place.

**What we gave up** — A value type shaped exactly to the spec. If a fixture turns on a null-versus-missing distinction that `var` cannot carry, we will need a small wrapper.

**How we'll know if this was right** — All 59 fixtures pass without a special case for number or null handling outside the adapter.

**What actually happened** —
