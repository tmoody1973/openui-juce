# 011: Claude is the model Sixteen calls in live mode

**Decision.** In live mode, Sixteen sends each request to Anthropic's Claude models. The key is read from
the `SIXTEEN_API_KEY` environment variable on the user's machine and is never stored in the repo, the
saved project or the plugin. It is deliberately not `ANTHROPIC_API_KEY`: other tools on the same machine,
Claude Code among them, read that name too, and a shared variable could change which account they bill.

**Why this came up.** Sixteen turns a typed request ("give me sixteen pads with a drum kit") into an
OpenUI Lang program that streams into the panel. Something has to write that program. Requirement R13 asks
for a streaming client for "any OpenAI-compatible endpoint or the OpenUI Gateway", so the choice of service
was open (CLAUDE.md, open question 4). It matters because the model's skill at writing OpenUI Lang decides
how good the demo looks, and the service decides what a producer would have to pay for later.

**Options.**
1. **Anthropic (Claude) (chosen).** Strong at producing structured text that follows a grammar. Cost: our
   client speaks the OpenAI-style protocol, so we must confirm that Anthropic's OpenAI-compatible endpoint
   streams the way R13 needs, or add Anthropic's own streaming format to the client.
2. **The OpenUI Gateway.** The organisers' own service, closest to how judges expect an OpenUI app to run.
   Cost: another account and key, and a dependency on a service we have not tested.
3. **OpenAI, or OpenRouter (one key, many models).** The most direct fit for our OpenAI-style client. Cost:
   no particular strength at this task over option 1, and OpenRouter adds a middle party.

**What we chose and why.** Option 1, chosen by Tarik on December 12, 2026. The client stays
OpenAI-compatible (R13), so switching services later is a change of address and key, not of code.

**What we gave up.** A tested path today: whether Anthropic's OpenAI-compatible endpoint streams correctly
is not yet confirmed and must be checked against Anthropic's current documentation before Milestone 7. A
user who wants live mode needs their own Claude key, which matters for the paid-product plan (who pays for
each request is still open). Replay mode needs no key and no network (R14), so the demo never depends on it.

**How we'll know if this was right.** In Milestone 7, all nine requests in CLAUDE.md 4.4 stream from Claude
into a working, playable panel with zero diagnostics, and the first control appears within a few seconds
of pressing Enter. The same nine run from recordings with no key set.

**What actually happened.**

