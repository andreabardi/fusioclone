"""Run with pedalboard and numpy against the Windows Release binary."""
from pathlib import Path
import numpy as np
from pedalboard import load_plugin

root = Path(__file__).resolve().parents[1]
plugin = load_plugin(str(next((root / "build/Fusioclone_artefacts/Release/VST3").glob(
    "*.vst3/Contents/x86_64-win/*.vst3"))))
rate = 48000
t = np.arange(rate) / rate
signal = .18 * sum(np.sin(2*np.pi*f*t) for f in (30, 1000, 12000))
x = np.array([signal, -.4*signal], dtype=np.float32)


def render(**settings):
    for key, value in settings.items():
        assert key in plugin.parameters, key
        plugin.parameters[key].raw_value = value
    y = plugin(x, rate, buffer_size=128, reset=False)
    assert np.isfinite(y).all()
    return y[:, rate//2:]


dry = render()
assert np.std(dry) > .05
for control in ("input_trim_db", "output_trim_db"):
    db = 20*np.log10(np.std(render(**{control: 0.0}))/np.std(dry))
    print(control, db, "dB")
    assert abs(db+12) < .02
    render(**{control: .5})

render(drive=1., density=1., low_gain_db=1., threshold_db=0., x_over_khz=0., width=0.)
for switch in ("vintage_drive_in", "violet_eq_in", "hf_compressor_in",
               "stereo_image_in", "transformer_in"):
    wet = render(**{switch: 1.})
    off = render(**{switch: 0.})
    delta = np.std(wet-dry)/np.std(dry)
    print(switch, "relative RMS difference", delta)
    assert delta > .0001 and np.max(np.abs(off-dry)) < .0001

chain = render(input_trim_db=0., vintage_drive_in=1., violet_eq_in=1.,
               stereo_image_in=1., transformer_in=1., hf_compressor_in=1.)
assert np.std(chain-dry) > .01
for bypass, gain in ((.5, 1.), (1., 10**(-12/20))):
    assert np.max(np.abs(render(bypass=bypass)-dry*gain)) < .0001
assert np.max(np.abs(render(bypass=0.)-chain)) < .0001
print("Full chain, Red, White and reactivation passed")
