import cv2 as c, numpy as np, av, hashlib, json

# Coordinate sulla fotografia frontale del progetto, ridotta a 1770 px
zones=dict(trim=(110,268),HPF=(268,381),Drive=(381,582),EQ=(582,867),
           HF=(867,1070),Image=(1070,1270),Output=(1270,1390),Transformer_meter_bypass=(1390,1640))

def scan(root,video):
    c.setNumThreads(3)
    sift=c.SIFT_create(contrastThreshold=.022)
    ref=c.resize(c.imread('references/SSL Fusion front.jpg',0),(1770,1180))[440:730]
    k,d=sift.detectAndCompute(ref,None)
    matcher=c.FlannBasedMatcher(dict(algorithm=1,trees=4),dict(checks=40))
    matcher.add([d])
    matcher.train()
    stream=av.open(str(video))
    stream.streams.video[0].thread_type='AUTO'
    due=0
    for frame in stream.decode(video=0):
        if frame.time<due: continue
        out=root/f'{int(due*2):05}.npz'
        due+=.5
        if out.exists(): continue
        x=frame.to_ndarray(format='bgr24')[300:850]
        l,b=sift.detectAndCompute(c.cvtColor(x,c.COLOR_BGR2GRAY),None)
        m=[] if b is None else [i for i,j in matcher.knnMatch(b,k=2) if i.distance<.77*j.distance]
        y=np.zeros((1,1,3),np.uint8)
        if len(m)>=9:
            a=np.float32([l[i.queryIdx].pt for i in m])
            z=np.float32([k[i.trainIdx].pt for i in m])
            h,s=c.findHomography(z,a,c.RANSAC,4)
            if h is not None and s.sum()>=8 and np.ptp(z[s.ravel()>0,0])>650:
                corners=c.perspectiveTransform(np.float32([[[200,130],[1550,130]]]),h)[0]
                if 1050<np.diff(corners[:,0])[0]<1940:
                    y=c.warpPerspective(x,h,(1770,290),flags=c.INTER_LINEAR|c.WARP_INVERSE_MAP)
        np.savez(out,t=frame.time,img=c.imencode('.jpg',y,[1,95])[1])

# Centri sulla mediana dei pannelli rettificati: la faccia sporge dal piano.
knobs=dict(input=(187,142,31),HPF=(322,141,22),Drive=(434,139,21),Density=(529,139,22),
           LF1=(641,187,20),LF2=(676,82,20),HF1=(774,82,23),HF2=(809,187,21),
           Threshold=(922,139,21),Xover=(1016,140,22),Space=(1127,139,21),
           Width=(1221,138,22),output=(1327,139,30))

def estimate(gray,x,y,r):
    spot=gray[y-50:y+50,x-50:x+50]
    circles=c.HoughCircles(spot,c.HOUGH_GRADIENT,1,18,param1=110,param2=16,minRadius=r-4,maxRadius=r+4)
    if circles is None:return '?'
    dx,dy,r=circles[0,0]
    if np.hypot(dx-50,dy-50)>15:return '?'
    x+=dx-50
    y+=dy-50
    a=np.deg2rad(np.arange(-155,156))
    rad=np.linspace(.32*r,.85*r,14)[:,None]
    profile=gray[np.rint(y-rad*np.cos(a)).astype(int),np.rint(x+rad*np.sin(a)).astype(int)].astype(float)
    score=np.median(profile-(np.roll(profile,18,1)+np.roll(profile,-18,1))/2,0)
    i=score.argmax()
    if score[i]<38 or score[i]-max(score[abs(np.arange(len(a))-i)>22])<10:return '?'
    return int(i-155)

def covered(img):
    hsv=c.cvtColor(img,c.COLOR_BGR2HSV)
    skin=c.inRange(hsv,(0,48,55),(24,255,255))
    return {z for z,(a,b) in zones.items()
            if c.connectedComponentsWithStats(skin[35:245,a:b])[2][1:,4].max(initial=0)>2000}

def timeline(root):
    cache=root/'interpretations.json'
    readings=json.loads(cache.read_text()) if cache.exists() else {}
    stable=[]
    prev=None
    valid=0
    for path in sorted((root/'frames').glob('*.npz')):
        with np.load(path) as f:
            t=float(f['t'])
            img=c.imdecode(f['img'],1)
        if img.shape[0]<290:
            prev=None
            continue
        valid+=1
        roi=img[45:235,140:1640]
        small=c.resize(c.cvtColor(roi,c.COLOR_BGR2GRAY),(375,48),interpolation=c.INTER_AREA)
        if prev is not None:
            diff=c.absdiff(small,prev)
            if diff.mean()<7 and (diff>32).mean()<.04:
                if stable and t-stable[-1][1]<.65 and c.absdiff(small,stable[-1][3]).mean()<8:
                    stable[-1][1]=t
                    stable[-1][4].append(path)
                else:stable.append([t-.5,t,path,small,[path]])
        prev=small
    print('registrati',valid,'gruppi',len(stable))
    rows=[]
    visible={}
    for start,end,path,_,paths in stable:
        if end-start<1:continue
        with np.load(path) as f:
            img=c.imdecode(f['img'],1)
            stamp=float(f['t'])
        gray=c.cvtColor(img,c.COLOR_BGR2GRAY)
        keys=[]
        hidden=covered(img)
        for i in np.unique(np.linspace(0,len(paths)-1,min(5,len(paths))).astype(int)):
            with np.load(paths[i]) as f:
                pic=c.imdecode(f['img'],1)
            key=hashlib.sha256(pic.tobytes()).hexdigest()
            keys.append(key)
            if key not in readings:
                mono=c.cvtColor(pic,c.COLOR_BGR2GRAY)
                blocked=covered(pic)
                readings[key]={name:('?' if any(zones[z][0]<=xyz[0]<zones[z][1] for z in blocked)
                                     else estimate(mono,*xyz)) for name,xyz in knobs.items()}
        tmp=cache.with_suffix('.tmp')
        tmp.write_text(json.dumps(readings,indent=2))
        tmp.replace(cache)
        angles={}
        spread={}
        for name in knobs:
            values=[readings[k][name] for k in keys if readings[k][name]!='?']
            ok=len(values)>=2 and np.ptp(values)<=18
            angles[name]=float(np.median(values)) if ok else '?'
            if ok:spread[name]=[min(values),max(values)]
        files=[]
        changes=[]
        for zone,(a,b) in zones.items():
            if zone in hidden:continue
            earlier=visible.get(zone)
            visible[zone]=(stamp,img,gray)
            if earlier:
                last,prior,old=earlier
                diff=c.absdiff(gray[45:235,a:b],old[45:235,a:b])
                if c.blur(diff,(20,20)).max()<32:continue
                changes.append(zone)
            for when,pic in [(last,prior),(stamp,img)] if earlier else [(stamp,img)]:
                file=f'{when:.3f}_{zone}.png'
                crop=pic[35:245,a:b].copy()
                c.putText(crop,f'{when:.2f}s',(2,16),0,.41,(0,220,255))
                c.imwrite(str(root/file),crop)
                files.append(file)
        rows.append(dict(id=f'S{len(rows):03}',start=start,end=end,frame=path.name,pts=stamp,
                         hash=';'.join(keys),changes=';'.join(changes),crops=';'.join(files),**angles,spread=json.dumps(spread),
                         bypass='?',sections='?',transformer='?',routing='?',confidence='bassa; gradi candidati',
                         contamination='possibile mano: '+','.join(sorted(hidden)),eligible='solo descrittivo'))
    return rows

if __name__=='__main__':
    from pathlib import Path
    root=Path('build/fusion/demo/frames')
    root.mkdir(exist_ok=True,parents=True)
    scan(root,Path('references/videoreference.mp4'))
