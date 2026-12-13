# Factory kit report

Format: 48 kHz, 24-bit PCM WAV (docs/dsp-spec.md accepts any WAV rate; it fixes no factory format). One-shots mono, loops stereo. Deterministic: seed 16, a re-run gives byte-identical files (verified by hashing all files across two runs).

## What each sound is made of

| Pad | File | Recipe |
| --- | --- | --- |
| 0 | kick_deep | Sine with a 170 to 46 Hz pitch sweep, 0.2 s decay, a low-passed noise click, light tanh saturation. |
| 1 | kick_punch | Shorter, tighter sweep (240 to 58 Hz), harder saturation, a high-passed noise click on top. |
| 2 | snare_body | Two sine tones (about 260 to 178 Hz, plus 330 Hz) for the shell, band-limited noise (1.4 to 9 kHz) for the wires. |
| 3 | snare_crack | Higher, faster tone (340 to 215 Hz), band-passed noise around 3.8 kHz, a bright noise snap, saturated. |
| 4 | clap | Band-passed noise (1.3 kHz) shaped by four staggered 3 ms bursts, 10 ms apart, then a 75 ms reverb-like tail. |
| 5 | rim | Two short sines (1750 Hz and 480 Hz) plus a 3 ms noise tick, saturated. |
| 6 | hat_closed | Six detuned square waves (808-style metal cluster) plus high-passed noise, band-passed near 9.5 kHz, 17 ms decay. |
| 7 | hat_open | Same recipe, 150 ms decay. |
| 8 | hat_pedal | Same recipe, lower high-pass (5 kHz), less noise, 40 ms decay. |
| 9 | tom_low | G2 sine with a downward glide, a quiet fifth-above overtone, a stick-noise tick, 0.2 s decay. |
| 10 | tom_mid | D3, same recipe, 0.16 s decay. |
| 11 | tom_high | A3, same recipe, 0.13 s decay. |
| 12 | crash | High-passed noise plus a metal square cluster, two-stage decay (0.14 s and 0.55 s), 1.7 s. |
| 13 | ride | Band-passed metal cluster, three inharmonic bell sines (1150, 1688, 3120 Hz), a stick tick, 1.4 s. |
| 14 | cowbell | Two square waves (540 and 800 Hz) through a resonant band-pass, fast then slow two-stage decay. |
| 15 | blip | Pitched A5 FM pluck (sine modulated by a second sine, with a short upward pitch drop). |

Every one-shot: 0.25 ms fade-in, 40 ms cosine fade-out, DC removed through the fades, peak set to -1 dBFS.

Loops are built from the kit's own one-shots (mixed circularly so tails wrap, no seam), each hit panned and gain-staged, soft-clipped, DC-removed and peaked at -1 dBFS. Two bars each.

| File | Tempo | Content |
| --- | --- | --- |
| loop_straight_120 | 120 bpm | Straight rock beat: punch kick, crack snare on 2 and 4, 8th hats, crash on 1, open hat, clap layer, tom fill in the last beat. |
| loop_swung_90 | 90 bpm | Swung 16ths (62 percent), deep kick, body snare, ghost rim, 16th hats with an accent pattern, ride and open hat. |
| loop_perc_128 | 128 bpm | Percussion loop: cowbell, rim, pedal hat, clap, toms, and a pitched blip melody (the blip resampled to other notes). |

The tempos 90, 120 and 128 were chosen because two bars land on a whole number of samples (256000, 192000, 180000). 140 bpm would not (164571.43).

## Generator output

```
file                               peak dBFS  RMS dBFS  seconds
kit/kick_deep.wav                      -1.00     -9.43    0.650
kit/kick_punch.wav                     -1.00     -8.06    0.380
kit/snare_body.wav                     -1.00    -13.63    0.380
kit/snare_crack.wav                    -1.00    -13.26    0.320
kit/clap.wav                           -1.00    -20.33    0.420
kit/rim.wav                            -1.00    -15.28    0.140
kit/hat_closed.wav                     -1.00    -19.68    0.140
kit/hat_open.wav                       -1.00    -19.69    0.750
kit/hat_pedal.wav                      -1.00    -20.31    0.220
kit/tom_low.wav                        -1.00     -9.71    0.600
kit/tom_mid.wav                        -1.00    -10.65    0.600
kit/tom_high.wav                       -1.00    -11.40    0.600
kit/crash.wav                          -1.00    -20.33    1.700
kit/ride.wav                           -1.00    -19.37    1.400
kit/cowbell.wav                        -1.00    -15.13    0.320
kit/blip.wav                           -1.00    -12.93    0.200
loops/loop_straight_120.wav            -1.00    -12.22    4.000
loops/loop_swung_90.wav                -1.00    -13.67    5.333
loops/loop_perc_128.wav                -1.00    -12.31    3.750
kit one-shots total: 8.820 s; all files total: 21.903 s
```

## Checker output (python3 -I tools/kitgen/check_kit.py, exit code 0)

```
ok   kick_deep              0.650 s  peak  -1.00 dBFS  dc 1.1e-11
ok   kick_punch             0.380 s  peak  -1.00 dBFS  dc 2.4e-10
ok   snare_body             0.380 s  peak  -1.00 dBFS  dc 4.6e-10
ok   snare_crack            0.320 s  peak  -1.00 dBFS  dc 1.0e-10
ok   clap                   0.420 s  peak  -1.00 dBFS  dc 3.5e-10
ok   rim                    0.140 s  peak  -1.00 dBFS  dc 4.8e-09
ok   hat_closed             0.140 s  peak  -1.00 dBFS  dc 4.8e-10
ok   hat_open               0.750 s  peak  -1.00 dBFS  dc 8.3e-11
ok   hat_pedal              0.220 s  peak  -1.00 dBFS  dc 1.1e-11
ok   tom_low                0.600 s  peak  -1.00 dBFS  dc 8.3e-11
ok   tom_mid                0.600 s  peak  -1.00 dBFS  dc 0.0e+00
ok   tom_high               0.600 s  peak  -1.00 dBFS  dc 9.5e-11
ok   crash                  1.700 s  peak  -1.00 dBFS  dc 5.0e-11
ok   ride                   1.400 s  peak  -1.00 dBFS  dc 1.6e-10
ok   cowbell                0.320 s  peak  -1.00 dBFS  dc 2.6e-10
ok   blip                   0.200 s  peak  -1.00 dBFS  dc 2.6e-10
ok   loop_straight_120      4.000 s  peak  -1.00 dBFS  dc 1.3e-10
ok   loop_swung_90          5.333 s  peak  -1.00 dBFS  dc 8.8e-10
ok   loop_perc_128          3.750 s  peak  -1.00 dBFS  dc 8.1e-11
total seconds of audio: 21.903
CHECK PASSED: 19 files, 21.903 s total
```

## File sizes (bytes)

```
28844 blip.wav
60524 clap.wav
46124 cowbell.wav
244844 crash.wav
20204 hat_closed.wav
108044 hat_open.wav
31724 hat_pedal.wav
93644 kick_deep.wav
54764 kick_punch.wav
201644 ride.wav
20204 rim.wav
54764 snare_body.wav
46124 snare_crack.wav
86444 tom_high.wav
86444 tom_low.wav
86444 tom_mid.wav
1080044 loop_perc_128.wav
1152044 loop_straight_120.wav
1536044 loop_swung_90.wav
```

Total on disk: 4.9M.
Total seconds: 21.903 (kit one-shots 8.820 s, loops 13.083 s). Under the 26 s cap even if everything were loaded.

## Not done

I cannot listen to audio here. The numbers (peak, RMS, length, DC, tail) are measured; how the sounds sound is untested by ear. Expect to tweak recipes in make_kit.py after a listen.
