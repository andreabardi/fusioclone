import argparse,csv,hashlib,json,re,subprocess,sys
from pathlib import Path
import numpy as np, scipy.signal as s, soundfile as sf, pedalboard, pyloudnorm
import matplotlib.pyplot as plt
import panel

args=argparse.ArgumentParser()
args.add_argument('--run',default='demo')
args.add_argument('--pair')
args.add_argument('--report',action='store_true')
args.add_argument('--audio',action='store_true')
opt=args.parse_args()
root=Path('build/fusion')/opt.run
root.mkdir(parents=True,exist_ok=True)
video=Path('references/videoreference.mp4')
fs=44100
def table(name,rows,keys=None):
    with (root/(name+'.csv')).open('w',newline='',encoding='utf8') as f:
        w=csv.DictWriter(f,fieldnames=keys or rows[0].keys())
        w.writeheader()
        w.writerows(rows)

def save(name,data):
    out=root/(name+'.json')
    tmp=out.with_suffix('.tmp')
    tmp.write_text(json.dumps(data,indent=2,default=float),encoding='utf8')
    tmp.replace(out)

def load(name):
    return json.loads((root/(name+'.json')).read_text(encoding='utf8'))

def sha(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def session_binary(meta):
    current=Path(meta['binary'])
    saved=Path('build/fusion/demo/original.vst3')
    if saved.exists() and sha(saved)==meta['sha256']:return saved
    return current

def cmd(*a):
    return subprocess.check_output(a,text=True,encoding='utf8').strip()

def db(x):return 20*np.log10(np.maximum(abs(x),1e-12))
def rms(x):return np.sqrt(np.mean(x*x))
def corr(a,b):return np.sum(a*b)/max(np.linalg.norm(a)*np.linalg.norm(b),1e-15)
def locate(a,b):
    # Posizione comune ai due canali, correlazione normalizzata
    n=len(a)
    e=np.r_[0,np.cumsum(np.sum(b*b,axis=1),dtype=float)]
    score=sum(s.correlate(y,x,'valid',method='fft') for x,y in zip(a.T,b.T))
    score/=np.sqrt(np.maximum(e[n:]-e[:-n],1e-10)*max(np.sum(a*a),1e-10))
    i=int(np.argmax(abs(score)))
    return i,[corr(x,y) for x,y in zip(a.T,b[i:i+n].T)]

def source():
    wav=root/'source.wav'
    if not wav.exists():
        tmp=root/'new.wav'
        subprocess.run(['ffmpeg','-v','error','-y','-i',video,'-vn','-c:a','pcm_f32le',tmp],check=True)
        tmp.replace(wav)
    assert sf.info(wav).samplerate==fs and sf.info(wav).channels==2
    return sf.read(wav,dtype='float32')[0]

def loops(x):
    env=np.log(1e-6+np.mean(np.diff(x[:len(x)//441*441].reshape(-1,441,2),axis=1)**2,(1,2)))
    e=env-env.mean()
    ac=s.correlate(e,e,method='fft')[len(e)-1:]
    peaks=s.find_peaks(ac[:2000],distance=10)[0]
    save('envelope',[(i/100,ac[i]/ac[0]) for i in sorted(peaks,key=lambda i:-ac[i])[:8]])
    rows=[]
    for t in range(0,len(x)//fs-24,2):
        a=x[t*fs:(t+2)*fs]
        b=x[(t+1)*fs:(t+24)*fs]
        i,_=locate(a[::8],b[::8])
        j=max(0,i*8-32)
        k,r=locate(a,b[j:j+len(a)+64])
        lag=fs+j+k
        start=t*fs
        y=x[start+lag:start+2*lag]
        full=min(corr(u,v) for u,v in zip(x[start:start+lag].T,y.T)) if len(y)==lag else None
        rows.append(dict(t=t,lag_samples=lag,seconds=lag/fs,L=r[0],R=r[1],cycle_min=full))
    table('loops',rows)
    save('cycles',[q for q in rows if (q['cycle_min'] or 0)>.9])

bands=[30,100,300,1000,3000,6000,10000,16000,20000]
meter=pyloudnorm.Meter(fs)
def metrics(x):
    x=x.astype(float)
    assert np.isfinite(x).all()
    l,r=x.T
    m,h=(l+r)/2,(l-r)/2
    peak=db(abs(x).max())
    d=dict(rms_db=db(rms(x)),peak_db=peak,crest_db=peak-db(rms(x)),LR_db=db(rms(l))-db(rms(r)),
           rho=corr(l,r),mid_db=db(rms(m)),side_db=db(rms(h)),LUFS=meter.integrated_loudness(x))
    f,p=s.welch(np.array([l,r,m,h]),fs,nperseg=4096,noverlap=2048,window='hann')
    for a,b in zip(bands,bands[1:]):
        v=p[:,(f>=a)&(f<b)].sum(1)*fs/4096
        for label,power in zip(('LR','M','S'),[v[:2].mean(),*v[2:]]):
            if power>1e-9:d[f'{label}_{a}']=db(np.sqrt(power))
    return d

def selftest():
    m,h=np.random.default_rng(42).normal(0,.05,(2,fs))
    x=np.array([m+h,m-h]).T
    y=np.array([m+2*h,m-2*h]).T
    i,r=locate(x,np.pad(2*x,((73,10),(0,0))))
    a,b,c=map(metrics,[x,2*x,y])
    assert i==73 and min(r)>.99999
    assert abs(b['rms_db']-a['rms_db']-6.0206)<.0001
    assert abs(c['side_db']-a['side_db']-6.0206)<.0001 and abs(c['mid_db']-a['mid_db'])<1e-6
    save('synthetic',dict(delay=i,gain=b['rms_db']-a['rms_db'],side=c['side_db']-a['side_db']))

def bench():
    binary,=Path('build').glob('*artefacts/Release/VST3/*/Contents/*/*.vst3')
    v=pedalboard.load_plugin(str(binary.resolve()))
    save('session',dict(commit=cmd('git','rev-parse','HEAD'),status=cmd('git','status','--short'),
        binary=str(binary),sha256=sha(binary),version=v.version,python=sys.version,
        packages=cmd(sys.executable,'-m','pip','freeze').splitlines(),ffmpeg=cmd('ffmpeg','-version').splitlines()[0],
        video=sha(video),streams=json.loads(cmd('ffprobe','-v','error','-show_streams','-show_format','-of','json',video))))
    spec=re.findall(r'^\s+(continuous|toggle|choice)\("([^"]+)", "([^"]+)"(.*);',Path('src/Parameters.cpp').read_text(),re.M)
    rows=[]
    for (k,a),(kind,id,name,decl) in zip(v.parameters.items(),spec,strict=True):
        default=a.raw_value
        tries=[]
        n=len(re.findall('"[^"]+"',decl)) if kind=='choice' else 2 if kind=='toggle' else 5
        for val in np.linspace(0,1,n):
            a.raw_value=float(val)
            tries.append((float(val),a.raw_value,a.string_value))
        a.raw_value=default
        assert len(set(q[2] for q in tries))==n
        rows.append(dict(id=id,name=name,host=k,unit=a.units,default_norm=default,display=a.string_value,
                         declaration=decl,step=a.step_size,write_read_display=json.dumps(tries)))
    table('plugin_parameters',rows)
    def render(x,params,block=512):
        p=pedalboard.load_plugin(str(binary.resolve()))
        for key,val in params.items():setattr(p,key,val)
        z=p(np.tile(x.T,3).astype('f'),fs,buffer_size=block,reset=True).T[-len(x):]
        assert np.isfinite(z).all() and z.shape==x.shape
        return z
    imp=np.zeros((fs,2))
    imp[1000,0]=.5
    imp[3000,1]=-.25
    qa={}
    for mode in ['Off','Red (True)','White (Post-Trim)']:
        y=render(imp,dict(bypass=mode))
        qa[mode]=dict(delay=(abs(y).argmax(0)-[1000,3000]).tolist(),signed=y[abs(y).argmax(0),[0,1]].tolist(),max_error=abs(y-imp).max())
    comp=dict(hf_compressor_in=True,threshold_db=-10,x_over_khz=4)
    t=np.arange(fs)/fs
    tone=lambda f:np.sin(2*np.pi*f*t)
    burst=tone(9000)*np.select([t<.1,t<.4,t<.5],[.8,.04,.22],.04)
    cases=dict(sweep=np.tile(.1*s.chirp(t,20,1,20000,method='logarithmic'),(2,1)).T,
               MS=np.array([.2*tone(200)+.1*tone(1100),.2*tone(200)-.1*tone(1100)]).T,
               burst=np.array([burst,burst]).T,multi=np.tile(.09*(tone(83)+tone(997)+tone(9011)),(2,1)).T)
    for level in [-36,-18,-6]:cases[str(level)]=np.tile(10**(level/20)*tone(997),(2,1)).T
    configs=dict(flat={},hf=comp,eq=dict(violet_eq_in=True,low_gain_db=6,high_gain_db=-6),
        width=dict(stereo_image_in=True,width=6),space=dict(stereo_image_in=True,space_db=6),
        transformer=dict(transformer_in=True),hpf=dict(hpf='50 Hz'))
    for drive in (4,10):
        for density in (.2,.8):configs[f'd{drive}_{density}']=dict(vintage_drive_in=True,drive=drive,density=density)
    y=render(cases['burst'],comp)
    qa['burst']={str(b):abs(render(cases['burst'],comp,b)-y).max() for b in (512,128)}
    save('qa',qa)
    data={}
    for name,x in cases.items():
        for key,cfg in configs.items():
            y=render(x,cfg)
            d=metrics(y)
            if name=='burst':d['envelope_db']=[db(rms(q)) for q in np.split(y,100)]
            if name.startswith('-'):
                p=abs(np.fft.rfft(y[:,0]))
                d['THD_2_10_db']=db(np.linalg.norm(p[1994:9971:997])/p[997])
            data[name+'/'+key]=d
    save('stimuli',dict(configs=configs,results=data))

def candidates(rows,x):
    pairs=[]
    rejects=[]
    usable=[r for r in rows if r['end']-r['start']>=1.7]
    for r in rows:
        if r['end']-r['start']<1.7:
            rejects.append(dict(A=r['id'],B='',reason='meno di 1 s dopo margini'))
    for a,b in zip(usable,usable[1:]):
        reason='durata o distanza'
        start=round((a['start']+.35)*fs)
        stop=round((b['start']+.35)*fs)
        n=fs
        if stop-start<45*fs:
            target=x[stop:round((b['end']-.35)*fs)]
            reason='correlazione insufficiente o clipping'
            best=.92
            row=None
            for j in range(start,round((a['end']-.35)*fs)-n+1,n):
                sample=x[j:j+n]
                k,_=locate(sample[::8],target[::8])
                lo=max(0,8*k-40)
                i,r=locate(sample,target[lo:lo+n+80])
                idx=stop+lo+i
                if min(r)>best and max(abs(sample).max(),abs(x[idx:idx+n]).max())<1 and db(rms(sample))>-45:
                    best=min(r)
                    shifts=[k for k in panel.knobs if '?' not in (a[k],b[k]) and abs(a[k]-b[k])>18]
                    row=dict(id=a['id']+'_'+b['id'],A=a['id'],B=b['id'],sample_A=j,sample_B=idx,
                             tA=j/fs,tB=idx/fs,offset=idx-j,L=r[0],R=r[1],zone=b['changes'],
                             parameter=';'.join(shifts) or '?',tipo='evento parziale 1 s; stati ignoti',affidabilita='solo audio; esclusa calibrazione')
            if row:
                pairs.append(row)
                continue
        rejects.append(dict(A=a['id'],B=b['id'],reason=reason))
    table('excluded',rejects,['A','B','reason'])
    table('pairs',pairs,'id A B sample_A sample_B tA tB offset L R zone parameter tipo affidabilita'.split())
    save('events',pairs)
    return pairs

def measure(pair,x,export):
    name=pair['id']
    a,b=[x[pair['sample_'+k]:pair['sample_'+k]+fs] for k in 'AB']
    gain=db(rms(a))-db(rms(b))
    matched=b*10**(gain/20)
    ma,mb,mc=map(metrics,[a,b,matched])
    delta=lambda q:{k:q[k]-ma[k] for k in ma.keys()&q.keys()}
    save(name,dict(A=ma,B=mb,compensation_db=gain,delta=delta(mb),matched_delta=delta(mc)))
    if export:
        for label,y in [('A',a),('B',b),('B_matched',matched)]:sf.write(root/f'{name}_{label}.wav',y,fs,subtype='FLOAT')
        fig,ax=plt.subplots(2,1,figsize=(8,6),layout='constrained')
        for label,y in [('A',a),('B',b)]:
            ax[0].plot(np.arange(100)*10,[db(rms(z)) for z in np.split(y,100)],label=label)
        ax[0].set(xlabel='Tempo (ms)',ylabel='RMS (dBFS)')
        for prefix in ['LR','M','S']:
            ax[1].semilogx(bands[:-1],[delta(mb).get(f'{prefix}_{j}',np.nan) for j in bands[:-1]],'o-',label=prefix)
        ax[1].set(xlabel='Limite inferiore banda (Hz)',ylabel='B − A (dB)')
        for p in ax:p.legend()
        fig.suptitle(name+' · filmato, stato incerto')
        fig.savefig(root/(name+'.png'))
        plt.close(fig)

def read(name):
    with (root/(name+'.csv')).open(encoding='utf8') as f:return list(csv.DictReader(f))

def report():
    rows=read('timeline')
    events=load('events')
    cycles=load('cycles')
    session=load('session')
    d=load('stimuli')['results']
    fig,ax=plt.subplots(3,1,figsize=(9,8),layout='constrained')
    ax[0].scatter([i['t'] for i in cycles],[i['seconds'] for i in cycles],s=7)
    ax[0].set(xlabel='Filmato (s)',ylabel='Ritardo candidato (s)')
    for key in ['eq','hpf','transformer']:
        ax[1].semilogx(bands[:-1],[d['sweep/'+key]['LR_'+str(i)]-d['sweep/flat']['LR_'+str(i)] for i in bands[:-1]],'o-',label=key)
    ax[1].set(xlabel='Limite inferiore banda (Hz)',ylabel='VST sweep Δ (dB)')
    ax[1].legend()
    ax[2].plot(np.arange(100)*10,np.subtract(d['burst/hf']['envelope_db'],d['burst/flat']['envelope_db']))
    ax[2].set(xlabel='Tempo (ms)',ylabel='VST HF Δ RMS (dB)')
    fig.savefig(root/'overview.png')
    plt.close(fig)
    examples=''
    states={r['id']:r for r in rows}
    for p in events:
        r=load(p['id'])
        angles=', '.join(f"{k} {states[p['A']][k]}° → {states[p['B']][k]}°" for k in p['parameter'].split(';') if k!='?')
        examples+=f"\n|{p['id']}|{p['tA']:.3f}|{p['tB']:.3f}|{min(p['L'],p['R']):.3f}|{r['delta']['rms_db']:+.2f}|{r['delta']['crest_db']:+.2f}|{angles or '?'}|"
    cross='\n'.join(f"|{r['t']}|{float(r['sec']):.5f}|{float(r['median_corr']):.3f}|{r['offset_min']}…{r['offset_max']}|" for r in read('period_check') if r['sec'] in ('9.6','15.483871','15.609756'))
    text=f"""# SSL Fusion · confronto esplorativo

**Aggiornamento:** [analisi WAV con dry dichiarato e prove di livello](drive48/REPORT.md). Le conclusioni sotto riguardano la sola analisi automatica del video.

**Nessuna modifica DSP raccomandata.** Zero coppie causali, zero configurazioni hardware confermate, zero casi di verifica. Nessun WAV originale trovato, bypass globale e stato degli altri moduli incerti. I dati consentono confronti fra eventi del video e misure autonome del plugin. Una ricerca dei parametri su questi eventi confonderebbe la catena già registrata con la simulazione.

|Priorità|Intervento|Evidenza e rischio|
|---|---|---|
|1|Acquisire ingresso stereo, bypass globale ripetuto e livello nominale|Il trim cambia il punto di lavoro di Drive e compressore. Conservare scale e preset.|
|2|Verificare soglia e recupero HF con burst e crossover noti|Sul VST a 9 kHz, soglia −10, crossover 4 kHz, Δ RMS a 30 ms {d['burst/hf']['envelope_db'][3]-d['burst/flat']['envelope_db'][3]:.2f} dB. Controllare Engine.cpp:95–113 e 238, funzione reduction e conversione della soglia.|
|3|Riprendere Width e Space con Side anche sotto 200 Hz|Width +6 produce {d['MS/width']['side_db']-d['MS/flat']['side_db']:+.2f} dB sul Side a 1100 Hz; Space +6 produce {d['MS/space']['side_db']-d['MS/flat']['side_db']:+.2f} dB. src/dsp/Engine.cpp:151–152 filtra il Side prima del moltiplicatore.|
|4|Isolare HPF, EQ, Drive/Density e Transformer|Registrare almeno tre posizioni più repliche per controllo, trim comune, routing e LED documentati. Una modifica a src/Parameters.cpp:25–51 rischia di spostare le automazioni.|

## Filmato

H.264 1920×1080 24 fps, AAC stereo 44100 Hz; PTS iniziali zero. Dettagli e timebase in session.json. PCM float senza normalizzazione. **Un unico loop identico per tutto il video non è dimostrato.** L'autocorrelazione dell'inviluppo mostra picchi a 2,42 e 0,48 s. In {len(cycles)} finestre sovrapposte il segmento lungo quanto il ritardo coincide col successivo (correlazione positiva >0,90 su ciascun canale). Esempi a 12 s: 9,6 s; a 480 s: circa 15,484 s. Multipli, sottoperiodi e cambi di materiale restano possibili. Nessuna segmentazione musicale certa.

{len(rows)} intervalli candidati; lacune e azioni escluse. Le stime angolari sono ipotesi ottiche, senza incertezza calibrata. Nessuna semantica attribuita ai LED. {len(events)} confronti descrittivi da 1 s. Offset intero comune, nessun warping. Possibili parlato, tagli, code, deriva, AGC e ritardo audiovisivo. Nessuna verifica all'ascolto o stima affidabile della ripetibilità hardware.

{len(read('calibration'))} letture ottiche candidate. Ultima colonna: spostamenti apparenti oltre 18° fra mediane, soglia esplorativa. Il segno positivo indica rotazione oraria da ore 12. Una lettura mancante non implica immobilità. Il passaggio da un evento all'altro può includere altre regolazioni. Controllare i provini prima di attribuire significato ai valori.

|Evento|A s|B s|min corr.|Δ RMS dB|Δ crest dB|Spostamenti candidati|
|---|---:|---:|---:|---:|---:|---|{examples}

Δ positivo significa aumento in B. I JSON separano livelli preservati e compensazione RMS in uscita. Mancano ΔVST per questi eventi, residui, curve di calibrazione e WAV calibrati. Nessun fit, trim ottimizzato o test di regressione della calibrazione.

## Verifica incrociata del periodo

Otto finestre consecutive da un secondo per istante, ricerca locale da −12 a +13 campioni. A 286 s il ritardo 15,60976 s funziona, a 480 s funziona 15,48387 s. Il periodo fisso 9,6 s non spiega entrambi. Gli offset a bordo ricerca sono inconcludenti.

|Inizio s|Periodo s|Mediana min(L,R)|Scarto campioni|
|---:|---:|---:|---:|
{cross}

## Banco

Con sinusoide a 997 Hz e picco −6 dBFS, spostare Density da 0,2 a 0,8 aumenta RMS di {d['-6/d4_0.8']['rms_db']-d['-6/d4_0.2']['rms_db']:+.2f} dB a Drive 4 e lo varia di {d['-6/d10_0.8']['rms_db']-d['-6/d10_0.2']['rms_db']:+.2f} dB a Drive 10. Questa interazione rende rischiosa una correzione comune; nessuna prova di difetto hardware o software.

Fusioclone {session['version']} · `{session['binary']}` · SHA256 `{session['sha256']}` · Git `{session['commit']}`. Provenienza esatta della build rispetto alle modifiche locali non certificata. Pedalboard, stereo 44,1 kHz, 512 campioni, HQ 4×. 77 combinazioni sintetiche, istanza nuova, due secondi di preroll. Impulso a trim zero e test di ripetibilità: qa.json (latenza osservata all'uscita host, possibile compensazione). CTest Release 4/4 e tests/VstAudio.py superati nella sessione iniziale. Costi e token AI non disponibili; deleghe fallite, analisi locale.

![Periodi e prove sintetiche](overview.png)
"""
    (root/'REPORT.md').write_text(text,encoding='utf8')

def verify_periods(x):
    results=[]
    for t in (12,286,480,920):
        for sec in (.48,1.935484,1.95122,7.7419355,9.6,15.483871,15.609756):
            lag=round(fs*sec)
            shifts=[]
            quality=[]
            for j in range(8):
                start=(t+j)*fs
                i,r=locate(x[start:start+fs],x[start+lag-12:start+lag+fs+13])
                shifts.append(i-12)
                quality.append(min(r))
            results.append(dict(t=t,lag=lag,sec=sec,min_corr=min(quality),median_corr=np.median(quality),
                                max_corr=max(quality),offset_min=min(shifts),offset_max=max(shifts)))
    table('period_check',results)

def main():
    if opt.report:return report()
    if opt.pair:
        p=next((p for p in load('events') if p['id']==opt.pair),None)
        if not p:sys.exit('ID assente in pairs.csv')
        measure(p,source(),True)
        return report()
    if (root/'session.json').exists():
        meta=load('session')
        if meta['video']!=sha(video) or sha(session_binary(meta))!=meta['sha256']:
            sys.exit('Input cambiato: scegliere un nuovo --run')
    if not (root/'synthetic.json').exists():selftest()
    if not (root/'cycles.json').exists():loops(source())
    if not (root/'period_check.csv').exists():verify_periods(source())
    if opt.audio:return
    if not (root/'stimuli.json').exists():bench()
    if not (root/'events.json').exists():
        frames=root/'frames'
        frames.mkdir(exist_ok=True)
        if not (root/'scan.done').exists():
            panel.scan(frames,video)
            (root/'scan.done').touch()
        rows=panel.timeline(root)
        if not rows:sys.exit('Pannello non localizzato')
        table('timeline',rows)
        table('actions',[dict(start=a['end'],end=b['start'],state='azione o perdita tracking') for a,b in zip(rows,rows[1:])],['start','end','state'])
        table('calibration',[dict(section=next(z for z,(a,b) in panel.zones.items() if a<=panel.knobs[k][0]<b),parameter=k,time=r['pts'],hardware=r[k],uncertainty=str(json.loads(r['spread'])[k])+' min/max osservati',unit='gradi da verticale',
              confidence='contrasto locale senza verifica',validation='sospesa') for r in rows for k in panel.knobs if r[k]!='?'],
              'section parameter time hardware uncertainty initial recommended range before after unit confidence validation'.split())
        candidates(rows,source())
    x=source()
    for i,p in enumerate(load('events')):
        if not (root/(p['id']+'.json')).exists():measure(p,x,i<5)
    report()

if __name__=='__main__':
    manual=opt.pair in ('V','inizio','quarto')
    if not manual:main()
    if not opt.audio and (manual or not opt.pair) and Path('references/soundReference.wav').exists():
        import drive,check48
        drive.main()
        if not opt.report:
            drive.r.root=root
            check48.check()
