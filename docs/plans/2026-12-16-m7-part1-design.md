# Milestone 7, part 1: one request working live (design)

Written 2026-12-16. Branch `milestone-7` at 8984d37 (part 0 done). Scope and approach chosen in conversation by
Tarik Moody the same day; calls marked "Claude's call" are open to his correction.

## 1. Intent

A person types **"Give me sixteen pads with a drum kit"** into Sixteen and presses Enter. Claude writes the
panel live; a four-by-four grid of pads streams in one pad at a time, and each pad plays the moment it appears,
by click or laptop key (CLAUDE.md 4.4, request 1). It is the first time the renderer, the part-0 bridge and the
sound work together in front of a person, and it is the heart of the buildathon demo.

The part list (from the part-0 design): **0** keys and binding (done); **1** one request live (this document);
**2** every tool, component and request, the window, versions and undo; **3** rack levels 2 and 3.

## 2. What a person needs (agreed with Tarik, 2026-12-16)

1. **Fast.** The first pad within about 3 s of pressing Enter; all sixteen within about 15 s.
2. **No dead pads.** Every pad sounds the moment it appears, from the kit already loaded at startup. Click
   height sets velocity (CLAUDE.md 4.2).
3. **Playing never stops.** The panel streams in while the person keeps hitting pads; no audio click or dropout.
   Typing in the request field never triggers a pad.
4. **Pads say what's on them.** Each pad shows its sound's name and lights when hit.
5. **You can tell what is happening.** A status strip shows idle, streaming ("Streaming, 11 of 16 pads"), done,
   or what went wrong in plain words ("No key set", "Claude didn't answer"). The panel never goes blank and the
   app never crashes. **Escape** stops a request part-way, keeping what has arrived.
6. **Cheap to use freely.** The long instructions sent with every request are cached (section 4).
7. **Works without the network.** The same request plays back from a recording with no key and no network, at
   a chosen speed, looking the same as the live run (R14). Tests run from recordings too.
8. **Reopen keeps the panel (small version, pulled forward from part 2).** Saving Sixteen's state also saves the
   text of the current panel; reopening a project redraws it with no call to Claude. Versions and undo stay in
   part 2.

**Success check:** with `SIXTEEN_API_KEY` set, type the request: the first pad appears in under 3 s and plays,
all sixteen in under 15 s, the strip reads done, zero diagnostics. Remove the key, switch to Replay, same request:
the same panel streams in from the recording.

## 3. Non-goals and anti-goals

- **Not in part 1:** edits that merge into an existing panel (request 2+, R8 in Sixteen), the other eight
  requests, Knob/Meter/Scope/Spectrum/Keyboard/Waveform/LoudnessMeter/Progress components, decision 014's play
  strip, decision 007's MCP tool provider, the rack tools, `load_sample`, `set_pattern`, sending error reports
  back to the model (spec/prompt.md :301), versions and undo. All part 2 or 3.
- **Anti-goals:** a model reply that can click, stall or crash the audio; a key written anywhere (repo, saved
  state, recording, log); a web view; any existing drum machine's name or styling; a panel that goes blank
  because one statement was bad (the renderer drops it and shows the rest, R9).

## 4. Approaches for the Claude connection (Tarik chose A)

| | Approach | Cost |
|---|---|---|
| **A (chosen)** | One streaming client that reads two formats: Claude's own streaming format, used by Sixteen live so the system prompt is cached; and the OpenAI-style format, kept for any OpenAI-compatible service or the OpenUI Gateway (R13). | Two small format readers instead of one, both behind one network layer and one set of recording tests. |
| B | OpenAI-style only; Claude through its OpenAI-compatible endpoint. | No prompt caching on that endpoint (Anthropic docs, OpenAI SDK compatibility, "Prompt caching is not supported"): every request pays for and waits on the full prompt. |
| C | Claude's format only. | Breaks R13, which the judges score as spec coverage. |

Why A: the producer list asks for speed and low cost, which caching helps; A keeps the renderer usable with other
services, which matters because the renderer is the entry. Fallback if time runs out: drop the Claude reader and
run live through B's endpoint.

## 5. Design

### 5.1 Transport (new `modules/openui_juce/transport/`, juce_core only)

- **Network thread.** A request runs on its own `juce::Thread`: a POST with `juce::WebInputStream` (already used
  by `render/ImageLoader.cpp:464` for GET; POST and streamed reads are new). The thread reads the body as it
  arrives, splits it into server-sent-event lines (a stream of `event:` / `data:` lines separated by blank lines),
  hands each line to a format reader, and passes the extracted text to the message thread, where it is pushed into
  the Panel (`Panel::push`, `Panel::end`; `render/Panel.h:77-78`). The screen and audio never wait on the network
  (CLAUDE.md 5). The thread never touches components.
- **Two format readers.** Claude's streaming events (text arrives in `content_block_delta` events whose delta is
  `text_delta`; errors arrive as `error` events) and OpenAI-style chunks (`choices[0].delta.content`, ending with
  `data: [DONE]`). Each turns raw lines into: text, end, or an error with a plain-English message. Exact event
  names are confirmed against Anthropic's current docs when the plan is written (Claude's call: Context7, not
  memory).
- **Request builders.** Claude format: system prompt as a cached block (prompt caching), the user's request as
  the message, `stream: true`. OpenAI format: system + user messages, `stream: true`.
- **Configuration from the environment only** (decision 011): `SIXTEEN_API_KEY` (required for Live);
  `SIXTEEN_MODEL` (optional, default `claude-sonnet-5-5`, Claude's call); `SIXTEEN_ENDPOINT` (optional; when set,
  an OpenAI-compatible base URL, and the OpenAI format is used). The key is never logged, saved or recorded.
- **First task is a check, not a build (Claude's call).** Before anything else, a small test proves that
  `juce::WebInputStream` hands over a POST response bit by bit on macOS, against a local test server that sends
  one event every 200 ms. If it waits for the whole body instead, the first-pad target fails; work stops and Tarik
  chooses the next path, since any other way (curl, a native call) breaks the no-new-dependency rule.
- **Cancel.** Escape (or a new request) cancels the stream (`WebInputStream::cancel`, as ImageLoader does) and
  ends the program with what has arrived.
- **Errors** map to plain words in the strip: no key, network unreachable, HTTP status with Claude's own error
  message, stream ended early, timeout (Claude's call: 20 s with no bytes).

### 5.2 Stored messages and replay (spec/prompt.md section 7)

- **Recording format = the spec's stored-message format.** Each completed response is written as a stored
  message with marker lines (`]]>openui:content?library=sixteen%40<version>`, the program, `]]>openui:end`;
  spec/prompt.md :352-413). A marker-line reader and writer go in `transport/` and follow every MUST there (marker
  only at line start, last `content` wins, a held-back partial marker while streaming, markers never shown and
  never sent to the model).
- **Replay player.** Reads a stored message and pushes it into the Panel at a chosen rate (characters per second,
  elapsed-time based like `apps/gallery/GalleryWindow.cpp:246-263`). Replay shares the push path with Live, so a
  replay looks the same.
- **Where recordings live.** `recordings/` at the repo root (CLAUDE.md 5), embedded into Sixteen as binary data.
  The stored message keeps the request in its `context` section as JSON, `{"request": "...", "model": "..."}`
  (Claude's call; spec :372-376 lets the host define that JSON, and the request builder strips it before anything
  reaches the model). In Replay mode, the request text is matched (trimmed, case-insensitive) against the recordings' requests; no
  match shows "No recording for this request".
- **Capturing the real one.** After each Live response, Sixteen keeps the stored message in its app data folder.
  Recording request 1 for the repo is a manual step with Tarik's key (section 7); the recording is a real Claude
  response, never hand-written.
- **Hand-written test fixtures are allowed, outside `recordings/` (Claude's call).** Tests and early Replay work
  use small hand-written stored messages under `tests/`, each marked synthetic in its `context`. `recordings/`
  holds only real Claude responses. (The "no easy test signals" rule in CLAUDE.md 2.3 is about audio, not panels.)
- **Raw-stream test fixtures.** Separately, tests keep captured raw event streams (both formats) to test the two
  readers, including a stream that ends early and an error event.

### 5.3 The model's instructions (R12)

- **Spec export.** `ComponentRegistry::librarySpec()` (`render/ComponentRegistry.h:66`) already builds the
  library spec; part 1 writes it as `openui-spec.json` and commits it (R12), from Sixteen's registry (standard
  components plus Pad and PadGrid).
- **System prompt generator in C++.** Generates the prompt from the library spec and options, in the order and
  line formats of spec/prompt.md section 4-5 (:247-277): syntax rules, component list (`signature — description`),
  built-ins, tool section, hoisting and streaming guidance. Options for part 1: `toolCalls` and `bindings` on,
  `editMode` off, Sixteen's tools as descriptors, and a short Sixteen preamble (pad numbering 1-16, parameter IDs
  `pad3_cutoff`, the kit's sound names, "build pads one statement at a time").
- **Determinism (spec :216).** The prompt must be byte-identical to the reference generator for the same inputs.
  Check: a golden prompt produced once by the reference JS generator (`@openuidev/lang-core`
  `generateSystemPrompt`, spec :218) from the committed spec, committed as a test fixture; the C++ output must
  match it byte for byte. (Open: whether the reference generator is available offline; see section 8.)

### 5.4 Pad and PadGrid (registered through R11)

- **Pad** (`Pad(pad, label?)`): one pad by number 1-16. Registered with `ComponentRegistry::add` (R11); its
  factory captures Sixteen's note poster, so the renderer module stays free of audio code. Shows the number at
  the top and the label at the bottom (mockup `docs/mockups/light/2-pads.html`); the label defaults to the loaded
  sound's display name from the kit manifest (`kick_deep` → "Kick deep", Claude's call), and a label the model
  writes overrides it. Click posts note `35 + pad` (`PadKeys.h:16`) with velocity from click height, and a note-off
  on release. A note-off is harmless: pads are one-shots, and a note-off only ends a note-repeat hold
  (`dsp_core/pads/PadsDevice.cpp:269`), so `trigger_pad` sends its note-off straight after the note-on. Lights orange ("Playing") on its own click or a laptop key. **MIDI hits play but do not light the pad in
  part 1** (Tarik, 2026-12-16): lighting from MIDI needs an engine-to-screen readout, which part 2 builds once for
  the meters as well. Part 1 changes nothing in `dsp_core`.
- **PadGrid** (`PadGrid(pads)`): lays sixteen pads out in hardware order (top row 13-16, bottom row 1-4, the same
  as `PadKeys`), with square cells and a 2 px gap (mockup). Each Pad goes in the cell for **its own number**, not
  its place in the list (Claude's call), so the model can write pads in any order; the prompt says so. A Pad with
  a number outside 1-16, or a second Pad with the same number, is dropped with a diagnostic (R9). A pad that has not arrived yet leaves its cell empty,
  so the grid fills in as statements stream. The newest pad shows "Arriving" while the stream runs.
- Colours, sizes and type come from the light theme tokens and the mockup's inline styles.

### 5.5 Sixteen's tools (ToolProvider, R7)

- A Sixteen ToolProvider (`lang/Tools.h:17`) with two tools for part 1: **`trigger_pad`** (Mutation: pad,
  velocity; posts note-on then note-off through the engine note inbox, `Engine::postNote`) and **`list_samples`**
  (Query: name, length, tempo, key for each kit sound, from the manifest). The rest of the tool table is part 2.

### 5.6 The window (Sixteen editor)

- **Size** 960×640 (mockup), replacing today's 1200×800 placeholder; resizable with that as minimum (Claude's
  call).
- **Status strip** (48 px, top): "Sixteen", status square + text (idle / streaming with pad count / done / error),
  tempo and output meter display (fed from `$seq_tempo` and the analysis readout), Live | Replay switch. Live is
  the default when `SIXTEEN_API_KEY` is set, otherwise Replay (Claude's call).
- **Panel** (middle): one `render::Panel` with Sixteen's registry, tools and a `ParameterBridge`
  (`openui_audio`), plus `publishAnalysis` (`apps/sixteen/AnalysisFeed.h:15`) each display frame, so meters work
  when part 2 adds them. Light theme.
- **Empty state** (mockup `1-empty`): "Ask for an instrument." with suggestion keys. Part 1 shows only "Sixteen
  pads with a drum kit"; the other three return in part 2 when their components exist (Claude's call).
- **Request field** (64 px, bottom): "Ask" label, a `juce::TextEditor` (so the part-0 focus seam yields keys to
  it), Build button; Enter builds. Each Build replaces the panel (edit merging is part 2).
- **Lifetime order** (from part 0): processor outlives Panel, Panel outlives bridge; tools outlive Panel.

### 5.7 Save and reopen (small version)

- The processor keeps the current panel's stored message (text only). `getStateInformation` writes it into the
  reserved `Panel` node (`dsp_core/engine/SavedState.cpp:96`); `setStateInformation` reads it back. The editor, on
  opening, pushes and ends that text into its Panel, with no call to Claude. Parameter values already restore
  (Milestone 6), so bound controls come back where they were.

### 5.8 Part-0 items carried into part 1

- **Numbers typed into text controls:** an Input or Select bound to a number parameter must accept numeric text
  (a whole-string finite number) instead of rejecting it each keystroke; add the Input test the re-review asked
  for.
- **Real-time gate blind spot:** `tests/rt/rtsan_bridge_gate.py` also fails any report whose stack includes
  `ParameterBridge` or `openui::` (decision 018 names this gap).
- **Stuck note when focus moves:** when focus moves from the editor to any child (the request field, a Pad), every
  held pad key is released, so no note stays on.

## 6. Constraints

- Real-time rules (CLAUDE.md 2.4; dsp-spec section 6 with Amendment 14): nothing new on the audio thread. Only permitted locks: the graph node-callback lock and JUCE's parameter
  `listenerLock`.
- `lang/` stays GUI-free (`lang_gui_free` test); `transport/` depends on juce_core only.
- No new dependency beyond JUCE. No web view. No key in any file. No downloaded audio. No owner paths in repo
  files. Tests never open a network connection (`OPENUI_IMAGE_LOADER_OFFLINE`-style switch for transport).
- Library rules (spec/prompt.md :190-196): component names start uppercase; required props first.

## 7. What Tarik does

- Set `SIXTEEN_API_KEY` in his shell (never pasted into chat) when the live step is reached.
- Run the live request once in the Standalone and approve the recording that goes into `recordings/`.
- Approve the window runs and the Standalone launches the plan calls for.

## 8. Left to the builder, and open items

- Exact Claude streaming event names and the prompt-caching request shape: confirm in current Anthropic docs.
- Whether the reference prompt generator can run offline to make the golden prompt (it is a Node package; using
  it may need an install, which needs Tarik's OK). If not, the golden is the C++ output reviewed by hand against
  spec/prompt.md, and the byte-identical check is recorded as not verified.
- Replay speed default (Claude's call: about the live rate measured from the first real recording).
- How Pad derives velocity from click height (linear over the pad's height, Claude's call).
