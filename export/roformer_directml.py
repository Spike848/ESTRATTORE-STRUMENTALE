"""Esporta un RoFormer in ONNX in una forma che DirectML esegue bene (misurato con ONNX Runtime 1.24.4, DirectML 1.15.4, RTX 4080 SUPER).

Uso: python -I roformer_directml.py <rofo.py> <radice con ckpt/ e src/msst/> <nome> <bs|mel> <uscita.onnx> [gruppi]

Stessi pesi e stessa matematica di rofo.py. Cambiano due cose:
1. GLU finale: con il grafo unico DirectML sbaglia Split -> (a, Sigmoid(g)) -> a * Sigmoid(g) SENZA dare errori
   (SDR della voce circa 0 dB). Qui la sigmoide si calcola prima dello Split: risultato giusto.
2. Attenzione nel tempo: i gruppi di bande sono in catena (ognuno dipende dal precedente con una somma di zero).
   Senza catena DirectML li tiene tutti in memoria insieme: a 1723 colonne servivano 13 GB, con la catena circa 4.
"""
import os, sys, importlib.util
src, root, name, kind, out = sys.argv[1:6]
groups = int(sys.argv[6]) if len(sys.argv) > 6 else 9
import torch, yaml
spec = importlib.util.spec_from_file_location('rofo', src); rofo = importlib.util.module_from_spec(spec); spec.loader.exec_module(rofo)
mm, rms = rofo.mm, rofo.rms

def attention(s, x, cs, n0, n1):
    x = rms(x, s.g, s.dt)
    q, k, v = mm(x, s.w).split(512, -1)
    f = lambda t: t.reshape(n0, n1, 8, 64).permute(0, 2, 1, 3)
    c, sn = cs
    def rotate(t):
        a, b = f(t).split(32, -1); return torch.cat([a * c - b * sn, b * c + a * sn], -1)
    q, k, v = rotate(q), rotate(k).transpose(-1, -2), f(v)
    if s.groups > 1:
        z = n0 // s.groups + (n0 % s.groups > 0); o = []
        z = [z] * (n0 // z) + ([n0 % z] if n0 % z else [])   # misure scritte per esteso: torch esporta male un ultimo gruppo piu' piccolo
        for a, b, d in zip(q.split(z, 0), k.split(z, 0), v.split(z, 0)):
            if o: a = a + torch.clamp(o[-1].amax((0, 1, 2, 3), keepdim=True).abs(), max=0.0)
            o.append(mm(torch.softmax(mm(a, b), -1), d))
        o = torch.cat(o, 0)
    else: o = mm(torch.softmax(mm(q, k), -1), v)
    o = o * torch.sigmoid(mm(x, s.gw) + s.gb).permute(0, 2, 1).unsqueeze(-1)
    return mm(o.permute(0, 2, 1, 3).reshape(n0, n1, 512), s.ow)
rofo.Attn.forward = attention

class L(yaml.SafeLoader): pass
L.add_constructor('tag:yaml.org,2002:python/tuple', lambda l, n: tuple(l.construct_sequence(n)))
mc = dict(yaml.load(open(f'{root}/ckpt/{name}.yaml'), Loader=L)['model'])
sd = torch.load(f'{root}/ckpt/{name}.ckpt', map_location='cpu', weights_only=True); sd = sd.get('state_dict', sd)
fi = bpf = None
if kind == 'mel':
    sys.path.insert(0, root + '/src/msst')
    from models.bs_roformer.mel_band_roformer import MelBandRoformer
    mc['use_torch_checkpoint'] = False; ref = MelBandRoformer(**mc)
    bands = [int(b) for b in ref.num_freqs_per_band.tolist()]
    fi = torch.arange(1025).repeat(len(bands), 1)[ref.freqs_per_band]; bpf = ref.num_bands_per_freq
else: bands = [int(b) for b in mc['freqs_per_bands']]
net = rofo.Net(sd, mc['depth'], mc.get('num_stems', 1), bands, freq_idx=fi, bpf=bpf, dt=torch.float16, groups=groups).eval()
tmp = out + '.tmp'
with torch.no_grad():
    torch.onnx.export(net, (torch.randn(1, 24, 4100),), tmp, input_names=['spec'], output_names=['mask'],
                      dynamic_axes={'spec': {1: 'frames'}, 'mask': {1: 'frames'}}, opset_version=17, dynamo=False, do_constant_folding=True)

import onnx
from onnx import helper as h
m = onnx.load(tmp); g = m.graph; made = {o: n for n in g.node for o in n.output}; nodes = []; count = 0
for n in g.node:
    p = made.get(n.input[0]) if n.input else None
    if n.op_type == 'Sigmoid' and p is not None and p.op_type == 'Split':
        o = n.output[0]; count += 1; axis = [a.i for a in p.attribute if a.name == 'axis'][0]
        nodes += [h.make_node('Sigmoid', [p.input[0]], [o + '_a'], o + '_a'), h.make_node('Split', [o + '_a', p.input[1]], [o + '_x', o], o + '_s', axis=axis)]
    else: nodes.append(n)
del g.node[:]; g.node.extend(nodes); onnx.checker.check_model(m); onnx.save(m, out); os.remove(tmp)
print(name, 'bande', len(bands), 'GLU riscritte', count, os.path.getsize(out))
