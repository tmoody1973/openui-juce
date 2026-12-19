# Milestone 7 entry criteria (carried from Milestone 6)

Written 2026-12-14, when Milestone 6 (`dsp_core`) closed. The list combines two sources: the final whole-branch review of Milestone 6 and the items the Milestone 6 build ledger deferred to Milestone 7. Tarik asked for it to live in the repo so it outlasts the build's scratch workspace. The Milestone 7 plan must include every item below, or say why it drops one.

## Must do before Milestone 7 is called done

1. **DONE (commit 0cbf0cb; `sixteen_state_tests`, "pads_cap reaches the sample store"; P12 through the tool in the commit `feat(sixteen): load_sample, seconds counters, Progress (S3, MOO-954)`; `sixteen_request_tests`, "P12 through load_sample": refused, 0.1000 s remaining in the tool result and in `$pads_seconds_left`).** The `pads_cap` parameter now reaches `SampleStore::setCapEnabled` from the processor, and P12 was re-measured through `load_sample`. Original item (before P12 was re-measured; it then said "Still open: P12 re-measured through `load_sample` once that tool exists"): **Wire the 26-second sample cap.** The host-visible `pads_cap` parameter (`dsp_core/params/Parameters.cpp:87`) has no production consumer. Today `SampleStore::setCapEnabled` is called only from tests and `dsp_render`. `load_sample` and the "1988 mode" request need it, and P12 must then be re-measured through the tool rather than the CLI.
2. **DONE (commit 0cbf0cb; `sixteen_state_tests`, "analysis drains with no editor" and "analysis drain never blocks or reads while another thread holds the engine writer lock (a re-prepare)"; `sixteen_binding_tests`, "analysis publishes").** The processor drains the tap; the editor is not involved. Original item: **Drain the analysis tap from the processor, not the editor.** Nothing calls `AnalysisTap::read()` in the plugin yet. Integrated loudness only advances while the tap is drained, and the lock-free queue drops records when it is full. So a closed editor, or an offline bounce, would lose programme. `capture_loudness` depends on this.
3. **DONE (part 2a Task 9: commits 7348a78, 3f7a0da, 029407e; X1 0, R2 max_diff 0 with all eight effect kinds in the path, ALLOC_G10 0, RTSan 0).** Original item: **Re-run X1, R2 and ALLOC_G10 with the effects routed.** At rack level 1 the effect slots are unconnected and see silence. Until routing lands, the effect path has no whole-engine proof of block-size invariance, state round trip or zero allocation with signal flowing through it.
4. **DONE (part 2a Task 9, same commits; C1 0 FAIL of 70; the EQ → Compressor switch measures −79.4 dBFS after the compressor-output fade fix in 3f7a0da). Still open, parked to Milestone 8: C1 add, remove and move rows and R1, because `dsp_render` cannot rewire mid-render.** Original item: **Extend the C1 effect-type row to all eight kinds.** Today it walks EQ → Delay → Reverb → Chorus → Phaser → EQ only. Compressor, Drive and Limiter are never switched under the click detector, and those include the kinds with latency.

5. **First task: laptop keys play the pads (Tarik, 2026-12-14).** CLAUDE.md 4.2 says "sixteen computer keys map to pads in the standalone app". Today no key input exists in `apps/sixteen` or `dsp_core`. Key presses must reach the audio thread through a lock-free queue (`AbstractFifo`), not `MidiKeyboardState`, which takes a lock in `processNextMidiBuffer`. It needs a test that pressing a key yields that pad's note in the next block, with 0 allocations. MidiKeys (a third-party app) is the stopgap until then.

## Deferred to Milestone 7 by Milestone 6 rulings

- **DONE (part 1/2a: `set_effect` and `Device` go through `RackHost::activate` to `Engine::setEffectType`, `apps/sixteen/SixteenProcessor.h:93`).** Original: **`set_effect` must call `Engine::setEffectType`.** This is the only writer of per-type effect defaults. Until it is called, changing an effect's type from a host's generic editor leaves p1–p6 at the previous type's values.
- **DONE (part 2a Task 9: the processor calls `setLatencySamples` after a rebuild, `apps/sixteen/SixteenProcessor.cpp:96`). M8 carry: call it after the writers lock is released, or post it to the message thread.** Original: **Re-report latency after a graph rebuild.**
- **AFTER SUBMISSION (part 2a design, section 9, Tarik's call): no request needs them and the spec is silent.** **MIDI CC64 (sustain), CC123 (all notes off) and pitch bend.**
- **DONE (part 2a Task 11, commit aabc769: `dsp_core/analysis/LoudnessHistory.h`, read by `capture_loudness` and the LoudnessMeter).** Original: **A loudness history accessor** for the loudness-over-time chart.
- **A brief window after a stale kit publish**, before the queued reload. It heals itself and `saveState` stays correct.
- **DONE (the S3 commit above; `sixteen_request_tests`, "cap refuses past 26 s with the numbers"): `remainingSeconds` is always max(0, 26.0 - used), for an unknown name, a bad pad and the cap alike.** Original: **The `remainingSeconds` meaning across refusal reasons.** The tool surfaces this value.
- **Restore into a running instance glides each parameter from its default.** `SixteenStateTests` hides this behind a 200 ms settle.
- **AFTER SUBMISSION (part 2a design, section 9): owner question.** **The master limiter's on/off crossfade is still linear.** Amendment 11's list does not name it, so this is an owner question.
- **AFTER SUBMISSION (part 2a design, section 9): owner note.** **A pad sample region shorter than 5 ms starts below full gain** because of the Amendment 12 sample-end fade. This is an owner note.
- **Off-thread construction and restore wiring.** When the Engine is built, or state is restored, off the message thread, the graph rewire is posted to the message loop. Until that loop runs, the graph is unwired (silence) or MIDI follows the new active set while audio follows the old wiring. Check this against real hosts and pluginval before Milestone 8.
- **`seq_play` does nothing in a stopped DAW** (Amendment 13), because DAWs report a position. The Milestone 7 interface and copy must say so. Audacity's effect playhead behaviour is unverified.
- **Level 2 DONE (part 2a Tasks 9 and 12: position, bypass and `fxN_input` drive the graph; deactivation fades over 20 ms, `tests/dsp_tests/EngineRoutingTests.cpp:314`). Level 3 (free patching, cables) is part 3.** Original: **Rack level 2 and 3 consumers.** Position, bypass and `fxN_input` parameters have no consumer yet, and `Engine::setActive` rewires without the 20 ms fade.

## Deferred to Milestone 8 (listed here so they are not lost)

- Allocation counters on Linux and Windows. `dsp_alloc` reports SKIPPED there.
- The host-jitter dropped-step case.
- Optimised-build CPU with many parameters gliding at once.
- A glide-aware click detector. Today the Delay p1 (−2.4 dBFS) and p4 (−8.8 dBFS) guards are nominal.
- MidiRouter drops events past 1,024 per destination per block, note-offs included, so a MIDI flood can leave a note stuck.
- Confirm the RTSan build's 3 allocations per render come from the sanitizer's own start-up, by running with `symbolize=false`.
- `lang_tests`' 2,000 ms timing check fails under heavy machine load. CI needs a quiet runner or a load-aware bound, and the bound is the owner's call.
