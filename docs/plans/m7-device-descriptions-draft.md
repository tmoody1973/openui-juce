# Device descriptions for `describe_device` (DRAFT)

**Draft for Tarik Moody's review. Generated from `docs/dsp-spec.md` (signed off 2026-12-11) on 2026-12-13.**
Nothing here is final. Audience: curious beginners who know nothing technical about electronic music.
Supports decision 015 (`docs/decisions/015-explain-this.md`). Section numbers in brackets point at the spec, for example (dsp-spec 3.1).

## How to read this file

- Facts (signal order, IDs, ranges, units, defaults, behaviour) come only from dsp-spec.md.
- "Says" and "Listen for" lines are plain-language wording written for this draft. The mechanism behind each one is in the spec. The wording is mine and needs your check.
- Parameter counts: one entry per ID pattern (so `pad{n}_cutoff` is one entry for all 16 pads). 69 entries in total.
- "NOT IN SPEC" means the spec is silent. I left it blank rather than fill it from general knowledge.

## NOT IN SPEC gaps (every one)

1. Default value of `{dev}_position` for pads, synths and effects (spec 2.4 gives only the range 1 to 12).
2. Default for `pads_bypass`, `synth{d}_bypass` is not stated; only `fx{n}_bypass` has a default (off, 3.3). Source-bypass behaviour is in section 4.
3. Which tempo the delay's Sync setting follows (spec gives the formula and a 92 BPM example, 3.3.3, but not whether it reads `seq_tempo`, the host, or both).
4. What Ping-pong does to the sound (spec lists the switch only, 3.3.3).
5. Units and audible meaning of Reverb Room size, Damping and Width (spec: 0 to 1, no unit, 3.3.4).
6. Units and audible meaning of Chorus Depth and Phaser Depth (spec: 0 to 1, no unit, 3.3.5, 3.3.6).
7. Internal stages of Reverb, Chorus and Phaser beyond the class names and the 6 all-pass stages; the signal-path blocks for these three are generic.
8. What the waveforms (saw, square, sine) sound like. The spec names them and says saw and square are alias-free (3.2, decision 10) but gives no description of tone.
9. Pad kit contents (which sound is on which pad). Spec covers the engine, not the factory samples.
10. Lesson order (section "Suggested lesson order" under each device) is editorial; the spec has no teaching order.
11. Display text for the effect parameters when a type's slot is unused is "-" (3.3); no other display strings are defined.
12. Spec gives no default for `fx{n}_p1` to `p6` expressed in the normalised 0 to 1 form; defaults below are the mapped values the spec lists per type.

---

## 1. Drum pads (`pad{n}_*`, `pads_*`), 16 pads

**Signal path (How sound flows):** Sample > Lo-fi > Filter > Envelope > Level + Pan > Out (3.1)

**Under the hood:** our own `SynthesiserVoice` (not `SamplerVoice`), `dsp::StateVariableTPTFilter` as a low-pass, `juce::ADSR` as the envelope; two voices per pad (3.1).

**Voice rules a beginner can learn from:** hit a pad harder (click nearer the top) and it plays louder; a third hit on a busy pad cuts that pad's oldest sound with a 3 ms fade (3.1, 4). Velocity (how hard you hit) maps to volume from 0 dB at the hardest hit down to -36 dB at the softest (3.1).

### Per-pad parameters

`pad{n}_level` | Level | -60 to +6 dB | default 0 (3.1)
- Says: How loud this one pad is. 0 dB leaves the sample as it is, lower is quieter.
- Listen for: low = the pad nearly disappears, high = it jumps out against the other pads.

`pad{n}_pan` | Pan | -1 to +1 | default 0 (3.1)
- Says: Where the pad sits between the left and right speakers. -1 is all left, +1 is all right.
- Listen for: low = sound moves to the left speaker, high = it moves to the right. At 0 it is centred.

`pad{n}_pitch` | Pitch | -24 to +24 semitones (st) | default 0 (3.1)
- Says: How high or low the sample plays. A semitone is the smallest step on a piano, and 12 of them make one octave.
- Listen for: low = deeper and slower, high = higher and faster, because the sample is played at a different speed.

`pad{n}_start` | Start | 0 to 100 % of the sample | default 0 (3.1)
- Says: Where in the sample playback begins. 0 plays from the start, higher values skip the front part.
- Listen for: low = the whole sound with its opening hit, high = you lose the front and hear only the tail.

`pad{n}_attack` | Attack | 0 to 1000 ms | default 0 (3.1)
- Says: How long the sound takes to fade in after you hit the pad. 0 means instantly.
- Listen for: low = a sharp, snappy hit, high = a soft swell that arrives late.

`pad{n}_decay` | Decay | 10 to 10000 ms | default 10000, meaning the whole sample plays (3.1)
- Says: How long the sound takes to fade out. Short values chop the sound off, the maximum lets it ring to the end.
- Listen for: low = a short click or thud, high = the full natural length of the sample.

`pad{n}_cutoff` | Cutoff | 20 to 20000 Hz | default 20000 (3.1)
- Says: A low-pass filter lets low sounds through and trims the high ones. Cutoff is where the trimming starts, measured in hertz (Hz, vibrations per second).
- Listen for: low = dull and muffled, high = bright and open. At 20000 the filter is effectively open.

`pad{n}_resonance` | Reso | 0 to 1 | default 0 (3.1)
- Says: Boosts the sound right around the cutoff point, which gives the filter a ringing, whistling edge.
- Listen for: low = a plain, smooth filter, high = a pointed, singing peak at the cutoff (about +20 dB at 1, test P9).

`pad{n}_mute` | Mute | off or on | default off (3.1)
- Says: Silences this pad. The sound fades out over 5 ms so it does not click.
- Listen for: off = the pad plays as normal, on = the pad goes quiet and stays quiet.

### Whole-device switches

`pads_level` | Level | -60 to +6 dB | default 0 (3.1)
- Says: The volume of all 16 pads together, after each pad's own level.
- Listen for: low = the whole kit sinks, high = the whole kit pushes forward.

`pads_lofi` | Lo-fi | off or on | default off (3.1, 5)
- Says: Makes every pad sound rougher and older on purpose, using one fixed setting: 12-bit sound at a 26.04 kHz sample rate. There are no knobs for it.
- Listen for: off = clean, on = gritty and a little crunchy, with a duller top end. Switching fades over 10 ms.

`pads_cap` | 26 s limit | off or on | default off (3.1, 5)
- Says: Caps the total length of loaded samples at 26 seconds. When it is on, a sample that would go over is refused, not cut short.
- Listen for: nothing changes in the sound. Watch the counter `$pads_seconds_left` (shown to 0.1 s) go down as samples load.

### Suggested lesson order (editorial)
1. Level, then Pan: the two easiest to hear (where and how loud).
2. Pitch: same sample, new note.
3. Attack and Decay: the shape of the hit.
4. Cutoff, then Resonance: brightness, then the whistle.
5. Lo-fi and the 26 s limit: "1988 mode" in one lesson.

---

## 2. Synth (`synth{d}_*`), 3 devices, 8 notes at once each

**Signal path (How sound flows):** Osc 1 + Osc 2 > Amp envelope > Sum of notes > Filter > Level > Out (3.2)

**Under the hood:** our own PolyBLEP oscillators (a method that keeps saw and square waves from making false high notes), `juce::ADSR` for the amp envelope, `dsp::LadderFilter` for the filter. One filter per synth, shared by all held notes (3.2, decision 8).

**Timing note for the lesson:** waveform, octave, attack, decay and sustain are read when a note starts, and release when it ends. Changing waveform, octave, attack, decay or sustain while a note is held applies to the next note; a release change still reaches the held note, because release is read when it ends (3.2). The lesson should say "play a new note" after each change.

### Oscillator parameters (two per synth, `o` is 1 or 2)

`synth{d}_osc{o}_wave` | Waveform | saw, square, sine | default saw (3.2)
- Says: The basic shape of the raw tone. Each shape has a different amount of buzz.
- Listen for: sine = smooth and pure, saw and square = brighter and buzzier. (NOT IN SPEC: how saw and square differ in tone.)

`synth{d}_osc{o}_octave` | Octave | -2 to +2, whole numbers | default 0 (3.2)
- Says: Moves this oscillator up or down in octaves. One octave up doubles the pitch.
- Listen for: low = a deep rumble, high = a thin, high note.

`synth{d}_osc{o}_detune` | Detune | -50 to +50 cents (ct) | default 0 (3.2)
- Says: A cent is one hundredth of a semitone. Detune nudges this oscillator slightly out of tune.
- Listen for: low or high away from 0 = with both oscillators on, a slow wobble and thicker sound. At 0 the two blend into one.

`synth{d}_osc{o}_level` | Level | -60 to 0 dB | default: osc 1 is 0, osc 2 is -60, which is off (3.2)
- Says: How loud this oscillator is in the mix. Osc 2 starts silent, so turn it up to hear it.
- Listen for: low = this oscillator fades away, high = it joins in at full strength.

### Envelope parameters (shape of each note)

`synth{d}_attack` | Attack | 1 to 10000 ms | default 5 (3.2)
- Says: How long a note takes to fade in after you press the key.
- Listen for: low = a sharp start, high = a slow, pad-like swell.

`synth{d}_decay` | Decay | 1 to 10000 ms | default 200 (3.2)
- Says: How long the note takes to fall from its peak down to the sustain level.
- Listen for: low = a quick pluck, high = a long, gradual settling.

`synth{d}_sustain` | Sustain | 0 to 1 | default 0.7 (3.2)
- Says: The level the note holds at while you keep the key down. 1 is full loudness, 0 is silence.
- Listen for: low = the note dies away even while held, high = it holds strongly until you let go.

`synth{d}_release` | Release | 1 to 10000 ms | default 200 (3.2)
- Says: How long the note rings after you let go of the key.
- Listen for: low = it stops at once, high = it trails away slowly.

### Filter and output

`synth{d}_cutoff` | Cutoff | 20 to 20000 Hz | default 20000 (3.2)
- Says: The filter trims some of the sound. In low-pass mode it trims highs, so cutoff is where the trimming starts.
- Listen for: low = dark and muffled, high = bright and open.

`synth{d}_resonance` | Reso | 0 to 1 | default 0 (3.2)
- Says: Boosts the sound around the cutoff. Near 1 the filter can start to sing by itself ("self-oscillates"), even with no input.
- Listen for: low = smooth, high = a sharp, whistling peak, and near 1 a pitched tone of its own.

`synth{d}_filter` | Filter | low-pass, band, high | default low-pass (3.2)
- Says: Which part of the sound the filter keeps. Low-pass keeps lows, band keeps a middle slice, high keeps the highs.
- Listen for: low-pass = warm, band = thin and nasal, high = airy and bass-free. Changing it dips the sound for 5 ms out and 5 ms back in (3.2, 4).

`synth{d}_level` | Level | -60 to +6 dB | default 0 (3.2)
- Says: How loud this whole synth is at its output.
- Listen for: low = the synth sinks into the mix, high = it pushes to the front.

### Suggested lesson order (editorial)
1. Waveform: pick a tone to start with.
2. Cutoff, then Resonance: the classic "wah" sweep.
3. Attack, then Release: how notes start and end.
4. Osc 2 Level + Detune: thicken the sound with a second voice.
5. Octave, then Filter mode: bigger changes, last.

---

## 3. Effects, common to all eight types (`fx{n}_*`), 8 slots

Every slot holds one effect at a time; changing the type crossfades over 20 ms (3.3). Each effect has up to six generic knobs, `fx{n}_p1` to `fx{n}_p6`, that mean different things per type (below).

`fx{n}_type` | Type | EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive, Limiter | default EQ (3.3)
- Says: Which effect this slot runs.
- Listen for: each choice changes the whole character of the slot. Switching crossfades over 20 ms.

`fx{n}_mix` | Mix | 0 to 100 % | default by type: EQ 100, Compressor 100, Delay 30, Reverb 25, Chorus 50, Phaser 50, Drive 100, Limiter 100 (3.3.1 to 3.3.8)
- Says: How much of the effected sound you hear against the original, untouched sound. 0 is all original, 100 is all effect.
- Listen for: low = the effect fades out and you hear the dry sound, high = you hear only the effect.

`fx{n}_bypass` | Bypass | off or on | default off (3.3)
- Says: Switches the effect out of the chain while the sound still passes through. It fades over 10 ms.
- Listen for: on = the effect disappears, off = it comes back.

`fx{n}_input` | Input | Auto, Pads, Synth 1 to 3, Synth 1 to 3 pre-filter, Fx 1 to 8 (and Input in the FX plugin) | default Auto (2.4, 3.3)
- Says: Which device feeds this effect. Auto means the nearest device above it in the rack.
- Listen for: changing it moves the effect onto a different sound. The master dips for 10 ms out and 10 ms in while the route changes (4).

`{dev}_position` | Position | 1 to 12 | default NOT IN SPEC (2.4)
- Says: Where a device sits in the rack order. Devices are `pads`, `synth1` to `synth3` and `fx1` to `fx8`. Master has no position and is always last.
- Listen for: moving an effect earlier or later changes what it hears, so the result changes. Equal positions are ordered by device index (2.4).

`{dev}_bypass` for `pads` and `synth1` to `synth3` | Bypass | off or on | default NOT IN SPEC (2.4)
- Says: For a sound source, bypass fades its output to silence over 10 ms while notes keep running underneath (4).
- Listen for: on = the source goes silent, off = it returns.

---

## 3.1 EQ, three band (type EQ)

**Signal path:** In > Low shelf > Mid bell > High shelf > Mix > Out (3.3.1)

**Under the hood:** three `dsp::IIR::Filter` per channel, built with `makeLowShelf`, `makePeakFilter` and `makeHighShelf` (3.3.1).

`fx{n}_p1` | Low gain | -18 to +18 dB | default 0 (3.3.1)
- Says: Turns the bass up or down. A shelf lifts or cuts everything below its frequency.
- Listen for: low = thin, light bass, high = bigger, heavier bass.

`fx{n}_p2` | Low freq | 20 to 500 Hz, log | default 120 (3.3.1)
- Says: Where the bass control starts working. "Log" means the knob moves through low pitches in finer steps than high ones.
- Listen for: low = only the deepest rumble is affected, high = the lower body of the sound is affected too.

`fx{n}_p3` | Mid gain | -18 to +18 dB | default 0 (3.3.1)
- Says: Turns the middle of the sound up or down. A bell lifts or cuts a rounded region around its frequency.
- Listen for: low = hollow, scooped middle, high = forward, honky middle.

`fx{n}_p4` | Mid freq | 200 to 8000 Hz, log | default 1000 (3.3.1)
- Says: Which part of the middle the mid control reaches.
- Listen for: low = the effect moves into the warm "body" range, high = it moves up to the presence range.

`fx{n}_p5` | High gain | -18 to +18 dB | default 0 (3.3.1)
- Says: Turns the treble up or down.
- Listen for: low = dark and soft, high = bright and airy.

`fx{n}_p6` | High freq | 2000 to 18000 Hz, log, kept below 0.45 of the sample rate | default 8000 (3.3.1)
- Says: Where the treble control starts working.
- Listen for: low = a wider part of the top is affected, high = only the very top sparkle is.

### Suggested lesson order (editorial)
1. Low gain: the easiest to hear.
2. High gain: the opposite end.
3. Mid gain and Mid freq: find a spot.
4. Low freq and High freq: set how wide each control reaches.

---

## 3.2 Compressor (type Compressor)

**Signal path:** In > Level detector > Squash > Make-up gain > Mix > Out (3.3.2)

**Under the hood:** `dsp::Compressor` (peak detector with ballistics, hard knee) followed by our own `dsp::Gain` for make-up (3.3.2).

`fx{n}_p1` | Threshold | -60 to 0 dB | default -18 (3.3.2)
- Says: The level above which the compressor starts turning the sound down. Compressing means making loud parts quieter so the sound is more even.
- Listen for: low = more of the sound gets squashed, high = only the loudest peaks do.

`fx{n}_p2` | Ratio | 1 to 20, middle of the knob is 4 | default 4 (3.3.2)
- Says: How firmly it turns loud parts down. At 1 nothing happens. At 4, every 4 dB over the threshold comes out as 1 dB over (curve in 3.3.2).
- Listen for: low = a gentle, natural touch, high = a flat, held-down, strongly controlled sound.

`fx{n}_p3` | Attack | 0.1 to 100 ms, log | default 10 (3.3.2)
- Says: How fast it clamps down once the sound goes over the threshold.
- Listen for: low = hits are tamed right away, high = the front of each hit slips through before the squeeze.

`fx{n}_p4` | Release | 10 to 1000 ms, log | default 100 (3.3.2)
- Says: How fast it lets go once the sound drops back under the threshold.
- Listen for: low = quick recovery, a lively sound, high = slow recovery, a smoother, more held feel.

`fx{n}_p5` | Make-up | 0 to +24 dB | default 0 (3.3.2)
- Says: A volume boost after the squeeze, to bring the quieter result back up.
- Listen for: low = quieter overall, high = louder overall, without changing how it was squeezed.

`fx{n}_p6` | Unused (3.3.2). Display shows "-".

### Suggested lesson order (editorial)
1. Threshold with a steady loop: hear when it begins to bite.
2. Ratio: how hard it bites.
3. Make-up: get the loudness back.
4. Attack, then Release: the feel.

---

## 3.3 Delay (type Delay)

**Signal path:** In > Delay line > Damping filter > Feedback > Mix > Out (3.3.3)

**Under the hood:** `dsp::DelayLine` with `Lagrange3rd` interpolation, up to 2 s long, with a state-variable low-pass in the feedback loop (3.3.3).

`fx{n}_p1` | Time (free) | 1 to 2000 ms, log | default 375 (3.3.3)
- Says: How long before the echo comes back. It is used when Sync is "free".
- Listen for: low = a tight slap, high = a long, spaced-out echo. Changing it glides in pitch instead of clicking (3.3.3).

`fx{n}_p2` | Feedback | 0 to 95 % | default 35 (3.3.3)
- Says: How much of each echo is fed back in to make the next echo. More feedback means more repeats.
- Listen for: low = one echo, high = a long trail of repeats that fades slowly.

`fx{n}_p3` | Damping | 1 to 20 kHz, log; 20 kHz means the filter is off | default 8 kHz (3.3.3)
- Says: A low-pass filter inside the echo loop. Each repeat loses a little treble, like an echo in a soft room.
- Listen for: low = repeats get dull and dark quickly, high = repeats stay bright. At 20 kHz it is off.

`fx{n}_p4` | Sync | free, 1/16, 1/8, dotted 1/8, 1/4 | default 1/8 (3.3.3)
- Says: Locks the echo time to the beat. Time then equals (60 / BPM) x number of beats. At 92 BPM, 1/8 is 0.326 s (3.3.3). BPM means beats per minute.
- Listen for: moving from 1/16 to 1/4 = echoes get farther apart, in time with the music. Which tempo it follows is NOT IN SPEC.

`fx{n}_p5` | Ping-pong | off or on (on at 0.5 or above) | default off (3.3.3)
- Says: NOT IN SPEC (the spec lists the switch with no description of its effect).
- Listen for: NOT IN SPEC.

`fx{n}_p6` | Unused (3.3.3). Display shows "-".

### Suggested lesson order (editorial)
1. Mix: hear the echo against the dry sound.
2. Sync: echoes locked to the beat.
3. Feedback: how many repeats.
4. Damping: how the repeats darken.
5. Time (with Sync set to free): echoes off the beat grid.

---

## 3.4 Reverb (type Reverb)

**Signal path:** In > Reverb > Mix > Out (3.3.4). Internal stages NOT IN SPEC.

**Under the hood:** `dsp::Reverb`, wet level 1 and dry level 0, with the slot's mix doing the blend (3.3.4).

`fx{n}_p1` | Room size | 0 to 1 | default 0.5 (3.3.4)
- Says: How big the imagined room is. Bigger rooms give a longer tail. (Units NOT IN SPEC.)
- Listen for: low = a small, short space, high = a large hall with a long tail.

`fx{n}_p2` | Damping | 0 to 1 | default 0.5 (3.3.4)
- Says: How much treble the tail loses as it fades. (Units NOT IN SPEC.)
- Listen for: low = a bright, shimmering tail, high = a dark, soft tail.

`fx{n}_p3` | Width | 0 to 1 | default 1.0 (3.3.4)
- Says: How wide the tail spreads across left and right. At 0 left and right are identical (test E8).
- Listen for: low = a narrow, centred tail, high = a wide tail around you.

`fx{n}_p4` | Freeze | off or on (on at 0.5 or above) | default off (3.3.4)
- Says: Holds the reverb tail at a steady level instead of letting it die away (test E9: wet energy stays constant with the input off).
- Listen for: off = the tail fades, on = it holds and hums on its own.

`fx{n}_p5`, `fx{n}_p6` | Unused (3.3.4). Display shows "-".

### Suggested lesson order (editorial)
1. Mix: dry sound against the space.
2. Room size: small to large.
3. Damping: dark to bright.
4. Width: narrow to wide.
5. Freeze: hold the tail.

---

## 3.5 Chorus (type Chorus)

**Signal path:** In > Short moving delay > Mix > Out (3.3.5). Internal stages NOT IN SPEC beyond rate, depth, centre delay and feedback.

**Under the hood:** `dsp::Chorus`, with its internal mix fixed at 1 (fully wet) so the slot mix does the blend (3.3.5).

`fx{n}_p1` | Rate | 0.01 to 10 Hz, log | default 1.0 (3.3.5)
- Says: How fast the effect wobbles, in hertz (cycles per second).
- Listen for: low = a very slow drift, high = a fast, shimmering wobble.

`fx{n}_p2` | Depth | 0 to 1 | default 0.25 (3.3.5)
- Says: How far the wobble swings. At 0 there is no movement (test E10: output delay then equals the centre delay). Units NOT IN SPEC.
- Listen for: low = a steady, thickened sound, high = a stronger, seasick wobble.

`fx{n}_p3` | Centre delay | 1 to 30 ms | default 7 (3.3.5)
- Says: The average length of the short delay the effect is built from.
- Listen for: low = a subtle, close doubling, high = a looser, more distinct doubling.

`fx{n}_p4` | Feedback | -0.95 to +0.95 | default 0 (3.3.5)
- Says: Sends some of the effect back into itself. Negative values flip it.
- Listen for: low or high away from 0 = a more metallic, ringing tone. At 0 there is none.

`fx{n}_p5`, `fx{n}_p6` | Unused (3.3.5). Display shows "-".

### Suggested lesson order (editorial)
1. Mix and Rate: hear it move.
2. Depth: how far it moves.
3. Centre delay: the thickness.
4. Feedback: the metallic edge.

---

## 3.6 Phaser (type Phaser)

**Signal path:** In > 6 all-pass stages > Sweep > Mix > Out (3.3.6)

**Under the hood:** `dsp::Phaser`, 6 all-pass stages, internal mix fixed at 1 (3.3.6).

`fx{n}_p1` | Rate | 0.01 to 10 Hz, log | default 0.5 (3.3.6)
- Says: How fast the sweeping sound moves, in cycles per second.
- Listen for: low = a slow, drifting sweep, high = a fast, fluttery one.

`fx{n}_p2` | Depth | 0 to 1 | default 0.5 (3.3.6)
- Says: How wide the sweep travels. At 0 with feedback 0 the sound is unchanged (test E11). Units NOT IN SPEC.
- Listen for: low = barely any movement, high = a wide, dramatic sweep.

`fx{n}_p3` | Centre freq | 100 to 5000 Hz, log | default 1000 (3.3.6)
- Says: The middle pitch of the sweep.
- Listen for: low = the sweep sits in the low and middle, high = it sits in the bright upper range.

`fx{n}_p4` | Feedback | -0.95 to +0.95 | default 0.3 (3.3.6)
- Says: Sends some of the effect back into itself, which sharpens the sweep.
- Listen for: low = a soft, gentle sweep, high = a pointed, whooshing one. Negative values give a different, hollow colour.

`fx{n}_p5`, `fx{n}_p6` | Unused (3.3.6). Display shows "-".

### Suggested lesson order (editorial)
1. Mix and Rate: hear the sweep.
2. Depth: how wide.
3. Centre freq: where it sits.
4. Feedback: how sharp.

---

## 3.7 Drive (type Drive)

**Signal path:** In > Drive (tanh, 4x) > Tone > Trim > Mix > Out (3.3.7)

**Under the hood:** y = tanh(g x) x trim, run through `dsp::Oversampling` at 4x (2 stages, `filterHalfBandPolyphaseIIR`), then a state-variable low-pass for tone (3.3.7). Oversampling adds a small, reported delay (latency) while Drive is the slot type (3.3.7).

`fx{n}_p1` | Drive | 0 to +36 dB | default +12 (3.3.7)
- Says: How hard the sound is pushed into the curve that rounds off peaks. More drive means more crunch.
- Listen for: low = clean and clear, high = fat, buzzy distortion.

`fx{n}_p2` | Tone | 1 to 20 kHz, log; 20 kHz means off | default 12 kHz (3.3.7)
- Says: A low-pass filter after the distortion that tames harsh top end.
- Listen for: low = dark and smooth, high = bright and gritty. At 20 kHz it is off.

`fx{n}_p3` | Output trim | -24 to +6 dB | default -6 (3.3.7)
- Says: A volume control after the distortion, because more drive usually makes things louder.
- Listen for: low = quieter, high = louder, with the same crunch.

`fx{n}_p4` to `fx{n}_p6` | Unused (3.3.7). Display shows "-".

### Suggested lesson order (editorial)
1. Drive: clean to crunchy.
2. Output trim: keep the volume fair.
3. Tone: tame the fizz.
4. Mix: blend crunch with the clean sound.

---

## 3.8 Limiter, effect slot (type Limiter)

**Signal path:** In > Gentle squash > Fast squash > Make-up > Hard clip > Out (3.3.8)

**Under the hood:** stock `dsp::Limiter`, used as-is. It is two compressors, then make-up gain of (3.75 minus threshold) dB, then a hard clip at +/-1.0 (3.3.8). It adds no delay.

`fx{n}_p1` | Threshold | -24 to 0 dB | default -6 (3.3.8)
- Says: The ceiling the limiter works at. Lower thresholds make the output louder, because the make-up gain rises as the threshold falls (decision 6).
- Listen for: low = louder and denser, high = quieter and more natural. Gain at -40 dBFS input with -6 threshold is +9.75 dB (test E15).

`fx{n}_p2` | Release | 1 to 1000 ms, log | default 100 (3.3.8)
- Says: How fast the limiter lets go after a loud moment.
- Listen for: low = a quick recovery, sometimes a flutter, high = a slower, smoother recovery.

`fx{n}_p3` to `fx{n}_p6` | Unused (3.3.8). Display shows "-".

### Suggested lesson order (editorial)
1. Threshold: lower it and hear it get louder and flatter.
2. Release: the recovery.
3. Mix: blend with the untouched sound.

---

## 4. Step sequencer (`seq_*`), 1 device

**Signal path:** Clock > Step grid > Swing > Pad hit (3.4)

**Under the hood:** our own clock. In a host it follows `AudioPlayHead` position and tempo (`getPpqPosition`, `getBpm`); on its own it uses an internal clock (3.4).

**Basics for the lesson:** steps are 16th notes (four per beat). Each pad has up to 64 steps and each step has a velocity from 0 to 127, where 0 is off. Patterns are saved with the project but are not host parameters (3.4).

`seq_tempo` | Tempo | 40 to 240 BPM | default 92 (3.4)
- Says: The speed of the beat, in beats per minute. Ignored when a host is playing, because the host's tempo wins (3.4).
- Listen for: low = a slow groove, high = a fast one.

`seq_swing` | Swing | 50 to 75 % | default 50 (3.4)
- Says: Pushes every second 16th note a little later, which gives the beat a lilting, bouncing feel. 50 is perfectly straight.
- Listen for: low (50) = a stiff, even grid, high = a bouncier groove. 66.67 is a triplet feel and 75 is a dotted 16th (3.4).

`seq_length` | Length | 1 to 64 steps, whole numbers | default 16 (3.4)
- Says: How many steps the pattern has before it loops. 16 steps is one bar.
- Listen for: low = a short loop that repeats quickly, high = a longer pattern before it comes round again. Applies at the next bar.

`seq_repeat` | Repeat | off, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 | default off (3.4)
- Says: While you hold a pad, it retriggers on a grid. "T" means triplet (three notes where two would be). The first hit plays at once.
- Listen for: 1/4 = a slow stutter, 1/32 = a fast roll. It runs even when Play is off (3.4).

`seq_play` | Play | off or on | default off (3.4)
- Says: Starts the pattern from step 1.
- Listen for: off = silence from the sequencer, on = the pattern plays.

### Suggested lesson order (editorial)
1. Play and Tempo: hear a pattern at different speeds.
2. Swing: straight to bouncy.
3. Length: shorter and longer loops.
4. Repeat: hold a pad and roll.

---

## 5. Master (`master_*`), 1 device, always last

**Signal path:** Sum > Volume > Lookahead delay > Limiter > Out (3.5). Meters tap the output after the limiter (3.6).

**Under the hood:** our own look-ahead limiter (not the stock `dsp::Limiter`); ceiling -1.0 dBFS sample peak; look-ahead of 1.5 ms; release time constant 100 ms (3.5, decision 5). Master has no position or bypass (3.5).

`master_volume` | Volume | -60 to +6 dB | default 0 (3.5)
- Says: The final loudness of everything together, before the limiter.
- Listen for: low = quieter overall, high = louder, until the limiter starts catching the peaks.

`master_limiter` | Limiter | off or on | default on (3.5)
- Says: A safety stage that stops the final sound from going above -1.0 dBFS (decibels relative to full scale, the loudest level a digital system can hold). Switching fades over 10 ms.
- Listen for: on = loud peaks are held down and the sound stays clean, off = peaks pass through and the output can go above 0 dBFS (decision 18).

### Suggested lesson order (editorial)
1. Volume: the one control that moves everything.
2. Limiter: push the volume up with it on, then off.
3. Meters (`$meter_peak_l`, `$loudness_integrated`): see the numbers move.
