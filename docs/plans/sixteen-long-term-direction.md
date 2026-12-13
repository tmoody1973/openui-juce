# Sixteen: long-term direction (after the entry)

**Status:** idea, not scheduled. Nothing here starts before December 20, 2026.
**Written:** December 13, 2026, from a conversation between Tarik Moody and Claude.
**Related:** decision 013 (modular-ready, not modular yet), decision 014 (the model arranges, never writes sound
code in the entry).

Internal planning only. The products named below are comparisons for our own thinking; none of them may be
named or imitated in Sixteen's interface or copy (CLAUDE.md 2.6 and 4.3). In the product, "inspired by" is the
only claim allowed.

## The question

Could Sixteen grow into something as powerful as Reason (Reason Studios) or Max (Cycling '74), and be open
source the way JUCE is?

## Short answer

Yes, as a multi-year project. The edge is not matching their feature lists. It is the thing neither has.

## What each one is

- **Reason** is a complete studio in a rack: instruments, effects and a sequencer, with cables on the back.
  Polished; patching is fixed at the level of whole devices. Roughly 25 years of work.
- **Max** is a blank canvas. You build your own instruments and tools from small boxes wired together, down to
  single-sample code (its "gen~" layer). Endlessly flexible, with a steep learning curve. Roughly 35 years of work.

**Where Sixteen sits today:** a small Reason, with Max-style patching at level 3 of the rack (CLAUDE.md 4.3).
Decision 013 already lays out the path toward Max: small modules, modulation, and a Csound "code" module, which
is Sixteen's equivalent of gen~.

## The edge

In both programs a person builds the patch by hand. In Sixteen you describe it in words, the model builds the
patch and the panel, and you keep editing in words ("darker", "add swing"). Do not try to out-feature them; make
describing a sound as good as patching one.

## Open source "like JUCE"

JUCE is not simply free. It is dual-licensed: free under AGPLv3, or paid for closed products. That is a proven
model Sixteen could copy.

| Project | Licence model | Lesson |
| --- | --- | --- |
| JUCE | AGPLv3 or paid commercial | Dual licensing funds the work |
| Pure Data | BSD (permissive), free | Max's open-source sibling, written by Max's original author; large community, rough user experience |
| VCV Rack | GPL core, paid premium modules | An open core with a paid add-on store works |
| Cardinal | GPL, all free | Packages a modular rack as a plugin (prior art in decision 013) |

## Rough path

1. **The entry:** the fixed rack, as planned (Milestones 5 to 10).
2. **Small modules:** oscillator, filter, envelope, LFO, using the single table of kinds from decision 013.
3. **Modulation, polyphony and feedback loops:** the open questions listed in decision 013.
4. **The Csound code module:** model-written sound, fenced by a fixed limiter (decision 013, option 3).
5. **A module kit for other people:** anyone writes a module, registers it, and the model can patch it. This is
   where open source pays off: the community grows the library.
6. **Hosting other plugins inside it:** unexamined (decision 013).

## Cautions

- **Naming:** Sixteen's product, interface and copy cannot name or imitate Reason or any other rack software
  (CLAUDE.md 4.3).
- **Timing:** none of this before December 20. The entry scores the renderer, and every hour spent here comes
  out of Milestones 5 to 10.

## Open question for Tarik

When you picture this finished, which person are you building for?

- someone who wants to **play and produce** quickly (the Reason side), or
- someone who wants to **invent their own instruments and tools** (the Max side)?

Both are valid. They lead to different products. Answer before the post-submission design session.

**Tarik's answer (December 13, 2026):** both, and above all people who are curious about electronic
production but do not know the technical side or where to start. Not a song generator in the style of Suno:
the person makes the music, and the AI builds the instrument and helps them understand it.

**What this implies for the design (Claude's proposal, not yet decided):**
- **One product with layers, not two products.** Start on the play-and-produce side: ask, get a playable
  panel, make a beat in minutes. Let the person open the hood later and find the patching and module side
  underneath, the same instrument all the way down.
- **The panel teaches.** OpenUI can put explanation next to controls in one panel (Markdown, Callout, Steps
  components), so a generated filter can arrive with one line saying what a filter does and a prompt to try
  turning it. No other instrument generates its own lesson alongside its controls.
- **Positioning:** "AI builds the instrument, you make the music," the opposite of a song generator.

## Market evidence (searched December 13, 2026)

Evidence is mixed. These are search-result snippets, not full reports read end to end.

- **Market size is real but the estimates disagree.** Reports put music production software at USD 1.63
  billion in 2026 (Research and Markets), USD 4.76 billion (Contrive Datum Insights) and USD 8.10 billion
  (Value Market Research). Treat any single figure as unreliable.
- **The beginner barrier is a recognised problem.** Coherent Market Insights names the high cost and steep
  learning curve for beginners as major factors holding the market back; Market Research Future names
  learning resources that draw in beginners "who may have previously felt intimidated" as a growth driver.
- **Producers reject generated songs.** MusicTech (November 2025) reports a study in which over 80% of
  producers are against AI-generated songs and 81% support clear labelling. Sound On Sound's "AI & Music
  Tech in 2026" reports worry that AI tools compromise creative intent and individuality.
- **Producers do use AI as a tool.** Tracklib's 2024 survey of 1,107 producers found 25% used AI in making
  music (as summarised by wearethemusicmakers.co).
- **The democratising hope exists among musicians.** A 2025 interview study (AI & Society, Springer) records
  hope that AI makes production accessible to people without formal training.

**Reading of the evidence (Claude):** a market for "AI that helps you make it yourself" is plausible and
fits where producer sentiment sits. The risks: beginners already have free starting points (GarageBand,
BandLab), beginners spend little, and the claim that people feel they made the music themselves has to be
tested with real beginners, not assumed.

## Not verified

These came from general knowledge, not from sources checked for this document. Confirm before using any of them
in public copy or a decision:

- the "roughly 25 years" and "roughly 35 years" figures;
- each licence in the table above (only Cardinal's GPL was checked, in decision 013);
- that Pure Data's author also wrote the original Max;
- that VCV Rack sells premium modules alongside a GPL core.

## After submission: the teaching sidebar becomes a course

Decision 015 puts a collapsible teaching sidebar in the entry, showing "Explain this" as a step-by-step
mini-lesson. After December 20 it grows into a full beginner course:

- **Lessons we write and review, saved as OpenUI Lang files and replayed** (the same replay path as R14), so a
  lesson is identical every time and never depends on a model call. Starting path: what a beat is; kick, snare
  and hat; swing; filters; envelopes; synth basics; effects and the signal chain.
- **Same rules as the mini-lesson:** one idea per step, something to do in every step, a check, visible progress.
- **"Point at it":** a lesson highlights the control it is talking about in the rack. Needs a renderer feature to
  find a live control by statement name across panels and draw a highlight on it.
- **Open questions:** who writes and reviews lessons; whether finished progress is saved per user; whether
  lessons can adapt (the model picks the next lesson from what the person has done).

## After submission: the rest of "Explain this"

From Tarik's requirement set X1 to X11 (decision 015 lists what the entry builds). Left for later:
- **X2 right-click "What does this do?"** on any control; needs care because hosts put their own automation
  menu on right-click of plugin controls.
- **X4 Highlight:** the explained control is outlined in the rack and lit in the flow strip, in the accent
  colour, clearing when the explanation closes.
- **X6 "Why does it sound like that?":** name the one to three controls or modulations most responsible and
  offer Try it on each; needs a defined neutral value per control and the modulation work (groups A and F).
- **X7 Compare:** after an edit, list what changed with before and after values and an instant, lossless A/B.
- **X8 Show the code:** for a Csound device, link each control to the code line that reads it.
- **X9 Levels:** plain or technical explanations, plain by default.
- **X1 for Csound devices.**
- **X3's undo step:** the sweep recorded as one undoable step, once Sixteen has undo.

## After submission: sound features from the December 13 comparison

Decision 016 keeps these out of the entry; each needs a DSP spec change Tarik signs off:
- A third oscillator; FM, hard sync and ring modulation between oscillators.
- A wave bank with morphing; drawing an oscillator's partials (harmonic by harmonic).
- Two filters per synth (low, high, band pass, notch, comb) in series or side by side.
- Three LFOs, free or tempo-locked, routable to any parameter (also needed for "why does it sound like that?").
- Envelopes for filter and pitch, not only volume.
- More effects: fuzz, flanger, a separate crusher.
- Granular: play a recording as a cloud.
- AAX (Pro Tools): needs an Avid developer agreement and Avid's signing tools.

## Tracking

Everything in this file is tracked in Linear project P-MOO-46, "Sixteen after Dec 20" (Backlog until the entry ships): engine growth MOO-974 to MOO-981, learning MOO-982 to MOO-984 and MOO-971, platform MOO-985 to MOO-989.
