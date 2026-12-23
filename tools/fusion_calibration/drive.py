"""Confronti locali con il WAV della dimostrazione, a 48 kHz."""
import run as r
import numpy as np
import soundfile as sf
import itertools,json
from pathlib import Path
from scipy.signal import resample_poly

wav=Path('references/soundReference.wav')
rate=48000
fields=['RMS','crest','bassi','alti']
cases={'inizio':(11.65,1,6.5,.5),'V':(22.5,2,4.2,.6),'quarto':(30.95,3,3.5,.4)}

def feat(z):
    level=r.db(r.rms(z))
    f,p=r.s.welch(z.T,rate,nperseg=4096,noverlap=2048)
    def band(lo,hi):
        return r.db(np.sqrt(p[:,(f>=lo)&(f<hi)].mean(0).sum()*rate/4096))-level
    return np.array([level,r.db(abs(z).max())-level,band(40,150),band(4000,12000)])

def main():
    base=r.root
    meta=r.load('session')
    binary=r.session_binary(meta)
    out=base/'drive48'
    out.mkdir(exist_ok=True)
    r.root=out
    if r.opt.report:
        report()
        return
    # Il percorso del binario può cambiare senza cambiare il rendering.
    code=Path(__file__).read_bytes().split(b'def report():')[0]
    fingerprint=[r.sha(wav),r.sha(binary),r.hashlib.sha256(code).hexdigest()]
    assert fingerprint[1]==meta['sha256']
    if (out/'hash.json').exists() and fingerprint!=r.load('hash'):
        raise ValueError('Usare un nuovo --run')
    r.save('hash',fingerprint)
    x,sr=sf.read(wav,frames=215*rate,dtype='float32')
    assert sr==rate and x.shape==(215*rate,2)
    video=sf.read(base/'source.wav',frames=215*44100,dtype='float32')[0]
    check=[]
    for t in (1,20,87,127,210):
        y=resample_poly(x[(t-1)*rate:(t+2)*rate],147,160,axis=0)
        i,c=r.locate(video[t*44100:(t+1)*44100],y)
        check.append(dict(video_s=t,wav_minus_video_ms=(i-44100)/44.1,L=c[0],R=c[1]))
    r.table('sync',check)
    # Stessi campioni di fase, lontani dal taglio iniziale.
    dry=x[:round(3.9*rate)]
    def window(t,n):
        j=round(t*rate)
        i=j-n*460800
        a,b=dry[i:i+24000],x[j:j+24000]
        assert len(a)==len(b) and np.max(np.abs(b))<1
        return i,a,b
    refs=[]
    for t,n in [(19.65,2),(87.4,9),(88.1,9),(32.05,3)]:
        i,a,b=window(t,n)
        refs.append(dict(t=t,phase=i/rate,corr=min(map(r.corr,a.T,b.T)),**dict(zip(fields,feat(b)-feat(a)))))
    r.table('controls',refs)
    tol=np.maximum([.5,1,1,1.5],np.max(np.abs([[v[k] for k in fields] for v in refs[:3]]),0))
    r.save('tol',tol.tolist())
    def render(trim,d,h):
        p=r.pedalboard.load_plugin(str(binary.resolve()))
        p.vintage_drive_in=True
        p.drive=float(d)
        p.density=float(h)
        p.input_trim_db=float(trim)
        p.output_trim_db=float(-trim)
        assert abs(float(p.drive)-d)<.051 and abs(float(p.density)-h)<.051
        z=p(np.tile(dry.T,2),rate,buffer_size=512,reset=True).T[len(dry):]
        assert np.isfinite(z).all()
        return z
    cache=r.load('grid') if (out/'grid.json').exists() else {}
    summary=[]
    for name,(t,n,d,h) in cases.items():
        if r.opt.pair and name!=r.opt.pair:continue
        i,a,b=window(t,n)
        target=feat(b)-feat(a)
        def score(trim,u,v):
            key=f'{trim}/{u:.1f}/{v:.1f}'
            if key not in cache:
                z=render(trim,u,v)
                cache[key]={}
                for label,(s,m,*_) in cases.items():
                    j,ref,_=window(s,m)
                    cache[key][label]=(feat(z[j:j+24000])-feat(ref)).tolist()
                r.save('grid',cache)
            delta=np.array(cache[key][name])
            err=(delta-target)/tol
            return dict(trim=trim,drive=u,density=v,loss=np.mean(np.sqrt(1+err**2)-1),
                        delta=delta.tolist(),residual=(delta-target).tolist())
        rows=[]
        for trim in (0,-6,6):
            initial=score(trim,d,h)
            grid=[score(trim,u,v) for u,v in itertools.product(range(1,12,2),[0,.2,.4,.6,.8,1])]
            best=min(grid,key=lambda q:q['loss'])
            for du,dv in itertools.product([-.8,-.4,0,.4,.8],[-.1,0,.1]):
                u,v=round(best['drive']+du,1),round(best['density']+dv,1)
                if 1<=u<=11 and 0<=v<=1:grid.append(score(trim,u,v))
            grid.append(initial)
            best=min(grid,key=lambda q:q['loss'])
            near=[q for q in grid if q['loss']<=best['loss']+.1]
            row=dict(id=name,A=i/rate,B=t,corr=min(map(r.corr,a.T,b.T)),rho=r.corr(*a.T),
                     trim=trim,hardware=target.tolist(),initial=initial,best=best,
                     close=[[q['drive'],q['density']] for q in near])
            rows.append(row)
            if trim:continue
            for label,y in [('A',a),('B',b),('initial',render(0,d,h)[i:i+24000]),
                            ('fit',render(0,best['drive'],best['density'])[i:i+24000])]:
                sf.write(out/f'{name}_{label}.wav',y,rate,subtype='FLOAT')
                if label!='A':sf.write(out/f'{name}_{label}_matched.wav',y*r.rms(a)/r.rms(y),rate,subtype='FLOAT')
            fig,ax=r.plt.subplots(2,1,layout='constrained')
            for label,q in [('Iniziale',initial),('Ricerca',best)]:
                ax[0].plot(fields,q['delta'],'o-',label=label)
                ax[1].plot(fields,q['residual'],'o-',label=label)
            ax[0].plot(fields,target,'o-',label='Filmato')
            ax[0].set_ylabel('Variazione (dB)')
            ax[1].set_ylabel('VST − filmato (dB)')
            for aplot in ax:aplot.legend()
            fig.savefig(out/f'{name}.png')
            r.plt.close(fig)
        r.save(name,rows)
    report()

def report():
    lines=['# Vintage Drive · WAV 48 kHz','',
           'Stime locali senza validazione. Solo V dispone di una posa ottica stabile. Il WAV contiene la dimostrazione; ingresso approssimato dai primi 3,9 s dichiarati dry. Offset di ciclo 460800 campioni, stereo senza warping. Finestre di 0,5 s.','',
           '|Caso|A/B s|corr. min|trim dB|Drive/Density iniziali|migliori|Δ RMS filmato|Δ RMS iniziale|Δ RMS fit|residuo fit dB|',
           '|---|---|---:|---:|---|---|---:|---:|---:|---:|']
    rows=[]
    for name in cases:
        if not (r.root/f'{name}.json').exists():continue
        for e in r.load(name):
            q,b=e['initial'],e['best']
            lines.append(f"|{name}|{e['A']}/{e['B']}|{e['corr']:.3f}|{e['trim']}|{q['drive']}/{q['density']}|{b['drive']}/{b['density']}|{e['hardware'][0]:+.2f}|{q['delta'][0]:+.2f}|{b['delta'][0]:+.2f}|{b['residual'][0]:+.2f}|")
            for j,k in enumerate(['Drive','Density']):
                vals=[v[j] for v in e['close']]
                key=k.lower()
                rows.append(dict(section='Vintage Drive',parameter=k,time=e['B'],trim=e['trim'],
                    hardware={'V':'V circa -52/+33 gradi','inizio':'poco oltre metà / metà','quarto':'1/4 / sotto metà'}[name],
                    initial=q[key],candidate=b[key],normalized=round((b[key]-1)/10 if j==0 else b[key],3),
                    range=[min(vals),max(vals)],loss_before=q['loss'],loss_after=b['loss'],validation='esplorativo; posa e catena incerte'))
    r.table('calibration',rows)
    lines.extend(['',f"Griglia: {len(r.load('grid'))} rendering distinti memorizzati. Drive 1:2:11, Density 0:0,2:1, poi ±0,8 passo 0,4 e ±0,1 passo 0,1. Anche punto iniziale. Nuova istanza HQ, 512 campioni, preroll 3,9 s. Trim ingresso comune compensato in uscita; usare la stessa riga di trim per tutti i casi.",
        f"Ordine dei vettori: RMS, crest, 40–150 Hz e 4–12 kHz relativi a RMS. Welch Hann 4096 overlap 50%. Pseudo-Huber medio con pesi uguali, scale dB {r.load('tol')}: massimo assoluto dei tre controlli presunti spenti o pavimento 0,5/1/1/1,5 per incertezza di livello, picco e bande AAC. Quasi equivalenti entro +0,1 di costo; combinazioni nei JSON. Residuo positivo: aumento maggiore nel plugin. Nessuna estrapolazione.",
        'WAV matched: compensazione solo in uscita pari a −Δ RMS. I punti iniziali sono ipotesi, non conversioni certificate delle tacche. Le due pose fuori da V possono includere movimenti. Nessun punto indipendente con stato noto per validare una curva.'])
    lines.extend(['','## Verifica del solo guadagno (sessione demo)',
        'WAV anticipato di 36,28 ms sul video in cinque finestre (sync.csv). Tempi nella tabella in secondi WAV. I controlli a 19,65, 87,4 e 88,1 s differiscono dal dry di +0,025…+0,222 dB RMS. Anomalia a 19,65 s: +7,10 dB relativi sulle alte, quindi banda poco affidabile. Non sono repliche certificate.',
        'La griglia converge al limite Density 1 e Drive 1. Non è una mappatura utilizzabile. In src/dsp/Colour.h:132–156 il fattore makeup=1+0,35×Density arriva a +2,61 dB prima del contributo non lineare. Verificare prima la catena e il livello; evitare di cambiare il mapping o i preset.',
        'In validation.csv si esclude una posa, si stima un offset di uscita medio sulle altre due e si renderizza la posa esclusa. Trim 0: errore assoluto medio RMS da 3,26 a 0,72 dB. Trim −6 e +6 compensati: errore finale 0,43 e 1,35 dB. Tre prove esplorative, zero verifiche con posizioni certificate. Per V, +3,3 dB in uscita lascia +0,06 dB RMS e −0,95 dB crest. Il guadagno non recupera il transiente. File *_output.wav al trim 0.',
        'La finestra a 15 s cade fuori dai quattro secondi dry. A 59 s +5,85 dB con catena combinata. A 87,5 s +0,025 dB compatibile con sezioni spente. A 127 s +6,01 dB combinati. Ingresso quasi mono: nessuna calibrazione Image. Vedere states.csv per le esclusioni.',
        'Foto a 211 s: stima Drive alto, Density alta, LF 30 Hz, HF 8 kHz, Low circa +5, High circa −2, Space negativo, Width positivo. Pulsante bypass luminoso: modalità e percorso audio non confermati. Nessuna attribuzione alle singole sezioni. Servono un loop dry stereo completo, stati documentati e repliche a trim fisso.'])
    (r.root/'REPORT.md').write_text('\n'.join(lines),encoding='utf8')

if __name__=='__main__':main()
