# Fusioclone — Project milestones

Update this file when work starts, a blocker changes or an acceptance check passes.
Use **TBD** for planned work, **WP** for work in progress and **DONE** for completed, verified work.
Record verification results before marking a milestone DONE.

## 1.0.0 — Windows x64 stable (DONE)

Steinberg 47/47, pluginval level 10, CTest 4/4 and audio regressions passed.
See [release verification](README.md#windows-packaging-and-verification).

## M5: Verify stereo Insert Send/Return (WP)

Windows Release 0.4.1: `ctest --test-dir build -C Release -V` runs
`DSP` and `InsertHost`. The latter loads the actual VST3 in JUCE, activates
both auxiliary buses, restores INSERT on and sends isolated L/R impulses
through a half-gain loop delayed by one 128-sample block. At 48 kHz HQ,
each impulse reached Send at sample 46 and Output at 220 (46 + 128 + 46).
The opposite channel stayed silent. DSP repeats with blocks 32/128/512
and 2x/4x/8x (36/46/50 samples per leg). A +6 dB low shelf on DC verifies
EQ before Send in Standard and after Return in PRE EQ. Send remained
continuous through INSERT and Red/White bypass changes.

Gig Performer 5.4.2 manual test: 4x4 pins visible, each Send channel passed
audio separately. Zenoclone input meters tracked PRE EQ with boosted shelves.
Send stayed active with INSERT off. Feeding Zenoclone independently confirmed
Return selection and bypass with a 500 ms wet delay. Closing even one direct
Return cable stopped signal at Zenoclone despite GP accepting the wiring.
The user confirmed the full loop works via Global Rackspace.

Next: measure added Global Rackspace latency against a dry impulse with
Zenoclone at unity, 100% dry. Record sample rate, block size and quality.

## Milestone status

M5 follow-up: capped DSP scratch blocks at 1024 samples, removed the input
meter copy and cleared stale activity on reset. Release CTest passed including
8192-sample preparation at five rates. Eight 48 kHz VST3 renders matched
the previous binary byte for byte. Active CPU times were essentially flat.

| ID | Milestone | Status | Operational notes |
|---|---|---|---|
| M1 | Design, references and scaffolding | DONE | Verified all 27 APVTS definitions against Appendix A. Windows x64 Release builds passed for VST3 and Standalone. |
| M2 | DSP core and tests | DONE | Tested Drive harmonics and aliasing, HPF, shelves, compression, Image, Transformer and metering. Model 2 delays at 48 kHz: 72/92/100 samples. Confirm calibration against hardware in M5. |
| M3 | Routing, bypass and Stereo LMC | DONE | Passed four internal slot positions, Red/White nulls, interrupted fades, parallel mix, offline Listen and state recall. Insert IN is available on the rack and via MIDI. Slot empty by default. |
| M4 | Front and rear panels, interactions | DONE | Rendered front, active, rear and reduced views. Verified hold logic, `.fusion` recall and 28 MIDI Learn targets. Passed 27 stress configurations with 256 switches each. Verify physical MIDI and host routing in M5. |
| M5 | Windows release | WP | 0.1.1: Pedalboard verified both trims and five switches in the VST3 binary. Editor and MIDI tests passed. Recheck reported unchanged output in Gig Performer, physical MIDI, Standalone hardware, automation, latency and real-time safety. Review asset rights before distribution. |

M5: 0.2.0 passed 45 stress configurations. See [model validation](docs/Model2.md).

M5 real-time audit: `tests/Realtime.py --baseline` records the current
Release VST3 renders and offline medians in build/. After rebuilding, run
without arguments to compare float bytes including switching and tails.
Keep FIR latency fixed and inactive filter histories live for reactivation.

0.4.0: Optional VST3 stereo Send and Return. Verified binary bus enumeration
and processor audio for all four bus layouts and routing positions. Live
host feedback routing and round-trip delay remain host-specific.

0.3.2: [Appendix C routing audit](docs/SignalRouting.md). Fixed stale
peak memory across meter taps. DSP, Panel, Stress and VST audio tests passed.

0.3.1: Listen solos the compressed HF band. Three-pole detector calibration
is provisional. At 48 kHz, 12 kHz tone at −20 dBFS peak, 8 kHz crossover,
Threshold +10 to −10 dB changed Listen by −9.88 dB and main by −4.85 dB.
The 500 Hz rejection test and all three CTest suites passed.

0.3.0: Added [factory coloration recipes](docs/SuggestedColoration.md).
HF detection now rejects more low-mid energy. Listen follows that detector.
Drive LED accounts for stronger peak rounding. Verify LED targets with real stems.

0.2.2: Vintage Drive now raises small-signal gain with Density and rounds
transients progressively. `tests/HardwareModel.py` checks the guide p. 10
meter example using a synthetic 20 dB crest signal. Drive 5 and 70% Density
are test settings; SSL does not identify the original settings or source.
The meter shows a 1.5 dB RMS increase despite the caption saying decrease.

0.2.1: Retuned Vintage Drive at intermediate Density after listening feedback.
At 48 kHz, 1 kHz sine, −18 dBFS peak and 50% Density, H2–H9 THD rose
from 0.463% to 1.502% at Drive 6 and 0.881% to 2.854% at 11.
These are software regression targets pending hardware comparison.
`python tests/StageResponse.py` (Pedalboard and NumPy) passed isolated Release VST3 sweeps at 44.1/48/96 kHz. Stock EQ, Image and below-threshold compression are neutral. `build/StageAB.wav` contains 4 seconds per stage (2 dry, 2 wet): Output Trim, HPF, Drive, EQ, HF, LMC, Image, Transformer. Gig Performer signal path remains unverified.

M2/M3: Windows x64 Release VST3 and Standalone built. CTest DSP passed 225 checks.
See [measurements and limitations](README.md#dsp-validation-and-limits),
[acceptance checks and reference links](README.md#milestones-and-acceptance-checks)
and [Appendix A](docs/specifica_di_progetto_clone_vst_ssl_fusion.md#appendice-a).
0.4.1: Stronger Vintage Drive excitation and level-dependent asymmetry.
At 48 kHz, 1 kHz, −18 dBFS peak and 50% Density, H2–H9 THD measured
0.057%, 3.268% and 5.914% at Drive 1/6/11. Prefer HQ: the two-tone
mid-Density spectral residual against 192 kHz was −75.8 dB in Eco vs
−94.2 dB in HQ. CTest, HardwareModel and StageResponse passed.
