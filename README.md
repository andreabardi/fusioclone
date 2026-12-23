# Fusioclone 1.0.0

First stable Windows x64 release. [Download the installer](https://github.com/andreabardi/fusioclone/raw/v1.0.0/Fusioclone-1.0.0-Win64-Setup.exe).
Close audio hosts, run Setup as administrator and rescan VST3 plug-ins.
The installer is unsigned. It installs the bundle in
`C:\Program Files\Common Files\VST3` and the standalone app, licences and
sources in `C:\Program Files\Fusioclone`. Uninstall via Windows Settings.
Use the Microsoft Visual C++ v14 x64 Redistributable if the runtime is missing.

Free software under [AGPLv3 only](LICENSE), without warranty to the extent
permitted by law. See [notices and third-party rights](NOTICE.md).

The stereo DSP chain runs in VST3 and Standalone. The resizable rack exposes
27 parameters from [Appendix A](docs/specifica_di_progetto_clone_vst_ssl_fusion.md#appendice-a).
The host also exposes Drive Makeup (±6 dB, default 0 dB).
Parameters persist in processor state. The draft `v1_*`
IDs have been retired without preset or automation migration.
`engine.inputPeak` and `engine.outputPeak` report the latest block's maximum absolute sample
across both channels. A zero-length block reports zero.

## Rack controls

- **SAVE AS** writes a `.fusion` file. **LOAD** recalls parameters and Insert IN.
  MIDI assignments stay with the host session when you change presets.
- **Factory presets** includes [21 coloration recipes and Neutral](docs/SuggestedColoration.md)
  plus three Demo 180s drum settings: Violet, HF and Iron.
  Trims, bypass, insert and quality stay unchanged. Set bypass to Off to audition.
- Route MIDI to the effect, select **MIDI LEARN**, click any of the 27 parameters
  or Insert IN and move a controller. Each channel/CC pair controls one target.
  Use **CANCEL** while waiting or **MIDI LEARN** then right-click a control to unmap it.
  Select HF Comp or Stereo LMC before learning the shared crossover/mix position.
  Use absolute CC values (0–127). The message thread applies the latest value
  per target at 60 Hz. For sample-timed changes use host automation where supported.
- Double-click a knob to reset it. Hold HF IN for 5 seconds to switch between
  crossover and LMC mix. Hold INSERT for 2 seconds to switch stereo/M/S.
  Hold BYPASS for 2 seconds to switch Red/White. REAR shows the routing reference.
- In Gig Performer, scan **Andrea Bardi / Fusioclone** and connect both channels
  in series. Disable host bypass and set rack BYPASS to Off. With a steady tone
  and default settings, turn Output Trim to -12 dB. The header's sampled OUT
  peak should drop 12 dB relative to IN. Check for parallel dry paths if the
  downstream signal stays unchanged. See [VST3 insert wiring](docs/SignalRouting.md#vst3-wiring).
- Optional Windows Release binary test: `python tests/VstAudio.py` with NumPy
  and Pedalboard installed. It exercises trims and five effect switches in a host.
  Oversampling changes apply at the next audio preparation.

## Windows x64 build

Install Visual Studio with Desktop development with C++, a Windows SDK, Git
and CMake 3.22 or newer with support for your Visual Studio version.
The first configure downloads JUCE 8.0.8.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release -V
```

Find both targets under `build/Fusioclone_artefacts/Release/` in `VST3/` and `Standalone/`.

### Windows packaging and verification

Run from the repository root after the Release build with Git, curl and
Inno Setup 6 installed. For an offline rebuild, copy the installed Source
directory to a writable folder, extract JUCE-8.0.8.zip into `build/_deps/juce-src`
and pass `-DFETCHCONTENT_SOURCE_DIR_JUCE=<absolute-path-to-juce-src>` to CMake.
Copy LICENSE, NOTICE.md and GPL-3.0.txt from the installation (the last
into `build/`) and JUCE-8.0.8.zip into `build/` instead of downloading again.

```powershell
git -C build/_deps/juce-src archive --format=zip -o ../../JUCE-8.0.8.zip 8.0.8
curl.exe -fsSL https://www.gnu.org/licenses/gpl-3.0.txt -o build/GPL-3.0.txt
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" FusiocloneSetup.iss
```

Version 1.0.0 names the VST3 program `Default`. Steinberg validator passed
47/47 checks. JUCE exports both compatibility metadata formats; the validator
prefers `moduleinfo.json`. Processing uses 32-bit samples. Pluginval passed
at strictness 10, as did CTest (DSP, Panel, Stress, InsertHost), VstAudio,
HardwareModel and StageResponse. Realtime.py matched commit `eb87661`
bit for bit in eight render scenarios. Physical audio hardware and individual
DAW configurations require separate checks.

The panel suite checks preset recall, MIDI assignments, holds and rendering.
Set `$env:FUSIOCLONE_CAPTURE='1'` before CTest to save PNGs in `build/`.
The stress suite exercises 44.1/48/88.2/96/192 kHz, 32/128/1024 samples and 2x/4x/8x.
Each configuration runs 256 switches covering all 32 combinations of five modules.
Mean callback time measures throughput; it cannot guarantee glitch-free playback.

## Repository

```text
fusioclone/
├── CMakeLists.txt
├── README.md
├── STEP.MD               Milestone status and operational notes
├── docs/                 Specification, manuals, routing diagram and URLs
├── references/           Front and rear panel photographs
├── tests/DspTests.cpp    Processor regression suite
└── src/
    ├── Parameters.h
    ├── Parameters.cpp
    ├── PluginProcessor.h
    ├── PluginProcessor.cpp
    ├── PluginEditor.cpp
    ├── HoldButton.h
    └── dsp/
        ├── DspStage.h
        ├── Colour.h
        ├── Engine.h
        └── Engine.cpp
```

## Milestones and acceptance checks

Track progress and open decisions in [STEP.MD](STEP.MD).

1. **Design and references.** Reconcile [the specification](docs/specifica_di_progetto_clone_vst_ssl_fusion.md)
   with the [user guide](docs/Fusion_User_Guide_V1.4.0.pdf). Resolve the insert
   and calibration questions below before freezing the host contract.
   The [June 2023 brochure](docs/SSL%20Music%20Production%20Tools%20June%202023.pdf)
   (PDF p. 12) establishes the analogue 2U format. Track measured behavior separately
   from circuit hypotheses. No undocumented component list is assumed.
2. **DSP core and tests.** Start with Vintage Drive: compare alias spectra at
   2×, 4× and 8×, measure even/odd harmonics and gain across Density, and keep noise off.
   Test the signal path in order: input trim, third-order HPF, Drive, minimum-phase
   Violet shelves, HF compressor, M/S Image, independently oversampled Transformer
   and output trim. Use `juce::SmoothedValue` for continuous changes and crossfade
   filter steps. Prepare storage outside the audio callback. Verify latency,
   allocation-free processing and block-size independence.
3. **Routing, bypass and LMC.** Verify all four [insert paths](docs/ssl_inserts.jpg):
   stereo before EQ or after HF compression; M/S before or after Image
   (left = Mid, right = Side). Check against the [rear panel](references/SSL%20Fusion%20rear.jpg)
   and SSL's [overview](https://www.solidstatelogic.com/products/fusion?tab=overview)
   and [features](https://www.solidstatelogic.com/products/fusion?tab=features)
   from [the URL list](docs/useful%20urls.md). Null-test Red against dry input
   and White against the post-input-trim tap with latency compensation.
   Check parallel Stereo LMC and DAW mode recall.
4. **Front, rear and interactions.** Match the [front panel](references/SSL%20Fusion%20front.jpg)
   with a slightly lighter background. Use the rear photo to check I/O labels.
   Follow guide pp. 12, 14–15: hold HF IN for 5 seconds to switch HF/LMC
   (yellow/white and blue/white), hold Insert for 2 seconds for blue M/S mode.
   Check LED states, 3-second peak hold and input metering in bypass.
5. **Release.** Validate VST3 in a Windows host and Standalone with audio hardware.
   Check automation, preset recall, fixed HQ latency and real-time safety.
   Review asset rights and omit SSL logos from distribution per the specification.

## DSP validation and limits

Quality changes take effect at the next `prepareToPlay`. Both nonlinear stages
retain their delays in bypass. Appendix A's 2× Eco mode takes precedence over
the zero-latency target in §3.3.

| Mode | Delay (samples) | Selected aliases (dBc) |
|---|---:|---:|
| Eco 2× | 72 | -53.71 |
| HQ 4× | 92 | -116.86 |
| Ultra 8× | 100 | -109.02 |

Windows x64 Release, 48 kHz, 11 kHz sine at 0.8 peak, Drive 11, Density 1,
noise off. The test sums power at the folded third, fifth, seventh and ninth
harmonics relative to the fundamental. Other aliases are outside this metric.
The default HQ mode gave the lowest result for this stimulus.

The suite also exercises rapid automation and block sizes from 1 to 513 at
44.1, 48 and 96 kHz. The callback guard detects ordinary C++ `new` calls;
native allocations and lock contention still need profiling.

- Drive, compressor timing, Space and Transformer are provisional models pending hardware measurements.
- Model 2 uses +22 dBu for a full-scale sine. O/L triggers above +5 dBFS after input trim.
- Run `python tests/HardwareModel.py` with NumPy and Pedalboard after the Windows Release build.
  See [calibration and compatibility](docs/Model2.md) before opening older sessions.
- `Engine::slot` accepts a zero-latency stereo callback installed while stopped.
  `insertIn` defaults off and responds to INSERT and MIDI. An enabled VST3
  Insert Return takes precedence over that callback. A silent return mutes the inserted path.
- HF Listen solos the compressed high band. The three-pole detector has unity sensitivity at X-Over. Listen is suppressed when the host signals offline rendering. Disable it for real-time prints.
