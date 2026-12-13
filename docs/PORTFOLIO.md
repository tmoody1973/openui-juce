# openui-juce as a portfolio piece: what this project shows, and what I am learning

**What this file is.** A map from the skills AI product and applied-AI roles look for to the evidence in this
repository, plus space for me to say, in my own words, what I learned. Claude drafted the evidence and the
structure on December 13, 2026. Every "In my words" line is mine to write. A portfolio written entirely in
Claude's voice reads as AI-generated; the split is what makes it credible.

**Status:** draft. The project is mid-build (Milestone 5 of 10, entry due December 20, 2026). Outcomes are not in
yet, so nothing here claims results the project has not measured.

---

## 1. The project in one paragraph

I am building an entry for the OpenUI Buildathon (Renderer track) by directing Claude Code as an engineering
team. The entry is `openui_juce`, a C++ library that turns a language models write (OpenUI Lang) into native
controls inside audio software, streaming as the model types. The working example is Sixteen, an instrument where
you ask for pads, a synth or effects and a playable panel builds itself, with every knob driving real sound. I set
the product direction, make the trade-off calls, own the specs and approve every design before code is written.

**In my words:** _(why I chose this project, and what I wanted to find out)_

---

## 2. Why it works as a portfolio piece

Claude's reading of what AI product and applied-AI hiring tends to probe. This is general knowledge, not a
sourced survey; check it against the job descriptions you target.

| What they look for | Evidence in this repo |
| --- | --- |
| **Framing the problem and the user** | Two products for two audiences: the renderer for developers, Sixteen for musicians (`README.md`). Sixteen's long-term audience: curious beginners who don't know where to start, positioned against song generators (`docs/plans/sixteen-long-term-direction.md`). |
| **Scoping under a hard deadline** | Decisions that split "in the entry" from "after submission" with the cost of each side: 010 (audio engine in parallel), 013 (modular-ready, not modular yet), 014, 015 (the Explain requirements X1 to X11 sorted into now and later). |
| **AI system design judgment** | Decision 014: the model arranges tested parts and never writes sound code, so a bad reply gives a poor layout, never broken audio. Decision 015: explanations come from checked engine text, not the model's memory, and work offline. Decisions 007 (tools over MCP) and 011 (which model runs live mode). |
| **Evaluation discipline** | 59 of 59 official conformance fixtures under a strict count I chose (decision 004). Every program streamed one character at a time. Controls keep focus and typed text through 1,000 re-parses. Contrast measured against WCAG 4.5:1 (`README.md` Status table). |
| **Skepticism about measurements** | `docs/LEARNING-LOG.md`, Milestone 2: a robustness test reported "53 cases" while silently skipping five; two tests could not fail. Passing numbers were not taken at face value. |
| **Directing AI agents safely** | Specs before code (the DSP spec was signed off before any audio code, and tests may not be edited to pass); a fresh AI reviewer after every task; research before building (`docs/plans/research/`); hard rules on secrets, downloads, licensing and copying other products' looks (`CLAUDE.md` section 2). |
| **Competitive analysis that changes the plan** | `docs/plans/research/vibeplugin-review.md`: a rival approach studied at source level, turned into ranked lessons and two product changes (decision 014). |
| **A product principle that limits the AI** | Principle 6 in `mission-and-explain.md`: the model builds instruments and explanations, never composes or generates audio, and a test fails if a pattern tool runs without being asked. Wording rules forbid claiming outcomes not yet tested. |
| **Responsible AI and IP** | No product names or look-alikes (decision 008, `CLAUDE.md` 2.6 and 4.3); AGPL licensing explained in the README; positioning built on producer sentiment against AI-generated songs (market evidence in the long-term direction doc). |
| **Writing for non-engineers** | Every decision record is written for a smart non-engineer, with options, costs and what was given up (`docs/decisions/`). |

**In my words:** _(which two or three of these I would lead with in an interview, and why)_

---

## 3. What a sharp interviewer will ask, and honest answers to prepare

1. **"Did you write the code?"** No. I directed an AI engineering team: I set the requirements, made the calls,
   approved designs, owned the specs and the definition of done. Be ready to explain any decision in
   `docs/decisions/` without notes, because that is the skill being claimed.
   **In my words:** _
2. **"How do you know it works?"** Point at measured results, not adjectives: the Status table in the README, the
   test commands that produce each number, and the learning-log entries where a number turned out to be wrong.
   **In my words:** _
3. **"What did you cut, and what did it cost?"** The "after submission" lists in decisions 013 and 015.
   **In my words:** _
4. **"What would you do differently?"** Comes from the retros (section 5), which only I can write.
   **In my words:** _
5. **"Is there a market?"** The evidence is mixed and labelled as such (long-term direction doc). The honest
   answer includes the risks: free competitors, beginners spend little, and the core promise is untested with
   real beginners.
   **In my words:** _

**For applied-AI roles specifically:** they may weigh hands-on building more. Owning one piece end to end yourself
would strengthen the story, for example writing the explanation-truthfulness test from decision 015 or the system
prompt for live mode.

---

## 4. What I am learning (concepts, one line each)

Claude's list of the concepts this project has made me work with. Each "In my words" line is a one-sentence
explanation I write once I can explain it without looking.

| Concept | Where it shows up | In my words |
| --- | --- | --- |
| Streaming parsing: making sense of text that is still arriving | R4, decision 003 | |
| Stable identity: updating a control instead of rebuilding it, so it keeps its state | R10, decision 006 | |
| Conformance tests as a definition of done, and why a strict count matters | decision 004 | |
| A test that cannot fail is worse than no test | Learning log, Milestone 2 | |
| Real-time audio rules: why the audio thread may never wait | `CLAUDE.md` 2.4 | |
| Fixed parameters: why plugin hosts need every knob declared at load | `CLAUDE.md` 4.2, decision 014 | |
| Let the model arrange, keep the facts and the sound in tested code | decisions 014, 015 | |
| Offline fallback: the product still works when the model is not there | decision 015 (X10) | |
| Spec first, then tests, then code, and never edit the spec to pass a test | `docs/dsp-spec.md`, `CLAUDE.md` 2.3 | |
| Read the primary source, not a summary of it | `CLAUDE.md`, the VibePlugin review | |
| Running AI builders in parallel and merging their work safely | M5 design 6.11 | |

---

**Tracking:** every milestone and task lives in Linear project `P-MOO-45` (issues MOO-943 to MOO-971), each with intent, acceptance criteria, a verification checklist, a closing evidence comment, and a blank "What I learned" section for me.

## 5. Retros (mine to write)

Each milestone already has a factual entry in `docs/LEARNING-LOG.md`, and each decision has a blank "What actually
happened" field. Filling those in after submission is the single most valuable thing for this portfolio: it is
where the judgment shows, and it has to be in my voice.

---

## 6. To make it portfolio-ready after December 20

- Fill in "What actually happened" in each decision and "In my words" in the learning log.
- The demo video, with the "explain this device" moment.
- The submission result, and the judges' feedback if any.
- Run the user check in `mission-and-explain.md` 2.6: five producers who have not seen Sixteen build an instrument, use Explain, then say in their own words what two controls do and how two devices connect. Four of five correct on both unlocks the claim "helps people understand how instruments work". Record the result whatever it is; a failed check written up honestly is still strong portfolio material.
- A one-page case study written from this file: problem, my role, three decisions, results, what I learned.

**Note:** this file lives in the repository, which becomes public when pushed. If any of it should stay private,
move it out of the repo before the first push.
