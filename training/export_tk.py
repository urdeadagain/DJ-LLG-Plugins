import sys,torch,numpy as np,json,math,time
import os,transkun;TK=os.path.dirname(transkun.__file__)
import moduleconf
import transkun.ModelTransformer as MT
conf=MT.Config()
for k,v in json.load(open(TK+'/pretrained/2.0.conf'))['Model']['config'].items():setattr(conf,k,v)
m=MT.TransKun(conf=conf);ck=torch.load(TK+'/pretrained/2.0.pt',map_location='cpu',weights_only=False)
print(m.load_state_dict(ck.get('best_state_dict',ck.get('state_dict')),strict=False));m.eval();m.backbone.useGradientCheckpoint=False;torch.set_grad_enabled(False)
T=691
class A(torch.nn.Module):
    def __init__(s):super().__init__();s.b=m.backbone;s.s=m.scorer;s.register_buffer('i',torch.tensor(m.targetMIDIPitch))
    def forward(s,x):
        c=s.b(x,s.i);q,k,d=s.s.map(c[0]).split([256,256,1],-1);S=torch.matmul(q/16.0,k.transpose(-1,-2))
        t=torch.arange(T).float();S=S*(t[:,None]-t[None]).abs();return S,d[...,0],c[0]
class B(torch.nn.Module):
    def __init__(s):super().__init__();s.v=m.velocityPredictor;s.o=m.refinedOFPredictor
    def forward(s,x):return s.v(x),s.o(x)
assert m.scorer.map[0].out_features==513
x=torch.randn(1,T,229,6)
S,d,c=A().eval()(x);S0,_=m.scorer(m.backbone(x,torch.tensor(m.targetMIDIPitch)));r=S0[:,:,0].permute(2,0,1);print('match ref',(r-(S+torch.diag_embed(d))).abs().max(),r.abs().max())
torch.onnx.export(A().eval(),(x,),'models/piano_net.onnx',input_names=['x'],output_names=['S','diag','ctx'],opset_version=18,dynamo=False)
torch.onnx.export(B().eval(),(torch.randn(3,768),),'models/piano_heads.onnx',input_names=['x'],output_names=['vel','of'],dynamic_axes={'x':{0:'n'},'vel':{0:'n'},'of':{0:'n'}},opset_version=18,dynamo=False)
f=m.framewiseFeatureExtractor;w=torch.cat([f.spectrogramExtractor.win[None],f.spectrogramExtractor.winGen.get().t()]).numpy().astype('<f4');mel=f.freq2mels.numpy().astype('<f4');print(w.shape,mel.shape)
open('models/piano_front.bin','wb').write(w.tobytes()+mel.tobytes())
import onnxruntime as o
t=time.time();s=o.InferenceSession('models/piano_net.onnx');R=s.run(None,{'x':x.numpy()});print('onnx err',abs(R[0]-S.numpy()).max(),abs(R[2]-c.numpy()).max(),'sec',time.time()-t)
