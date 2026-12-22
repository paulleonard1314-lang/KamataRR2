"""Nothing that was set by hand may change: compares a pack with the one it was made from."""
import sys
import numpy as np,kmc,refine,view,cv2
def tris(p,sel=None):
    v=p['v'].tobytes();out={}
    for n,(f,c,t,kd) in enumerate(p['r']):
        out[n]=sorted(b''.join(sorted(v[i*32:i*32+32] for i in p['i'][x:x+3])) for x in range(f,f+c,3))
    return out
def check(a,b):
    e=[]
    if a['anch']!=b['anch'] or a['ext']!=b['ext'] or a['hinges']!=b['hinges'] or a['base']!=b['base']:e.append('header')
    for n,(x,y) in enumerate(zip(a['pics'],b['pics'])):
        if x[0].shape==y[0].shape:
            if x[0].tobytes()!=y[0].tobytes() or (x[1] is not None and x[1].tobytes()!=y[1].tobytes()):e.append(f'pic {n}')
            continue
        d=cv2.resize(x[0],None,fx=2,fy=2,interpolation=1).astype(int)
        if np.abs(d[...,3]-y[0][...,3]).max()>1:e.append(f'pic {n} alpha')
        k=cv2.resize((x[0][...,3]<250).astype('u1'),None,fx=2,fy=2,interpolation=0)>0
        if k.any() and np.abs(d-y[0])[k].max()>1:e.append(f'pic {n} colour at cut-outs')
        back=cv2.resize(y[0][...,:3].astype('f4'),x[0].shape[1::-1],interpolation=cv2.INTER_AREA)
        dif=np.abs(back-x[0][...,:3])[cv2.dilate((x[0][...,3]<250).astype('u1'),np.ones((9,9)))==0]
        if dif.size and np.percentile(dif,99.5)>14:e.append(f'pic {n} colour {np.percentile(dif,99.5):.1f}')
    if [(p['ws'],p['kind'],p['index']) for p in a['parts']]!=[(p['ws'],p['kind'],p['index']) for p in b['parts']]:e.append('parts')
    for p,q in zip(a['parts'],b['parts']):
        name=(p['ws'],p['index'])
        if [r[2:] for r in p['r']]!=[r[2:] for r in q['r']]:e.append(f'{name} ranges')
        if (p['ws'],p['index'])!=(0,0) and not(p['ws'] and p['index']<8):
            if p['v'].tobytes()!=q['v'].tobytes() or p['i'].tobytes()!=q['i'].tobytes():e.append(f'{name} changed')
    s=refine.Shell(a,a['parts'][0],[]);t0=tris(a['parts'][0]);t1=tris(b['parts'][0]);special=len(a['pics'])-1;np_=0
    for n,(f,c,t,kd) in enumerate(a['parts'][0]['r']):
        if kd in(4,5,8,3) or t==special:
            np_+=1
            if t0[n]!=t1[n]:e.append(f'shell range {n} kind {kd}')
    pinned=[(c,n) for c,n,p in s.tris if p]
    have={n:set(x) for n,x in t1.items()}
    miss=sum(b''.join(sorted(r.astype('<f4').tobytes() for r in c)) not in have[n] for c,n in pinned)
    if miss:e.append(f'{miss} pinned triangles changed')
    return e,len(pinned)
def cover(a,b):
    """holes: the car's outline and what shows of the lamps, from 14 sides. returns worst share"""
    out=[]
    import copy
    def one(k,yaw,pit,special):
        j=dict(k,parts=[dict(p) for p in k['parts']],pics=[[np.zeros_like(p[0]),None,p[2]] for p in k['pics']])
        for i,p in enumerate(j['pics']):
            p[0][...,3]=k['pics'][i][0][...,3]
            if i==len(j['pics'])-1:p[0][...,1]=255
            else:p[0][...,0]=255
        # flat colours: emissive kind for all but glass
        for p in j['parts']:p['r']=[(f,c,t,1 if kd!=3 else 3) for f,c,t,kd in p['r']]
        return view.rend(j,yaw,pit,dist=110,W=480,H=270,ss=2,mode=0,bg=0.,f=1.9,paint=(0,0,0))
    for yaw in range(0,360,45):
        for pit in(4,28):
            x,y=(one(k,yaw,pit,1).astype(int) for k in(a,b))
            lx,ly=(z[...,1]>90)&(z[...,1]>z[...,0]) if 0 else (x[...,1]>60),(y[...,1]>60)
            sx,sy=x.sum(2)>40,y.sum(2)>40
            inner=cv2.erode(sx.astype('u1'),np.ones((5,5)))>0
            holes=int((inner&~sy).sum()); lost=int((cv2.erode(lx.astype('u1'),np.ones((3,3)))>0)[~ly].sum())
            out.append((holes,lost,yaw,pit))
    return max(o[0] for o in out),max(o[1] for o in out),max(out,key=lambda o:o[0]+o[1])
if __name__=='__main__':
    a,b=(kmc.read(f) for f in sys.argv[1:3]);wrong,pinned=check(a,b);holes,lost,where=cover(a,b)
    print(f'{pinned} pinned triangles, holes {holes}, lamp pixels lost {lost}',*wrong,sep='\n')
    sys.exit(bool(wrong or holes or lost))
