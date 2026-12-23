"""Replay a blocchi con automazione, solo sulle fasi disponibili del dry."""
import run as r
import numpy as np
from pathlib import Path

fs=44100
out=Path('build/fusion/replay')
out.mkdir(exist_ok=True,parents=True)
r.root=out
dry=Path('references/loopdry.wav')
ref=Path('references/soundReference.wav')
binary,=Path('build').glob('*artefacts/Release/VST3/*/Contents/*/*.vst3')
# Secondi video; valori approssimati dai gesti, non misure dei potenziometri.
events={
    0:dict(hpf='OFF',analog_noise=False),
    4:dict(x_over_khz=4,threshold_db=-10),
    7:dict(vintage_drive_in=True,drive=6.5,density=.5),
    15:dict(drive=8.5,density=.75),18:dict(drive=6),19:dict(vintage_drive_in=False),
    21:dict(vintage_drive_in=True,drive=4.2,density=.6),
    31:dict(drive=3.5,density=.4),37:dict(drive=4.2,density=.6),
    39:dict(violet_eq_in=True,low_frequency='30 Hz',high_frequency='8 kHz',high_gain_db=0),
    41:dict(low_gain_db=-9),44:dict(low_gain_db=8),46:dict(low_gain_db=-9),48:dict(low_gain_db=6),
    51:dict(low_frequency='70 Hz',low_gain_db=5),52:dict(low_frequency='90 Hz'),
    59:dict(low_frequency='30 Hz',low_gain_db=4.5),
    64:dict(high_gain_db=9),65:dict(high_gain_db=-9),67:dict(high_gain_db=0,high_frequency='12 kHz'),
    83:dict(high_gain_db=3.5,high_frequency='20 kHz'),
    87:dict(vintage_drive_in=False,violet_eq_in=False),
    89:dict(vintage_drive_in=True,violet_eq_in=True),
    90:dict(hf_compressor_in=True),94:dict(high_gain_db=8),
    97:dict(violet_eq_in=False),98:dict(violet_eq_in=True),
    114:dict(high_gain_db=-2,x_over_khz=5),
    117:dict(stereo_image_in=True,space_db=6,width=3),121:dict(space_db=0,width=0),
    127:dict(space_db=12,width=6)}

inferred={23.24:dict(vintage_drive_in=False),24.7:dict(vintage_drive_in=True),
          31.64:dict(vintage_drive_in=False),33.04:dict(vintage_drive_in=True)}

def stream(x,makeup,block,plugin=binary,extra=False):
    p=r.pedalboard.load_plugin(str(plugin.resolve()))
    if 'drive_makeup_db' in p.parameters:p.drive_makeup_db=float(makeup)
    q=np.zeros((2,512),'f')
    p(q,fs,buffer_size=block,reset=False)
    q[:,100]=.25
    latency=int(np.argmax(p(q,fs,buffer_size=block,reset=False)[0]))-100
    assert 0<=latency<400
    p(np.zeros_like(q),fs,buffer_size=block,reset=False)
    z=np.pad(x,((0,latency),(0,0)))
    output=np.empty_like(z)
    actions=iter(sorted((events | (inferred if extra else {})).items()))
    t,params=next(actions)
    for i in range(0,len(z),block):
        while i>=round(t*fs)-1600:
            for k,v in params.items():
                if k=='high_frequency':
                    p.parameters[k].raw_value=['8 kHz','12 kHz','16 kHz','20 kHz'].index(v)/3
                    assert p.parameters[k].string_value==v
                else:setattr(p,k,v)
            t,params=next(actions,(999,{}))
        y=p(z[i:i+block].T.copy(),fs,buffer_size=block,reset=False)
        output[i:i+block]=y.T
    assert np.isfinite(output).all()
    return output[latency:],latency

def main():
    if r.opt.report:return report()
    a,sr=r.sf.read(dry,dtype='float32')
    y,sr2=r.sf.read(ref,frames=48000*132,dtype='float32')
    assert sr==fs and sr2==48000 and a.shape==(235008,2)
    y=r.s.resample_poly(y,147,160,axis=0)
    start,c=r.locate(a[:3*fs],y[:5*fs])
    assert min(c)>.99
    level=float(r.db(r.rms(y[start:start+3*fs])/r.rms(a[:3*fs])))
    x=np.zeros_like(y)
    starts=[start+423360*j for j in range(14)]
    for i in starts:x[i:i+len(a)]=a*10**(level/20)
    # Stima RMS solo su prima posizione, verifica sui cicli successivi.
    initial,delay=stream(x,0,512)
    train=slice(starts[1]+fs,starts[1]+4*fs)
    gain=round(float(r.db(r.rms(y[train])/r.rms(initial[train]))),1)
    assert 0<=gain<=6
    fit,_=stream(x,gain,512)
    small,_=stream(x,gain,128)
    adaptive,_=stream(x,gain,512,extra=True)
    r.save('inferred',inferred)
    old=Path('build/fusion/demo/original.vst3')
    comparison=None
    if old.exists():
        previous,_=stream(x,0,512,old)
        comparison=float(abs(previous-initial).max())
    r.save('automation',events)
    r.save('session',dict(plugin=str(binary),sha=r.sha(binary),dry=r.sha(dry),ref=r.sha(ref),
           offset=start,corr=min(c),rho=r.corr(*a.T),gain=gain,level=level,delay=delay,
           previous_error=comparison,previous_sha=r.sha(old) if old.exists() else None))
    rows=[]
    for j,i in enumerate(starts):
        for sec in range(5):
            lo=i+sec*fs+4410
            sl=slice(lo,lo+35280)
            refseg=y[sl]
            row=dict(cycle=j,time=lo/fs,phase=sec+.1,corr=min(map(r.corr,x[sl].T,refseg.T)),
                     block_delta=r.db(r.rms(small[sl])/r.rms(fit[sl])))
            m=r.metrics(refseg)
            for key,signal in [('dry',x),('initial',initial),('fit',fit),('adaptive',adaptive)]:
                v=r.metrics(signal[sl])
                for k in ('rms_db','crest_db','peak_db','LR_30','LR_100','LR_3000','LR_6000'):
                    if k in v and k in m:row[key+'_'+k]=v[k]-m[k]
            row['wave_error_db']=r.db(r.rms(fit[sl]-refseg)/r.rms(refseg))
            row['state']='train' if j==1 else 'check'
            rows.append(row)
    r.table('windows',rows,sorted(set().union(*(q.keys() for q in rows))))
    for label,z in [('input',x),('initial',initial),('fit',fit),('adaptive',adaptive),('reference',y)]:
        r.sf.write(out/f'{label}.wav',z,fs,subtype='FLOAT')
    report()

def report():
    data=r.read('windows')
    meta=r.load('session')
    lines=[]
    fig,ax=r.plt.subplots(2,1,figsize=(11,6),layout='constrained')
    for axis,k in zip(ax,['rms_db','crest_db']):
        for name in ['initial','fit','adaptive']:
            axis.scatter([float(v['time']) for v in data],[float(v[name+'_'+k]) for v in data],s=12,label=name)
        axis.set(xlabel='Tempo WAV (s)',ylabel='Residuo '+k+' (dB)')
        axis.axhline(0,color='gray')
        axis.legend()
    fig.savefig(out/'errors.png')
    r.plt.close(fig)
    for j in range(14):
        group=[q for q in data if int(q['cycle'])==j]
        vals=[np.mean([abs(float(q[k])) for q in group]) for k in ['initial_rms_db','fit_rms_db','fit_crest_db','block_delta']]
        lines.append(f"|{j}|{float(group[0]['time']):.2f}|"+'|'.join(f'{v:.3f}' for v in vals)+'|')
    test=[q for q in data if int(q['cycle'])>=2]
    def mae(key):
        return np.mean([abs(float(q[key])) for q in test])
    text=f"""# Replay VST3 · 132 s

Su 60 finestre dei cicli 2–13, errore RMS medio assoluto da {mae('initial_rms_db'):.3f} a {mae('fit_rms_db'):.3f} dB. Crest da {mae('initial_crest_db'):.3f} a {mae('fit_crest_db'):.3f} dB. Il ciclo 3 peggiora. In adaptive.wav due spegnimenti Drive ipotizzati dai ritorni al livello dry a 23,2–24,6 e 31,6–33,0 s WAV portano l'errore RMS a {mae('adaptive_rms_db'):.3f} dB. Questa variante usa la traccia di verifica per inferire i gesti (inferred.json), quindi è solo una ricostruzione a posteriori.

Dry 5,329 s, origine WAV {meta['offset']/fs:.6f} s, correlazione minima L/R {meta['corr']:.5f}, livello comune {meta['level']:+.2f} dB stimato sul primo tratto non processato. Correlazione stereo dry {meta['rho']:.6f}. Fase ripetuta ogni 9,6 s. Nei WAV il silenzio tra le porzioni simulate indica ingresso sconosciuto. La traccia reference contiene anche le parti mancanti. Nessuna sostituzione del dry con materiale processato.

Drive Makeup {meta['gain']:+.1f} dB stimato solo da RMS sul ciclo 1 (fase 1–4 s). Il parametro agisce sul ramo Drive prima degli stadi successivi. Valore di fabbrica 0. Le altre posizioni sono ipotesi in automation.json, inclusi tempi intermedi EQ e interpretazione di 5 kHz come crossover. Il modello non distingue il contributo di trim esterni. Nessun recupero affidabile dello stereo, del Transformer o dei gesti nei vuoti. Le finestre includono possibili transizioni e errori di fase.

VST3 reale 44,1 kHz HQ, parametri al primo blocco dopo il timestamp video meno 1600 campioni. Istanza continua, nessun reset fra blocchi, rendering offline a 512 e 128 campioni. Latenza misurata {meta['delay']} campioni. Scarto massimo lineare rispetto al precedente con makeup zero: {meta['previous_error']}. SHA256 {meta['sha']}.

Errori assoluti medi in dB, cinque finestre da 800 ms per ciclo. Ultima colonna: differenza RMS 128/512. In windows.csv segno VST meno riferimento; dry ha la stessa convenzione. Solo ciclo 1 usato nella stima; gli altri non costituiscono posizioni hardware certificate.

|Ciclo|Inizio s|RMS prima|RMS dopo|Crest dopo|Blocchi|
|---|---:|---:|---:|---:|---:|
"""
    (out/'REPORT.md').write_text(text+'\n'.join(lines)+'\n\n![Residui](errors.png)\n',encoding='utf8')
    print(meta['gain'],meta['previous_error'],lines[:4])

if __name__=='__main__':main()
