# Sixteen light mockups: notes for approval

These four screens redraw `docs/mockups/1-empty`, `2-pads`, `3-synth` and `4-rack` in the light look
chosen in decision 008 (`docs/decisions/008-hardware-minimal-look.md`). The window size (960 by 640),
the regions and the content are the same as the dark originals. Only the look changed. The dark
originals stay as they are and become the dark theme reference.

Each `.html` file is self-contained. It uses only fonts already on the machine, so nothing is
downloaded. The `.png` beside it was rendered from that HTML with the Google Chrome already installed
on this Mac, in headless mode (no window), at 1920 by 1280 pixels, the same size as the original PNGs.
Knobs and segment numerals are drawn by two small functions in each file (`knobSVG`, `segSVG`), so the
geometry is written down once and is easy to copy into JUCE paint code.

These are web drawings for reference only. Sixteen is native JUCE and never uses a web view.

## Words used here

- **Ground**: the background colour everything sits on.
- **Accent**: the one bright colour, kept for whatever is live or has just changed.
- **Hairline**: a line or gap one or two pixels wide.
- **Graphite**: a very dark warm grey, used for keys and knob caps instead of pure black.
- **Two-tone function keys**: two kinds of square button. Dark graphite keys are the main action or the
  selected choice. Light grey keys are secondary actions or unselected choices.
- **Segmented numerals**: digits built from seven bars, the way a pocket calculator shows numbers. Unlit
  bars stay faintly visible.
- **Display strip**: a small black window that holds numbers, meters and waveforms.
- **Contrast ratio**: the WCAG measure of how readable text is against what is behind it, from 1:1 (no
  difference) to 21:1 (black on white). Normal text needs at least 4.5:1.

## What changed on each screen, and why

### 1. Empty panel (`1-empty`)

- Ground went from charcoal to warm off-white. Decision 008 makes this Sixteen's default look.
- The wordmark is "Sixteen" in the system sans, bold, normal case. The dark version spelled it in
  spaced capitals in a downloaded display face. The new one is plainer and owes nothing to any product.
- The idle indicator is a hollow square rather than a grey dot. Square shapes run through the whole
  look. A hollow mark reads as "off" without needing a colour.
- Tempo and the output meter now sit together in one black display strip. Tempo is in segmented
  numerals. This gives the window a single place for live numbers.
- Live and Replay are two square function keys. The selected one is graphite.
- The four suggestions became a two-by-two block of light function keys with hairline gaps instead of
  rounded pills. It is the "tight grid" principle applied to text buttons.
- A small "PANEL EMPTY" label was added above the headline. It is the tiny uppercase label style and
  says plainly what the dashed area is.
- The request field keeps its orange border, because the field has focus and is the live thing on this
  screen. "Build" is a graphite key with the Lucide `corner-down-left` icon (the Enter key).

### 2. Pads (`2-pads`)

- The sixteen pads are square graphite keys with 2-pixel gaps, instead of rounded tiles 12 pixels apart.
  The grid keeps its 452-pixel width and its numbering.
- Pad 3 (playing) is filled orange with dark text, plus a small "PLAYING" tag. Pad 16 (arriving) has an
  orange inside border plus an "ARRIVING" tag in orange text. Orange is readable on graphite (5.27:1).
  The tags mean the state is never shown by colour alone.
- Knobs: graphite caps, a light pointer line, a thin track. The value arc is graphite. Only knobs that
  just changed (Swing, Cutoff) get an orange arc. There is one knob colour, not a set of colours.
- Knob names are tiny uppercase labels printed under the knob, on the panel, never on the knob cap.
  Values sit under the names in the monospace face.
- The snare waveform moved into a black display window. The meter colour `#3ED6B5` only reaches
  1.62:1 on the light panel. On black it reaches 10.42:1. So meters and waveforms stay mint green, but
  only inside black displays.
- 1988 mode: the switch is a square slider, orange because it was just turned on. The seconds counter
  "7.6" is segmented numerals in a small black display, with the label "OF 26 S LEFT" beside it.

### 3. Bass synth (`3-synth`)

- Waveform choices (Saw, Square, Sine; Low-pass, Band, High) are rows of two-tone keys with 2-pixel
  gaps. The selected key is graphite.
- Knobs follow the same rules as screen 2. Only Detune (both oscillators) and Attack, the parameters the
  request asked for, have orange arcs.
- The output waveform sits in a black display.
- The keyboard is a standard two-octave piano with square corners. White keys are near-white, black keys
  are ink, and a graphite frame shows through 2-pixel gaps. Held notes are orange. A small "KEYS" label
  with the range and held notes was added above it, so the keyboard has a printed label like every
  other control.

### 4. Device rack (`4-rack`)

- Each device is a flat card with a hairline border, stacked top to bottom in signal order.
- Every header has, left to right: the position number as one segmented digit in a small black display,
  the device name, its kind as a tiny uppercase label, an "ON" label beside a square bypass switch, then
  three light function keys with Lucide icons: `chevron-up` (move up), `chevron-down` (move down) and
  `x` (remove).
- The arriving delay has an orange border, an orange position digit, an "ARRIVING" tag (dark text on
  orange) and orange knob arcs. Nothing else on the screen is orange except the "3 Delay" step in the
  signal path, because that is the same live thing.
- The empty slot is a dashed outline with a "SLOT 4, EMPTY" label.
- The signal path is a row of light keys joined by the Lucide `arrow-right` icon, not cables or wires.
- The master meter sits in a black display.

## Palette

| Role | Hex | Where |
| --- | --- | --- |
| Ground | `#E8E4DC` | window background, status strip, request bar |
| Panel | `#F4F1EB` | cards |
| Field | `#FBFAF7` | request field, white piano keys |
| Hairline | `#CBC5BA` | card borders, knob tracks, dividers |
| Dashed outline | `#A8A196` | empty panel, empty slot |
| Ink | `#1D1E20` | main text, black piano keys |
| Muted ink | `#5A564F` | secondary text, tiny labels, values |
| Hint | `#6E6A62` | placeholder text in the request field |
| Graphite key | `#2C2E31` | pads, selected keys, knob caps, Build key, switches |
| Key legend | `#F3EFE8` | text on graphite keys, knob pointers |
| Key legend, muted | `#B8B2A8` | pad numbers on graphite keys |
| Light function key | `#D8D3C9` | unselected keys, move and remove keys, suggestion keys |
| Display | `#0F1011` | black display strips and windows |
| Display text | `#F3EFE8` | lit segments |
| Display label | `#9A958C` | tiny labels inside displays |
| Unlit segment | `#1E2023` | the faint bars of segmented numerals |
| Meter track | `#232528` | empty part of meters, inside displays only |
| Accent | `#FF7A45` | live or just changed, nothing else |
| Meter | `#3ED6B5` | meters and waveforms, inside black displays only |

The accent and meter colours are the same as the dark theme, so the two themes share their signal
colours. The charcoal palette in CLAUDE.md 4.4 is unchanged and remains the dark theme.

## Contrast

Ratios computed with the WCAG 2 relative-luminance formula. All text is at least 4.5:1.

| Text | Background | Ratio | Used for |
| --- | --- | --- | --- |
| Ink `#1D1E20` | Ground `#E8E4DC` | 13.16 | status text, headline |
| Ink `#1D1E20` | Panel `#F4F1EB` | 14.80 | device names, knob labels |
| Ink `#1D1E20` | Field `#FBFAF7` | 15.98 | typed request |
| Muted `#5A564F` | Ground `#E8E4DC` | 5.75 | body copy on screen 1, "ASK" label |
| Muted `#5A564F` | Panel `#F4F1EB` | 6.47 | card titles, values, device kind, rack notes |
| Hint `#6E6A62` | Field `#FBFAF7` | 5.16 | placeholder |
| Key legend `#F3EFE8` | Graphite `#2C2E31` | 11.88 | pad names, Build, selected keys |
| Muted legend `#B8B2A8` | Graphite `#2C2E31` | 6.47 | pad numbers |
| Ink `#1D1E20` | Light key `#D8D3C9` | 11.19 | unselected keys, suggestions |
| Ink `#1D1E20` | Accent `#FF7A45` | 6.45 | playing pad, "3 Delay", ARRIVING tag |
| Accent `#FF7A45` | Graphite `#2C2E31` | 5.27 | ARRIVING on pad 16 |
| Accent `#FF7A45` | Ink `#1D1E20` | 6.45 | PLAYING tag |
| Display text `#F3EFE8` | Display `#0F1011` | 16.62 | segmented numerals |
| Display label `#9A958C` | Display `#0F1011` | 6.40 | BPM, OUT, OF 26 S LEFT |
| Accent `#FF7A45` | Display `#0F1011` | 7.37 | position digit of the arriving device |

Pairs that are not text, listed so the choices are visible:

| Graphic | Background | Ratio | Note |
| --- | --- | --- | --- |
| Meter `#3ED6B5` | Display `#0F1011` | 10.42 | why meters live inside black displays |
| Meter `#3ED6B5` | Panel `#F4F1EB` | 1.62 | rejected, too faint |
| Accent `#FF7A45` | Panel `#F4F1EB` | 2.29 | never used for text on light; see below |
| Graphite `#2C2E31` | Ground `#E8E4DC` | 10.74 | pads and keys stand out clearly |

WCAG asks 3:1 for the shapes of controls. Orange borders and arcs on the light panel reach 2.29:1, so
they are never the only signal: the arriving device and pad also carry a text tag, and every knob also
has a light pointer on a graphite cap (11.88:1) and a printed value.

## Typeface

The mockups use the system sans and system monospace (on this Mac, San Francisco and SF Mono), so
nothing is downloaded.

Proposal for bundling in the app: **Inter** for text and **JetBrains Mono** for values and numbers. Both
are published under the SIL Open Font License 1.1, which allows bundling in software, including AGPLv3
software, as long as the licence text ships with the fonts and the fonts are not sold on their own. The
dark mockups already name these two families, so one bundled pair would serve both themes.

**Licence status: UNVERIFIED.** No licence file for either family exists on this machine, so I have not
read one. Before bundling, download each family from its official repository, read its `OFL.txt`, and
commit that file beside the fonts.

## Likeness check

One line for each "not taken" item in decision 008:

- **Key layout or numbering**: the pads are a 4 by 4 grid numbered 1 to 16 from the bottom left, exactly
  as in the dark mockup Tarik already approved, and the keyboard is a standard piano. No product's
  keypad shape, key count or key numbering was copied.
- **Four-colour knob set**: every knob is the same graphite. Orange shows only on a knob that just
  changed.
- **Display artwork**: displays contain only numbers drawn as plain seven-bar segments, meter bars and
  waveforms. No artwork, icons or illustrations from any product display. The SVG Tarik shared was not
  opened, used or copied.
- **Product names**: no product or company name appears in any mockup.
- **Logos**: there is no logo. "Sixteen" is set as plain text in the system sans.
- **House typeface**: system fonts only, and the bundling proposal is Inter and JetBrains Mono, which are
  general-purpose open fonts.
- **Japanese subtitle treatment**: no secondary-language text or subtitles anywhere.
- **Rack software (CLAUDE.md 4.3)**: devices are flat cards with hairline borders. No rack ears, screws,
  brushed metal, faceplate depth or patch cables. The signal path is a row of keys joined by arrows.
- **Product images**: none were searched for, downloaded or embedded. The only outside material is the
  vendored Lucide icon paths, which are ISC-licensed and already in the repository.

## Approval

Approved by Tarik on December 12, 2026, as drawn, including the four open calls: pad numbering with
1 at bottom left, pad names printed on the pads, orange knob arcs below 3:1 because every knob also
prints its value as text, and Inter plus JetBrains Mono (licence files to be read and committed before
bundling). These four screens are now the reference for Sixteen's default light look; the charcoal
mockups in `docs/mockups/` remain the dark-theme reference.

## 5. Teaching sidebar (`5-learn`), added December 13, 2026: approved December 18, 2026 (Tarik)

Drawn for decision 015 (`docs/decisions/015-explain-this.md`). Same window, styles, knob and segment code
as screens 1 to 4; the `<head>` is copied from `4-rack.html`. The `.png` was rendered the same way, headless
Chrome at 1920 by 1280.

- The rack narrows and a sidebar opens on the right. It is a second live OpenUI panel, opened and closed by
  the new graphite "Learn" key in the status strip (shown pressed) or the X in the sidebar header.
- The request "What does resonance do here?" produced the sidebar. Its content is laid out by the model from
  facts the `describe_device` tool returns; the model does not write the explanations itself.
- "How sound flows" is a row of light keys joined by arrows, the same signal-path pattern as screen 4. It
  follows `docs/dsp-spec.md` 3.2: oscillators, amp envelope, filter, level, out. The step being taught
  (Filter) is orange.
- Progress is five hairline-gapped bars: graphite for done, orange for the current step, light grey for
  not yet.
- Done steps collapse to one row with a check; later steps are rows with a chevron. Only the current step is
  open, so the sidebar never becomes a wall of text.
- The open step holds: a two-sentence explanation, a black display showing the "try it" sweep in progress
  (orange bar and segmented value 64), one "Under the hood" line naming the JUCE class from
  `docs/dsp-spec.md` 3.2 (`juce::dsp::LadderFilter`), a check question, and two keys: "Yes, next"
  (graphite) and "Again" (light).
- In the rack, the Reso knob shows the sweep live: orange arc, value 64 %, and an orange "Try it: sweeping
  Reso" tag in the synth header, so the state is never shown by colour alone.
- Every knob prints its value and unit under its name (decision 014).

Not shown here: the play strip above the panel and the per-device-kind colours (both decision 014); they need
their own drawings once Milestone 5's theme values exist.

Likeness check: no product names, logos or artwork; the course pattern (steps, progress, check question) is
generic teaching layout, not taken from any product. Icons are Lucide (ISC): graduation-cap, check,
rotate-ccw, chevron-right, x, arrow-right, corner-down-left.

## Sixteen logo (added December 13, 2026)

Tarik supplied the logo files, now in `apps/sixteen/brand/`. In every mockup the plain-text `Sixteen` mark in the status strip stands for `sixteen-mark.svg` beside the word; the native app uses the mark there. The mockup HTML is not redrawn for this.

Dec 18, Tarik's call: the app strip shows sixteen-lockup.svg (mark + wordmark) in place of the typed word.

## 6. Library sidebar (`6-library`), added and approved December 18, 2026

Drawn for decision 020 (`docs/decisions/020-sidebar-new-history-saved.md`). The `<head>` is copied from
`5-learn.html`; rendered with headless Chrome at 1920 by 1280. Icons from the vendored Lucide 0.562.0:
plus, panel-left, history, save, bookmark, x.

- A light "Library" key at the left of the status strip opens a 268 px sidebar on the left; the rack narrows.
  The Learn key stays on the right. Only one sidebar is open at a time.
- "New instrument" is the graphite key at the top: it clears the panel and starts fresh.
- "History, this instrument" lists one row per request, oldest first. The current version has the orange
  outline and a NOW tag; the strip says "Done, version 3 of 3". Clicking an older row returns to it
  (decision 016). Long requests are cut with an ellipsis.
- "Saved instruments": a light "Save this instrument…" key, then one card per instrument with name, devices
  and date. Loading one makes no model call.
- Contrast of the new pairs was not measured; they reuse colour pairs from screens 1 to 5.

Tarik approved this screen on December 18, 2026, with one sidebar at a time, History saved with the instrument,
and saved instruments in `~/Library/Sixteen/instruments/`.
