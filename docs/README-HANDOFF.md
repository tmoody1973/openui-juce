# Handoff package: openui_juce and Sixteen

Unzip this folder, rename it if you like, and use it as the root of the new repository.

## What is in here

| File | What it is |
| --- | --- |
| `CLAUDE.md` | The brief Claude Code reads every session: goals, rules, verified facts, requirements, architecture, milestones, tests |
| `KICKOFF.md` | The first prompt to paste, plus prompts for later sessions |
| `docs/PRD.md` | The full product requirements document |
| `docs/mockups/` | Four screens of Sixteen as PNG and HTML: empty panel, pads, synth, device rack |
| `docs/dsp-spec.md` | Template for the audio spec, to be completed and signed off before any DSP code |
| `.mcp.json` | Project-level Context7 MCP server config |
| `.gitignore` | Build and secret exclusions |

## Setup, once

1. Install the Superpowers plugin inside Claude Code:
   ```
   /plugin marketplace add obra/superpowers-marketplace
   /plugin install superpowers@superpowers-marketplace
   ```
2. Context7 is configured by `.mcp.json`; approve it when Claude Code asks. It needs
   Node.js for `npx`. The alternative is `/plugin install context7@claude-plugins-official`.
3. Have on your machine: Xcode with command-line tools, CMake 3.22 or newer, and a DAW
   or Audacity for host tests.
4. `git init` in this folder.
5. Open Claude Code here and paste the prompt from `KICKOFF.md`.

## What Claude Code will ask you for

- Sign-off on `docs/dsp-spec.md` before the audio engine milestone.
- A sixteen-sound drum kit and a few loops, your own or CC0, with licences.
- The model endpoint for live mode and its API key as an environment variable.
- Your Apple team ID and signing identity at the signing step.

## Things only you do

- Ask on the OpenUI Discord which component set judges score against.
- Check the leaderboard for the six Renderer entries with unclear names.
- Verify the December 8, 1988 date against a second source.
- Record the video, publish the post tagging OpenUI, and submit the build by December 20.

## Notes

- The mockups use Space Grotesk, Inter and JetBrains Mono. All three are open-licensed
  fonts that can be bundled with the app.
- The architecture diagram in the PRD did not export; `CLAUDE.md` section 5 describes
  the same structure in text.
