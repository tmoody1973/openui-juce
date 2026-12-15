# Mission, vision, principles, and "Explain this"

Add this file to the repo as `docs/mission-and-explain.md`.

Part 1 is the product's statement of purpose. Use it for the README, the video, the
public post and any copy. Part 2 is a feature plan for Claude Code, in the same style
as the other plan files. Updated December 13, 2026 (Tarik's call): the entry builds X1 (pads, synths,
effects), X2 by asking, X3, X4, X5, X7, X10, X11 and First sound F1 to F5 in Milestone 7 (X4 and X7 added the same day); the rest of Part 2
starts after every milestone in `CLAUDE.md` section 6 (0 to 10) is complete. See decision 015.

---

## Part 1: Mission, vision and principles

### Mission

Make the instrument you can ask for. Sixteen turns a sentence into something you can
play, record and perform. The answer arrives as an interface, not as text: OpenUI
streams real knobs, pads and meters into the window while you watch, each one wired to
the sound. Because every instrument is built in front of you and stays open, Sixteen
also shows you how it works: which controls shape a sound, and how instruments fit
together in a rack.

### Vision

An instrument's interface should fit the music being made, not the other way round. We
believe the next instruments won't ship with a fixed front panel. Their controls will
be drawn for the sound in front of you, in an open language any tool can read. We want
every producer to have a rig that is theirs alone, built by asking and played by hand.
And we want asking for an instrument to be a way of learning one: a producer should
come away knowing more about sound than when they started.

We think AI's best role in music is to build the instrument, not the song. Sixteen
never makes the music for you. It gives you something new to play, and the music stays
yours.

### Principles

1. **Sound before settings.** Nothing stands between opening the app and hearing
   something.
2. **The interface is the answer.** Ask a question and you get controls you can play,
   never a paragraph to read. Each control appears as it is generated and works the
   moment it lands.
3. **Nothing interrupts the music.** A slow model, a failed build or a bad file never
   stops playback.
4. **Open all the way down.** The panel is written in OpenUI Lang, an open standard,
   and the sound code and the file format are all readable and editable.
5. **Show the workings.** Every device can explain itself: what each control does,
   where it sits in the signal path, and the code underneath.
6. **The player makes the music.** The model builds instruments, panels and
   explanations. It may set up a pattern you ask for. It never composes a track,
   performs for you or generates audio.

### Short version

> Sixteen is the instrument you can ask for. Say what you want to play, and OpenUI
> draws the controls for it as native knobs and pads, live, wired to real sound. Then
> it shows you how the sound works. AI builds the instrument. You make the music.

### Comparison line (README, pitch and posts only)

> Tools like Suno generate the song. Sixteen generates the instrument, and you play it.

### Keeping principle 6 true in the product

- The model writes notes only when a person asks for a specific pattern, such as "a
  four-on-the-floor kick" or "an arpeggio in D minor". It never fills in parts
  unasked, and never generates a full arrangement.
- `set_pattern` and `set_note_pattern` are called only in response to such a request.
  A test replays every example request and fails if a pattern tool is called by a
  request that did not ask for one.
- No tool generates audio. Factory sounds are recorded for the project or CC0, with
  the licence listed per file.
- Every pattern the model writes is editable by hand and marked in the panel as
  generated, so the person can see what they played and what was set up for them.

### Wording rules

- Say what the product does: "shows", "reveals", "lets you see", "designed to help you
  understand".
- Do not claim outcomes that have not been tested: not "teaches synthesis", not "makes
  you a better producer", not "understand any instrument". Sixteen explains the
  instruments it builds.
- The stronger claim "helps people understand how instruments work" may be used once
  the user check in section 2.6 has been run and passed.
- Never say Sixteen "writes", "composes" or "makes" music. It builds instruments.
- The mission, the vision, the principles and the app's own interface name no other
  company's product. A factual comparison, such as the comparison line below, is
  allowed in the README, the pitch and public posts.
- Do not imitate any other company's product, hardware or visual style.

---

## Part 2: Plan for "Explain this" and first sound

These two features make principles 1 and 5 true in the product. Read `CLAUDE.md` first;
its rules all apply. Look up every API with Context7 before using it, follow the
Superpowers skills, and do not cut scope.

### 2.1 First sound (principle 1)

| ID | Requirement | Done when |
| --- | --- | --- |
| F1 | The empty panel has one prominent control, "Play something", that loads a factory kit and starts a pattern | one click from first launch produces sound |
| F2 | It needs no API key, no account, no network and no setup screen | passes with the network off and no provider configured |
| F3 | Audio output defaults to the system device; the settings screen is never shown first | first launch goes straight to the panel |
| F4 | The suggested requests on the empty panel work from recorded responses when no provider is set, and say so | each suggestion builds its instrument offline |
| F5 | Time from first launch to first sound is measured in a test | under 30 seconds on a clean machine, including the click |

### 2.2 Explain this (principle 5)

A person can ask about any device, any control, or the whole rack, and the answer is a
panel they can play with, not a block of text.

| ID | Requirement | Done when |
| --- | --- | --- |
| X1 | **Explain a device.** "Explain this device" or the Explain button in a device header returns a panel with: a labelled signal-flow strip for the device, one line per control saying what it does to this sound, and the current value of each | works for pads, synths, effects and Csound devices |
| X2 | **Explain a control.** Right-click a control and choose "What does this do?", or ask "what does resonance do here?". The answer names the control's effect on this sound in one or two sentences and offers Try it | works for every bound control |
| X3 | **Try it.** A Try it button sweeps the control from low to high and back over a few seconds while the instrument plays a short phrase, then restores the original value | the value after the sweep equals the value before; the sweep is recorded as one undoable step (after submission, once Sixteen has undo) |
| X4 | **Highlight.** While a control is being explained, it is outlined in the panel and its place in the signal-flow strip is lit | visible in the accent colour; clears when the explanation closes |
| X5 | **Explain the rack.** "How do these fit together?" returns the signal path of the whole rack: which device feeds which, where effects sit, what is ducking what, and what shares the clock | matches the engine's actual routing, checked in a test |
| X6 | **Why does it sound like that?** "Why is this wobbly?" or "why is the bass so wide?" points at the one to three controls or modulations most responsible, highlights them, and offers Try it on each | the controls named are ones whose value actually differs from neutral |
| X7 | **Compare.** "What changed?" after an edit lists the controls and devices that changed, with before and after values and an A/B switch | A/B switches the sound instantly and losslessly |
| X8 | **Show the code.** For a Csound device the explanation links each control to the line of code that reads it, in the View code panel | clicking a control scrolls to and marks its line |
| X9 | **Levels.** A setting chooses plain language or technical language for explanations. Plain is the default | both produce an explanation for the same device |
| X10 | **Offline basics.** With no provider set, Explain still works for built-in devices from written descriptions shipped with each module and parameter | passes with the network off |
| X11 | **Never interrupts.** Explanations appear in a side panel or overlay; the instrument keeps playing and nothing in the rack changes unless the person presses Try it | audio is unaffected by opening or closing an explanation |

### 2.3 How it is built

- **Facts come from the engine, words come from the model.** The signal path, control
  list, current values, ranges and modulation routing are read from the engine through
  tools. The model writes the sentences around them. An explanation must never
  describe a control or a connection the engine does not report.
- **Every module and parameter ships with a description.** One plain line and one
  technical line each, stored beside the module. These feed the model and are what
  X10 shows offline.
- **Panels use standard OpenUI components**: Stack and Card for layout, Text and
  Callout for explanations, Steps for a signal path, Table for before-and-after
  values, Button for Try it, SwitchItem for A/B. One custom component, `SignalFlow`,
  draws the labelled strip and is registered through the component API (R11).
- **Try it runs through the parameter bridge without a host gesture** (Tarik, December 13,
  2026), so a DAW that is recording automation never records the sweep; the value is
  restored exactly afterwards. An undo step waits until Sixteen has undo.

### 2.4 Tools

| Tool | Kind | Effect |
| --- | --- | --- |
| `describe_device(slot)` | Query | kind, signal flow, every control with name, value, range, unit, description, and what modulates it |
| `describe_rack()` | Query | devices in order, connections, sidechains, shared clock |
| `describe_control(variable)` | Query | one control's full record |
| `diff_since(marker)` | Query | controls and devices changed since a saved point |
| `highlight(variables)` | Mutation | outline controls and light their place in the signal flow |
| `sweep_control(variable, seconds)` | Mutation | the Try it sweep, restoring the value afterwards |
| `set_ab(state)` | Mutation | switch between the before and after states |

### 2.5 Tests

| Area | Test | Pass mark |
| --- | --- | --- |
| Truthfulness | for every example instrument, compare each explanation's named controls and connections with `describe_device` and `describe_rack` | nothing named that the engine does not report |
| Try it | sweep every control of every example | value restored exactly; audio changes during the sweep; one undo step (after submission) |
| Offline | X1, X2, X5 with no provider and no network | work for built-in devices |
| Non-interference | open, use and close explanations during playback and recording | no dropouts; recording unaffected |
| Code links | every control of every Csound example | link lands on the line that reads its channel |
| First sound | F5 on a clean machine | under 30 seconds |
| Renderer | explanation panels streamed one character at a time | no crash; highlight state survives re-parse |

### 2.6 User check for the stronger claim

Before any copy says Sixteen "helps people understand" instruments:

1. Five producers who have not seen the product each build one instrument and use
   Explain on it.
2. Each is asked to say, in their own words, what two of its controls do and how two
   devices in the rack connect.
3. The owner records the answers. If at least four of five are correct on both, the
   stronger wording may be used. Record the result in this file.

This check is run by the owner, not by an agent.

### 2.7 Order of work

1. Write the plain and technical descriptions for every existing module and parameter.
2. The describe tools and the truthfulness test.
3. `SignalFlow` component and highlight.
4. X1, X2, X5 with recorded responses, then live.
5. Try it, A/B and diff.
6. X6, code links for Csound devices, levels, offline mode.
7. First sound, F1 to F5.

Add to `CLAUDE.md`: a pointer to this file, the tools in 2.4, and the six principles
at the top under "What we are building".

### 2.8 Kickoff prompt

```
Read CLAUDE.md and docs/mission-and-explain.md in full, and any other plan files in
docs/.

1. Check every milestone in CLAUDE.md section 6, 0 to 10. Run each "done when" check
   and show me the output. If any is not complete, list what is open and stop.
2. Add the six principles to CLAUDE.md and show me the diff. Add the pattern-tool test
   from "Keeping principle 6 true in the product" to the example test suite.
3. List every module and parameter that needs a plain and a technical description,
   draft them, and show me a sample of ten for approval before writing the rest.
4. Use superpowers:writing-plans for steps 2 to 4 of section 2.7. Save the plan to
   docs/plans/ and wait for my go-ahead.

Build with superpowers:test-driven-development. The truthfulness test is written
first: an explanation may only name controls and connections the engine reports. Do
not cut any requirement, and follow the wording rules in Part 1 for all copy.
```
