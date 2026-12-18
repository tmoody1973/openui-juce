# Sixteen brand files

Supplied by Tarik Moody, December 13, 2026. These are the only Sixteen logo files; do not redraw or recolour them.

| File | What it is | Use it for |
| --- | --- | --- |
| `sixteen-mark.svg` | The mark: a 4 by 4 pad grid, one pad lit orange, on the light ground. 1000 x 1000 | Small sizes, favicons (not drawn in the app since December 18, 2026) |
| `sixteen-lockup.svg` | Mark plus the "Sixteen" wordmark (letters are outlined shapes, no font needed). 3000 x 1000 | Sixteen's status strip (Tarik's call, December 18, 2026), README, docs, the video, the public post |
| `sixteen-app-icon.png` | App icon: cream pads and one orange pad on a dark ground. 1254 x 1254 raster | macOS Standalone app icon, wired through CMake `ICON_BIG` (December 18, 2026) |

## Colours in the files

- Light ground `#E8E4DD` (the app's light ground token is `#E8E4DC`; treat them as the same colour).
- Pads `#16181A` (logo only; not a UI token).
- Lit pad `#FF7A45`, the accent. It means "live", the same rule as in the UI.

## Rules

- The renderer (`openui_juce`) has no logo; this mark is Sixteen's only. The README keeps the renderer first.
- Keep the one lit pad orange and the other fifteen one colour.
- Plain shapes only: the SVGs contain rectangles and paths, no scripts, links, images or fonts (checked December 13, 2026).

## Open

- Which typeface the wordmark was drawn from, and its licence, for the credits.
