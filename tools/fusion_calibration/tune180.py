"""Fit locale, tempo WAV; solo porzioni comuni ai due file."""
import replay as p
import numpy as np
import csv

r,fs=p.r,p.fs
out=p.out.parent/'tune180'
out.mkdir(exist_ok=True)
r.root=out
a,sr=r.sf.read(p.dry,dtype='float32')
y,sr2=r.sf.read(p.ref,frames=180*48000,dtype='float32')
assert sr==fs and sr2==48000 and len(y)==8640000
y=r.s.resample_poly(y,147,160,axis=0)
start,c=r.locate(a[:3*fs],y[:5*fs])
assert min(c)>.99
starts=[start+423360*j for j in range(19)]
def db(x):return float(r.db(r.rms(x)))
def level(j):
    sl=slice(fs,4*fs)
    return db(y[starts[j]:][sl])-db(a[sl])
source=level(15)
trim=level(0)-source
x=a*10**(source/20)
print('input/output, bypass check',source,trim,level(18)-source,flush=True)
timeline=r.root.parent/'demo'/'timeline.csv'
with timeline.open() as f:
    states=[q for q in csv.DictReader(f) if float(q['start'])<180]

def features(z):
    freq,ps=r.s.welch(z.mean(1),fs,nperseg=4096,noverlap=2048)
    bands=[30,100,300,1500,5000,10000,16000]
    return np.array([db(z),20*np.log10(abs(z).max())-db(z)]+[
        10*np.log10(max(1e-14,ps[(freq>=l)&(freq<h)].sum()*fs/4096))-db(z)
        for l,h in zip(bands,bands[1:])])

base=dict(output_trim_db=round(trim,1),vintage_drive_in=True,drive=5,density=.59,
          drive_makeup_db=3.8,violet_eq_in=True,low_frequency='50 Hz',low_gain_db=4.5,
          high_frequency='20 kHz',high_gain_db=3.5,analog_noise=False)
hf=dict(hf_compressor_in=True,threshold_db=3,x_over_khz=5)
image=dict(stereo_image_in=True,width=1,space_db=4)
renders=0
def render(params,block=512):
    global renders
    renders+=1
    p.events={0:params}
    return p.stream(x,params.get('drive_makeup_db',0),block)[0]

def windows(z):
    return np.stack([features(z[i:i+35280]) for i in range(4410,5*fs,fs)])
targets=[windows(y[i:i+len(x)]) for i in starts]
def score(err):
    return float(np.mean(np.minimum(abs(err),6)@np.array([.35,.15,.1,.08,.08,.08,.08,.08])))

# Ciclo 8: Violet. Ciclo 12: HF + Image quasi mono. Nessun fit su 13–14.
history=[]
def search(params,j,grid):
    def trial(q):
        v=score(windows(render(q))-targets[j])
        history.append(dict(cycle=j,loss=v,params=q))
        return v
    best=trial(params)
    for k,values in grid.items():
        for value in values:
            q=params|{k:value}
            e=trial(q)
            if e<best:params,best=q,e
    print(j,round(best,3),params,flush=True)
    return params

fit=search(base,8,dict(drive=[2,4,6,8],density=[.35,.5,.75],
                       drive_makeup_db=[2,3,4,5],low_frequency=['30 Hz','70 Hz','90 Hz'],
                       low_gain_db=[3,5,6,7,8],high_frequency=['8 kHz','12 kHz','16 kHz'],
                       high_gain_db=[0,2,4,6,8]))
def fine(q,keys):
    return {k:[round(q[k]+d,2) for d in [-.5,-.2,.2,.5]] for k in keys}
fit=search(fit,8,fine(fit,['drive','low_gain_db','high_gain_db','drive_makeup_db']))
comp=search(fit|hf|image,12,dict(threshold_db=[-10,-6,-3,0,6,10],x_over_khz=[3,4,6,8,12,16]))
comp=search(comp,12,fine(comp,['threshold_db']) if abs(comp['threshold_db'])<10 else {})
r.save('passes',history)
events=p.inferred|{0:dict(output_trim_db=round(trim,1),analog_noise=False),
 7:dict(vintage_drive_in=True,drive=6.5,density=.5),15:dict(drive=8.5,density=.75),
 19:dict(vintage_drive_in=False),21:dict(vintage_drive_in=True,drive=4.2,density=.6),
 29:dict(density=.4),37:dict(drive=5,density=.59),
 39:dict(violet_eq_in=True,low_frequency='30 Hz',high_frequency='8 kHz',high_gain_db=0),
 41:dict(low_gain_db=-9),44:dict(low_gain_db=8),46:dict(low_gain_db=-9),48:dict(low_gain_db=6),
 51:dict(low_frequency='70 Hz'),52:dict(low_frequency='90 Hz'),59:dict(low_frequency='50 Hz',low_gain_db=4.5),
 64:dict(high_gain_db=9),65:dict(high_gain_db=-9),67:dict(high_gain_db=3.5,high_frequency='12 kHz'),
 77:base,87:dict(vintage_drive_in=False,violet_eq_in=False),89:dict(vintage_drive_in=True,violet_eq_in=True),
 91:hf,117:image,121:dict(space_db=0,width=0),125:dict(space_db=-12,width=-6),129:image,
 133.5:dict(transformer_in=True),135.7:dict(transformer_in=False),137:dict(transformer_in=True),
 138:dict(drive=4,density=.5),140.5:dict(transformer_in=False),141.5:dict(transformer_in=True),
 144.5:dict(bypass='Red (True)'),149.5:dict(bypass='Off'),
 155:dict(low_frequency='70 Hz',high_frequency='12 kHz',high_gain_db=-9,threshold_db=-6,x_over_khz=3.5),
 160:dict(drive=9.5,density=.8,space_db=-5,width=4),165:dict(input_trim_db=6),168:dict(output_trim_db=-7),
 173:dict(bypass='Red (True)'),178:dict(bypass='Off')}
tuned=events|{77:fit,91:{k:comp[k] for k in hf}}
signals={}
for label,seq,block in [('before',events,512),('after',tuned,512),('check',tuned,128)]:
    p.events=seq
    signals[label]=[]
    for i in starts:
        # Local time, preserve all events up to the segment.
        p.events={t-i/fs:q for t,q in seq.items()}
        signals[label].append(rendered:=p.stream(x,3.8,block)[0])
        renders+=1
    r.sf.write(out/(label+'.wav'),np.vstack(signals[label]),fs,subtype='FLOAT')
    r.save(label,seq)
refs=[y[i:i+len(x)] for i in starts]
r.sf.write(out/'ref.wav',np.vstack(refs),fs,subtype='FLOAT')
rows=[]
for j,i in enumerate(starts):
    for k in range(5):
        t=i/fs+k+.1
        sl=slice(k*fs+4410,k*fs+39690)
        v=refs[j][sl]
        lag=r.s.correlate(v.mean(1),x[sl].mean(1),method='fft').argmax()-len(v)+1
        row=dict(cycle=j,time=t,clip_start=j*len(x)/fs+k+.1,
                 id=next((q['id'] for q in states if float(q['start'])<=t and t+.8<=float(q['end'])),'-'),
                 lag=int(lag),corr=min(map(r.corr,x[sl].T,v.T)),ref_db=db(v),
                 block_db=db(signals['check'][j][sl])-db(signals['after'][j][sl]))
        for label in ('before','after'):
            err=features(signals[label][j][sl])-targets[j][k]
            row[label]=score(err)
            row.update(zip([label+'_'+b for b in 'level crest 30 100 300 1500 5000 10000'.split()],err))
        rows.append(row)
r.table('results',rows,list(rows[0]))
r.save('meta',dict(sha=r.sha(p.binary),offset=start,source=source,trim=trim,renders=renders))
for j in range(19):
    print(j,*[round(float(np.mean([abs(v[key]) for v in rows if v['cycle']==j])),3)
              for key in ['before','after','before_level','after_level','block_db']])
