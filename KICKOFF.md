# Kickoff prompt

Open Claude Code in this folder and paste the block below as your first message.

```
Read CLAUDE.md in full, then docs/PRD.md, then look at the four PNGs in docs/mockups/.

Before writing any code:
1. Confirm the Context7 tools (resolve-library-id, query-docs) and the Superpowers
   skills are available. If either is missing, stop and tell me the install command
   from CLAUDE.md section 2.
2. Use Context7 to read the OpenUI Lang 1.0 spec and the JUCE CMake API. Tell me
   anything in CLAUDE.md section 3 that the current docs contradict.
3. Answer the two open questions you can settle from the docs: the exact syntax for an
   action that runs a tool, and whether thesysdev/openui PR #1385 has shipped.

Then use superpowers:brainstorming on Milestones 0 and 1 only, and
superpowers:writing-plans to save a plan to docs/plans/. Show me the plan and wait for
my go-ahead.

After I approve, do Milestone 0 with superpowers:test-driven-development and finish
with superpowers:verification-before-completion: show the build output for the
Standalone, VST3 and AU targets and the fixture runner reporting 0 of 59.

Rules that apply all the way through: look up any JUCE or OpenUI API you are not
certain of with Context7 and never guess; do not cut scope or mark anything optional;
do not commit or push unless I ask; ask me for the drum samples, the model endpoint and
the Apple signing details when you reach them.
```

## Prompts for later sessions

Start each new session with:

```
Read CLAUDE.md and the latest plan in docs/plans/. Tell me which milestone we are on
and what its "done when" check is, then continue. Use Context7 for any API you are not
certain of.
```

When a milestone's checks pass:

```
Run superpowers:requesting-code-review on this milestone, fix what it finds, then
superpowers:verification-before-completion. Paste the check output. Then plan the next
milestone with superpowers:writing-plans.
```

Before Milestone 6 (audio engine):

```
Complete docs/dsp-spec.md from the template and show it to me for sign-off. Do not
write any DSP code until I approve it.
```
