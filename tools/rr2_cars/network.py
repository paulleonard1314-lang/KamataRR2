"""RealESRGAN_x4plus(_anime_6B).pth or realesr-general-x4v3.pth -> ONNX (input `in`, output `out`), with no torch: the weights are read out of the archive.

    python network.py <file.pth> <out.onnx> [<end.onnx>]

With a third file x4plus is written as two networks (in_pieces.py): the body, `in` to `seen`, and the end, `seen` to `out`.
"""
import pickle,zipfile,sys,collections,numpy as np,onnx
from onnx import helper as H,numpy_helper as N,TensorProto as T
def weights(path):
    z=zipfile.ZipFile(path);root=z.namelist()[0].split('/')[0]
    class U(pickle.Unpickler):
        def find_class(s,m,n):
            if n=='_rebuild_tensor_v2':return lambda st,off,size,stride,*a:np.lib.stride_tricks.as_strided(st[off:],size,[x*st.itemsize for x in stride]).copy()
            if n=='_rebuild_parameter':return lambda d,*a:d
            if n=='OrderedDict':return collections.OrderedDict
            if n.endswith('Storage'):return {'FloatStorage':np.float32,'HalfStorage':np.float16}[n]
            raise ValueError(m+n)
        def persistent_load(s,p):return np.frombuffer(z.read(root+'/data/'+p[2]),p[1])
    d=U(z.open(root+'/data.pkl')).load()
    return d.get('params_ema') or d['params']
def rrdb(path,out,end=None):
    w=weights(path);n=[];ini=[]
    def conv(x,name,o):
        for s in('weight','bias'):ini.append(N.from_array(w[name+'.'+s].astype('f4'),name+'.'+s))
        n.append(H.make_node('Conv',[x,name+'.weight',name+'.bias'],[o],pads=[1]*4));return o
    def lr(x):n.append(H.make_node('LeakyRelu',[x],[x+'l'],alpha=.2));return x+'l'
    def addm(a,b,o):n.append(H.make_node('Mul',[b,'k'],[o+'m']));n.append(H.make_node('Add',[a,o+'m'],[o]));return o
    ini.append(N.from_array(np.float32(.2),'k'));ini.append(N.from_array(np.array([1,1,2,2],'f4'),'s'))
    f=x=conv('in','conv_first','f0');B=1+max(int(k.split('.')[1]) for k in w if k.startswith('body.'))
    for b in range(B):
        x0=x
        for r in(1,2,3):
            c=[x];p=f'body.{b}.rdb{r}'
            for i in range(1,6):
                if i>1:n.append(H.make_node('Concat',c,[f'{p}c{i}'],axis=1));q=f'{p}c{i}'
                else:q=x
                y=conv(q,f'{p}.conv{i}',f'{p}o{i}')
                if i<5:c.append(lr(y))
            x=addm(x,y,p+'r')
        x=addm(x0,x,f'b{b}')
    n.append(H.make_node('Add',[f,conv(x,'conv_body','cb')],['seen']));x='seen';body,n=n,[]
    for u in(1,2):
        n.append(H.make_node('Resize',[x,'','s'],[f'u{u}'],mode='nearest',coordinate_transformation_mode='asymmetric',nearest_mode='floor'));x=lr(conv(f'u{u}',f'conv_up{u}',f'v{u}'))
    conv(lr(conv(x,'conv_hr','hr')),'conv_last','out')
    def save(nodes,first,channels,last,f):
        used={i for m in nodes for i in m.input}
        g=H.make_graph(nodes,'g',[H.make_tensor_value_info(first,T.FLOAT,[1,channels,'h','w'])],[H.make_tensor_value_info(last,T.FLOAT,None)],[i for i in ini if i.name in used])
        m=H.make_model(g,opset_imports=[H.make_opsetid('',17)]);m.ir_version=8;onnx.save(m,f)
    if end is None:save(body+n,'in',3,'out',out)
    else:save(body,'in',3,'seen',out);save(n,'seen',len(w['conv_first.bias']),'out',end)
def compact(path,out):
    w=weights(path);n=[];ini=[];x='in'
    for k in sorted({int(name.split('.')[1]) for name in w}):
        v=w[f'body.{k}.weight'].astype('f4')
        if v.ndim==4:
            ini+=[N.from_array(v,f'w{k}'),N.from_array(w[f'body.{k}.bias'].astype('f4'),f'b{k}')];n.append(H.make_node('Conv',[x,f'w{k}',f'b{k}'],[f'o{k}'],pads=[1]*4))
        else:ini.append(N.from_array(v.reshape(-1,1,1),f's{k}'));n.append(H.make_node('PRelu',[x,f's{k}'],[f'o{k}']))
        x=f'o{k}'
    ini.append(N.from_array(np.array([1,1,4,4],'f4'),'s'))
    n+=[H.make_node('DepthToSpace',[x],['d'],blocksize=4,mode='CRD'),H.make_node('Resize',['in','','s'],['u'],mode='nearest',coordinate_transformation_mode='asymmetric',nearest_mode='floor'),H.make_node('Add',['d','u'],['out'])]
    g=H.make_graph(n,'g',[H.make_tensor_value_info('in',T.FLOAT,[1,3,'h','w'])],[H.make_tensor_value_info('out',T.FLOAT,None)],ini)
    m=H.make_model(g,opset_imports=[H.make_opsetid('',17)]);m.ir_version=8;onnx.save(m,out)
if __name__=='__main__':(rrdb if 'conv_first.weight' in weights(sys.argv[1]) else compact)(*sys.argv[1:])
