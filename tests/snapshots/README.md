# Snapshot baselines

A baseline is a reference picture of how a component looks. There are 82 per theme (light, dark, contrast), 246 in all, at
`tests/snapshots/<theme>/<Component>.png`. The snapshots test draws each component again and fails if the new picture differs from its
baseline by more than a small tolerance (2 per colour channel, and at most 0.1% of pixels).

## One sample per component, and borrowing

A picture is a gallery sample drawn at width 600. A component with its own sample (for example Card) uses it. A component without one
(for example Button, Slider, Series or Col) borrows the first sample, in catalogue order, whose tree contains it. So about 50 distinct
pictures stand behind the 82 names, and the test log says how many ("82 of 82 match (light), 50 distinct pictures") and prints which
sample each borrowed name uses.

Adding or reordering a sample can change which sample a component borrows, and so change its picture. If that happens the test goes red
and the failure names the files. Check the new picture looks right, then re-record.

## What no baseline shows

`Modal.png` shows the Modal closed. The open Modal body is in no baseline: it is checked pixel by pixel in the "Theme switch" and "M5
integration" groups of `render_tests` instead.

## What the pictures depend on

They are drawn by macOS text and image code, so they depend on the macOS version and the installed fonts. A different macOS version or
font set can need a re-record. The test only exists on macOS.

## Commands

Compare (from the repository root, after building):

    ctest --preset snapshots

A mismatch leaves the new picture and a pixel count under `build/dev/snapshot-failures/<theme>/`, never in this folder.

Re-record all 246 baselines, then compare:

    OPENUI_RECORD_SNAPSHOTS=1 build/dev/tests/render_tests_artefacts/Debug/render_tests --test "Snapshots"
    ctest --preset snapshots

Recording writes files and compares nothing. It refuses to write a blank picture. Review the changed pictures before committing them.
