# Fusioclone — Project milestones

Update this file when work starts, a blocker changes or an acceptance check passes.
Use **TBD** for planned work, **WP** for work in progress and **DONE** for completed, verified work.
Record verification results before marking a milestone DONE.

| ID | Milestone | Status | Operational notes |
|---|---|---|---|
| M1 | Design, references and scaffolding | DONE | Verified all 27 APVTS definitions against Appendix A. Windows x64 Release builds passed for VST3 and Standalone. |
| M2 | DSP core and tests | DONE | Tested Drive harmonics and aliasing, HPF, shelves, compression, Image, Transformer and metering. Delays: 98/122/130 samples. Confirm model and overload calibration against hardware in M5. |
| M3 | Routing, bypass and Stereo LMC | DONE | Passed four internal slot positions, Red/White nulls, interrupted fades, parallel mix, offline Listen and state recall. Insert IN is available on the rack and via MIDI. Slot empty by default. |
| M4 | Front and rear panels, interactions | DONE | Rendered front, active, rear and reduced views. Verified hold logic, `.fusion` recall and 28 MIDI Learn targets. Passed 27 stress configurations with 256 switches each. Verify physical MIDI and host routing in M5. |
| M5 | Windows release | WP | 0.1.1: Pedalboard verified both trims and five switches in the VST3 binary. Editor and MIDI tests passed. Recheck reported unchanged output in Gig Performer, physical MIDI, Standalone hardware, automation, latency and real-time safety. Review asset rights before distribution. |

M2/M3: Windows x64 Release VST3 and Standalone built. CTest DSP passed 225 checks.
See [measurements and limitations](README.md#dsp-validation-and-limits),
[acceptance checks and reference links](README.md#milestones-and-acceptance-checks)
and [Appendix A](docs/specifica_di_progetto_clone_vst_ssl_fusion.md#appendice-a).
