# Milestone 7 part 1: what carries forward

Part 1 ("Give me sixteen pads with a drum kit", live and in replay) finished on December 18, 2026 at commit
2ece062 on `milestone-7`. Its final whole-branch review and the re-review of the fixes both approved it. These
items were found and deliberately left for later. Each says where it goes.

## Part 2 (requests 2 to 9, Explain, versions, sidebar)

- **Replay needs the exact recorded wording** (case ignored). Other wording shows "No recording for this
  request." Offer every recorded request as a suggestion button on the empty panel, and list them word for word
  in `docs/what-to-ask.md` (M9).
- **Sixteen opens in Live whenever a key is set** and does not remember the Replay choice. Decide whether the
  mode should persist.
- **Empty Build during a running reply** reports Idle and clears the streaming indicator until the next status.
  The reply itself is unaffected.
- **Two PadGrids would fight over the pad count.** Must be settled before any request can show two grids.
- **A host restoring state while the window is open** does not redraw the panel (final review M2).
- **Saved live replies grow without limit** in `~/Library/Sixteen/recordings` (final review M3). JUCE's user
  application data folder on macOS is `~/Library`, not `~/Library/Application Support`.
- **The MCP tool provider from decision 007 is not built yet.** It counts toward spec coverage.
- **Dark theme switch in Sixteen.** The renderer switches themes; Sixteen opens light only.
- **Decision 020:** the left sidebar (New, History, Saved instruments). Mockup first.

## Milestone 8 (CI, pluginval, hosts, signing)

- **Linux Live cannot reach Claude over HTTPS** (final review I2). `JUCE_USE_CURL=0` leaves JUCE's own Linux
  client, which accepts only `http://`. Turn curl on for Linux and add the curl dev package to the CI image.
  Until then the README must not say Linux Live works.
- **A reply that arrived complete can be reported as a failure** if the connection errors afterwards (final
  review M7).
- **Portability in tests:** a POSIX-only `setenv` in a test; cancel/join timing on Windows and Linux; GUI test
  setup on headless Linux; confirm the sanitizer job runs `openui_audio_tests`.
- **`lang_tests`' 2,000 ms timing check** fails under heavy load (seen again December 18 in a parallel run;
  passed alone and in the full run). The bound is Tarik's call.
- **Platforms (Tarik, December 18):** macOS is the only download, signed and notarised. Windows and Linux are
  built and tested in CI only, with no download offered.

## Later, per Tarik

- **Dock icon is blank** although the built app contains `AppIcon.icns`. Likely the macOS icon cache; the
  generated icon has only 512 and 1024 px sizes.
- **The lockup on the dark theme** sits on its own light ground. Kept as is (Claude's call, December 18).

## Stretch goals after Milestone 10

- **Landing page** describing the whole project, renderer first, in the style of the light mockups, deployed to
  Vercel. Ask Tarik before the first deploy. Planned before the sound search.
- **Openverse sound search** (decision 019).
