# 013: Keep Milestones 6 and 7 ready for a modular product; build the modular product after submission

**Decision.** Before December 20 we do not add modular-synth features. We do make four cheap design choices
in Milestones 6 and 7 so a modular product built from text can grow out of Sixteen later without a rewrite.
The modular product gets its own design and plan after the entry is submitted.

**Why this came up.** On December 12, 2026, Tarik asked whether openui_juce could become something like a
modular instrument rack (a box of small building blocks, such as oscillators, filters, envelopes,
sequencers and effects, joined by virtual cables in any order), where the person describes the patch in
words and the model builds it. Two things were at stake: the entry closes on December 20 and adding scope now
risks it, and some Milestone 6 and 7 choices could make the modular version much harder later if made
carelessly.

**Options.**
1. **Plan and build the modular product now.** Cost: a second product's worth of work in the last eight
   days before the deadline, on top of Milestones 4 to 10.
2. **Ignore it until after submission.** Cost: nothing now, but Milestone 6 and 7 code written without it in
   mind may have to be rebuilt.
3. **Make Milestones 6 and 7 modular-ready now, plan the product later (chosen).** Cost: a few constraints
   on code we are writing anyway, and a design session after December 20.

**What we chose and why.** Option 3, proposed by Claude and agreed by Tarik on December 12, 2026.
The device rack already lets a request add devices and patch them together (CLAUDE.md 4.3, level 3), so the
entry already demonstrates "a patch from words" at the size of whole devices. The four constraints, none of
which changes the signed-off DSP spec:

1. **One table of kinds.** The kinds of engine a slot can hold (today the eight effect types) come from a
   single table, kind name to the code that builds it. A new kind of module is a new row, not new plumbing.
2. **Generic tools.** `add_device`, `connect` and `disconnect` name slots and ports in a general form
   (`slot:output` to `slot:input`), never a fixed list of pairs, so a new module kind needs no new tool.
3. **The Patch view draws what the graph holds.** The cable view registered through R11 reads nodes and
   connections from the graph's data, not from a hard-coded list of device kinds.
4. **The patch is text.** Saved connections are stored as readable text next to the OpenUI Lang panel, so a
   patch can be shared as a file and, because the model edits programs by statement name (R8), a person
   can say "make it darker" to an existing patch.

**What we gave up.** The modular product itself waits until after the contest. These design questions stay
open for that session:
- **Size of a block:** whole devices, as today, or small modules such as a single oscillator or envelope.
- **Modulation:** one module steering another (an LFO, a slow wobble, moving a filter). Nothing in the DSP
  spec covers this yet.
- **Polyphony:** whether every voice runs its own copy of the patch.
- **Feedback loops:** the spec currently refuses any connection that makes a loop (dsp-spec.md 2.1); modular
  patches often want them, behind a one-block delay.
- **Many module kinds:** the spec builds every effect type in every slot in advance, which suits eight
  types but not a hundred; the brief's other rule (prepare off the audio thread, then swap in a pointer)
  scales better.
- **Hosting other plugins:** JUCE's `AudioPluginFormatManager` and `KnownPluginList` exist in our copy of
  JUCE; safe scanning, crashes in third-party code and plugin licences are unexamined.
- **Teaching the model a large library:** how `list_modules` describes a hundred modules without
  overflowing the prompt.

**Engine options for the modular product** (added December 12, 2026, at Tarik's request, to be decided in
the design session):
1. **Our own modules only.** Every block is C++ we write and test against the DSP spec, as in Milestone 6.
   Safest and fully under our tests. Cost: the library grows only as fast as we can write and verify
   modules.
2. **Csound as the whole engine.** The model writes each instrument as Csound text as well as its panel, so
   any sound the language can express is available with no module library to build. Cost: model-written
   sound can be broken or dangerously loud, so it needs a fixed safety limiter and a loudness check after
   every generated instrument, and our measured DSP tests no longer cover what plays.
3. **Both: Csound as one module kind (chosen by Tarik on December 12, 2026, as the direction; details settled in the design session).** Our tested modules stay the backbone, and a
   "code" module holds a Csound instrument the model writes, sitting in the graph like any other block and
   fenced by the same limiter. This needs no extra plumbing if constraint 1 above holds: Csound becomes one
   more row in the table of kinds. Cost: two engines to maintain, and Csound has to be compiled away from the
   audio thread and crossfaded in, which is unverified.

**Prior art to study in the design session.** DISTRHO Cardinal (github.com/DISTRHO/Cardinal), suggested by
Tarik on December 12, 2026: an open-source modular synthesizer packaged as an audio plugin, built on VCV
Rack's code. It has already met several of the open questions above, so its documents are worth reading
first: plugin variants with fixed inputs and outputs (main, Synth, FX, Mini), "Host" modules that carry DAW
automation, time and MIDI into the patch, polyphonic cables, experimental plugin hosting inside the rack,
and a Mini variant that keeps the sound engine separate from the interface. The rule for using it: **ideas
and architecture only, no code and no artwork.** Its code is licensed GPLv3 or later, which would bind any
product that copies it, and some of its panel artwork is under non-commercial or custom licences
(Cardinal's README and docs/LICENSES.md). It is also built on a different framework (DPF), not JUCE.

Csound (csound.com, github.com/csound/csound), suggested by Tarik on December 12, 2026: a long-standing
sound-synthesis language that can be embedded in another program through its API. It points to a different
design: the model writes the instrument itself as Csound text, not only the panel, so the module library is no
longer the limit. Its licence is LGPL 2.1 (checked on GitHub), which suits an AGPLv3 entry and allows a closed
product that links it as a separate library (to be confirmed by a lawyer before any sale). Open questions for
that session: guarding against model-written instruments that are broken or dangerously loud (a fixed limiter
and loudness check after every generated instrument), compiling new instrument code away from the audio thread
and crossfading it in, and how Csound's named channels map to our `$variable` binding. Related prior art:
Cabbage (github.com/rorywalsh/cabbage), a framework for audio plugins written in Csound; its licence is not
stated in GitHub's metadata and must be read before anything is borrowed.

**How we'll know if this was right.** After submission, adding one new module kind (for example an LFO
effect type) touches only its engine, one table row and its tests: no tool, saved-state or cable-view code
changes. If any of those has to change, a constraint above was not kept.

**What actually happened.**

