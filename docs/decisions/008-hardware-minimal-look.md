# 008: A hardware-minimal look for the light theme and for Sixteen

**Decision.** The renderer's light theme, and Sixteen itself, take their look from the principles of
small hardware instruments of the kind Teenage Engineering makes: a warm off-white ground, graphite
controls, one loud orange accent for whatever is live, chunky square keys on a tight grid, tiny
uppercase labels, thin-line icons and a black display strip. The likeness of any real product is not
copied.

**Why this came up.** On December 12, 2026, Tarik shared images of the EP-133 K.O. II, the OP-1 and the
Porta 4-track, plus an SVG of the EP-133's display artwork, and said he wants that style for the
OpenUI components. Two things were at stake. Requirement R15 already asks for a light and a dark
theme, so the style had a natural home. But the project brief (CLAUDE.md 2.6) forbids "the name,
logo, styling or advertising of any existing sampler or drum machine", and the EP-133 is one. A
public entry that looks like a copy of a commercial product invites a trade-dress complaint and
weakens the claim that Sixteen has its own identity.

**Options.**
1. **The look shapes the renderer's light theme only.** Sixteen keeps the dark charcoal mockups. Cost:
   the style Tarik likes would not reach the example app people see in the demo.
2. **The light theme and Sixteen both take the look, as principles (chosen).** Cost: the four Sixteen
   mockups in `docs/mockups/` are redrawn, the agreed charcoal palette in CLAUDE.md 4.4 is replaced
   as Sixteen's default, and every styling choice has to be checked against "principle, not
   likeness".
3. **Park it until Milestone 5.** Cost: nothing now, but the Sixteen mockups would be built twice if
   the decision came later.

**What we chose and why.** Options 1 and 2 together. Claude recommended option 1. Tarik chose to
apply the look to both the light theme and Sixteen on December 12, 2026. The brief's rule stays in
force, so the line is drawn like this:

- **Taken (principles):** warm off-white ground, graphite keys, a single orange-red accent (our
  existing `#FF7A45` already fits), square keys on a grid with hairline gaps, small uppercase labels
  printed beside a control rather than on it, thin-line icons (the bundled Lucide set already is),
  a black display strip with segmented numerals, two-tone function keys.
- **Not taken (likeness):** any product's key layout or numbering, the OP-1's four-colour knob set,
  the EP-133 display artwork in the SVG Tarik shared (it is that company's own artwork and is not
  put in the repo), product names, logos, the house typeface, the Japanese subtitle treatment.

The dark theme stays as the charcoal palette of the existing mockups, so R15's run-time switch shows
both.

**What we gave up.** A redo of four mockups before Sixteen's interface is built. The signed-off
charcoal palette stops being Sixteen's default. A typeface must be found whose licence allows bundling
in an AGPLv3 app. And there is a judgment risk on every screen: a look built on another company's
principles can still drift into resemblance, which only a deliberate side-by-side check catches.

**How we'll know if this was right.** Before Sixteen's interface work in Milestone 7, the redrawn
mockups are put beside the reference photos. Someone who has not seen this note should be able to
say "that is in the same spirit" but not "that is an EP-133". Tarik approves the mockups before any
Sixteen UI code is written. In Milestone 5, the theme switch shows both themes on every component in
the gallery.

**What actually happened.**

