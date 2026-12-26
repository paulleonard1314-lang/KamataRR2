"""Reads and writes car.kmc (KMC6/KMC7, src/assets/mod_car.cpp); an untouched pack comes back byte for byte."""
import struct,numpy as np
VT=np.dtype([('p','<f4',3),('n','<f4',3),('uv','<f4',2)])
def read(f):
    b=open(f,'rb').read();o=[4]
    def g(fmt):
        s=struct.calcsize('<'+fmt);v=struct.unpack_from('<'+fmt,b,o[0]);o[0]+=s;return v
    k={'magic':b[:4],'base':g('I')[0],'anch':g('12f'),'ext':g('4f')}
    n=g('I')[0];k['hinges']=[g('I3ff'+('f' if b[:4]==b'KMC7' else '')) for _ in range(n)]
    k['pics']=[]
    for _ in range(g('I')[0]):
        w,h,fl=g('3I');a=np.frombuffer(b,np.uint8,w*h*4,o[0]).reshape(h,w,4).copy();o[0]+=w*h*4
        m=None
        if fl&1: m=np.frombuffer(b,np.uint8,w*h,o[0]).reshape(h,w).copy();o[0]+=(w*h+3)//4*4
        k['pics'].append([a,m,fl])
    k['parts']=[]
    for _ in range(g('I')[0]):
        ws,kd,ix,nv,ni,nr=g('BBHIII')
        v=np.frombuffer(b,VT,nv,o[0]).copy();o[0]+=nv*32
        i=np.frombuffer(b,'<u4',ni,o[0]).copy();o[0]+=ni*4
        r=[g('IIiI') for _ in range(nr)]
        k['parts'].append(dict(ws=ws,kind=kd,index=ix,v=v,i=i,r=r))
    assert o[0]==len(b),(o[0],len(b))
    return k
def write(k,f):
    o=[k['magic'],struct.pack('<I12f4fI',k['base'],*k['anch'],*k['ext'],len(k['hinges']))]
    for h in k['hinges']:o.append(struct.pack('<I%df'%(len(h)-1),*h))
    o.append(struct.pack('<I',len(k['pics'])))
    for a,m,fl in k['pics']:
        o+=[struct.pack('<3I',a.shape[1],a.shape[0],fl),a.tobytes()]
        if m is not None:
            t=m.tobytes();o.append(t+b'\0'*(-len(t)%4))
    o.append(struct.pack('<I',len(k['parts'])))
    for p in k['parts']:
        o+=[struct.pack('<BBHIII',p['ws'],p['kind'],p['index'],len(p['v']),len(p['i']),len(p['r'])),p['v'].tobytes(),p['i'].astype('<u4').tobytes()]
        for r in p['r']:o.append(struct.pack('<IIiI',*r))
    open(f,'wb').write(b''.join(o))
