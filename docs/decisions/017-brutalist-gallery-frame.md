# 017: Give the fixture gallery a brutalist frame; leave every component in the three themes

**Decision.** The gallery's own frame (sidebar, header, counters, the source-beside-render layout) takes a
brutalist style: hard black rules, a visible grid, monospace labels and raw counts. The 82 components inside
it keep the light, dark and high-contrast themes exactly as a renderer user gets them.

**Why this came up.** On December 13 Tarik asked whether the gallery could use a brutalist design as a nice
touch. The gallery is the screen judges use to check spec coverage (82 of 82 components, 59 of 59 fixtures),
so its look shapes their first impression of the entry. Tarik named the feeling a judge should have in the
first five seconds: "Oh wow, what a great use of an OpenUI renderer for C++ and JUCE, and this is rigorous."
At stake: a gallery that looks generic, or one so styled that a judge cannot tell what the renderer really
draws.

**Options.**
1. **Brutalist frame only.** The frame gets its own small set of colours and type, separate from the
   renderer's themes and outside the 82-component count. Cost: about half a day in Track 4, one more mockup
   to approve at Task 4.2; no change to the 246 snapshot baselines.
2. **A fourth "brutalist" theme for every component.** Cost: 82 more snapshots, another contrast pass and
   another set of colours to approve, in the last week. Judges do not score a fourth theme.
3. **Leave the gallery plain.** Cost: nothing to build, but the one screen judges study says nothing about
   the care behind it.

**What we chose and why.** Option 1, Tarik's call (December 13, 2026), on Claude's recommendation. "Rigorous"
comes from structure shown in the open: numbered components, named fixtures, raw counts, the OpenUI Lang
source beside each render. "Oh wow" comes from motion: the panel streaming in beside its source while the
counters climb. The frame stays monochrome; the accent orange marks only what is live, such as the stream
counter while tokens arrive. This keeps the frame compatible with decision 008's hardware-minimal look, and
close in spirit to the high-contrast theme.

**What we gave up.** Two visual languages share one window: a loud frame around calm components. If the
frame is too heavy it competes with what it frames. The frame also adds code to the gallery app that is not
part of the renderer module. It must not imitate any existing product's styling (CLAUDE.md 2.6).

**How we'll know if this was right.** At the Task 4.2 stop, Tarik sees the frame mockup next to the contact
sheet and can tell the frame from the components at a glance. Later: at least one person who has not seen the
project, shown the gallery for five seconds, describes it with words like "thorough" or "serious" rather than
"busy".

**What actually happened.**

