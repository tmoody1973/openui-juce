# Carried forward from Milestone 3

Items found during Milestone 3 (December 12, 2026) and deliberately left for a later milestone or for the owner. Copied verbatim from the build ledger, which is deleted after the milestone. The final whole-branch review triaged each one; its verdicts are noted below the list.

## Carried items

- CARRY to Tasks 4, 8: read embedded JSON with juce::String::fromUTF8 (standardLibraryJson, standardLibraryJsonSize) — implicit const char* conversion asserts on non-ASCII
- Task 1: minor (deferred → Task 8): StandardLibraryTests only checks the zip starts with PK; Task 8 asserts zip readable + 1912 entries
- Task 1: minor (deferred): embed.py header comment derives a path from the checkout folder name; regenerating from a differently named checkout changes the file and breaks SHA256SUMS — use a repo-relative path
- Task 1: minor (deferred): generated .cpp not chmod a-w (checksum guards it)
- CARRY to Task 9: a form field (bound or not) appears in formState only after its first write; Task 9 decides, against the reference Form/Input, whether a control registers its field when mounted
- Task 3: review — spec ❌ (1 Important: query generation resets when a pruned query is re-added, so a stale in-flight answer lands); ⚠️ renderer rebind/unbind re-registration spans tasks → CARRY to Task 9
- Task 3: minor (deferred): bound field reads its old var after a patch rebinds/unbinds it, until the next setFieldValue (see Task 9 carry)
- Task 3: minor (deferred): weak null assertion CarryForwardTests isVoid()||==var(); missing tests: double @Run while streaming, multibyte 512-char pattern, direct bindField unit test in StoreTests
- Task 3: minor (deferred, plan-mandated cap): a 512-char cap does not stop a short catastrophic pattern like (a+)+$ — final review to triage (std::regex backtracking on the message thread)
- CARRY to Task 9: when a control's bound $var prop changes or disappears on a patch (or the control moves to another form), the renderer must re-register the field binding (Store::bindField / setField) so formState never reads a stale var
- Task 3: minor (deferred): no test for a late mutation answer arriving after re-add + fresh run (code handles it)
- CARRY to Task 10: reference CheckBoxGroup rejects an all-false object ("At least one option is required"); spec 5.4 'required' fails only empty values (null, "", [], {}) — spec wins unless the component sends an empty value when nothing is ticked; decide there against spec + reference
- Task 4: minor (deferred): no test that the CTest assertion regex fires; FormValidation unknown rule name falls to "Invalid format"
- Task 4: minor (deferred): registryJsonEqual doc comment 'Children are never ordered' ambiguous
- CARRY to Task 9: restoring focus after a reparent fires focusLost/focusGained on the moved control — caret tests must include a move between parents
- CARRY to Task 6: Panel merges reconciler diagnostics(), which are cleared every pass
- CARRY to Task 13 / M8 CI: focus tests need a focusable window — may fail on headless Linux CI; plan a skip-with-reason or a virtual display
- Task 5: minor (deferred): default setSlotChildren appends new children at the end of the JUCE child list (z-order/getChildComponent(i) differ from slot order; Tab and accessibility follow layout per juce_FocusTraverser.cpp:163-176) — Task 4 container
- Task 5: minor (deferred): primitive compare treats two binary/method vars as equal; no test exercises adjustChildContext (Task 9 Form will)
- CARRY to Task 6: after parenting a rebuilt root, Panel restores focus (reconciler cannot)
- Task 5: minor (deferred): visit() silently returns null on an (unreachable) unnamed collision — add jassertfalse; reconcilerSamePrimitivesOrValues misnamed; typeOf public accessor beyond brief (tests only); no test for the focus guard (focus moved to another window not taken back); 0 vs -0 compare equal (reference Object.is distinguishes)
- Task 6: minor (deferred): TDD order — Ruling 10/11 code written before tests; RED shown afterwards by disabling the code (3+3 expected failures)
- Task 6: minor (deferred → final review): @Set(@Boom()) gives two runtime-error diagnostics (evaluator at evaluation + Runtime::writeState at trigger via keepRuntimeErrors) — de-duplicate in Runtime or document; actionErrorsInDiagnostics asserts no count
- Task 6: minor (deferred): VBlank path (showing) coalescing untested; showing-but-no-vblank (minimised) has no fallback; timerTicksQueries wall-time slack ~150 ms may flake on loaded CI; Ruling 10 validation pointer could match a reused address after a Form rebuild with surviving children
- Task 6: minor (deferred): no test re-measures preferred height at the new width (PanelTall fixed height); not-showing test proves the outcome (one pass), not the mechanism
- CARRY to M5: TextContent/InlineHeader/CardHeader Markdown (plain text now); secondary text and separator colours (default LookAndFeel now); 1.5 line spacing and 18 px paragraph spacing; weights 560/600 and the Inter font
- CARRY to M8 (CI): HardeningTests "review 5" is a wall-clock limit in a Debug build; it flaked once in 7 local runs under load and will flake on shared CI runners. Threshold not changed (owner rule). Options for owner/final review: measure work done (pushes × snapshot cost) instead of time, or run timing checks only in the release preset.
- Task 7: minor (deferred): update/setSlotChildren lay out twice outside a pass (resized + invalidatePreferredSize) — perf only
- Task 8: minor (deferred): no test drives mouseUp WeakReference path (triggerClick only); IconSet lookup after DeletedAtShutdown leaks; IconSet::tint test-only; icon misses not cached (scan only on name change)
- Task 9: minor (deferred → final review, owner decision): old form keeps a stale formState entry after a move (Store has no remove; matches reference; a submit from the old form sends the extra field)
- Task 9: minor (deferred): page-level unbound→bound leaves stale plain entry in formState(""); update relies on bindField running synchronously (safe: reconcile never runs inside a Runtime::post drain); destroyed-field unregister guarded only by UB → ASan in Task 13
- Task 9: minor (deferred): FormValidation "newer" = vector position, so an older same-name field that re-registers moves to the end and shadows; pickPending() mutates pickInFlight (rename/comment); Select bindField carry uses synced during a pending pick (self-heals on onChange)
- Task 10: accepted: CheckBoxGroup required is spec-pure (component sends {} / empty when nothing ticked → "This field is required"); componentType "Chips"/"OptionCards" from reference, lower-case others ours; OptionCards topContent Image + markdown → CARRY M4/M5
- Task 10: minor (deferred): public mutable draw counters in SwitchLookAndFeel (production class)
- Task 10: minor (deferred): Choices.cpp:199 / SliderComponent.cpp:340 comments cite `field.value ?? defaultValue` but the rule is entry-keyed (stricter; void entry blocks default) — comment wording
- CARRY to M8 (streaming polish): applyPatch = begin+push+end merges/parses/evaluates the whole program 3x per patch (Debug profile: merge 2.7, eval 1.9, parse 0.6 ms) — observation, not a defect
- CARRY to final review: Panel::reconcileNow touches reconcilerNotes/viewport/layoutRoot after the self==nullptr check (Panel.cpp:223) while focus/layout callbacks could delete the panel (pre-existing)
- Task 11: minor (deferred): bare-tail statements (`x = $na`, `n = 4`, a statement that reopens after its first ')') count as closed while growing — fields are calls so own statement always bracketed; affects only by-reference names; in-stream redefine+rename keeps written=true (Task 9 bookkeeping skipped while open)
- Task 11: minor (deferred): FieldBase.h:24-25 24a doc paragraph out of order; unbound Input/TextArea/Select show empty (not props["value"]) while own statement open — window ≈ closing ')'; two same-named fields in one form share one store entry (pre-existing shared-entry model); no test for @Each-produced field inside an open statement (correct by construction)
- Task 12: minor (deferred to M4 gallery): default 900x700 window hides radio items/buttons; unbounded log; flushForTesting used in production code (comment); doubled Volume label is reference-faithful (Slider/index.tsx:39)
- Task 12: minor (deferred): no clamp on elapsed delta (long stall → rest of program in one push, bounded by program length); PreviewSmokeTests.cpp:363 triggerClick without null check; empty .oui logged as "could not read"
- CARRY to M9 README: name the divergence "fields stay enabled while streaming; typing held until the field's line closes" (Ruling 14/24)
- Task 13: ⚠️ TextFields.cpp:130 (int)props["rows"] UB for NaN/huge → folded into round 2; ⚠️ nestedFlushIsOnePass guards UAF only under ASan → CARRY to M8 CI: add an ASan+UBSan render_tests job
- Task 13: minor (deferred → final fix wave): TextFields.cpp:55 cites TextArea/index.tsx:16,27, should be :40 (schema.ts:8); FormTests 1e21 assertion compares against jsNumberToString itself (weak; 30.0 pins the change)
- FINAL REVIEW: dispatched (opus) on d0baa2b..0af2050, authored-only diffs review-final-A.diff (260 KB) + review-final-B.diff (452 KB); excluded vendor/, node_modules, package-lock, embedded generated data; asked to triage all 44 deferred/CARRY lines
- Ruling 31: carry to M8 — duplicate runtime-error dedupe (document now in ledger), perf (registry.find schema compare, SchemaContext rebuild, nested row measure), late-write-after-close test; carry to M7 — export FieldBase decision; stale formState stays an owner decision — cost if wrong: diagnostics double-count until M8
- Ruling 33: no second fix wave (skill rule) — the Ruling 32 false-positive residual surfaces to owner at finishing with a recommendation (narrow detector: exempt groups led by a literal separator the inner quantifier can't match) — cost if wrong: until fixed, a model-written email/slug pattern blocks submit

## Final review triage (Milestone 3)

- Fix before Sixteen goes live: done in M3 (Rulings 29, 30, 32, detector narrowed and tightened).
- Carry to M7: document and decide R11 contract details for third-party audio components (doc block added in RenderedComponent.h); export FieldBase or not.
- Carry to M8: duplicate runtime-error dedupe; perf (registry.find schema compare, SchemaContext rebuild, nested row measure); late-write-after-close test; bare-tail statements counting as closed; ASan+UBSan render_tests CI job; headless focus tests need a virtual display; HardeningTests wall-clock limit on CI; applyPatch parses three times.
- Carry to M5: accessible title ignores a numeric label (Reconciler.cpp:200-210).
- Carry to M9: README must name the divergence that fields stay enabled while streaming (Rulings 14, 24).
- Owner decision: stale formState after a field moves (matches the reference today).

## Added by the Milestone 4 final fix wave

- Ledger 70 (Schema.cpp fillSchemaDefaults): a default reached only through a `$ref` is not filled (an older limitation), and a third-party library whose anyOf discriminator has a default could match an earlier anyOf branch once repaired. Neither affects the standard library today.

## Added at the end of Milestone 4

- Carry to M5 (theming): move the pieces later .cpp files share across the unity build (TextRun, TextBlock, textProp, TblPagerButton, MdCloseButton, dcPlace, buttonOutlineWash, the cd* colours) into one internal header, e.g. components/Shared.h, so each file stands alone in an IDE (m4-rulings.md Ruling 34).
- Carry to M5: the review Minors left open — slotValuesInProps vs seesSlotValues naming, one address helper for the Reconciler keepPositions branch, one setSlotChildren helper (6 copies), one "write after the pass" helper (timer / callAsync / settleCarries), duplicated colour constants and error reds, a flat registration chain, ListItem clickable while streaming but Button disabled. Carousel shows one full-width slide (m4-rulings.md Ruling 26).
- Carry to M5 or M8 (unverified): on macOS, GIFs are decoded by CoreImage (JUCE_USE_COREIMAGE_LOADER default 1), not juce_GIFLoader, so the JUCE-matching size check in ImageLoader.cpp (iszGif) protects Windows and Linux only. A spec-reading walk could disagree with the JUCE walk on an empty graphic control extension. Options: require both walks to agree, or read the frame-0 size through ImageIO before decoding on macOS.
- Carry to M8 (CI): wall-clock tests fail under sanitizer slowdown (Table tenThousandRows: 1251 ms vs 500 ms; Hardening review 5) and calloutReparseLeavesCountdownAlone depends on 250/300 ms pumps. Thresholds unchanged; CI needs a plan for timing tests.
- Carry to M8 (CI): UBSan reports in JUCE's vendored libjpeg encoder (jpglib/jchuff.c, jfdctint.c) are reached only by test JPEG helpers. Suppress the vendored sources in the CI sanitizer config; do not change the tests.
- Carry to M8: images do not load on Linux unless JUCE is built with curl (gallery, sixteen and tests set JUCE_USE_CURL=0).
- Fix when touched: FieldBase.h:76 cites "m3-rulings.md Ruling 29" for the NaN display rule, but M3 Ruling 29 is the reconcile use-after-free. Drop the number.
- Owner: JUCE's README asks AI tools to say a commercial JUCE licence may be required. The project chose AGPLv3 (CLAUDE.md section 3); CLAUDE.md section 8 question 3 (read JUCE's LICENSE.md in full) is still open.
