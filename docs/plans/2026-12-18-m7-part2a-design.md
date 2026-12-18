# Milestone 7, part 2a: requests 2 to 9 working live (design)

Written December 18, 2026. Status: approved by Tarik on December 18, 2026, with Amendment 15 signed. Follows part 1 (`2026-12-16-m7-part1-design.md`,
merged to local `main` at d4e0d4b) and its carry-over list (`m7-part1-carry-over.md`).

## 1. Intent

CLAUDE.md section 4.4 lists nine requests Sixteen must answer live and from recordings. Part 1 made request 1 work
("Give me sixteen pads with a drum kit"). Part 2a makes requests 2 to 9 work, with every generated control playing
real audio. Sixteen is the required working example for the renderer entry; these requests are what the video and
the judges will try. The rest of part 2 (MCP tool provider, versions and the Library sidebar, Explain, dark theme)
builds on top of 2a and has its own design.

## 2. What Tarik decided (December 18, 2026)

- **Order of part 2:** 2a requests 2–9, then 2b MCP provider, 2c versions + undo + Library sidebar + envelope,
  2d Explain sidebar, 2e dark-theme switch. Part 3 keeps only rack level 3 (free patching).
- **Rack level 2 moves into 2a.** The eight effect slots are unconnected today, so they process silence
  (`m7-entry-criteria.md` item 3). Requests 6, 8 and 9 need routing.
- **Loops in the sample table are auditioned through a hidden preview player** (option A): one extra sample voice with
  no host parameters, and a new `audition_sample` tool. Needs DSP spec Amendment 15 (section 6), signed by Tarik
  before any of its audio code.
- **Devices appear through a `Device` component** (option A, after the builder check). Mutations only run from a
  click (spec/language.md: "runs only through `@Run`, never on load"), so a tool cannot add a device when a reply
  arrives. A `Device` on the panel switches its slot on; removing it switches the slot off.
- **"Before the synth's filter" keeps the signed spec 2.4** (option A): the delay takes the synth's sound before its
  filter, and the synth's filtered sound still goes to the output. The panel's copy says "the delay now hears the
  synth before its filter".
- **Build one request at a time** (option 1): each slice ends with a request you can play and record. Routing lands
  as its own slice just before request 6.

## 3. Non-goals and anti-goals

- No level 3 (`connect`, `disconnect`, the Patch component): part 3.
- No versions, undo, Library sidebar, Explain or dark theme: parts 2b–2e.
- No new sound features beyond the preview player (decision 016). No change to any signed DSP value.
- **Anti-goal:** a request that renders but plays nothing, or a control whose sound does not change. Each slice is
  done only when its request plays audibly from a generated panel.
- **Anti-goal:** a later request resetting an earlier device's values (R8). Every slice keeps the earlier panels.

## 4. Approaches considered

1. **One request at a time (chosen, Tarik).** Each slice adds the tools and components its request needs, then the
   recording. Cost: a tool or component may be revisited by a later slice.
2. **Layer by layer** (all tools, then all components, then routing, then recordings). Cost: nothing works end to end
   until the end; a late problem risks every request.

## 5. Design: the slices, in build order

Every slice follows the same shape: (a) tools and components, each with tests first; (b) the model's instructions
updated (tool descriptors and component guidance in `SixteenPrompt`, `openui-spec.json` regenerated and its golden
file updated); (c) Tarik runs the request Live in the Standalone and the reply becomes a bundled recording;
(d) Replay of that recording is checked to play offline. Components register through R11 only, in
`modules/openui_audio/components/`, like `Pad` and `PadGrid`. Tools join `SixteenTools` (R7).

### S1. Follow-up requests edit the panel (prerequisite for every later slice)

Part 1 sent every request as a fresh program (`editMode` off, `SixteenPrompt.cpp:93`). Requests 2 to 9 are edits.
- Turn on the spec's edit mode (spec/prompt.md 6.4): the host sends the current program with each request; the model
  answers with only the changed statements; the host merges them by statement name after streaming ends (R8, the
  `editing/` fixtures already pass in the renderer). The saved panel source is the merged result.
- The request text and the current program are the model's context; earlier replies are not resent.
- Done when: request 2 adds controls and request 1's pads keep their values, identity and sound.

### S2. "Add swing and a filter on every pad"

- **Knob** component: rotary `Slider` plus `Label`, bound by the binding rule; range, unit and skew come from the
  parameter, never from the model (CLAUDE.md 4.2).
- **`set_pattern`** (Mutation): `{ pad: 1–16, steps: [16 booleans or velocities] }` writes one pad's pattern through
  `Engine::setPattern`. Swing only changes something audible when a pattern plays, so the model also places a play
  control bound to `$seq_play`.
- Copy rule from Amendment 13: in a DAW, play follows the host transport; the play control's label says so when a
  host transport is reported.
- Done when: turning the generated swing knob audibly changes the groove of a playing pattern, and the pads from
  request 1 keep their values.

### S3. "Turn on 1988 mode"

- **`load_sample`** (Mutation): `{ pad, name }` loads a library sample onto a pad on the loader thread, then swaps it
  in (CLAUDE.md 2.4). With `pads_cap` on, it refuses a load that would pass 26.0 s and answers the needed and
  remaining seconds (spec 5). Settles the carried item "`remainingSeconds` meaning across refusal reasons": remaining
  is always `max(0, 26.0 − used)`, whatever the reason.
- Publish `$pads_seconds_used` and `$pads_seconds_left` as read-only variables (spec 5).
- **Progress** component (`ProgressBar`) for seconds used out of 26.
- Re-measure P12 through `load_sample` (entry criterion 1).
- Done when: the generated switch turns lo-fi on audibly, the counter shows seconds left, and a load past the cap is
  refused with the numbers.

### S4. "Show me every sample with its tempo and key"

- Uses `list_samples` (exists) and the renderer's Table (sortable).
- **`audition_sample`** (Mutation, new): `{ name }` plays that library sample through the preview player;
  `{ name: null }`, or the name already playing, stops it. Answers `{ name, seconds }`. Kit rows may also use
  `trigger_pad`; loops use `audition_sample`.
- "Send to pad" on a row uses `load_sample`.
- **Waveform** component (`AudioThumbnail`) showing one library sample.
- Done when: every row, loops included, can be heard; sorting works; a row can be sent to a pad.

### S5. "A bass synth, two detuned oscillators, slow attack"

- **`list_devices`** (Query): every slot, its kind, active, position, bypass, input (CLAUDE.md 4.3).
- **Device** component (R11), Tarik's choice: `bass = Device("synth", 2, [children])`, with kinds `pads`, `synth`
  (slot 1–3) and `effect` (slot 1–8, plus an effect type name). While it is on the panel its slot is active; an
  effect's type is set through `Engine::setEffectType` when the Device appears or its type argument changes. It
  draws the device header from CLAUDE.md 4.3 (position number, name, kind, bypass switch bound to `{dev}_bypass`,
  move up and down, remove). Rules:
  - it acts only once its statement is complete and streaming has ended (spec "interactive features wait", the same
    hold PadGrid uses), so a half-written `Device("syn` never switches anything;
  - a slot already used by another Device on the panel gets a diagnostic and stays as it is;
  - a device removed with its header button stays removed after save and reopen, even though the statement is still
    in the program until the next edit (builder chooses how; a test pins it).
- **`add_device`** (Mutation): `{ kind, position?, effect_type? }` for buttons (for example "add another delay"):
  activates the lowest free slot and answers its number. No free slot: answers which devices could be replaced
  (CLAUDE.md 4.3). Requests use the Device component, not this tool.
- **`list_modules`** and **`list_parameters`** (Queries) as listed in CLAUDE.md 4.2.
- **Keyboard** component (`MidiKeyboardComponent`): its note events go to the engine through the lock-free note inbox,
  never through `MidiKeyboardState` into the audio thread (it locks). `Engine::postNote` gains a MIDI channel so the
  keyboard plays on its synth's channel 2–4 (spec 2.2).
- **Scope** component (`AudioVisualiserComponent`) fed from the analysis readout on the message thread.
- Done when: the generated knobs shape a playing synth; the on-screen keyboard plays that synth and only it.

### S-R. Rack level 2 routing (before request 6)

- `Engine::rebuildConnections` derives connections from positions, bypass and `fx{n}_input` exactly as spec 2.4 says
  (Auto = nearest device above; same input: lower position wins, the other gets silence and a diagnostic; a loop is
  refused with silence and a diagnostic; equal positions order by device index).
- Changes crossfade over 20 ms (spec 4); `Engine::setActive` gains that fade (carried item).
- The processor re-reports latency after a rebuild (carried item).
- Entry criteria 3 and 4: re-run X1, R2 and ALLOC_G10 with effects routed and signal flowing; extend the C1 type row
  to all eight effect kinds.
- Done when: an effect placed after the pads audibly processes them, and the routing tests pass.

### S6. "Three-band EQ, a compressor and an output meter"

- The effect devices arrive as `Device("effect", n, "EQ")` and `Device("effect", m, "Compressor")`; the type is set
  through `Engine::setEffectType` (the only writer of per-type defaults, carried item).
- **`set_effect`** (Mutation): `{ slot, type }` for buttons that change an effect's type; same engine call,
  crossfaded.
- **Meter** component bound to `$meter_peak_l/_r` and `$meter_rms_l/_r`; **Spectrum** component bound to `$spectrum`.
- Done when: the EQ and compressor knobs audibly change the sound and the meter moves with it.

### S7. "Is this ready for broadcast?"

- **`capture_loudness`** (Query): integrated loudness, true peak, loudness range so far, and the loudest moments
  (time, short-term LUFS), from a new loudness history kept off the audio thread (carried item).
- **LoudnessMeter** component bound to the loudness read-only variables.
- The panel: a pass/fail card against a stated target, a loudness-over-time line chart (renderer's LineChart), and a
  Table of the loudest moments. Claude's call: the default target is EBU R128 broadcast, −23 LUFS integrated and
  −1 dBTP true peak, named on the card; the model may use another target if the person names one.
- Done when: the card's numbers match `capture_loudness` and the chart shows the session so far.

### S8. "Add a bass synth and a delay after it"

- No new tools: two `Device` statements (a synth, then a Delay effect after it, input Auto) merged into the panel.
- Done when: both devices join the rack under what is there, play together, and nothing already in the rack resets.

### S9. "Move the delay before the synth's filter" / "bypass the delay" / "remove the synth"

- **`move_device`** (Mutation): `{ device, position, input? }`, used by the header's move buttons. A spoken "move"
  request is an edit that changes the Device's position or the effect's `fx{n}_input` binding. "Before the synth's
  filter" sets the delay's input to that synth's pre-filter tap, as spec 2.4 defines it (Tarik: keep the spec), and
  the copy says "the delay now hears the synth before its filter".
- **`remove_device`** (Mutation): used by the header's remove button; deactivates the slot (20 ms fade). A spoken
  "remove the synth" is an edit that deletes the Device statement.
- Every device panel gets the header from CLAUDE.md 4.3: position number, name, kind, a bypass SwitchItem bound to
  `{dev}_bypass`, move up and down Buttons, a remove Button. All standard components.
- Done when: each of the three requests changes both the rack on screen and the sound.

### Carried items folded in

- Host restore while the window is open redraws the panel (part-1 final review M2): S2.
- Two PadGrids on one panel: the second reports a diagnostic and stays empty; one grid owns the pads. S2.
- Empty Build during a running reply leaves the streaming indicator alone: S2.
- Replay's exact wording: every bundled recording appears as a suggestion button on the empty panel (Tarik,
  December 18). The first slice that adds a recording adds the buttons.
- `seq_play` in a stopped DAW: copy rule in S2.

## 5a. Rules settled after the builder check (Claude's calls unless marked)

- **Mutations run only from a click.** The spec says `Mutation` "runs only through `@Run`, never on load"
  (spec/language.md, line 417), and a model-declared default never moves a bound parameter (part-0 design). So a
  request cannot change the engine just by being rendered; anything that must happen on arrival needs another route
  (Tarik chose the `Device` component, S5).
- **Slot numbers are written by the model, from the current program.** With edit mode on, the model sees which slots
  the panel already uses and takes the lowest free one. Recordings therefore carry fixed slot numbers.
- **Positions:** a new device goes after the last active one; removing a device closes the gap (later devices move up
  one); `move_device` shifts the devices between the old and new place. Each changed position is written as a
  parameter with a gesture, so bound headers update.
- **Restore:** the engine's saved rack (active set, positions, patterns, pad sources) and the saved panel source are
  both restored; the panel re-renders over an engine that is already in the right state.
- **"A filter on every pad":** one Cutoff knob per pad, each bound to its own `pad{n}_cutoff` (the binding rule, no new
  Knob API), laid out compactly. Revisit after the S2 recording if it looks crowded.
- **Replays chain in order** (1, then 2, ...). The suggestion buttons list the recorded requests in that order. Until
  part 2c adds "New instrument", a replay applies onto whatever panel is showing.

## 6. DSP spec Amendment 15 (signed by Tarik, December 18, 2026; now in `docs/dsp-spec.md`)

Proposed text, to be added after Amendment 14 in `docs/dsp-spec.md`:

> Amendment 15, 2026-12-18, Tarik's decision for Milestone 7 part 2a: **preview player**.
> - One extra sample voice that is not a pad and has no host parameter. It plays one library sample (kit or loop)
>   once from start to end at the file's own pitch (read rate = file rate / fs, the pad voice's 4-point Hermite
>   interpolation), at 0 dB gain, centre, with no filter, lo-fi or envelope.
> - Start and stop use the pad voice's 5 ms raised-cosine fade (Amendment 11). Starting a new sample fades the
>   current one out first. When the sample ends it stops.
> - Its output joins the master sum, before master volume and the limiter, so it is heard at the same level as the
>   rack and shows in the meters and loudness.
> - Decoding runs on the loader thread; the decoded buffer reaches the audio thread by pointer exchange; the old
>   buffer is freed off the audio thread (rule 6). It does not count toward the 26-second limit, is not saved and is
>   not affected by MIDI or the sequencer.
> - Test: with fs equal to the file rate, output after the fade-in equals the file's samples within 1e-6; idle
>   output is exactly 0; process allocates nothing.

**Owner decision inside the amendment:** whether audition sound should count in the broadcast loudness check.
Proposed: yes, it joins the master like everything else (simplest; a person auditioning during a check hears what is
measured). The alternative, keeping it out of analysis, needs a second mix point.

## 7. Constraints

- All of CLAUDE.md 2.3, 2.4 and 2.6. The audio thread only reads atomics and lock-free queues; permitted locks are the
  graph node-callback lock and JUCE's parameter `listenerLock` (Amendment 14). No `rtsan.supp` additions.
- `docs/dsp-spec.md` is only changed by Amendment 15, after Tarik signs it. No test threshold changes.
- Parameter list fixed at load: the model activates slots, never creates parameters.
- Each tool's bad input answers `{ ok: false, code: "tool-error", message }`, plain and path-free, as in part 1.
- Keys from the environment only (`SIXTEEN_API_KEY`).

## 8. What Tarik does

- Signs Amendment 15 (or changes it) before S4's audio code.
- Runs each request Live in the Standalone at the end of its slice, with the exact wording from CLAUDE.md 4.4, and
  says yes to bundling the reply as a recording.
- Listens: each slice's "done when" is partly by ear.

## 9. Left to the builder, and open items

- Exact JSON shapes of tool answers beyond what is named here, following part 1's style.
- Whether the Scope reads a new analysis feed or the existing readout; whichever adds no audio-thread work.
- **Open for Tarik, not blocking 2a:** the entry criteria's MIDI CC64 (sustain), CC123 (all notes off) and pitch bend
  (spec is silent; no request needs them). Proposed: after submission. Also the two owner notes (master limiter's
  linear on/off crossfade; pad regions under 5 ms starting below full gain): proposed, leave as is.
- Request wording: Replay needs the exact recorded text; Live accepts any wording.
