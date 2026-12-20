# What to ask Sixteen

Sixteen has one request field. Each request adds, changes or removes part of the panel; what is already there keeps its
settings. This page covers both modes.

## Replay mode: no key, no network

Replay streams real recorded replies at the pace they first arrived. A request must match a recording's wording. Case
does not matter; punctuation does, so copy these exactly. They build on each other, so play them in this order (the
empty panel also offers them as buttons):

| # | Type exactly | What appears |
| --- | --- | --- |
| 1 | `Give me sixteen pads with a drum kit` | a four-by-four pad grid, each pad playable the moment it lands |
| 2 | `Add swing and a filter on every pad` | swing, a groove button and a cutoff knob per pad, merged into the same panel |
| 3 | `Turn on 1988 mode` | a lo-fi switch and a counter of sample seconds left out of 26 |
| 4 | `Show me every sample with its tempo and key` | a sortable table with an audition button per row |
| 5 | `A bass synth, two detuned oscillators, slow attack.` | a synth with knobs and an on-screen keyboard (note the full stop) |
| 6 | `Three-band EQ, a compressor and an output meter` | an EQ and a compressor after the synth, and a meter |
| 7 | `Is this ready for broadcast?` | a pass or fail card, a loudness chart and the loudest moments, measured from what is playing now |
| 8 | `Add a bass synth and a delay after it,` | a second synth and a delay that echoes it (note the trailing comma) |
| 9 | `Move the delay before the synth's filter` | the delay now hears the synth before its filter |
| 10 | `Bypass the delay` | the delay's bypass switch turns on |
| 11 | `Remove the synth` | nothing is removed: with two synths, the model asks which one |
| 12 | `Add reverb to the drums` | a reverb that hears only the pads |
| 13 | `Remove Bass 2` | the second synth leaves; the delay that followed it goes silent, and the signal path says so |

Play while it builds: click a pad (higher on the pad is louder), use the keys `z x c v`, `a s d f`, `q w e r`,
`1 2 3 4` in the standalone app, or send MIDI notes 36 to 51. Other MIDI notes play the synth.

## Live mode: your own key

Click **Key** in the status strip, paste an Anthropic API key and click Save. Now any request goes to the model.

**What the model can build.** Sixteen's sound engine is fixed when it loads; the model switches parts on and arranges
controls for them:

- **Drum pads:** 16 sampler pads with level, pan, pitch, start, attack, decay, cutoff, resonance and mute, a step
  sequencer with tempo, swing, length and note repeat, and a lo-fi "1988 mode" with a 26-second sample limit.
- **Synths:** up to 3, each with two oscillators (waveform, octave, detune, level), an envelope and a filter.
- **Effects:** up to 8 slots, each one of EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive or Limiter, with a mix
  and a bypass. An effect hears the device above it unless you say otherwise ("add reverb to the drums").
- **Master:** volume and a limiter, always last.
- **Read-outs:** meters, a spectrum, a scope, a waveform, loudness against a broadcast target.

**Requests to try** (live replies vary; the recorded ones above are known to work)

- Name the device and what you want to touch: "a synth with a square wave, one octave down, short decay".
- Ask for edits by name: "make the pads filter darker", "bypass the compressor", "move the delay to the top".
- Ask about the sound: "is this ready for broadcast?"
- Ask for views: "show every sample with its tempo and key", "a step pattern for the kick on every beat".

**What it will not do, by design**

- Create a parameter or a device beyond the fixed slots. When every slot of a kind is full, it says so and names the
  devices you could replace.
- Write sound code. The model arranges controls the developer built; every sound comes from Sixteen's own engine.
- Guess when a request is ambiguous. With two synths, "remove the synth" gets a question back.

**Saved with your project.** In a DAW, the panel's text and every parameter value are saved with the project, so it
reopens with the same panel and sound, with no model call.
