# Carry-forward from Milestone 2

Copied from the Milestone 2 task ledger on 2026-12-12, when that ledger (a
git-ignored scratch folder) was deleted after the Milestone 2 commit `267746e`.

## Open, by milestone (from the final review)

**Milestone 3, where the renderer becomes the first real host**
- Thread affinity: assert that Runtime is called on the message thread.
- Cap the length of validation regex patterns written by the model.
- One merged `diagnostics()` list instead of separate sources.
- `setFieldValue` and `setField` take their parameters in different orders; make them match.
- Note for the renderer: coalesce `onChange` notifications per frame.
- Document that host functions must be pure.
- Cost of re-evaluating query arguments on every refresh.
- Prune query and mutation entries whose statements a patch deleted (in `endPatch`).
- `@Run(query)` dropped while a stream is open: set needsRefetch so it runs after `end()`.
- A tool provider that destroys the Runtime inside `call()` is unsupported (documented in Runtime.h); guarding it needs a liveness check at every provider call site.

**Milestone 5, theming**
- Added by Tarik, 2026-12-12 (decision 008): the light theme (R15) takes the hardware-minimal look as principles: warm off-white ground, graphite keys, one orange-red accent (`#FF7A45`), square keys on a grid with hairline gaps, small uppercase labels beside controls, thin-line icons, a black display strip with segmented numerals, two-tone function keys. No product's layout, knob colours, display artwork, names, logos or typeface. The dark theme keeps the charcoal palette of the existing mockups. Pick a typeface whose licence allows bundling in an AGPLv3 app.

**Milestone 7, the audio host bridge**
- Added by Tarik, 2026-12-12 (decision 008): before any Sixteen UI code, redraw the four mockups in `docs/mockups/` (`1-empty`, `2-pads`, `3-synth`, `4-rack`) in the hardware-minimal light look; compare them side by side with the reference photos for resemblance; Tarik approves them first.
- Store.cpp `storeSameValue` compares int64 through double: two distinct int64 values above 2^53 compare equal (host `setState` only; the parser produces doubles).
- The host must call `Runtime::tick` from a `juce::Timer`, or queries never refresh.
- Fallback messages for no-root, parse-failed, inline-reserved and query-cycle are just the code.
- Added by Tarik, 2026-12-12 (decision 007): an MCP tool provider. Spec language.md 6.4 lets a host supply tools "as a map of async functions keyed by name, or as an MCP client". Build the MCP option behind the same tool-provider interface as R7: list the server's tools, route Query and Mutation calls to them, `tool-not-found` with the tool list for a missing one, and a slow or dead server never freezes the panel or touches the audio thread. Choose the first transport (stdio or HTTP) in the Milestone 7 design.

**Milestone 8, CI on three platforms**
- Audit `<utility>` and `<limits>` includes across `lang/`.
- Validation `trim()` vs JavaScript whitespace (NBSP, BOM, U+2028).

## Closed by the final fix wave (F1 to F14)

F1 prefix-stream covers editing cases · F2 parseFloat prefix rules · F3 tick on
non-finite time and tiny intervals · F4 no refresh on unchanged writes · F5
Runtime destroyed inside a callback · F6 +Infinity test pin · F7 `catch (...)`
for host functions · F8 query refs not counted as unresolved · F9 stale mutation
answer dropped · F10 tool reset only once ended · F11 Runtime non-copyable · F12
push during a patch, beginPatch before end · F13 provider calling done twice ·
F14 missing `<cmath>` / `<algorithm>` includes. Owner decision 2026-12-12:
formState outside a form follows spec 6.3 (pinned in StoreTests).

## Raw deferred list (verbatim; some items closed above — check before acting)

- Task 1: minor (deferred): juce::var == is cross-type loose for enum/const (enum:[1] accepts "1"); library only uses string enums
- Task 1: minor (deferred): Schema.cpp uses std::floor without <cmath>
- Task 1: minor (deferred): no tests for top-level anyOf branch of isListSchema/isComponentOnlySlot; self-referential anyOf cycle unasserted
- Task 1: minor (deferred): SchemaContext::fromSchema yields no components if schema.properties is missing (later tasks must build it from the real schema)
- Task 2: minor (deferred): serializer writes action args (Set value, ToAssistant context, OpenUrl url, library args) as stream-end values, not expressions — matters only if saved state ever uses serializeProgram instead of raw source
- Task 2: minor (deferred): malformed Set/Run/Reset targets dropped silently, untested
- Task 2: minor (deferred): Serializer re-derives target positions from action names, duplicating actionCall's rule
- Task 2: minor (deferred): ActionTests gaps — multi-target Reset, empty Action(), explicit null context, extra args dropped
- Task 2: minor (deferred): ActionStep::value comment mentions @Each substitution before Task 5 delivers it
- Task 3: minor (deferred): duplicate errors when an uncached (cycle-cut) statement is evaluated twice — pre-existing mechanism, now more codes; check reference dedupe in final review
- Task 3: minor (deferred): cycle seeds runtimeMemo false (safe answer would be true)
- Task 3: minor (deferred): enums nested under anyOf/items checked mid-stream (spec 8.2 says enum checks wait)
- Task 3: minor (deferred): anyOf-of-arrays list schema: items not checked (no such schema in library)
- Task 3: minor (deferred): Button("Go", []) reports type-mismatch (spec silent)
- Task 3: minor (deferred): test gaps — default fallback, query-ref/function-call exemption, state-reading list item kept, Button+Metric asserts only count
- Task 3: minor (deferred): stack.empty()?…:stack.back() repeated 3x
- Task 3: minor (deferred): no-root from a root expression yielding no component tagged source "parser", spec 8.2 says "runtime" — pre-existing, now visible in errorObjects
- Task 3: minor (deferred): fixed-kind Object/Array reading runtime in a scalar-typed slot passes fitsSlotKind (only list/component/action kinds checked)
- Task 4: minor (deferred): call-argument enum misfits pass mid-stream (fitsSlot gets `ended`); 3.6 says call is null until args valid
- Task 4: minor (deferred): only std::exception caught from host functions; other throws become parse-exception (spec 3.6 wants runtime-error + null) — one catch(...)
- Task 4: minor (deferred): runtime list arguments checked whole, not per item; no ponytail: comment naming it
- Task 4: minor (deferred): throw/returns failures also held while streaming; comment should say deliberate
- Task 4: minor (deferred): ArgChecker abstract base with one implementation (acceptable in one TU)
- Task 4: minor (deferred): test gaps — runtime-only library action arg → runtime-error + inert; host function with no implementation
- Task 4: minor (deferred): inert action inside a plain list of actions untested (same code path)
- Task 5: minor (deferred): loopVars swap-and-restore duplicated (Evaluator.cpp ~293 and ~691), restore copies; scope guard would fix both
- Task 5: minor (deferred): Builtins.cpp std::copy without <algorithm>
- Task 5: minor (deferred): BuiltinTests p2.reset() needs a comment (proves clone independence)
- Task 5: minor (deferred): capture proven structurally only — when Task 11 runtime lands, add a test firing both buttons and checking $sel
- Task 5: minor (deferred): ASCII punctuation sorts after letters (code point); ponytail comment could name it
- Task 6: minor (deferred): firstFailingRule try wraps whole loop (dead in practice)
- Task 6: minor (deferred): std::regex byte-wise on UTF-8 (. and \w differ from JS for non-ASCII)
- Task 6: minor (deferred): test gaps — UTF-16 astral length, min/max strings, url edge forms, {} empty, required:false
- Task 6: minor (deferred): runValidation passes vacuously on empty cases array
- Task 7: minor (deferred): char-by-char mergeProvisional guard checks names only, not that a half-written span never replaces finished text (Task 12 runtime streaming test softens)
- Task 7: minor (deferred): statement-name regex duplicated in LangAdapter and MergeTests
- Task 7: minor (deferred): test gaps — ternary/nested null replaces not deletes, delete absent name, define+delete same name, reachableFrom on a cycle
- Task 7: minor (deferred): MergeTests hard-codes editing/001's expected list instead of reading the file
- Task 7: minor (deferred): Prepare.cpp anonymous-namespace startsStatement shadows lang::startsStatement TU-wide (pre-existing; rename)
- Task 7: minor (deferred): CRLF — only trailing \r trimmed; multi-line spans keep inner \r
- Task 7: minor (deferred): parseStatement catches only DepthExceeded; any other ExpressionParser throw escapes mergeLinesOf (StreamParser same exposure) — check in final review
- Task 8: minor (deferred): TDD order — RED was a compile failure from moving Store.cpp aside (tests do bite on mutation)
- Task 8: minor (deferred): StoreTests compares JSON::toString text; compare parsed values for formState
- Task 8: minor (deferred): coverage — overwrite-then-order, non-object defaults, reset unknown key, persisted then reset, same field in two forms
- Task 8: minor (deferred): juce::Identifier asserts on empty name (Store.cpp write/setField) — guard or guarantee non-empty
- Task 9: minor (deferred): collectReferences treats query-reads-query as a cut cycle → a/b and self/via report unresolved names alongside query-cycle (pre-existing; decide in final review whether a query result breaks the spec 2.3 chain; ask Tarik if unclear)
- Task 9: minor (deferred): clone test does not evaluate the clone against a later snapshot after the parser is gone
- Task 9: minor (deferred): self-read test does not assert requests[0].inCycle
- Task 10: minor (deferred): tick does not validate nowSeconds (NaN → UB in (int)floor; tiny interval can overflow int beats) — host-input boundary, fix in final wave
- Task 10: minor (deferred): Runtime destroyed from onChange during drain → use-after-free; host exception in onChange leaves queued work — document or token-check
- Task 10: minor (deferred): provider calls done then throws → tool-error overwritten by queued answer
- Task 10: minor (deferred): stale needsRefetch → one extra call (reference has same quirk)
- Task 10: minor (deferred): call keys depend on JSON key order (reference sorts keys)
- Task 10: minor (deferred): readQueryOptions re-evaluates defaults (Evaluator frozen)
- Task 10: minor (deferred): tests missing — answer after destruction, provider throws, mcp-error
- Task 11: Ruling: a mutation @Run clicked during an unfenced stream does not run and stops the plan with no event or diagnostic — spec 4.6 (MUST NOT run while streaming) and the reference (syncMutations early return; actions.ts halts on !ok) — cost if wrong: a click during streaming is lost instead of deferred.
- Task 11: minor (deferred): boundStateOf takes any BindingValue prop, not specifically the value prop (with per-form ceiling)
- Task 11: minor (deferred): actionErrors cleared per trigger (a resumed deferred plan writes into another trigger's list); failed @Set returns before refresh so onChange never fires
- Task 11: minor (deferred): duplicated tool-not-found / tool-error message building in Queries.cpp; test helper compact duplicates compactJson
- Task 11: minor (deferred): no test that @Run(query) after end() refetches and the next step still runs
- Task 11: minor (deferred): Queries.cpp also owns mutations; filename undersells it
- Task 11: minor (deferred): fenced response with no `content` line (or content marker mid-line) is not blocked; reference isBundle also covers `end`/scripts — read parseMessage and add later
- Task 12: minor (deferred): @Run(query) dropped while a stream is open (mid-patch mutation answer, or click during unfenced stream) — set needsRefetch so it runs after end; dropped @Run(mutation) silent (reference has same window)
- Task 12: minor (deferred): push() during a patch / beginPatch() before end() undefined — add a guard
- Task 12: minor (deferred): in-flight mutation reset on tool change erases loading → concurrent call; old answer writes under new tool — check tool in finishMutation
- Task 12: minor (deferred): deleted query/mutation entries never pruned (invisible unless same name+key returns); prune in endPatch
- Task 12: minor (deferred): test's `finished` ignores spec 4 rule 1 ternary look-ahead — comment
- Task 13: minor (deferred): per-area lines show combined counts; header comment should say so
- Task 13: minor (deferred): fault injection did not exercise event count/order, nothing-rendered, collapsing
- Task 14: minor (deferred): fallback message is just the code for no-root/parse-failed/inline-reserved/query-cycle
- Task 14: minor (deferred): Lexer.cpp:267-268 nested ternary re-spells keywords; a new isKeyword word would lex as Null
- Task 14: minor (deferred): stale comments Main.cpp:7 and Evaluator.cpp:118; Library.cpp:94 indentation; describeDiagnostic placement in ArgCheck.cpp
- Task 14: minor (deferred): ArgCheck.cpp:37-52 component match shadows function hint for @Text(...); custom function sharing a built-in name listed twice
- Final fix wave: Ruling: a provider that destroys the Runtime inside call() stays unsupported and documented in Runtime.h — guarding it needs a token check inside every call site of the provider; deferred to Milestone 3 hardening — cost if wrong: a host that does it crashes; listed for Tarik.
- Final fix wave: minor (deferred): Validation trim() vs JS StrWhiteSpaceChar for NBSP/BOM/U+2028; <utility>/<limits> header audit for Milestone 8 CI; tick beats=+inf only with ±1e308 clocks
- Final fix wave: minor (deferred, Milestone 7 host bridge): Store.cpp:19 compares int64 through double — two distinct int64 values above 2^53 judged equal (host setState only; parser produces doubles)

## Carry-forwards between tasks (status: Task 10 and 11 items closed in Task 12; Task 8 and 9 items not confirmed closed — check)

- Task 8: CARRY-FORWARD to Tasks 10/11: a field bound to a $var is stored in both vars and fields; @Reset($var) leaves formState stale — Runtime must route bound-field writes through set() or read through the bound var
- Task 9: CARRY-FORWARD to Tasks 10/11: evaluateExpression cannot report failure (returns null, discards diagnostics); Runtime needs runtime-error for a failing @Set value / mutation args
- Task 10: CARRY-FORWARD to Task 12: finishQuery's needsRefetch path calls startQuery without checking `ended` (refetch, then push, then answer → query during streaming); one `ended &&` guard
- Task 11: CARRY-FORWARD to Task 12: mutation state not reset to idle when a follow-up response changes its tool (reference registerMutations does)
