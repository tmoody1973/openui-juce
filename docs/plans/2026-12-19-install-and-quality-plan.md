# Install and code-quality plan (December 19, 2026)

Goal: pass the "someone else can install it and run your example" rule and aim for 5 of 5 on code quality
("native to the platform and easy to pick up"). Runs after Milestone 7 part 2a (Task 12c, Task 13), ahead of
parts 2b–2e. Approved by Tarik 08:20 CST.

## Step 0: finish part 2a
Task 12c, Task 13, merge milestone-7 to local main.

## Step 1: installable
1. Root `LICENSE` (AGPLv3 full text).
2. CI (GitHub Actions): macOS builds everything and runs every test group; Windows and Linux build the renderer
   and DSP tests. Live pass counts linked from the README. Proven by one deliberate red run, then reverted.
3. Release script: Release build, sign with Developer ID Application, notarise, staple, package a .dmg.
   Needs Tarik's Developer ID certificate and a notarytool keychain profile (Tarik creates both).
4. pluginval strictness 10 on AU and VST3, plus auval (install approved).
5. Secrets and owner-path scan of the whole repo, then push main (approved; confirmed again at the time).
6. Fresh-machine test: README only, timed, under five minutes (Tarik).

## Step 2: easy to pick up
7. `examples/hello-openui/`: a JUCE app of about 60 lines that streams a recorded reply into a panel.
8. README rewrite, renderer first: what it is (GIF), install (download / from source), use it in your own JUCE app,
   measured status linked to CI, how streaming works, Sixteen and keyless replay, use your own AI, llms.txt note.
9. A page on adding your own component, with a working ~30-line custom component.
10. Move `KICKOFF.md` and `README-HANDOFF.md` into `docs/` (approved).
11. Behaviour-preserving splits: `tests/sixteen_tests/RequestTests.cpp` (2,823 lines) one file per request;
    pieces out of `apps/sixteen/SixteenProcessor.cpp` (801) and `dsp_core/engine/Engine.cpp` (820). Same tests pass
    before and after. Last in step 2.
12. Doc comments on the renderer's public API (`openui_juce.h`, the registry).

## Step 3: video
Shot list on replays (no network in any take). Tarik records.

## Then
Parts 2b–2e and part 3 (cables) with whatever time remains.
