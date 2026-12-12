# 003: Parse streamed text when the screen asks, not on every chunk

**Decision.** The stream parser stores each incoming chunk and parses only when something asks for the current program, which in practice is once per screen frame. Making each parse cheaper (re-reading only the new tail) waits until Milestone 8.

**Why this came up.** The Milestone 1 review measured the parser re-reading the whole response for every chunk. A model streams a response as many tiny pieces of text. Re-reading the whole response for each one makes the work grow with the square of the response's length. On a 24 KB response sent in 4-character pieces, a Release build spent 3.3 seconds and a Debug build 48 seconds. In the worst case, 2000 opening brackets typed one at a time took 16 seconds. If we got this wrong, the panel would stutter while it streams in, and the recorded replays the judges watch would stall.

**Options.**
1. **Parse on every chunk (what we had).** Simplest. Cost: the work follows how finely the network splits the text, which we don't control.
2. **Parse when asked (chosen).** Each chunk is just appended to the text. Cost: whoever reads the program must ask at a sensible rate. The renderer will ask once per frame, about 60 times a second.
3. **Re-read only the new tail.** The fastest option. Cost: it must carry fence, comment and "content section" state across chunks, and get the spec's rule right that a change near the start of the response forces a full re-read. That is the most delicate part of the streaming rules, and a bug there would quietly corrupt output.

**What we chose and why.** Option 2 now, plus an early exit that skips any statement too deeply nested to ever be accepted. Option 3 waits for Milestone 8 ("streaming polish"). Chosen by Claude during the Milestone 1 review fixes. Option 2 makes the cost follow frames instead of chunks with about ten lines of change and no change to results: a one-shot parse is still the same code path, so "streaming equals parsing" holds by construction.

**What we gave up.** Each parse still re-reads the whole response, so a very long response gets slower per frame as it grows. A Debug build may drop frames on long responses before Milestone 8.

**How we'll know if this was right.** In Milestone 8, time one snapshot per frame while replaying the longest recorded response (the broadcast-loudness request). If a Release build stays under 4 ms per snapshot, option 3 isn't needed.

**What actually happened.**
