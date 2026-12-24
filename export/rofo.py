
# RoFormer (BS / Mel-Band) riscritto per l'esportazione ONNX. Pesi dai checkpoint originali, STFT esclusa.
# spec [1,T,4*F] -> mask [stems,T,4*F]; indice = (freq*2 + canale)*2 + (0 reale, 1 immaginario)
import torch, torch.nn as nn, torch.nn.functional as F, math
from itertools import groupby

EMU=[False]
def mm(a,b):
    # EMU: matmul fp16 calcolato in fp32 e arrotondato a fp16 (la CPU non ha matmul fp16 veloci)
    return (a.float()@b.float()).to(a.dtype) if EMU[0] else a@b

def rms(x, g, dt):
    x = x.float()
    n = (x*x).sum(-1, keepdim=True).sqrt().clamp_min(1e-12)
    return (x / n * g).to(dt)

class Attn(nn.Module):
    def __init__(s, sd, p, dt, groups, rot):
        super().__init__()
        s.dt=dt; s.groups=groups
        g=sd[p+'norm.gamma'].float(); s.g=nn.Parameter(g*math.sqrt(g.numel()))
        w=sd[p+'to_qkv.weight'].float()                      # [3*8*64, dim]
        # coppie (pari,dispari) -> (prima meta', seconda meta'): stesso prodotto scalare, grafo piu' semplice
        perm=torch.cat([torch.arange(0,64,2),torch.arange(1,64,2)])
        w=w.view(3,8,64,-1).clone(); w[0]=w[0][:,perm]*0.125; w[1]=w[1][:,perm]
        s.w=nn.Parameter(w.reshape(1536,-1).t().to(dt).contiguous())
        s.gw=nn.Parameter(sd[p+'to_gates.weight'].float().t().to(dt).contiguous()); s.gb=nn.Parameter(sd[p+'to_gates.bias'].to(dt))
        s.ow=nn.Parameter(sd[p+'to_out.0.weight'].float().t().to(dt).contiguous())
    def forward(s, x, cs, n0, n1):
        x=rms(x,s.g,s.dt)
        q,k,v=mm(x,s.w).split(512,-1)
        f=lambda t:t.reshape(n0,n1,8,64).permute(0,2,1,3)
        q,k,v=f(q),f(k),f(v)
        c,sn=cs
        def r(t):
            a,b=t.split(32,-1); return torch.cat([a*c-b*sn,b*c+a*sn],-1)
        q,k=r(q),r(k).transpose(-1,-2)
        if s.groups>1:
            z=n0//s.groups + (n0%s.groups>0)
            z=[z]*(n0//z)+([n0%z] if n0%z else [])     # tagli espliciti: l'esportatore sbaglia l'ultimo se non e' intero
            o=torch.cat([mm(torch.softmax(mm(a,b),-1),d) for a,b,d in zip(q.split(z,0),k.split(z,0),v.split(z,0))],0)
        else: o=mm(torch.softmax(mm(q,k),-1),v)
        o=o*torch.sigmoid(mm(x,s.gw)+s.gb).permute(0,2,1).unsqueeze(-1)
        return mm(o.permute(0,2,1,3).reshape(n0,n1,512),s.ow)

class FF(nn.Module):
    def __init__(s, sd, p, dt):
        super().__init__(); s.dt=dt
        g=sd[p+'net.0.gamma'].float(); s.g=nn.Parameter(g*math.sqrt(g.numel()))
        s.w1=nn.Parameter(sd[p+'net.1.weight'].float().t().to(dt).contiguous()); s.b1=nn.Parameter(sd[p+'net.1.bias'].to(dt))
        s.w2=nn.Parameter(sd[p+'net.4.weight'].float().t().to(dt).contiguous()); s.b2=nn.Parameter(sd[p+'net.4.bias'].to(dt))
    def forward(s,x):
        return mm(F.gelu(mm(rms(x,s.g,s.dt),s.w1)+s.b1),s.w2)+s.b2

class Net(nn.Module):
    def __init__(s, sd, depth, stems, bands, freq_idx=None, bpf=None, dt=torch.float32, groups=1):
        super().__init__()
        s.dt=dt; s.nb=len(bands); s.stems=stems
        P=nn.ParameterList
        # bande contigue di uguale larghezza raccolte in un solo MatMul
        s.runs=[]; i=0
        for w,g in groupby(bands):
            n=len(list(g)); s.runs.append((i,n,4*w)); i+=n
        s.sizes=[n*w for _,n,w in s.runs]
        ga=lambda f:torch.stack(f)
        s.bg=P([nn.Parameter(ga([sd[f'band_split.to_features.{i+j}.0.gamma'].float() for j in range(n)]).unsqueeze(1)*math.sqrt(w)) for i,n,w in s.runs])
        s.bw=P([nn.Parameter(ga([sd[f'band_split.to_features.{i+j}.1.weight'].float().t() for j in range(n)]).to(dt)) for i,n,w in s.runs])
        s.bb=P([nn.Parameter(ga([sd[f'band_split.to_features.{i+j}.1.bias'].to(dt) for j in range(n)]).unsqueeze(1)) for i,n,w in s.runs])
        s.ta=nn.ModuleList();s.tf=nn.ModuleList();s.fa=nn.ModuleList();s.ff=nn.ModuleList();s.tn=P();s.fn=P()
        rot=sd['layers.0.0.layers.0.0.rotary_embed.freqs'].float()
        for k,v in sd.items():
            if k.endswith('rotary_embed.freqs'): assert torch.equal(v.float(),rot),k
        s.register_buffer('rot',rot)
        s.outn='layers.0.0.norm.gamma' in sd
        for d in range(depth):
            for t,(A,B,N) in enumerate(((s.ta,s.tf,s.tn),(s.fa,s.ff,s.fn))):
                p=f'layers.{d}.{t}.'
                A.append(Attn(sd,p+'layers.0.0.',dt,groups if t==0 else 1,rot)); B.append(FF(sd,p+'layers.0.1.',dt))
                if s.outn: N.append(nn.Parameter(sd[p+'norm.gamma'].float()*16.0))
        s.final=nn.Parameter(sd['final_norm.gamma'].float()*16.0) if 'final_norm.gamma' in sd else None
        m=lambda st,l,x:[sd[f'mask_estimators.{st}.to_freqs.{b}.0.{l}.{x}'].float() for b in range(s.nb)]
        nl=len({k.split('.')[5] for k in sd if k.startswith('mask_estimators.0.to_freqs.0.0.')})
        s.nl=nl; s.mw=P(); s.mb=P(); s.lw=P(); s.lb=P()
        for st in range(stems):
            for l in range(nl-1):
                s.mw.append(nn.Parameter(ga([w.t() for w in m(st,2*l,'weight')]).to(dt))); s.mb.append(nn.Parameter(ga(m(st,2*l,'bias')).unsqueeze(1).to(dt)))
            W,Bi=m(st,2*(nl-1),'weight'),m(st,2*(nl-1),'bias')
            for i,n,w in s.runs:
                s.lw.append(nn.Parameter(ga([W[i+j].t() for j in range(n)]).to(dt))); s.lb.append(nn.Parameter(ga(Bi[i:i+n]).unsqueeze(1).to(dt)))
        s.mel=freq_idx is not None
        if s.mel:
            # freq_idx: per ogni posizione concatenata la frequenza reale; indici in ingresso e media in uscita
            fi=freq_idx
            s.register_buffer('gin',((fi[:,None]*4)+torch.arange(4)).reshape(-1))
            K=int(bpf.max()); tot=len(fi); tab=torch.full((K,len(bpf)),-1)
            cnt=[0]*len(bpf)
            for p,f in enumerate(fi.tolist()): tab[cnt[f],f]=p; cnt[f]+=1
            valid=(tab>=0)
            s.K=K
            s.register_buffer('gout',((tab.clamp_min(0)[:,:,None]*4)+torch.arange(4)).reshape(K,-1))
            s.register_buffer('gwt',(valid.float()/bpf[None].float())[:,:,None].expand(-1,-1,4).reshape(K,-1).clone())
    def forward(s, spec):
        x=spec[0]                                     # [T, C]
        if s.mel: x=x.index_select(1,s.gin)
        o=[]
        for (i,n,w),part,g,W,b in zip(s.runs,x.split(s.sizes,1),s.bg,s.bw,s.bb):
            o.append(mm(rms(part.reshape(-1,n,w).permute(1,0,2),g,s.dt),W)+b)
        x=torch.cat(o,0)                              # [bande, T, dim]
        T=x.shape[1]
        ph=torch.arange(T,dtype=torch.float32).unsqueeze(1)*s.rot.unsqueeze(0)
        ct=(ph.cos().to(s.dt),ph.sin().to(s.dt))
        pf=torch.arange(s.nb,dtype=torch.float32).unsqueeze(1)*s.rot.unsqueeze(0)
        cf=(pf.cos().to(s.dt),pf.sin().to(s.dt))
        for d in range(len(s.ta)):
            x=s.ta[d](x,ct,s.nb,-1)+x; x=s.tf[d](x)+x
            if s.outn: x=rms(x,s.tn[d],s.dt)
            x=x.permute(1,0,2)
            x=s.fa[d](x,cf,-1,s.nb)+x; x=s.ff[d](x)+x
            if s.outn: x=rms(x,s.fn[d],s.dt)
            x=x.permute(1,0,2)
        if s.final is not None: x=rms(x,s.final,s.dt)
        R=len(s.runs); outs=[]
        for st in range(s.stems):
            y=x
            for l in range(s.nl-1): y=torch.tanh(mm(y,s.mw[st*(s.nl-1)+l])+s.mb[st*(s.nl-1)+l])
            o=[]
            for (i,n,w),part,W,b in zip(s.runs,y.split([r[1] for r in s.runs],0),s.lw[st*R:st*R+R],s.lb[st*R:st*R+R]):
                a,g=(mm(part,W)+b).split(w,-1)
                o.append((a*torch.sigmoid(g)).permute(1,0,2).reshape(-1,n*w))
            m=torch.cat(o,1).float()
            if s.mel:
                q=0
                for k in range(s.K): q=q+m.index_select(1,s.gout[k])*s.gwt[k]
                m=q
            outs.append(m)
        return torch.stack(outs,0)
