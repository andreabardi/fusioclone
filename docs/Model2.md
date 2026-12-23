# Fusioclone 0.2.0 — calibration and compatibility

Source: the supplied board analysis and Fusion User Guide v1.4.0, printed
pp. 9–13 and Appendices B/C. These decisions supersede conflicting values
in §2.1 and the original Appendix A. Board markings cannot establish a netlist.

Use K = 22: peak meters read 22 + dBFS peak in sine-equivalent dBu.
For noise use 22 + 20 log10(RMS × √2). Auto follows the selected output,
including Red (raw) and White (post-trim). O/L taps post-trim at +27 dBu.
The floating-point path has no forced clip at the published 1% THD point.

Old saved states convert linear Width to dB and constrain it to ±6 dB.
Space retains its dB value within a wider ±12 dB range. Threshold clamps to
±10 dB. Review host automation and MIDI controllers: normalized lanes cannot
be migrated by the plugin. Save copies of old projects before resaving.

## What the software tests establish

- HPF remains a Butterworth candidate. Violet fits the supplied 24 boost
  readings within 0.47 dB across five rates. Cuts use inverse responses
  pending independent curves. The graphical uncertainty is about 0.5 dB.
- Drive uses asymmetric expansion and progressive limiting. Its LED estimates
  generated distortion. Optional hiss measured about −75 dBu at both midpoints.
- HF and LMC use linked peak detection with separate envelopes. Threshold
  zero represents +4 dBu provisionally. Mix is linear. Link and burst tests
  use a quiet right pilot and a louder left signal.
- Image preserves Mid. Transformer uses independent LF envelopes, soft
  saturation and HF phase rotation. At +16 dBu, 35 Hz measured −0.479 dB.
- FIR transition widths follow sample rate. Latency stays fixed within each
  preparation. Selected alias bins alone cannot establish broadband equivalence.
- With 60 Hz and 11003 Hz at peaks 0.5 and 0.25, the relative magnitude
  spectrum residual (20 Hz–20 kHz, 48 kHz versus 192 kHz Ultra) across
  2x/4x/8x stayed below −94 dB for Drive, −62 dB for LMC and −90 dB for
  Transformer. This excludes phase and does not isolate aliasing.

## Bench work pending

Capture calibrated converter loop, bypasses and neutral path before and
after a session at 96 kHz / 24 bit. Record loading, headroom and noise floor.
Use 10 s logarithmic sweeps from 10 Hz to 40 kHz at −10 dBu, retain phase,
then coherent tones, 60 Hz + 7 kHz (4:1), bursts and held-out combinations.
Compare unnormalized renders before loudness-matched listening. Test against
a high-rate reference over more stimuli and include group delay, THD+N and intermodulation.
Targets after measurement: 0.2 dB passband, 2 dB H2/H3 above a 15 dB
noise margin, 0.5 dB reduction and 15% timing. No unit captures are available.
Neutral line-stage distortion, crosstalk, channel mismatch and bypass noise
remain unmodelled to preserve deterministic nulls.
