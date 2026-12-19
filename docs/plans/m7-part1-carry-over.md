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
- **Part 2c, version list ideas (Tarik, December 19, 2026):** each version row keeps the request's own words, a
  play key to hear that version, and a keep or thumbs-up mark. The mark could be how Tarik picks which replies
  become recordings. "Start fresh vs change this" is already designed: the approved library mockup
  (`docs/mockups/light/6-library.png`) has a "+ New instrument" key and the request field reads "Ask for a change,
  or start a new instrument". Build it as drawn.
- **Part 2c, empty states (Tarik, December 19, 2026):** an empty Saved instruments list says what to do, for example
  "Nothing saved yet. Save this instrument puts it here." No list in the sidebar is ever blank without a line.
- **After December 20 (Tarik, December 19, 2026):** history across all sessions, grouped by day, with search; and
  instrument files you can share and import (the panel's OpenUI Lang text plus its setting values).
- **Own engines after December 20 (Tarik, December 19, 2026):** pitch envelope, FM, more effect types, each with a
  signed dsp-spec amendment first. Take only the kinds of controls other synths have (common vocabulary), never
  another product's code, names, presets or exact parameter tables. Closed engines such as sOURnd's cannot be used:
  their own terms bar GPL and AGPL plugins.
- **Synth playback (Tarik, December 19, 2026):** a synth sounds only while keys are held, so request 8 needs hands.
  If time allows before the deadline, add a bass lane to the step sequencer (16 steps, one note per step, the
  sequencer's tempo and swing). Cutoff: before Milestone 8's host tests, since new parameters must be fixed at
  load. Needs a dsp-spec amendment signed by Tarik.

## Stretch before the deadline, only if time (Tarik, December 19, 2026)

In this order. Scored and required work comes first; start one only when ahead of schedule. Hard cutoff for all
three: before Milestone 8's host tests, because hosts fix the parameter list at load. Each needs a dsp-spec amendment
signed by Tarik before any code, and its tests against reference signals.

| Rank | Addition | Why it impresses | Cost |
| --- | --- | --- | --- |
| 1 | Sequencer bass lane (16 steps, one note per step, the sequencer's tempo and swing) | The rack plays together hands-free: request 8 and the video | New parameters, spec amendment, about one task, re-record request 8 |
| 2 | Synth filter envelope (amount plus its own attack, decay, sustain, release) | The biggest jump in how good the bass sounds | Same kind of cost |
| 3 | Synth glide | Audible and small; a nice-to-have | Same kind of cost |

Pitch envelope and FM stay after December 20 (see Part 2, "Own engines").

## Milestone 8 (CI, pluginval, hosts, signing)

- **Your own AI (Tarik, December 19, 2026):** a local `SIXTEEN_ENDPOINT` (Ollama, LM Studio) must run without
  `SIXTEEN_API_KEY`, with a test. Milestone 9 adds a README section "Use your own AI" that promises "works with",
  not "works as well as". An MCP server so an outside agent can drive Sixteen waits until after December 20.
- **Old saves load into a newer build (Tarik, December 19, 2026):** a test that a state saved before a parameter
  existed loads with that parameter at its default, and that unknown values are ignored. Check what
  `AudioProcessorValueTreeState::replaceState` does with a parameter missing from the saved tree first: it may keep
  the current value rather than the default. Matters most if the sequencer bass lane lands.
- **Same sound at any block size (idea, Tarik, December 19, 2026):** render the same scenario at 1, 32, 64 and 512
  samples per block and compare. Adding it as a DSP test needs Tarik's OK on its tolerance; never loosen an
  existing threshold for it.

## Milestone 9 (README, install, recordings)

- **Machine-readable docs (Tarik, December 19, 2026):** add an `llms.txt` at the repo root pointing to the README,
  the install guide, `apps/sixteen/openui-spec.json` and the docs an agent needs.
- **Say that parameter IDs never change (Tarik, December 19, 2026):** the README states that parameter IDs are only
  ever added, never renamed or renumbered, so saved projects and host automation keep working.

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
