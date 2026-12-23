"""A plain software picture of a pack, to compare two of them without the game. Needs ras.so: g++ -O2 -shared -fPIC -o ras.so ras.cpp"""
import os,sys
import kmc,ctypes,numpy as np,cv2
L=ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)),'ras.so'))
class D(ctypes.Structure):_fields_=[(n,ctypes.c_int) for n in('first','count','tex','kind','w','h')]+[('rgba',ctypes.c_void_p),('mask',ctypes.c_void_p)]
def soup(k,lod=0):
    """list of (V,I,ranges) in draw order"""
    P={(p['ws'],p['index']):p for p in k['parts']};a=np.array(k['anch']).reshape(4,3)*16
    b=[0,1] if lod==0 else ([2,3] if lod==2 else [4])
    dr=[]
    if lod<4: dr.append((P[(0,b[1])],None,lambda K:K!=3))
    for i in range(4):
        if (1,i+(0 if lod==0 else 8)) in P: dr.append((P[(1,i+(0 if lod==0 else 8))],a[i],lambda K:True))
    dr.append((P[(0,b[0])],None,lambda K:True))
    if lod<4: dr.append((P[(0,b[1])],None,lambda K:K==3))
    return dr
def rend(k,yaw=35,pitch=12,dist=95,tgt=(0,-8,20),W=900,H=520,f=1.55,paint=(.75,.05,.04),mode=0,ss=2,lod=0,bg=.42,zoom=1):
    Vs=[];Is=[];ds=[];vo=io=0
    for p,off,sel in soup(k,lod):
        v=p['v'].copy()
        if off is not None:v['p']+=off.astype('f4')
        Vs.append(v);Is.append(p['i']+vo)
        for r in p['r']:
            if not sel(r[3]):continue
            d=D(r[0]+io,r[1],r[2],r[3],0,0,None,None)
            if r[2]>=0:
                a,m,_=k['pics'][r[2]];d.w,d.h=a.shape[1],a.shape[0];d.rgba=a.ctypes.data;d.mask=m.ctypes.data if m is not None else None
            ds.append(d)
        vo+=len(v);io+=len(p['i'])
    V=np.concatenate(Vs);I=np.concatenate(Is).astype('<u4')
    y,q=np.radians(yaw),np.radians(pitch)
    fw=-np.array([np.sin(y)*np.cos(q),-np.sin(q),np.cos(y)*np.cos(q)]);eye=np.array(tgt)-fw*dist
    rt=np.cross(fw,[0,-1,0]);rt/=np.linalg.norm(rt);dn=np.cross(fw,rt)
    if dn[1]<0:dn=-dn
    M=np.zeros((3,4),'f4')
    for i,x in enumerate((rt,dn,fw)):M[i,:3]=x;M[i,3]=-x@eye
    w,h=W*ss,H*ss;c=np.full((h,w,3),bg,'f4');arr=(D*len(ds))(*ds);pt=np.array(paint,'f4');M=np.ascontiguousarray(M)
    L.render(V.ctypes.data_as(ctypes.c_void_p),I.ctypes.data_as(ctypes.c_void_p),arr,len(ds),M.ctypes.data_as(ctypes.c_void_p),ctypes.c_float(f*h*zoom/1.),w,h,pt.ctypes.data_as(ctypes.c_void_p),mode,c.ctypes.data_as(ctypes.c_void_p))
    c=cv2.resize(np.clip(c,0,1),(W,H),interpolation=cv2.INTER_AREA);return (c*255).astype('u1')
def save(f,im):cv2.imwrite(f,im[...,::-1])
if __name__=='__main__':
    packs=[kmc.read(f) for f in sys.argv[2:]]
    save(sys.argv[1],np.vstack([np.hstack([rend(k,yaw,W=760,H=460) for k in packs]) for yaw in (35,215)]))
