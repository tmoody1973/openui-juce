# 016: Store each effect slot's type as a number from 0 to 63 that never changes length

**Decision.** Each effect slot's type (`fx{n}_type`) is a whole-number setting from 0 to 63. Numbers 0–7 are
the eight effects in the signed-off spec, 8–12 are held for the five effects in Tarik's example-instrument
notes (group E), and 13–63 are free for kinds nobody has planned yet. This amends one row of
`docs/dsp-spec.md` section 3.3.

**Why this came up.** Hosts (the music programs that load a plugin, such as Logic or Ableton) record
automation, a saved line of how a setting moves over time, as a position between 0 and 1. For a list
setting, JUCE works that position out as the item's number divided by the list length minus one
(`juce_AudioParameterChoice.cpp:47–49`). So if the list of effect types ever gets longer, every recorded
position points at a different effect: a song that switched to Reverb would switch to something else. The
signed spec had a list of 8; the example instruments add 5; decision 013 expects more kinds later. The
parameter list is fixed when the plugin loads, so Milestone 6 is the cheap moment to choose.

**Options.**
1. **A fixed number from 0 to 63 (chosen).** Its 0-to-1 position is the number divided by 63
   (`juce_AudioParameterInt.cpp:44–49`), and 63 never changes, so a kind keeps its position for good. Cost:
   hosts show a stepped value with names instead of a short dropdown, and numbers with no effect built yet
   pass sound through unchanged.
2. **A list of 13 now.** Clean dropdown. Cost: closed for good; any kind after those 13 breaks saved
   automation.
3. **Keep the signed list of 8.** No change today. Cost: adding the example-instrument effects later moves
   every saved automation line for effect type.

**What we chose and why.** Option 1. Proposed by Claude; Tarik chose it on December 13, 2026. It is the only
option that keeps decision 013's promise that a new kind of module is "a new row, not new plumbing" without
breaking anyone's saved songs.

**What we gave up.** A tidy 8-item menu in the host's own parameter view. Sixteen's own saved state was never
at risk (JUCE saves the number itself, `juce_AudioProcessorValueTreeState.cpp:150`); the cost lands on host
automation display only.

**How we'll know if this was right.** When the first group E effect is added, an automation lane recorded
before the change still selects the same effect after it, and the change touches only that effect's engine,
one row of the kind table and its tests.

**What actually happened.**

**In my words.**
