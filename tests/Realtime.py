"""Compare Release VST3 renders and median offline cost against a saved baseline."""
from pathlib import Path
import sys, time
import numpy as np
from pedalboard import load_plugin

build = Path(__file__).resolve().parents[1] / "build"
binary = next(build.glob("Fusioclone_artefacts/Release/VST3/*.vst3/Contents/x86_64-win/*.vst3"))
baseline = build / "realtime.npz"
before = None if "--baseline" in sys.argv else np.load(baseline)
data = {}
signal = np.random.default_rng(42).normal(0, .15, (2, 48000)).astype("float32")
silence = np.zeros_like(signal)
stages = dict(vintage_drive_in=1, violet_eq_in=1, hf_compressor_in=1,
              stereo_image_in=1, transformer_in=1)
for name, controls in [("Idle", {}), ("Neutral", {}),
                       *((k,{k:v}) for k,v in stages.items()), ("Chain",stages)]:
    p = load_plugin(str(binary))
    for k,v in dict(drive=.7,low_gain_db=.8,threshold_db=.1,width=.8,**controls).items():
        p.parameters[k].raw_value = float(v)
    def run(x):
        return p(x,48000,buffer_size=128,reset=False)
    x = silence if name=="Idle" else signal
    run(x)
    elapsed = []
    for _ in range(7):
        start = time.perf_counter()
        y = run(x)
        elapsed.append(time.perf_counter()-start)
    ms = np.median(elapsed)*1000
    for k in stages:
        p.parameters[k].raw_value = float(k not in controls)
    data[name] = np.concatenate((y,run(signal),run(silence)),axis=1)
    data[name+"_ms"] = ms
    if before is not None:
        assert before[name].tobytes()==data[name].tobytes(), name
        print(name, round(float(before[name+"_ms"]),2), "->", round(ms,2),"ms")
    else:
        print(name,round(ms,2))
if before is None:
    np.savez(baseline,**data)
