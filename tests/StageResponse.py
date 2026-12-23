"""Measure isolated Windows VST3 controls. Pass a binary path to test another copy."""
from pathlib import Path
import sys
import wave
import numpy as np
from pedalboard import load_plugin

root = Path(__file__).resolve().parents[1]
binary = Path(sys.argv[1]) if len(sys.argv) > 1 else next(
    (root / "build/Fusioclone_artefacts/Release/VST3").glob("*.vst3/Contents/x86_64-win/*.vst3"))
print(binary)
plugin = load_plugin(str(binary.resolve()))
defaults = {k: p.raw_value for k, p in plugin.parameters.items()}


def rms(a):
    return np.sqrt(np.mean(a.astype(float)**2))


def db(ratio):
    return 20*np.log10(max(ratio, 1e-10))


def render(**changes):
    for key, value in changes.items():
        plugin.parameters[key].raw_value = float(value)
    y = plugin(audio.copy(), rate, buffer_size=size, reset=False)
    assert y.shape == audio.shape and np.isfinite(y).all()
    return y[:, rate//2:]


def sweep(name, key, values, **setup):
    render(**defaults)
    ref = render(**setup)
    results = []
    for v in values:
        wet = render(**{key: v})
        results.append((db(rms(wet)/rms(ref)), db(rms(wet-ref)/rms(ref))))
    restored = render(**defaults)
    assert rms(restored-dry)/rms(dry) < 1e-4, name
    print(f"{name:22}", " ".join(f"{gain:+6.2f}/{diff:6.1f}" for gain, diff in results))
    return results


print("RMS gain / relative residual (dB), -200 = null")
for rate, size in [(48000, 128), (44100, 32), (96000, 1024)]:
    print(rate, size)
    t = np.arange(rate)/rate
    signal = sum(np.sin(2*np.pi*f*t) for f in (20, 60, 1000, 8000, 16000))
    audio = np.array([signal, -.4*signal], dtype=np.float32)*.18
    dry = render(**defaults)
    assert abs(rms(dry)/rms(audio)-1) < .001
    for key in ("input_trim_db", "output_trim_db"):
        for (g, _), target in zip(sweep(key, key, [0, .5, 1]), [-12, 0, 12]):
            assert abs(g-target) < .02
    for key in ("vintage_drive_in", "violet_eq_in", "hf_compressor_in",
                "stereo_image_in", "transformer_in"):
        _, diff = sweep(key, key, [1])[0]
        if key == "transformer_in":
            assert diff > -70
    for key, setup in [
        ("hpf", {}),
        ("drive", dict(vintage_drive_in=1)),
        ("density", dict(vintage_drive_in=1, drive=1)),
        ("low_gain_db", dict(violet_eq_in=1)),
        ("high_gain_db", dict(violet_eq_in=1)),
        ("low_frequency", dict(violet_eq_in=1, low_gain_db=1)),
        ("high_frequency", dict(violet_eq_in=1, high_gain_db=1)),
        ("threshold_db", dict(hf_compressor_in=1, x_over_khz=0)),
        ("x_over_khz", dict(hf_compressor_in=1, threshold_db=0)),
        ("lmc_wet_dry", dict(hf_compressor_in=1, compressor_mode=1, threshold_db=0)),
        ("width", dict(stereo_image_in=1)),
        ("space_db", dict(stereo_image_in=1)),
    ]:
        values = [0, 1/3, 2/3, 1] if key in ("hpf", "low_frequency", "high_frequency") else [0, .5, 1]
        response = sweep(key, key, values, **setup)
        assert max(d for _, d in response) > -50, key
        assert abs(response[0][0]-response[-1][0]) > .05, key
    assert sweep("Noise", "analog_noise", [1], vintage_drive_in=1)[0][1] > -110
    for key in ("insert_routing", "meter_source", "panel_brightness"):
        assert max(d for _, d in sweep(key, key, [0, 1/3, 2/3, 1])) < -90
    audio[1] = audio[0]
    dry = render(**defaults)
    assert sweep("Mono width", "width", [0], stereo_image_in=1, space_db=1)[0][1] < -90
    audio *= .1
    dry = render(**defaults)
    sweep("Quiet HF threshold", "threshold_db", [0], hf_compressor_in=1, x_over_khz=0)
    sweep("Quiet Drive", "drive", [1], vintage_drive_in=1)

# Coherent bins separate level changes from phase shifts.
rate, size = 48000, 128
t = np.arange(rate)/rate
clips = []
for label, freq, setup, minimum, maximum in [
    ("HPF 50", 20, dict(hpf=1), -26, -22),
    ("LF 90 +9", 40, dict(violet_eq_in=1, low_frequency=1, low_gain_db=1), 4, 10),
    ("HF 8k +9", 12000, dict(violet_eq_in=1, high_frequency=0, high_gain_db=1), 4, 10),
    ("HF compression", 10000, dict(hf_compressor_in=1, threshold_db=0, x_over_khz=0), -25, -3),
    ("LMC 100%", 1000, dict(hf_compressor_in=1, compressor_mode=1, threshold_db=0, lmc_wet_dry=1), -25, -3),
]:
    audio = np.tile(.3*np.sin(2*np.pi*freq*t), (2, 1)).astype(np.float32)
    dry = render(**defaults)
    gain = db(rms(render(**setup))/rms(dry))
    print(label, freq, "Hz", round(gain, 2), "dB")
    assert minimum < gain < maximum

# Identical two-second stereo phrases, dry then wet, one shared output gain.
phase = t % .25
bass = .36*np.sin(2*np.pi*56*t)*np.exp(-8*phase)
chord = .1*sum(np.sin(2*np.pi*f*t) for f in (220, 330, 440))
hat = .12*np.random.default_rng(42).standard_normal(rate)*np.exp(-40*(t % .125))
audio = np.array([bass+chord+hat, bass-.6*chord+.4*hat], dtype=np.float32)
for setup in [dict(output_trim_db=0), dict(hpf=1), dict(vintage_drive_in=1, drive=1, density=1),
              dict(violet_eq_in=1, low_frequency=1, low_gain_db=1),
              dict(hf_compressor_in=1, threshold_db=0, x_over_khz=0),
              dict(hf_compressor_in=1, compressor_mode=1, threshold_db=0, lmc_wet_dry=1),
              dict(stereo_image_in=1, width=0), dict(transformer_in=1)]:
    for settings in (defaults, setup):
        render(**settings)
        clip = np.tile(plugin(audio.copy(), rate, buffer_size=size, reset=False), (1, 2))
        fade = np.linspace(0, 1, 480)
        clip[:, :480] *= fade
        clip[:, -480:] *= fade[::-1]
        clips.append(clip)
samples = np.concatenate(clips, axis=1)
with wave.open(str(root / "build/StageAB.wav"), "wb") as out:
    out.setparams((2, 2, rate, 0, "NONE", "not compressed"))
    out.writeframes((samples.T * (28000/np.max(np.abs(samples)))).astype("<i2").tobytes())
