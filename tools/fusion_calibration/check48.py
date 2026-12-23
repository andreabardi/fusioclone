import run as r
from drive import cases,rate,wav,feat
import numpy as np

def check():
    binary=r.session_binary(r.load('session'))
    r.root=r.root/'drive48'
    assert r.load('hash')[:2]==[r.sha(wav),r.sha(binary)]
    x,_=r.sf.read(wav,frames=215*rate,dtype='float32')
    dry=x[:187200]
    tests=[]
    for trim in [0,-6,6]:
        data={k:next(e for e in r.load(k) if e['trim']==trim) for k in cases}
        for key,e in data.items():
            if r.opt.pair and key!=r.opt.pair:continue
            gain=round(float(np.mean([-v['initial']['residual'][0] for k,v in data.items() if k!=key])),1)
            p=r.pedalboard.load_plugin(str(binary.resolve()))
            p.vintage_drive_in=True
            p.drive,p.density=cases[key][2:]
            p.input_trim_db=float(trim)
            p.output_trim_db=float(gain-trim)
            i=round(rate*e['A'])
            a=dry[i:i+24000]
            y=p(np.tile(dry.T,2),rate,buffer_size=512,reset=True).T[len(dry)+i:len(dry)+i+24000]
            diff=feat(y)-feat(a)-e['hardware']
            tests.append(dict(excluded=key,trim=trim,gain=gain,before=e['initial']['residual'][0],
                              after=diff[0],crest=diff[1],peak=r.db(abs(y).max())))
            if trim==0:
                r.sf.write(r.root/f'{key}_output.wav',y,rate,subtype='FLOAT')
    r.table('validation'+(r.opt.pair or ''),tests)
    if r.opt.pair:return
    states=[]
    notes={15:'3/4 Drive e Density',51:'70 Hz circa +5',52:'90 Hz in movimento',59:'30 Hz +3…6',64:'High max',65:'High min',67:'High 0, 12 kHz',83:'20 kHz? >3 dB',87.5:'Drive EQ off',89:'Drive EQ on',90:'HF on',94:'20 kHz +6…10?',97:'toggle EQ',114:'-2 dB 5 kHz? fuori selettore EQ',117.5:'Image +6/+3',121.5:'Image 0/0',127:'Image max',211:'foto, bypass acceso?'}
    for t,note in notes.items():
        i=round(t*rate)%460800
        b=x[round(t*rate):round(t*rate)+24000]
        a=dry[i:i+24000]
        row=dict(t=t,note=note,phase=i/rate,corr='',rms_db='',crest_db='',rho=r.corr(*b.T),status='fase fuori dry')
        if len(a)==len(b):
            row['corr']=min(map(r.corr,a.T,b.T))
            row['status']='correlazione insufficiente'
            if row['corr']>.85 and abs(b).max()<1:
                delta=feat(b)-feat(a)
                row.update(rms_db=delta[0],crest_db=delta[1],status='combinato indicativo')
        states.append(row)
    r.table('states',states)

if __name__=='__main__':check()
