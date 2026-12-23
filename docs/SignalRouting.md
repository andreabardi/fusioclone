# Fusion signal routing audit — 0.3.2

Source: supplied landscape diagram, also printed in [Fusion User Guide
v1.4.0, Appendix C, p. 23](Fusion_User_Guide_V1.4.0.pdf#page=28).
Cross-check: [four insert paths](ssl_inserts.jpg). Solid lines carry audio;
dots mark junctions. Dotted links gang the stereo controls and switches.
The +/− line interfaces represent balanced connections. The −1 triangles
in the matrix invert polarity. Neither represents a delay.

```text
IN L/R → receiver → raw tap → Input Trim → trimmed tap + O/L
 → HPF → Drive → A → Violet EQ → HF Comp → B
 → encode → C → Mid unchanged / Side: Space → Width → D
 → decode → Transformer → Output Trim → active tap
raw / trimmed / active → final selector → stereo meter → drivers → OUT L/R
```

## One switched stereo send/return

| APVTS index | M/S | PRE | Node | Send and replacement return |
|---|---|---|---|---|
| 0 | off | off | B | L/R after dynamics, before matrix |
| 1 | off | on | A | L/R after Drive, before EQ and dynamics |
| 2 | on | off | D | Mid/Side after Width, before decode |
| 3 | on | on | C | Mid/Side before Space, **after** dynamics |

INSERT IN selects the return at the chosen point. With IN off, audio
continues locally. PRE changes the Side branch in M/S; Mid has no Image
processing. Image IN bypasses only Space and Width. Inverting the returned
Side swaps L and R even with Image out. Software uses M=(L+R)/2,
S=(L−R)/2, L=M+S, R=M−S; physical send normalization is unspecified.
`Engine::Impl::middle` wraps the slot in encode/decode for routes 2/3.
The internal callback requires zero latency.

## VST3 wiring

Since 0.4.0, enable **Insert Send** (second stereo output) and **Insert
Return** (second stereo input) in the host. Both default off. Keep the main
stereo input and output connected. REAR reports bus activation, not wiring.

1. Leave INSERT off. Route Send to the effect input and its output to Return.
   Never connect the main output to Return. Some hosts reject cycles even
   with separate buses. Use separate instances around the effect in that case.
2. Select the node above. In M/S, preserve Mid on left and Side on right.
3. Check return level before engaging INSERT. An active silent return is
   silence, not a missing bus. With Return disabled and no callback, INSERT
   passes the local path. Send remains live even in internal bypass.
4. An external loop may introduce block, converter or effect latency.
   The plugin reports internal latency only; measure and align in the host
   before parallel mixing. No automatic external round-trip compensation.

## Control and tap checks

- Both trims: ±12 dB. O/L samples each channel after Input Trim before
  HPF. Red takes raw, White takes trimmed. Both skip Output Trim and all
  effects at the output selector. Internal stages may still run. The host
  bypass is separate. Digital dry paths match oversampling latency.
- HPF: OFF or 30/40/50 Hz. Drive IN selects both nonlinear channels;
  Drive 1–11 and Density MIN–MAX share one activity indicator.
- Violet IN selects both shelves together: LF 30/50/70/90 Hz and HF
  8/12/16/20 kHz, each ±9 dB. The diagram does not specify shelf shape.
- HF IN selects the entire dynamics block. T/HOLD runs +10 to −10 dB
  clockwise; X-Over spans 3–20 kHz. Shared controls do not establish the
  detector link, ratio, time constants or absolute threshold. LMC comes
  from the guide text. LISTEN is a software extension: compressed high
  band in live HF mode only. At unity gain the main signal recombines
  exactly. The drawing does not prescribe a sidechain audition path.
- Space ±12 dB at 180 Hz precedes broadband Width ±6 dB on Side alone.
  TRANS switches the two transformers after decode, before Output Trim.
- Auto follows the final selector. Explicit Input is a software tap before
  Input Trim. Switching between taps now clears the old 3 s peak memory.
  The guide supplies +24 dBu meter ceiling and +27 dBu O/L reference.

## Regression evidence

`tests/DspTests.cpp`: nonlinear slot distinguishes all four positions.
A silent return prevents HF detection only at A and silences active output
at all four nodes. Red and White still pass their respective taps.
Other checks cover Side inversion, post-trim O/L, output meter gain,
peak expiry, tap changes and Threshold sweeps with LISTEN on and off.
`tests/VstAudio.py` exercises the compiled VST3 with the slot empty.
These checks establish software routing, not analog transfer functions.
