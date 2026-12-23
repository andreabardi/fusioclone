"""Coherent software measurements. No hardware capture is assumed."""
from pathlib import Path
import numpy as np
from pedalboard import load_plugin

root = Path(__file__).resolve().parents[1]
plugin = load_plugin(str(next((root/"build/Fusioclone_artefacts/Release/VST3").glob(
    "*.vst3/Contents/x86_64-win/*.vst3"))))
defaults = {k: p.raw_value for k, p in plugin.parameters.items()}


def render(x, **settings):
    for key, value in (defaults | settings).items():
        plugin.parameters[key].raw_value = float(value)
    if x.ndim == 1:
        x = np.stack((x, x))
    y = plugin(x.astype(np.float32), rate, buffer_size=257, reset=False)
    assert np.isfinite(y).all()
    return y[:, -rate:].astype(float)


def db(x):
    return 20*np.log10(np.maximum(np.abs(x), 1e-12))


def spectrum(x):
    return np.abs(np.fft.rfft(x))*2/rate


def sine(f, peak=.1):
    return peak*np.sin(2*np.pi*f*t)


for rate in (44100, 48000, 88200, 96000, 192000):
    t = np.arange(2*rate)/rate
    errors = []
    for band, bins, targets in [
        ("low", [100, 300, 1000], [[5.3,1.1,0],[7.1,2.5,0],[8.4,4.6,.4],[9,7.2,1.9]]),
        ("high", [1000, 5000, 10000], [[1,7.1,8.8],[.4,5.8,8.2],[.1,4.7,7.3],[0,3.9,6.8]])
    ]:
        x = sum(sine(f) for f in bins)
        for i, target in enumerate(targets):
            def shelf(g):
                y = render(x, violet_eq_in=1, **{band+"_frequency":i/3, band+"_gain_db":g})
                return db(spectrum(y[0])[bins]/.1)
            boost = shelf(1)
            errors.extend(abs(boost-target))
            assert max(abs(boost+shelf(0))) < .01
    iron = db(spectrum(render(sine(35,10**(-6/20)), transformer_in=1)[0])[35])+6
    print(rate, "max EQ error dB", round(max(errors),3), "35 Hz dB", round(iron,3))
    assert max(errors) < .5 and abs(iron+.5) < .1
    x = sine(1000)
    left = np.stack((x, 0*x))
    dry = render(left)
    for width in (0,1):
        y = render(left, stereo_image_in=1, width=width)
        assert np.max(abs(y.sum(axis=0)-dry[0])) < 1e-6
        assert np.max(abs(y[0]-y[1]-dry[0]*10**((12*width-6)/20))) < 1e-6
    assert np.max(abs(render(x, stereo_image_in=1, space_db=1, width=1)-dry[0])) < 1e-6
    assert np.max(abs(render(0*x, vintage_drive_in=1, transformer_in=1, hf_compressor_in=1))) < 1e-7

rate = 48000
t = np.arange(rate*2)/rate
tone = sine(35,.5)
direct = render(tone, transformer_in=1)
compensated = render(tone*10**(-6/20), input_trim_db=.75, transformer_in=1)
assert np.max(abs(direct-compensated)) < 1e-5
for f in (30,35,40):
    gains = [db(spectrum(render(sine(f,p), transformer_in=1)[0])[f]/p) for p in (.05,.5)]
    assert gains[0] > gains[1]
    print(f, "Hz transformer gain dB", np.round(gains,3))
# Match the guide's input crest using four loud cycles per second.
peak = 10**(-1.8/20)
bed = peak*np.sqrt((.02-.004)/.996)
program = sine(1000, np.where(abs(t%1-.5)<.002,peak,bed))
def levels(y):
    rms, pk = db(np.sqrt(np.mean(y*y))), db(max(abs(y)))
    return np.array([rms,pk,pk-rms])

baseline = levels(render(program)[0])
assert np.max(abs(baseline-[-21.8,-1.8,20])) < .01
wet = levels(render(program,vintage_drive_in=1,drive=.4,density=.7)[0])
print("Drive 5 Density 70% RMS, peak, crest", baseline.round(2), wet.round(2))
assert np.max(abs(wet-[-20.3,-1.8,18.4])) < .35
gains = [levels(render(program,vintage_drive_in=1,drive=.4,density=d)[0])[0]
         for d in (0,.25,.5,.75,1)]
assert np.all(np.diff(gains)>0), gains

for amount in (0,.5,1):
    y = render(sine(1000,10**(-18/20)),vintage_drive_in=1,drive=amount,density=.5)[0]
    h = spectrum(y)[1000:10000:1000]
    thd = 100*np.linalg.norm(h[1:])/h[0]
    print("Drive",1+10*amount,"nominal THD %",round(thd,3),"gain dB",round(db(h[0])+18,3))
    assert abs(db(h[0])+18-db(1.175)) < .5
    assert thd < .1 if amount == 0 else thd > (3 if amount == .5 else 4.5)

for d in (0,.25,.5,.75,1):
    y = render(sine(1000,.5), vintage_drive_in=1, drive=1, density=d)[0]
    h = spectrum(y)[1000:10000:1000]
    print("density", d, "H2-H9 dBc", db(h[1:]/h[0]).round(1),
          "THD %", round(100*np.linalg.norm(h[1:])/h[0],3))
    if d == 0:
        assert h[1] > h[2]
        assert h[0] > 2*spectrum(render(sine(1000,.25), vintage_drive_in=1, drive=1, density=d)[0])[1000]
    if d == 1:
        assert h[2] > h[1]

for mode in (0,1):
    settings = dict(hf_compressor_in=1, compressor_mode=mode, lmc_wet_dry=1,
                    threshold_db=0, x_over_khz=0)
    pilot = sine(10000,.01)
    quiet = render(np.stack((pilot*0,pilot)), **settings)
    loud = render(np.stack((sine(9000,.5),pilot)), **settings)
    assert np.std(loud[1]) < .5*np.std(quiet[1])
    # Measure linked gain on the quiet channel in coherent 1 ms windows.
    burst = sine(9000,.5)*((t>=1.1)&(t<1.5))
    response = render(np.stack((burst,pilot)), **settings)[1]
    reduction = -db(np.std(response.reshape(-1,48),axis=1)/np.std(quiet[1]))
    depth = np.mean(reduction[450:495])
    assert depth > 6 and abs(reduction[-1]) < .1
    up = np.flatnonzero(reduction[:500] >= depth*.9)[0]-np.flatnonzero(reduction[:500] >= depth*.1)[0]
    down = np.flatnonzero(reduction[500:] <= depth*.1)[0]-np.flatnonzero(reduction[500:] <= depth*.9)[0]
    print("LMC" if mode else "HF", "GR dB",round(depth,2),"10-90% ms",up,down)

for a,d in ((0,0),(.5,.5),(1,1)):
    hiss = render(0*t,vintage_drive_in=1,analog_noise=1,drive=a,density=d)[0]
    level = db(np.linalg.norm(spectrum(hiss)[22:20001]))+22
    print("hiss dBu", round(level,2))
    if a == .5:
        assert abs(level+75)<.5

x = sine(60,.4)+sine(7000,.1)
for first,second in [
    (dict(hpf=1),dict(vintage_drive_in=1, drive=1)),
    (dict(violet_eq_in=1,high_gain_db=1),dict(hf_compressor_in=1,threshold_db=0,x_over_khz=0)),
    (dict(stereo_image_in=1,width=1),dict(transformer_in=1))
]:
    stereo = np.stack((x,-x))
    y = render(stereo,**first,**second)
    for solo in (first,second):
        assert np.std(y-render(stereo,**solo)) > 1e-4
    print("60 Hz + 7 kHz, sidebands dBc", db(spectrum(y[0])[[6940,7060]]/spectrum(y[0])[7000]).round(1))

# Compare coherent magnitude spectra; phase and latency are excluded.
for stage, settings in [
    ("Drive midpoint", dict(vintage_drive_in=1, drive=1, density=.5)),
    ("Drive", dict(vintage_drive_in=1, drive=1, density=1)),
    ("LMC", dict(hf_compressor_in=1, compressor_mode=1, threshold_db=0, lmc_wet_dry=1)),
    ("Transformer", dict(transformer_in=1))
]:
    for rate, quality in [(192000,1), (48000,0), (48000,.5), (48000,1)]:
        t = np.arange(2*rate)/rate
        # Force re-preparation after setting quality.
        plugin(np.zeros((2,512),np.float32), 44100)
        y = render(sine(60,.5)+sine(11003,.25), oversampling=quality, **settings)
        band = spectrum(y[0])[20:20001]
        if rate == 192000:
            reference = band
        else:
            error = db(np.linalg.norm(band-reference)/np.linalg.norm(reference))
            print(stage, int(2**(1+2*quality)), "x magnitude residual dB",round(error,2))
            assert error < -20
