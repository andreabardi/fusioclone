# Suggested Coloration Settings

Source: user-supplied production notes, 23 December 2026. These are listening
suggestions, not measured hardware transfer curves. The tables preserve the
recipes and show how the factory menu interprets them. An asterisk marks a
chosen value where the source only gives a direction or listening target.

## Using the bank

Each selection replaces the coloration chain, including HPF, switches the
compressor to HF, and turns off Listen and noise. Neutral clears coloration.
Input and output trims, bypass, metering, insert, quality, brightness and MIDI
assignments stay as set. Use Bypass Off to audition. Allow headroom before
boosting EQ or Side. Use Save As to keep a variation as a `.fusion` file.

## Vintage Drive

Start at 15–25% of Drive travel (2.5–3.5). Increase for soft clipping,
harmonics and glue on drums, bass, guitars and synths. Density changes
harmonic balance and level; higher settings can reduce total distortion.
Density here uses a 0–10 scale. The LED depends on source level; adjust
Input Trim while listening and compare at matched output level.

| Preset | Drive | Density | Target |
|---|---:|---:|---|
| Drum Bus Glue | 9.5 (9–10) | 2.5 (2–3) | Green with orange flickers |
| Warm Thick Bass | 6 | 5 | Mostly orange |
| Crunch Guitar | 9.5 (9–10) | 7.5 (7–8) | Red on electric guitar |

## Violet EQ

Start within ±3 dB. Check weight at 30–90 Hz, low mids at 200–800 Hz and
presence at 3–6 kHz. Broad shelves reach beyond their marked frequencies.

| Preset | LF Hz / dB | HF kHz / dB |
|---|---|---|
| Balanced Mix | 50 / +3 | 8 / +2 |
| Airy Vocal | 50 / −3 | 12 / +4 |
| Moody Synth | 90 / +4 | 8 / −6 |

## HF Compressor

Use X-Over to isolate harsh highs, often 3–10 kHz. Adjust Threshold for
the desired activity on cymbals, acoustic guitar, piano or voice. Listen
solos the high band after gain reduction. Compression does not guarantee peak protection.

| Preset | X-Over kHz | Threshold dB | Target |
|---|---:|---:|---|
| Smooth Cymbals | 10 | 0* | Occasional green |
| Crisp Acoustic | 12 | +3 | Frequent flashes |
| Vocal De-esser | 8 | −3 | Sibilants only |

## Stereo Image

Width scales Side. Space shelves its bass. Check mono compatibility and try
10–20% more Side first. Clock positions assume a linear 7–5 o'clock sweep.
The hardware M/S send and return correspond to internal insert nodes here.

| Preset | Width | Space |
|---|---|---|
| Spacious Pad | 5 o'clock / +6 dB | 4 o'clock / +9.6 dB |
| Focused Strings | 9 o'clock / −3.6 dB | noon / 0 dB |
| Vocal Side Balance | noon / 0 dB | −1.5 dB* to taste |

## Transformer

Compare on and off for subtle low-end weight and harmonics, including on
synths. All three presets engage Transformer (orange).

- Punchy Drums: raise Drive to taste, starting at 5* with Density 5*.
- Rich Bass: LF +3 dB at 50 Hz*.
- Lively Electric: HF +2 dB at 12 kHz*.

## Full chain

Drive/Density values are starting points*. EQ units are Hz/dB and kHz/dB.
HF values are kHz/dB. All Width values are chosen dB offsets; Space is flat.

| Preset | Drive / Density | LF | HF | Compressor | Width | Transformer |
|---|---|---|---|---|---:|---|
| Warm and Smooth | 3 / 8 | 50 / +2* | 8 / −1.5* | 10* / −4* | +1.5 | On |
| Bright and Clear | 9 / 2.5 | 90 / −2* | 12 / +2* | 10* / +4* | −1.5 | Off |
| Vintage Lo-Fi | 9 / 8.5 | HPF 50 Hz, 18 dB/oct | 12 / −5* | 10* / +4* | +1 | On |
| Warm and Punchy | 5 / 5, orange | 50 / +3 | 20 / −3 | 8 / −4* | +1 | On |
| Bright and Airy | 2 / 5, green | 90 / +1.5 | 12 / +4.5 | 16 / +4* | +1.5 | Off |
| Vintage Crunch | 10 / 6, red | 90 / −3 | 20 / +6 | 16 / −4* | −1 | On |
