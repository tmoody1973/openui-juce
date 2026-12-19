# Recordings

Real Claude responses that Sixteen replays offline. In Replay mode Sixteen streams one of these into the panel at the pace it first arrived, so a request works with no API key and no network.

The build embeds every `*.openui.txt` file in this folder into Sixteen.

## Files

- `01-sixteen-pads.openui.txt`: request "Give me sixteen pads with a drum kit", model claude-sonnet-5-5, recorded 2026-12-16. It is a real, unedited response, captured live.
- `02-swing-and-filters.openui.txt`: request "Add swing and a filter on every pad", model claude-sonnet-5-5, recorded 2026-12-18. It is a real, unedited response, captured live. It edits the panel from 01 by statement name, so replay it after 01.
- `03-1988-mode.openui.txt`: request "Turn on 1988 mode", model claude-sonnet-5-5, recorded 2026-12-18. It is a real, unedited response, captured live. It edits the panel from 02 by statement name, so replay it after 01 and 02.
- `04-sample-table.openui.txt`: request "Show me every sample with its tempo and key", model claude-sonnet-5-5, recorded 2026-12-18. It is a real, unedited response, captured live. It edits the panel from 03 by statement name, so replay it after 01 to 03.
- `05-bass-synth.openui.txt`: request "A bass synth, two detuned oscillators, slow attack." (typed with a full stop), model claude-sonnet-5-5, recorded 2026-12-18. It is a real, unedited response, captured live. It edits the panel from 04 by statement name, so replay it after 01 to 04.
- `06-eq-compressor-meter.openui.txt`: request "Three-band EQ, a compressor and an output meter", model claude-sonnet-5-5, recorded 2026-12-19. It is a real, unedited response, captured live. It edits the panel from 05 by statement name, so replay it after 01 to 05. The EQ and compressor follow the bass synth (each effect takes the device above it).
- `07-broadcast-check.openui.txt`: request "Is this ready for broadcast?", model claude-sonnet-5-5, recorded 2026-12-19. It is a real, unedited response, captured live. It adds a broadcast card to the panel from 06 by statement name, so replay it after 01 to 06. The verdict, chart and table come from the live `capture_loudness` query, so on replay they show whatever is playing at the time, not the original mix.
- `08-bass-and-delay.openui.txt`: request "Add a bass synth and a delay after it," (typed with the trailing comma), model claude-sonnet-5-5, recorded 2026-12-19. It is a real, unedited response, captured live. It adds Bass 2 (synth slot 2) and a delay (effect slot 3) under the panel from 07 by statement name, so replay it after 01 to 07. The delay takes the device directly above it, so it echoes Bass 2.

## What is in a file

Each file holds the reply's OpenUI Lang text, followed by a context line. The context line gives the request, the model, when the first text arrived, and the total time, in milliseconds. That is all: no API key and no personal data is stored in these files.

## Making a new one

1. Run the request in Live mode with a key set.
2. Sixteen saves the reply to `~/Library/Sixteen/recordings/` (the app-data folder), named by date and time.
3. The owner copies the file in here unchanged and adds a line for it above.

Never edit a recording by hand. Replay is only worth anything while these stay real.
