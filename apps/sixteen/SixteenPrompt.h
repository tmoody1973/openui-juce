#pragma once

#include <openui_juce/openui_juce.h>

/** What Sixteen tells the model (R12): its LibrarySpec, its prompt options and the system prompt built from both. */

/** `registry`'s LibrarySpec with Sixteen's identity: `id "sixteen"`, `version "0.8.0"`, root `Stack`. */
juce::var sixteenLibrarySpec (const openui::render::ComponentRegistry& registry);

/** The tools the prompt lists, `{ name, description, inputSchema }`: `list_samples`, `trigger_pad`, `set_pattern`, then `load_sample` and `audition_sample`. */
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

/** The request-4 example the preamble teaches, as statements: `$sortField`, `$sample`, `samples` (a Query of list_samples), the
    `audition` Mutation, a Select that sorts, a Table with a Play Button per row, a Waveform of the row last played and `root`. The preamble is built from the same text. */
juce::String sixteenSamplesProgram();
