# 023: A Device can carry starting settings, applied once

**Decision.** A `Device` in a generated panel may carry starting values for its own parameters (for example a slow
attack and a detuned second oscillator). They are applied once, when a panel first places the device, and never
again: not when a project reopens, not when the panel is rebuilt, not when the device is unmounted and remounted.

**Why this came up.** On December 18, 2026, Task 8 built request 5, "A bass synth, two detuned oscillators, slow
attack". The synth panel arrived with the right knobs, but the attack stayed at its default, so the request's own words
were ignored. The cause is a deliberate rule (part 2a design, section 5a): a model's reply never changes the sound just
by being rendered, because a saved project that reloads its panel must not have its values overwritten. A
`Mutation` (a tool call that changes something) runs only when a person clicks it. Tarik had already chosen the
`Device` component as the one route by which a reply may act when it arrives.

**Options.**
1. **Starting settings on Device, applied once at first activation.** The request does what it says; later knob moves
   and saved projects always win. Cost: a small addition to Device and its tests, and a new rule to explain ("set once,
   never again").
2. **An "Apply" button** that runs a tool setting the values. Cost: an extra click in every demo, and the request is
   not done on its own.
3. **Leave the values to the person.** Cost: the request's words ("slow attack", "detuned") are ignored, which judges
   may notice.

**What we chose and why.** Option 1. Tarik's call, on Claude's recommendation. It is the only option where the
request does what it says, and it keeps the protection that matters: a value is written once, at the moment the device
first appears, and never behind the person's back afterwards. Request 6 (an EQ and a compressor) needs the same thing.

**What we gave up.** One more rule for a reader of the code to learn, and a model can now set sound values on arrival,
within one device's own parameters. A badly chosen starting value is heard immediately (it is still clamped to the
parameter's range). The record of which slots a panel has placed is saved with the project, so a device a panel has placed never gets its
starting values again, even after a reopen. A slot switched on only by the fresh-instance default (synth 1 starts on so a
MIDI keyboard can play it) still counts as not yet placed, so a request that fills synth 1 gets its starting values. A
project saved before this record existed has no placed slots, so its panel's starting values apply once more on the next
placement.

**How we'll know if this was right.** Request 5's live reply produces a synth whose attack knob already reads slow and
whose second oscillator is detuned, and reopening the saved project keeps any knob the person moved afterwards.

**What actually happened.**

