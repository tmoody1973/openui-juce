#pragma once

#include <openui_juce/openui_juce.h>

/** What Sixteen tells the model (R12): its LibrarySpec, its prompt options and the system prompt built from both. */

/** `registry`'s LibrarySpec with Sixteen's identity: `id "sixteen"`, `version "0.8.0"`, root `Stack`. */
juce::var sixteenLibrarySpec (const openui::render::ComponentRegistry& registry);

/** The tools the prompt lists, `{ name, description, inputSchema }`: `list_samples`, `trigger_pad`, `set_pattern`, then `load_sample`, `audition_sample`, `list_modules`, `list_parameters`, `list_devices`, `add_device`, `set_effect` and `capture_loudness`. */
juce::var sixteenToolDescriptors();

/** `toolCalls` and `bindings` on, `editMode` off, the tools above and Sixteen's preamble, which names the loaded kit
    by pad from `kitManifest` (the parsed samples/factory/manifest.json). */
juce::var sixteenPromptOptions (const juce::var& kitManifest);

/** `generateSystemPrompt (sixteenLibrarySpec (registry), sixteenPromptOptions (kitManifest))`. */
juce::String sixteenSystemPrompt (const openui::render::ComponentRegistry& registry, const juce::var& kitManifest);

/** The groove example the preamble teaches, as statements: `$transport`, `play` (a SwitchGroup binding seq_play), the three
    set_pattern Mutations and the `groove` Button; the layout (`root` a row Stack of `grid` and a column of Cards) and the sixteen cutoff Knobs. A program supplies `grid` and the pads. The preamble is built from the same text. */
juce::String sixteenGrooveProgram();

/** The 1988-mode example the preamble teaches, as statements: `$mode`, `lofi` (a SwitchGroup binding pads_lofi) and `seconds` (a
    Progress of $pads_seconds_left out of 26). A program adds its own `root`. The preamble is built from the same text. */
juce::String sixteenLofiProgram();

/** The request-5 example the preamble teaches, as statements: a `bass` Device (synth 2) whose body is the 3-synth mockup's layout: Oscillator 1,
    Oscillator 2 and Filter Cards in a row, an Envelope Card beside an Output Card holding a `Scope`, then a Keys title and a `Keyboard` for synth 2,
    every Knob bound to its own parameter. A program adds `bass` to `root`'s Stack. The preamble is built from the same text. */
juce::String sixteenSynthProgram();

/** The request-4 example the preamble teaches, as statements: `$sortField`, `$sample`, `samples` (a Query of list_samples), the
    `audition` Mutation, a Select that sorts, a Table with a Play Button per row, a Waveform of the row last played and `root`. The preamble is built from the same text. */
juce::String sixteenSamplesProgram();

/** The request-6 example the preamble teaches, as statements: an `eq` Device (effect 1, EQ) and a `comp` Device (effect 2, Compressor),
    each a Card of Knobs bound to that slot's p-values (labelled by the type's meanings, dsp-spec 3.3.1 and 3.3.2) beside a Card with
    its Mix Knob and a Bypass switch, then a `masterOut` Card holding a `Meter` of the master peak and a `Spectrum`. A program adds
    `eq`, `comp` and `masterOut` to `root`'s Stack. The preamble is built from the same text. */
juce::String sixteenEffectsProgram();

/** The request-7 example the preamble teaches, as statements: a `broadcast` Card titled with its EBU R128 target holding a `LoudnessMeter`
    of the loudness read-only variables, a pass/fail `TextCallout` against -23 LUFS integrated and -1 dBTP true peak, a `LineChart` of the
    short-term history and a `Table` of the loudest moments, all from `loud`, a Query of capture_loudness refreshed every 2 s. A program adds
    `broadcast` to `root`'s Stack. The preamble is built from the same text. */
juce::String sixteenBroadcastProgram();
