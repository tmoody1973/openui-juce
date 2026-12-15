# VibePlugin review: lessons for openui-juce

Subject: https://github.com/k1ln/VibePlugin (AGPL-3.0, default branch `main`, releases 0.5.0 to 0.5.7,
Oct 2026). Claude writes AssemblyScript DSP (compiled by an embedded `asc`, run in wasmtime) plus one
HTML GUI shown in a JUCE WebView. 64 fixed host parameters are renamed after each generation.

## Method and limits (read first)

- Read-only. Text was fetched with `gh api .../contents/<path>` into the session scratchpad, not cloned.
  Nothing from the repo was built, executed or installed. All content treated as data.
- Citations are `file:line` against `main` as fetched on 2026-12-13. Paths are relative to the repo root.
- Read in full: `src/Prompt.h`, `Planner.h`, `PluginProcessor.h`, `MidiRouter.h`, `SilenceProbe.h`,
  `BridgeProtocol.h`, `BridgeShim.h`, `Designs.h`, `VstaiDocument.h/.cpp`, `WasmEngine.cpp` (process/load paths),
  `tests/engine_test.cpp` (structure), `factory/*/tests/{fuzz,quality,behavior}.mjs`,
  `factory/tools/persist-check.mjs` (header + shim loading), `webplayer/README.md`, `docs/gallery/README.md`.
- Read in part: `LlmClient.cpp` (lines 29-109, 296-611, 694, 763), `PluginProcessor.cpp` (the param, gesture,
  build and state paths), `WebEditor.cpp` (timer and reflect paths), `PresetStore.h/PresetController.h`
  (headers only), `PluginExport.h` and `WebClapExport.h` (headers only), `scripts/ci.sh`, `scripts/test.sh`,
  the three workflow files (grepped), `CMakeLists.txt` (test targets only).
- NOT read: `webplayer/public/player.js`, `worklet.js`, `docs/gallery/{app,player}.js`, `PresetStore.h` body,
  `tests/preset_store_test.cpp`, `vst3_export_test.cpp`, `webclap-smoke.mjs`, any `factory/*/*.mjs` other than
  the four above, `ui/designs/*.html` other than `pro-tool.html` (partial), the project website, and the hosted
  cloud prompt (the app calls a server for "cloud" provider; Prompt.h:17 says to keep it in sync).

---

## Q1. Prompt.h / Planner.h

**System prompt structure** (`src/Prompt.h`, 1107 lines):
- `kSystemPrompt` L18-433 is the fixed system prompt (about 5.6K tokens per the cache comment, `LlmClient.cpp`
  near L421). Sections in order: the WASM ABI (L29-123: init/process/getInputPtr/getOutputPtr/getParamsPtr/
  getNumParams, optional noteOn/noteOff L58-61, tempo in `params[63]` L63-69, controlChange L71-80, transport
  L87-93, display slots L95-103, sample buffer L105-123); DSP rules (L125-143, including an "audible out of
  the box" rule at L137); three complete reference modules (effect, mono saw instrument, sample looper,
  L145-277); GUI rules (L279-401: `onReady/setParam/getParam/onParam`, a required sound bar L326-342, a
  "make it beautiful" block L345-401, tabs when more than about 24 controls L385-393); and edit rules
  (L403-433).
- Separate constants appended to the user turn, not the system prompt: `kAsTypeRules` L495-530 (f32/f64/i32
  pitfalls, "re-read once before you answer"), `kGuiHostContract` L536-577 (every control must register
  `onParam`, `data-param="<index>"`, no shadow state), `buildUserPreamble` L579-662 (target text, type rules,
  GUI contract, DESIGN LANGUAGE block with a precedence rule "the user's own style always wins" L624-638, and a
  STANDARD UI COMPONENT KIT block L642-650).
- Output contract: JSON `{name, assembly, html, edits, params, explanation}` (`kOutputSchemaJson` L435-473).

**Planning pass** (`src/Planner.h`, 161 lines): a separate cheap call that splits an oversized request into 2-6
steps (`kMaxSteps = 6` L30). Prompt at L42-57: do not split under about 40 requirements; step 1 builds the
core, later steps are change requests; keep parameter indices stable; presets last; each step prompt is
self-contained. Model `claude-opus-5-5` L31, `max_tokens` 8000, parses the first `{...}` (L115-160). It is
forced on after a single generation exceeded the output budget (the `force` flag).

**How edits send prior source back**: `buildUserTask` L664-710 sends the full current assembly and HTML plus a
CHANGE REQUEST and the instruction "return an `edits` patch, not the whole files". Third-party UI libs inlined
in the HTML are collapsed to a marker before sending (`UiLibs.h`, see Q7). Patches are applied by
`resolveEdits` L801-849; each `find` must match exactly once; otherwise `buildEditFallbackMessage` L851-861
asks for whole files.

**Prompt caching** (comment block `Prompt.h` L475-491, mechanics in `LlmClient.cpp` L421-494): stable material
(design language plus a roughly 59KB component kit, about 28K of about 34K tokens) goes first in the first user
message with a 1-hour breakpoint; the system prompt also gets a 1-hour breakpoint; the last message gets the
default 5-minute breakpoint so the fix loop reuses the prefix. Commit 3b3d8e9 (2026-08-22) records why:
caching originally saved nothing because the only breakpoint sat on the 5.6K system prompt and the 5-minute
TTL expired between turns.

**Applies to openui-juce?** Adapt. Our system prompt is built from `openui-spec.json` (R12), so the shape is
different, but the ordering is directly reusable: stable block first (component and parameter-ID spec, binding
rule, tool list, 2-3 worked example programs), volatile block last (current panel source, live device/slot
state, the request). Copy three habits: (a) a worked example for each request class in the prompt, since the
prompt carries reference modules rather than only rules; (b) an explicit precedence rule for conflicting style
instructions; (c) one rules block that lives in the client-built prompt, not only in a server-side system
prompt (see Q4 for the bug that taught them this). Avoid: a separate planner call for now. Our nine requests
are small; revisit only if a request overflows the output budget.

## Q2. LlmClient.cpp / LlmClient.h

- **Call shape** (`LlmClient.cpp` `callAnthropic` L341+): `stream:true` L400; `thinking: {type: adaptive,
  display: summarized}` L374-377; `output_config.effort` L371-372; per-model output ceilings 128K/64K
  L386-395; server-side fallback via `fallbacks:"default"` plus beta header for three model families
  L404-410, L502; two cache breakpoints L432-494.
- **Streaming and timeout**: SSE helper L29-109 breaks on `message_stop` because Anthropic sends no `[DONE]`;
  consumption at L519-553 with a 600000 ms ceiling; handles message_start usage, text_delta, thinking_delta,
  message_delta stop_reason, and error events. Cloud and GLM providers stream first, then fall back to a
  buffered POST if no terminator arrives (L296-336, L694, L763+). README ~L804 still says "non-streaming with
  a 10-minute timeout", which is stale against the code.
- **Retries**: no automatic network retry loop was found in the parts read. The only retry is the compile
  loop (below).
- **Errors are named**: refusal L588; `max_tokens` stop gets its own message ("hit its output limit") L595-611
  (commit 3b3d8e9: a truncated reply used to look like a compile failure). Token and cache counts are logged
  per call L555-568.
- **Runaway cap**: `LlmClient.h` L89-94 explains `maxOutputTokens`: they measured a 128K-token, 16-minute,
  roughly $3 runaway on a one-line request ("add a reverb").
- **Structured outputs**: on for new builds, off for edits (`LlmClient.h` L46, rationale `.cpp` L347-363).
  The commit message and comment report the schema broke byte-exact `find` snippets: 0 edits in 32K tokens
  with the schema versus 6 clean edits in 7K without. So constrained decoding hurt copy-exact output.
- **Output parsing and validation**: `parseLooseJson` L613. In `PluginProcessor.cpp`, `resolvePatch` L631-695
  detects a reply with no code change ("the AI replied without any code change" L655-673). Commit 3b3d8e9
  records the earlier bug: an empty reply was backfilled from the old source, "compiled fine", and reported
  success.
- **Compile-error repair loop** lives in `PluginProcessor.cpp`, not LlmClient: `maxFixAttempts = 3`
  (`PluginProcessor.h` L297); worker thread `std::thread(...).detach()` L519; loop L700-821: compile; on
  success run two one-shot semantic checks (GUI `onParam` string test L726-752, silence probe L756-787) that
  use a separate `--attempt` counter so they do not eat compile retries; on failure `attempt > maxFix` ends
  with an error L804-808, else append the assistant JSON plus `buildFixMessage` (`Prompt.h` L727-750,
  with targeted advice for AS200 and TS2322) and call again L810-820.
- **Free "manual" path**: `kManualFormat` `Prompt.h` L871-927 asks a chatbot for three fenced blocks
  (assemblyscript, html, json) or a single json block with `edits`; `buildManualPrompt` L931,
  `buildManualUpdatePrompt` L956 (short follow-up for the same chat), `buildManualFixPrompt` L975,
  `parseManualReply` L996-1106 (tolerates language-tag aliases, positional fallback that never reuses a claimed
  block, detects an edits-only reply). Applied via `requestBuildFromArtifact` (`PluginProcessor.cpp` L825+);
  no automatic retry on this path.
- **Model choice**: default model `claude-opus-5-5` (`LlmClient.h` L87); Cloud provider defaults to
  `claude-sonnet-5-5` (`PluginProcessor.cpp` L95); providers anthropic, glm, ollama, cloud (`LlmClient.h`
  L32); Planner pinned to opus.

**Applies to openui-juce?** Adopt the details, not the architecture. (1) R13 SSE client: handle the
provider-specific end of stream, name truncation separately from parse failure, and show stop_reason in the
status strip. (2) Cap output tokens per request class; a panel edit should never need more than a few thousand.
(3) Do not use constrained decoding for edit responses; OpenUI Lang's merge-by-statement-name (R8) makes
find/replace unnecessary, but "reply changed nothing" must still be detected and reported, not shown as
success. (4) The bounded repair loop maps to our R9 diagnostics: feed dropped-statement and unknown-component
diagnostics back, at most 3 times, with fix messages specific to the error kind. (5) The free manual path maps
to R14: add a "paste a model response" box in the gallery and Sixteen that feeds the same stream parser; it
costs little and lets judges without an API key exercise the renderer. Avoid: a compile step, since we have
none; also avoid detached threads with no cancel, which is how their worker is started (L519).

## Q3. Parameter pool

- **Slots**: 64 `VstaiHostParameter : AudioParameterFloat` (`PluginProcessor.h` L21-41), id `"p"+idx` version 1,
  name "Param N", range 0..1 (normalised), default `0.0f` at construction; `getName` returns a dynamic name
  when set. Created by `setupHostParameters` (`PluginProcessor.cpp` L1056-1066).
- **Per-generation metadata**: real min/max/default live in `hostMin/hostMax/hostActive` (`.h` L238-285) with
  `normToActual` L259 and `actualToNorm` L260-263; the host only ever sees 0..1.
- **Rename at runtime**: `syncHostParameters` L1068-1104 resets names and active flags, applies the document's
  params, sets `hostActive[i]` last, then on the message thread calls `setValueNotifyingHost(actualToNorm(...))`
  and `updateHostDisplay(ChangeDetails{}.withParameterInfoChanged(true))`. `loadDocumentIntoEngine` L388-405
  triggers it; `notifyChanged` L407-414 uses `withProgramChanged`.
- **Audio side**: `pushHostParamsToEngine` L1106-1113 copies active host params into the engine mirror each
  block; inactive slots are ignored.
- **Tempo slot**: index 63 (`kHostTempoParamIndex`, `WasmAbi.h`) gets the host BPM every block
  (`PluginProcessor.cpp` L305). The slot is still registered as a host parameter but never made active.
- **Regeneration vs automation**: README L438-466 states plainly that automation follows the slot, not the
  name, that a full rebuild can reshuffle the mapping, that "refinements that only add controls are safe", and
  that some DAWs need a refresh to show new names. No remapping or migration of automation lanes was found in
  code (not determined beyond the README warning).

**Applies to openui-juce?** Mostly avoid, and it is our selling point: our IDs are fixed and named at load
(`pad3_cutoff`), so there is no rename, no reshuffle, no stale automation. Adopt two small things: (a) declare
the true default in the parameter layout rather than registering 0.0 and pushing the real default after
(their approach breaks host "reset to default" until the first sync); (b) keep a reserved read-only
tempo/transport input exposed to the panel (`$transport_bpm`, `$transport_playing`) read from `AudioPlayHead`
on the message thread, as their tempo slot does on the audio thread. Document the fixed-ID guarantee in the
README as the reason a saved DAW project survives a regenerated panel.

## Q4. Bridge protocol, GUI binding, and the "knobs at design-time positions" bug

- **Protocol** (`BridgeProtocol.h`, 117 lines): URL-path messages `/__vstai/param/<index>/<value>` L9,
  `/__vstai/note/<note>/<vel>/1|0`, sample upload begin/data/end with base64url in 32KB chunks L13-18;
  `parseParam` L41-52. `BridgeShim.h` (442 lines) injects `window.vstai`; `handleBridgeFetch` L396-441 routes
  param, note, sample, ctxmenu and preset calls. Transport probe `/__vstai/ping` with a 1500 ms fallback to a
  `postMessage` relay L55-109; sends are fire-and-forget L91.
- **Gestures** (`PluginProcessor.cpp`): `setParamFromGui` L1028-1047 updates engine, document, then (if the slot
  is active) skips the host call when the value moved less than 1e-6 (so a boot re-push does not dirty the
  project), else `setValue(norm)` and `notifyHostFromGui`. `notifyHostFromGui` L229-241 hops to the message
  thread, calls `beginChangeGesture` on the first change, sends the value, and stamps the time; a 100 ms timer
  runs `closeIdleGestures` L243-258 which calls `endChangeGesture` after 250 ms idle or at destruction. So
  gesture end is inferred from a timeout, because a web page gives no mouse-up.
- **Host to GUI**: `WebEditor.cpp` runs a 30 Hz timer (L1097, L1137) that polls the engine mirror
  (`reflectParamsToGui` L1177-1205, relative epsilon 1e-5) and emits a `paramUpdate` event (`emitEvent` L1207);
  display values via `reflectDisplayToGui` L1158-1175. Pull-based, no listener.
- **The bug**: generated GUIs drew controls from their built-in default values and re-pushed those defaults at
  boot, so after reopening a session the engine played the saved sound while knobs pointed at defaults; DAW
  automation also did not move controls. Commit b0b5d25 ("0.5.0: GUIs follow DAW automation...") fixed it
  in four layers: (1) an `onParam` contract in the app-built prompt (`Prompt.h` L536-577), because the cloud
  path injects its own server system prompt so rules that lived only there never reached it; (2) a shim
  "boot-echo guard": `window.__vstaiRestored` plus `setParam` L210-217, where while `booting` a write that
  differs from the restored value is replaced by it (boot ends on first pointerdown/keydown or 6 s,
  `BridgeShim.h` L41-54), and `onParam` replays held values a tick after registration L224-237;
  (3) `guiFollowsHost` string test `Prompt.h` L756-772 with one repair call; (4) an export-time warning
  (`PluginProcessor.cpp` L203-206, L215-218). `Prompt.h` L755 calls the string test a heuristic and names
  `persist-check.mjs` "the real gate" (see Q6).

**Applies to openui-juce?** Adapt, and this is the highest-risk item for us. A generated OpenUI Lang program
can declare `$pad3_cutoff = 0.5`; if the parser or reconciler writes that initial value into the state store
and the bridge forwards it to the parameter, the same bug appears: reopening a saved project, or any re-parse
during streaming, snaps the sound back. Rule to add to the binding spec: for a variable whose name equals a
parameter ID, the parameter is the source of truth; the program's initial value is ignored, and the first
store value comes from the parameter on the message thread. Also apply their "skip no-op pushes" trick
(compare before calling `setValueNotifyingHost`). Our gesture handling is better by construction: `Slider`
and `ParameterAttachment` already give real drag start/end, so no idle timer is needed for dragged controls;
keep a short idle-close only for programmatic changes (tool calls, keyboard). Our host-to-control path should
be listener-driven, not a 30 Hz poll; poll only for meters. Test it with a saved-state replay (Q6).

## Q5. WasmEngine / WasmAbi

- **Hot swap** (`WasmEngine.cpp` L211-255): the new module is compiled and instantiated off the lock on the
  message thread; the swap then takes `juce::SpinLock::ScopedLockType`, sets `loaded=false`, tears down the old
  instance, installs the new one, resolves exports, calls `init`, copies the parameter mirror, and sets
  `loaded=true`. Header comment L7-9: the spin lock guards the swap and audio passes through during reload.
- **Audio thread**: `process` L324-396 uses `ScopedTryLockType`; if not locked, not loaded, or
  `numFrames > kMaxFrames` it returns early, leaving the input untouched (effects pass through; synths were
  cleared first, so they go silent). No crossfade, so the swap is audible as a gap or click.
- **Parameter mirror**: `float paramValues[64]` written from the message thread (`setParam` L276-281, comment
  "best-effort live write") and read on the audio thread with no atomics, a formal data race. Params are
  copied into WASM linear memory once per block L341.
- **Events**: timeline vector reserved at 512 in `prepare` L269 and `std::sort`ed on the audio thread
  L356-361 (can reallocate past 512 events); blocks are split at event offsets, minimum slice
  `kMinEventSliceFrames = 8` (`WasmAbi.h`), each slice handled by `processSlice` L398-425, which copies audio in
  and out of WASM memory and drops the block's output on a trap or error.
- **Safety nets found**: `ScopedNoDenormals` at `PluginProcessor.cpp` L285; an `isfinite` guard on display
  floats only L384-395; signature validation of optional exports (`hasSignature` L21-37); sample frames capped
  at `kMaxSampleFrames = 14400000` (`WasmAbi.h`). A grep for fuel, epoch, interrupt, timeout, NaN, clip and
  limiter found nothing in the engine. So generated DSP can hang or blow up the audio thread, and output is
  not clamped (the factory fuzz test enforces a ceiling instead, Q6). Whether `wasmtime_func_call` allocates
  on the audio thread: not determined.

**Applies to openui-juce?** Mostly avoid; we do not run model-written code on the audio thread, which removes
their whole fuel/NaN/hang class of risk. For `dsp_core`'s own swaps (effect slot type change, sample load,
device reorder): do what `CLAUDE.md` 2.4 already says and they do not, an atomic pointer exchange with a short
crossfade, no lock on the audio thread, and park the old object for deletion on the loader thread. Copy their
fuzz idea (Q6) onto our master chain: random parameter extremes must give no NaN and no peak beyond the
limiter ceiling. Use atomics for every parameter mirror and reserve event vectors at a fixed worst-case size.

## Q6. How generated plugins are verified; what CI runs

**Runtime checks inside the app**
- `SilenceProbe.h` L22-65: a private engine at 48 kHz, 100 blocks of 512, declared defaults applied; effects get
  0.35x random noise, instruments get one note-on (note 60, 261.63 Hz, velocity 0.8) at block 0; fails if
  peak < 1e-5 (L64) or output is non-finite; skipped for sample-based modules; `buildSilenceFixMessage`
  L67-87 turns the failure into a repair prompt (one shot, `PluginProcessor.cpp` L756-787).
- `guiFollowsHost` string check (Q4) and compile diagnostics (Q2).

**Headless tests in the repo** (`tests/`, built as `vstai_tests` via `scripts/test.sh`)
- `tests/engine_test.cpp` (508 lines) drives the real `WasmEngine` with no DAW or WebView. Groups: protocol
  parsing L119-137; effect and synth reference modules (load, gain, noteOn sound, noteOff decays to silence,
  L170-211); `sweepParam` L97-117, "does sweeping a parameter min to max change the audio"; sample-exact event
  timing against a probe module (note at frame 300, 17, 100, controllers, transport, display, L225-305);
  export layout L312-327; MIDI router L334-412 (note offsets, pedal hold, retrigger, all-notes-off);
  `runVstaiSweep` L416 sweeps every parameter of any saved `.vstai`, exits non-zero on a dead knob, and
  `p_outOfRange` L454 checks ranges. `docs/DEVELOPING.md` L241-254 calls it "a CI gate".
- Other targets (`preset_store_test.cpp`, `vst3_export_test.cpp`, `webclap_export_test.cpp`,
  `webclap-smoke.mjs`) were not read in detail.

**Per-plugin scripts** (`factory/<plugin>/tests/*.mjs`, 1,337 files under `factory/`)
- `fuzz.mjs` L1-42: N random patches (35% extreme min/max), seeded xorshift, sample rates 44.1/48/96 kHz,
  block sizes 64/256/480, 1-5 notes, fails on any NaN or peak above `ceil + 1e-4`, reports x-realtime.
- `quality.mjs` L1-76: per-preset gates (peak 0.3-0.97, DC < 0.01, RMS floor, tail silent at end, per-category
  spectral share such as kick low band or hat high band, L/R balance, velocity has an audible effect, other
  notes, 8x rapid retrigger) plus a distinctness score against every other preset.
- `behavior.mjs` L1-70: musical behaviour with numeric tolerances (key priority, glide time constant within 7%,
  scale cents, gate timing within 4 ms).
- `factory/tools/persist-check.mjs` (226 lines): headless Chrome; loads the shipped bridge shim by extracting the
  raw string literal out of `src/BridgeShim.h` (L33-36 area), renders the GUI under two restore states
  (plugin defaults versus a clearly different value per param), and fails if the pictures and DOM do not
  differ; a determinism stub freezes clock and random so a non-reproducible signal is reported as unknown.
- `factory/quality-gate.json` hides plugins that fail a minimum-parameter and quality bar from the gallery index.

**CI** (`.github/workflows/`, three files): `gallery.yml` rebuilds `docs/gallery/data/index.json` on push;
`gallery-vst3.yml` (manual dispatch) builds, exports, signs and zips per OS and fails if any plugin failed to
render, with a unique-VST3-id check (`docs/gallery/README.md` L119-121); `release.yml` (tag `v*`, 3-OS matrix,
ad-hoc codesign on macOS L143-151, package, publish). A grep of all three for `vstai_tests`, `ctest`,
`node tests`, `persist-check` and `test.sh` returned zero matches: none of the repo's tests run in CI. No
sanitizer, pluginval or auval step was seen.

**Applies to openui-juce?** Adopt strongly; this is the model for the example-instruments harness. Build a
`panel_check` that, for each recorded request in `recordings/`, (1) parses with zero error diagnostics and no
dropped statements; (2) confirms every `$var` that looks like a parameter ID exists in the layout, and every
audible request has at least one bound control (a silence probe at defaults, as in `SilenceProbe.h`);
(3) sweeps each bound control and checks the audio or meter changes (`sweepParam` analogue); (4) replays a
saved-state restore and checks the controls show the saved values (`persist-check` analogue, native: assert on
`Slider::getValue`); (5) runs a seeded fuzz over parameter extremes at two sample rates and block sizes,
asserting no NaN and no peak above the limiter ceiling (`fuzz.mjs` analogue); (6) for each fixture-driven
panel, compare against the one-shot parse (R4). Take the trick of testing shipped code, not a copy (they
extract the shim from the header). Do not copy their gap: wire all of it into CI from the first commit, with
sanitizers, pluginval and `auval` as already planned in `CLAUDE.md` section 7.

## Q7. Standard UI, component kit, "ten design styles"

- **It is HTML, not native JUCE.** `src/StandardUi.h`: `bakedStandardUiHtml()` is a fallback for the on-disk
  `ui/standard.html` (about 63 KB, inline CSS and JS using `window.vstai`); it serves as the starter GUI, the
  house-style reference in the prompt, and an editable seed (L1-30). `src/StandardUiPanel.h` is a JUCE tab with a
  source editor plus Save/Reset for that kit.
- **Design schools** (`src/Designs.h`, 113 lines): each design is one self-contained kit HTML under
  `ui/designs/<id>.html` that begins with a `<!--VSTAI-DESIGN {...} -->` JSON header (id, name, blurb,
  principles, theme) L13-19. `principles` text feeds the DESIGN LANGUAGE block of the prompt; `theme` is a set of
  chrome CSS tokens (bg, surface, ink, accent, radius) that re-skin the editor shell. `parseMeta` L60-94 parses
  it; fallback to the baked minimal kit L98-105.
- **Count**: `builtinIds()` L46-53 lists 18 built-in designs, not ten (pro-tool, minimal, modern-flagship,
  skeuomorphic, vintage-analog, neon-cyberpunk, glassmorphism, brutalist, terminal-phosphor, color-pop, bauhaus,
  hybrid-indigo, mono-flat, header-bars, silver-rack, digital-fm, wood-taupe, hardware-faceplate). The "ten
  styles" figure did not match the code.
- **Application**: a design is a full example page, not only tokens. `ui/designs/pro-tool.html` (1,088 lines)
  defines CSS custom properties in `:root` (L18-25) and per-section accent classes (L28-30), numbered tab pages,
  a header sound bar and a collapsible keyboard dock. The model is told to follow the chosen kit's principles and
  to reuse its components, with the user's own stated style taking precedence (`Prompt.h` L624-650).
- **UiLibs** (`src/UiLibs.h`): optional third-party controls (webaudio-controls, jQuery Knob, NexusUI) are
  referenced by a marker tag; `expand()` inlines them at accept time and `collapse()` swaps them back to the
  marker before the source goes back to the model (saves 70-330 KB of tokens per edit).

**Applies to openui-juce?** Adapt the idea, avoid the medium (a web view is forbidden by `CLAUDE.md` 2.6).
Mapping: their "kit" is our `openui-spec.json` plus worked example programs; their design schools are our
`LookAndFeel` themes (R15). Concretely: give each theme a small data file (name, blurb, principle text, token
set), feed the principle text into the prompt as a short DESIGN LANGUAGE block, and keep the token set out of
the model's reach. The marker-collapse trick has no direct use because OpenUI Lang is already compact, but the
principle holds: when sending the current panel back for an edit, send statement names and only the statements
being changed if the panel is large. One caution: pairing a style with a kit page rather than only tokens is
what made their generated GUIs look good; plan one example program per theme in the prompt, not tokens alone.

## Q8. State, presets, versioning

- **Document** (`VstaiDocument.h`, 122 lines): name, prompt history, assembly source, html, compiled wasm as
  base64, params (name, index, min, max, default, value), last explanation, `isInstrument`, presets (sparse map
  index to value, category, tags), `locked` whitelabel flag, provider, model, effort, thinking, and a revisions
  timeline (`kMaxRevisions = 25`, append-only with `parent` branching). `kFormatVersion = 1` L61, written as
  `"format"` at `VstaiDocument.cpp` L130.
- **Session state = same JSON**: `getStateInformation` L1203-1207 writes `document.toJsonString()`;
  `setStateInformation` L1209-1222 parses it, keeps the user's current provider/model if the saved JSON lacks
  those keys (`keepGenerationSettings`), then `loadDocumentIntoEngine` and `notifyChanged`.
- **Versioning**: `fromVar` (`VstaiDocument.cpp` L174-223) never reads `"format"`; it is lenient (missing key
  keeps a default, `value` defaults to `default` L206-207). No migration code and no version branch were found.
- **File safety**: `saveToFile` L235-249 writes `<file>.tmp` then moves it over the target.
- **Presets** (`PresetStore.h` L1-16, `PresetController.h` L1-22; bodies not read): factory sounds are the
  document's own presets (baked into exports); user sounds live in a JSON file in the user's application-data
  folder per vendor/product, not in the DAW session, so they follow the user across projects. A URL-style
  protocol (`/__vstai/presets/...`) serves the in-GUI browser; the controller is `juce_core` only so it is
  unit-testable. Export bakes user sounds in as factory presets.
- **Keyed by index**: presets and params are stored by slot index, so a regeneration that reshuffles indices
  silently remaps every saved preset (README warning, Q3).

**Applies to openui-juce?** Adapt. Sixteen's saved state is parameter values plus OpenUI Lang source
(`CLAUDE.md` 4.2): store the source text, never a compiled artefact (our equivalent of their base64 wasm would
be a cached tree; do not store it). Add a `"format"` integer and a `migrate(version)` hook from the first
saved file, since they wrote the field and never used it. Key values by parameter ID, not index; our fixed IDs
make presets survive panel changes. Reuse three patterns: tmp-file-then-rename for any file the user saves;
lenient reads where a missing key keeps the current value (do not let an old save overwrite the user's
current endpoint or API settings); and user presets in an app-data folder, separate from the project. The
revision timeline with parents is a candidate for undo of generated panels; defer unless asked.

## Q9. MIDI and the synth path

- **Router** (`src/MidiRouter.h`, 124 lines, audio-thread only): converts a `MidiBuffer` plus on-screen
  keyboard notes into sample-positioned events `route(midi, guiNotes, notesOut, controlsOut)` L39-79. Note-on
  carries `(id = note number, freq = juce::MidiMessage::getMidiNoteInHertz, vel = float velocity, offset)`
  L95; note-on velocity 0 is treated as note-off L57-58; GUI notes land at frame 0 L37-38.
- **Sustain is host-side**: CC64 never reaches the module (L7-11, L59-65); a note-off under the pedal is marked
  `sustained` and released at pedal-up; replaying a pedal-held note sends note-off then note-on L89-93; CC120
  and CC123 release everything L66-70, L113-120. The prompt tells modules not to implement sustain
  (`Prompt.h` L79-80).
- **Controllers**: other CCs pass through as `(num, value/127, offset)` L71-72; pitch bend is normalised to
  -1..1 as control 128 L73-75; channel pressure as 129 L76-77.
- **Polyphony owner**: no voice allocator exists in the host (whole file read); the engine delivers
  `noteOn(id, freq, vel)` and `noteOff(id)` and the generated module decides what to do. The prompt's
  reference synth is mono (summary of `Prompt.h` L145-277); a grep of `Prompt.h` and the README for "polyphon"
  and "voice" found no instruction to build polyphony, so polyphony is whatever the model happens to write.
  Not determined whether any shipped factory synth is polyphonic.
- **MIDI learn**: none in the plugin. README L470 says the knobs are ordinary host parameters, so "your DAW's
  own MIDI-learn does the job".

**Applies to openui-juce?** Adopt the router design for the `dsp_core` MIDI front end, with our own voices:
sample-accurate offsets, sustain pedal and all-notes-off handled once in the host layer, never by the model or
the panel. Our spec already assigns notes 36 to 51 to pads and the rest to the synth; add the pedal and
all-notes-off behaviour to `docs/dsp-spec.md` and test it as they do (engine_test L334-412: offsets, pedal
hold, retrigger, release). Polyphony stays ours: 8-note polyphony per device is fixed in the engine
(`CLAUDE.md` 4.2), which removes the "model forgot voices" failure mode. Skip in-plugin MIDI learn; fixed
parameter IDs already make DAW MIDI-learn work, and that line is worth repeating in our README.

## Q10. Gallery, web player, export

- **Static gallery** (`docs/gallery/README.md` L1-45): plain GitHub Pages site; `data/*.vstai` already embed the
  compiled wasm, GUI and params, so the player only fetches, decodes and runs it in an `AudioWorklet`
  (`worklet.js`, same ABI as `WasmAbi.h`); no server and no in-browser compile. Synths get an on-screen keyboard
  and Web MIDI; effects get 120 synthesised test loops (`scripts/gen-samples.mjs`) so there is no licence issue.
  Stable ids are file names; deep links `gallery/#<id>` and `play.html?id=<id>`.
- **Generated manifests**: `data/index.json`, `webclap/index.json` (id to file, bytes, hash, params),
  `vst3/index.json` are "DO NOT edit by hand"; CI regenerates the catalogue on push (`gallery.yml`). Categories
  come from `factory/gallery-categories.json`; `factory/quality-gate.json` hides plugins that fail the bar.
- **WebCLAP**: each plugin can be exported (`src/WebClapExport.h` L1-17) as `<name>.wclap.tar.gz` (module.wasm
  compiled together with a CLAP adapter, plus the GUI page with a different shim). Bundles are rendered locally,
  smoke-tested, cached by content hash, and committed (`docs/gallery/README.md` L55-71). Sample-using plugins
  are skipped.
- **Sandbox**: the self-hosted `webplayer/` runs published GUIs in an iframe with `sandbox="allow-scripts"`
  and an opaque origin; it states there is no authentication on publish (`webplayer/README.md` L44-46, L58-66).
- **Publish flow**: the plugin POSTs a `.vstai` to a proxy that opens a pull request; a human merges to publish;
  CI rebuilds the index (`docs/gallery/README.md` L143-157). Review-before-publish.
- **Whitelabel export** (`src/PluginExport.h` L1-19; body not read): a byte-identical copy of the running
  bundle, with the creation baked into `Contents/Resources/baked.vstai` (lock flag set), re-signed; at load the
  plugin sees the baked file and opens a locked editor with no authoring UI. The header admits a shared VST3
  class id means two exports collide; the gallery script later rejects any export that kept the shared id
  (`docs/gallery/README.md` L119-121). Signing and notarisation use a notary profile and the Developer ID cert.

**Applies to openui-juce?** Adopt the pattern, not the platform. Our gallery is a native app (no web view,
no browser player), so skip WebCLAP and the worklet. Keep: (a) `recordings/` as the single source of truth with
a generated, never-hand-edited manifest and a content-hash cache so only changed recordings are re-rendered;
(b) a smoke test that runs before an artefact is kept in the gallery (parse clean, render, no NaN); (c) a
quality gate file that hides broken recordings from the gallery list instead of deleting them;
(d) review-before-publish for any community-submitted recording. Our "export" is simply the signed Standalone,
VST3 and AU; the lesson from their export is to give each target a unique plugin identity and test for it in CI.

---

## Top lessons for openui-juce

Ranked by value. Evidence is from VibePlugin; "Where" names the openui-juce component.

1. **Build the verification harness before the example content.** Evidence: `SilenceProbe.h` L22-65,
   `tests/engine_test.cpp` `sweepParam` L97-117 and `runVstaiSweep` L416, `fuzz.mjs` L1-42, `quality.mjs`,
   `persist-check.mjs`; the repo has all of it and still shipped the saved-state bug. Where: example-instruments
   harness (`tests/`, `recordings/`): a `panel_check` that parses clean, probes silence at defaults, sweeps every
   bound control, replays a saved-state restore, and fuzzes parameter extremes with a peak ceiling.
2. **The parameter wins over the program's initial value.** Evidence: generated GUIs redrew defaults after
   reopen (commit b0b5d25; `BridgeShim.h` L41-54, L210-237; `PluginProcessor.cpp` L1028-1047 skips pushes that
   move less than 1e-6). Where: Sixteen binding and R5/R10: a `$pad3_cutoff = 0.5` in the program must never
   write to the parameter, a re-parse never resets a bound control, and the first store value is read from the
   parameter; add this to the binding rule and test it with 1,000 re-parses plus a state restore.
3. **Do the hot swap properly; their engine is the counter-example.** Evidence: try-lock plus pass-through,
   no crossfade, non-atomic float mirror, no NaN or clip guard, no fuel (`WasmEngine.cpp` L211-255, L276-281,
   L324-396, L356-361). Where: `dsp_core`: atomic pointer exchange plus short crossfade, atomics for every
   mirror, fixed-size event queues, final limiter, and a fuzz test on the master chain.
4. **Make "the model changed nothing" and "output truncated" first-class results.** Evidence: commit 3b3d8e9
   (empty reply backfilled and reported as success), `PluginProcessor.cpp` L655-673, `LlmClient.cpp` L595-611,
   `Prompt.h` L801-861. Where: R13/R8 transport and the status strip: show stop_reason, flag a response that
   produced no new statements, cap output tokens per request class; keep constrained decoding off for edits.
5. **Order the prompt stable-first, volatile-last, and keep every rule in the client-built prompt.** Evidence:
   `Prompt.h` L475-491, `LlmClient.cpp` L421-494 (1-hour cache on the stable prefix, short TTL on the tail),
   b0b5d25 (rules that lived only in the server prompt never reached the app path). Where: prompt generated
   from `openui-spec.json` (R12): spec, binding rule, tool list and worked examples first; current panel,
   device state and request last; one worked example per request class and an explicit style-precedence rule.
6. **Bound the repair loop and give each failure its own message.** Evidence: `maxFixAttempts = 3`
   (`PluginProcessor.h` L297), `buildFixMessage` L727-750, semantic repairs that do not consume retries
   L726-787. Where: R9 diagnostics feeding the live-mode request path in Sixteen: at most three retries, fix
   text keyed to the diagnostic kind (unknown component, unbound variable, dropped argument), separate counters
   for semantic checks.
7. **Wire the tests into CI on day one.** Evidence: the repo has a headless suite, a sweep, fuzz and a GUI
   check, and its three workflows run none of them (zero matches for `vstai_tests`, `ctest`, `node tests`);
   `docs/DEVELOPING.md` L254 claims a CI gate that is not wired. Where: CI (`CLAUDE.md` section 7) and the
   user's standing CI rule: fixture count, prefix-stream, sanitizers, pluginval and `panel_check` all run on
   every push, and a deliberately broken test is shown going red once.
8. **Handle MIDI and gestures once, in the host layer.** Evidence: `MidiRouter.h` L7-11, L59-70, L89-93
   (sustain, all-notes-off, retrigger, sample offsets), `PluginProcessor.cpp` L229-258 (gesture begin on first
   change, end after 250 ms idle). Where: `dsp_core` MIDI front end and `openui_audio` bridge: the model and the
   panel never see CC64; sustain and stuck-note release are tested like their router tests; keep idle-close
   only for programmatic changes.
9. **Save a format version and write the migration hook now; key by ID.** Evidence: `kFormatVersion = 1`
   written (`VstaiDocument.cpp` L130) and never read (L174-223), indexed presets break on reshuffle (README
   L438-466), tmp-then-rename saves (L235-249). Where: Sixteen `getStateInformation` (parameter values plus
   OpenUI Lang source): `"format"` plus `migrate()`, values by parameter ID, lenient reads, atomic file saves.
10. **Treat recordings as a generated, gated catalogue.** Evidence: `docs/gallery/README.md` L37-45, L55-71,
    `factory/quality-gate.json`, the unique-id check at L119-121, content-hash caching of rendered bundles.
    Where: gallery and `recordings/`: a generated manifest nobody edits, a content-hash cache, a smoke test
    before a recording is listed, and a gate file that hides broken entries; add a "paste a model response" box
    so reviewers without an API key can exercise the renderer (their manual path, `Prompt.h` L871-1106).
