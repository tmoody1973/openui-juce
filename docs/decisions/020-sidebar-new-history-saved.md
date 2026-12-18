# 020: Sixteen gets a left sidebar with New, History and Saved instruments, in the entry

**Decision.** Sixteen gains a "New" button and a sidebar that slides out from the left with two lists:
History (every request so far; clicking one returns the panel and the sound to that version) and Saved
instruments (instruments the player named and kept, loadable again into any session). Built in Milestone 7
part 2, after Tarik approves a light-theme mockup.

**Why this came up.** On December 18, 2026, Tarik asked for Sixteen to feel like the Claude app: a way to start
fresh, a list of what you asked for, and a place to keep instruments you made. At stake: without it, an
instrument lives only inside one DAW project and earlier versions are reachable only by undo.

**Options.**
1. **All three in the entry: New, History and Saved instruments (chosen).** Cost: roughly half a day in
   Milestone 7 part 2, plus a mockup round before building.
2. **New and History in the entry, Saved instruments after December 20.** Cost: smaller, since History is the
   visible face of the versions already planned (decision 016), but no library in the demo.

**What we chose and why.** Option 1, Tarik's call (December 18, 2026), on Claude's recommendation. Most of it
reuses work already planned or built:
- History lists the versions from decision 016; clicking a row restores that version, so the controls keep their
  identity and the sound follows the restored parameter values.
- Saved instruments stores what a DAW project already saves (parameter values plus the panel's OpenUI Lang
  source, CLAUDE.md 4.2) as a named file, and loads it back with no model call.
- "New" clears the panel and resets the rack to its empty state; the previous instrument stays in History.

Rules it keeps:
- CLAUDE.md 4.4: the main window stays one request field and the panel, not a chat log; the sidebar is a list,
  closed by default.
- The Explain sidebar (decision 015) stays on the right; this one is on the left.
- Decision 008: a light-theme mockup in `docs/mockups/light/` is approved by Tarik before any UI code.
- Real-time rules (CLAUDE.md 2.4): loading an instrument decodes samples and prepares effects off the audio
  thread, then swaps them in.

**What we gave up.** Half a day of Milestone 7 part 2 that could have gone to the remaining requests or rack
levels. Saved instruments are local files on one machine: no sharing, sync or online library.

**How we'll know if this was right.** In a test, loading a saved instrument restores the same panel and the same
parameter values as when it was saved; clicking a History row returns the exact earlier panel; the sidebar
appears in the video.

**Settled with the mockup (December 18, 2026, Tarik approved `docs/mockups/light/6-library`).**
- Only one sidebar is open at a time: opening Library closes Learn, and the other way round. Both at once would
  leave the rack about 330 px wide, too narrow for a synth's knobs.
- History is saved with the instrument, the same way the panel text is, so it survives quitting the app.
- Saved instruments live in `~/Library/Sixteen/instruments/`, next to the existing recordings folder. (JUCE's
  user application data folder on macOS is `~/Library`.)
- Still for the builder: the file format (likely the panel's OpenUI Lang text plus the parameter values).

**What actually happened.**
