# 019: Searching open sound libraries from Sixteen is a stretch goal after Milestone 10, one source only

**Decision.** If Milestone 10 is finished on December 19, Sixteen gains one new query tool, `search_sounds`,
that searches Openverse for CC0 and public-domain audio. The results stream into a table with a Play button and
a "Put on pad" button per row, and choosing a pad loads the sound through the planned `load_sample` path. It
runs in Live mode only. If Milestone 10 is not finished on December 19, this waits until after December 20.

**Why this came up.** On December 18, 2026, Tarik asked whether Sixteen could connect to open-source sound
libraries (Openverse, Freesound, Citizen DJ from the Library of Congress, the Internet Archive) and use
OpenUI to find sounds and put them on drum pads. The idea had come up in an earlier chat about the renderer
platform. At stake: a strong moment for the video, against two days left and work already planned for
Milestone 7 (Explain this, versions, the remaining requests).

**Options.**
1. **Stretch goal after Milestone 10, one source (chosen).** Openverse with CC0 and public domain only.
   Cost: about half a day; runs Live only, so it is not in the offline replays; may not happen at all.
2. **After December 20.** Cost: no risk to the entry, but no sound search in the video.
3. **Add it to Milestone 7 part 2 now.** Cost: most likely to reach the video, but competes with planned work
   for the same two days.

**What we chose and why.** Option 1, Tarik's call (December 18, 2026), on Claude's recommendation. It never
blocks the entry, and most of it reuses work already planned: request 4's sample table with a play button per
row, `list_samples`, and `load_sample`, which already loads a sample off the audio thread and swaps it in. It
follows decision 014: the model lays out the search and the results; Sixteen does the searching, downloading
and decoding.

What gets built, if it happens:
- `search_sounds` (Query): calls the Openverse audio search over HTTP off the message thread, CC0 and public
  domain filter on, and returns name, length, licence, source page and a file address per result.
- "Put on pad" downloads the file off the message and audio threads, decodes it (MP3, Ogg or WAV), applies the
  26-second cap, then hands it to `load_sample`.
- The licence, source and creator are stored with the sample in saved state, so credit travels with the project.
- Tests use a local fake server; no audio is downloaded while building (CLAUDE.md: the agent does not download
  audio). The first real download is Tarik's, in Live mode.
  CLAUDE.md's "do not download audio" binds the agent while it builds. At run time, the player's own Sixteen
  downloads a file only when the player asks for it ("Put on pad"), and only in Live mode.

**What we gave up.** Freesound (needs a key per player, lossy previews, a daily cap on full files), Citizen DJ
(no API, so it means bundling packs Tarik downloads and checks) and the Internet Archive (licence labels are
uploader-supplied) are left for after the entry. The search does not work offline, because replaying it would
mean shipping other people's audio in the repo.

**How we'll know if this was right.** The entry is submitted complete whether or not this lands; if it lands, a
Live request finds a CC0 sound and plays it on a pad in the video, and the saved project reopens with the
sound and its licence.

**Unchecked before building.** The Openverse API docs: whether anonymous access is allowed, its rate limits,
and which file formats the audio results point to.

**What actually happened.**
