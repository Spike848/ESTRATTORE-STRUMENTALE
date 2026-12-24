# Modelli: contratto, origine e licenze

Verifiche dell'esportazione su CPU (onnxruntime 1.32 / torch 2.16); le misure su GPU sono in fondo e in docs/QUALITA.md del progetto.
Solo la rete e' nei file ONNX: STFT, iSTFT, blocchi e sovrapposizione restano al C++.

## 1. RoFormer (kind roformer)

| File | id proposto | Uscite (stems) | hop | blocco consigliato (campioni) | frames |
|---|---|---|---|---|---|
| BS-RoFormer-Leap-Xe-Voc_fp16.onnx | leap_xe_voc | 1: voce | 512 | 881559 | 1722 |
| BS-RoFormer-Leap-Xe-Inst_fp16.onnx | leap_xe_inst | 1: strumentale | 512 | 881559 | 1722 |
| BS-RoFormer-Resurrection2-Voc_fp16.onnx | res2_voc | 1: voce | 512 | 881559 | 1722 |
| BS-RoFormer-FT1-Voc_fp16.onnx | ft1_voc | 1: voce | 512 | 960000 | 1876 |
| MelBand-RoFormer-Deux_fp16.onnx | deux | 2: [0] voce, [1] strumentale | 441 | 573300 | 1301 |

Contratto unico per tutti:
- Ingresso `spec`: float32 [1, frames, 4100]. Uscita `mask`: float32 [stems, frames, 4100]. `frames` e' dinamico; batch sempre 1.
- Indice nell'ultima dimensione: `((bin * 2) + canale) * 2 + parte`, bin 0..1024, canale 0 = sinistro, 1 = destro, parte 0 = reale, 1 = immaginaria.
- Per DirectML fissare la forma: `AddFreeDimensionOverrideByName("frames", N)` prima di creare la sessione.
- STFT: 44100 Hz stereo, nFft 2048, finestra Hann **periodica** di 2048, hop della tabella, centrata con riflessione di 1024 campioni ai bordi,
  nessuna normalizzazione (come torch.stft center=True, pad_mode="reflect", normalized=False). frames = campioni / hop + 1 (divisione intera).
- Nessuna normalizzazione dell'audio in ingresso: campioni float cosi' come sono, circa -1..1. Non serve compensazione.
- La maschera e' complessa: `Y = X * mask` (prodotto complesso, in float32), poi `Y[bin 0] = 0` in tutti i frame (zero_dc), poi iSTFT
  (stessa finestra, diviso la somma delle finestre al quadrato, taglio di 1024 campioni iniziali, lunghezza = blocco).
- Le bande (BS: larghezze fisse; Mel: bande sovrapposte con media) sono dentro il grafo: il C++ non deve fare nulla.
- L'altra traccia si ottiene per differenza: strumentale = originale - voce (o viceversa).

Blocchi e sovrapposizione (come MSST, `utils/model_utils.py: demix`): C = blocco, N = num_overlap (2 nelle configurazioni; 4 per ft1), passo = C / N,
bordo = C - passo. Se lunghezza > 2*bordo si riflette l'audio di `bordo` campioni ai due lati e lo si taglia alla fine. Finestra: 1 al centro, rampa lineare
0->1 (linspace, estremi compresi) sui primi C/10 campioni e 1->0 sugli ultimi C/10; niente rampa iniziale sul primo blocco e finale sull'ultimo. Somma pesata / somma dei pesi.
Ultimo blocco corto: riflessione se piu' lungo di C/2, altrimenti zeri.
Il blocco puo' essere accorciato se manca memoria (qualsiasi numero di frames funziona), ma i modelli sono configurati per i valori in tabella: misurare l'effetto.

Memoria: l'attenzione nel tempo cresce col quadrato di frames. Nel grafo e' gia' divisa in 9 gruppi di bande in catena
(per la memoria misurata vedi la nota in fondo).
Nota: i file sono fp16 all'interno (le normalizzazioni RMS restano in fp32 per evitare overflow), ingressi e uscite fp32.
La CPU di ONNX Runtime non ha tutti i kernel fp16 e converte in fp32: funziona, ma non e' la stessa aritmetica della GPU.

### Verifica contro l'implementazione PyTorch originale (MSST, caricamento strict)
Audio reale stereo (brano rock locale), errore massimo sul campione e SNR rispetto all'uscita del modello originale, 401 frames:

| Modello | mia riscrittura fp32 in ONNX | file fp16 in questa cartella, su CPU | aritmetica fp16 emulata in PyTorch |
|---|---|---|---|
| leap_xe_voc | 1.3e-6, 121 dB | 9.1e-4, 66.2 dB | 2.1e-3, 59.5 dB |
| leap_xe_inst | 1.7e-6, 123 dB | 7.6e-4, 68.2 dB | 1.6e-3, 62.5 dB |
| res2_voc | 4.5e-6, 117 dB | 1.6e-3, 65.7 dB | 2.3e-3, 60.6 dB |
| ft1_voc | 1.3e-6, 120 dB | 1.6e-3, 63.6 dB | 1.8e-3, 60.8 dB |
| deux | 9.7e-7, 125 dB | 6.3e-4, 69.2 (voce) e 69.8 dB (strumentale) | 1.2e-3, 60.9 dB |

- I file della cartella sono la versione per DirectML (vedi la nota in fondo), ricontrollati uno per uno su CPU con 401 e 251 frames.
- L'emulazione fp16 e le prove fp32 riguardano la prima versione del grafo: stessa matematica, altra disposizione dei nodi.
- A blocco intero (22 s di musica, demix completo con N = 2), prima versione fp16 contro originale: leap_xe_voc 1.7e-3, 66.5 dB; deux 5.8e-4, 70.9 e 76.4 dB. Nessun NaN.
- L'SNR qui misura la fedelta' dell'esportazione, NON la qualita' della separazione.

## 2. MDX karaoke: UVR_MDXNET_KARA.onnx (kind mdx, id kara)

- File ufficiale della release UVR. Ingresso `input` / uscita `output`: float32 [batch, 4, 2048, 256], canali [sin.re, sin.im, des.re, des.im], stesso contratto di Inst HQ 1.
- nFft 6144, hop 1024, dimF 2048, dimT 256, compensate 1.035, stem primario **voce** (principale). Confermati: l'impronta del file e' nella tabella
  model_data_new.json di UVR: {"compensate": 1.035, "mdx_dim_f_set": 2048, "mdx_dim_t_set": 8, "mdx_n_fft_scale_set": 6144, "primary_stem": "Vocals", "is_karaoke": true} (2^8 = 256).
- Bin da 2048 a 3072: zero. Strumentale con cori = originale - uscita * compensate.
- Il .pth di Replay non e' caricabile con weights_only=True (e' un modulo onnx2torch serializzato) e non e' stato eseguito.
  I suoi blocchi di pesi sono stati letti come byte: 220 tensori su 220 dell'ONNX (7.420.548 valori) sono identici.
- Verifica: stesso grafo rieseguito con operatori PyTorch su spettro musicale reale: errore massimo 0.000267 su un picco di 453.8 (relativo 5.9e-7).

## 3. De-eco: UVR-DeEcho-DeReverb.onnx (kind vrDeEcho, id deecho)

Parametri UVR: `4band_v3`, stem primario "No Reverb" (impronta del .pth trovata nella tabella UVR), rete CascadedNet nout 64, nout_lstm 128, fp32.

- Ingresso `mag`: float32 [1, 2, 673, 512] = [batch, canale, bin combinati, frame], modulo dello spettro combinato diviso il massimo **globale** del brano.
- Uscita `mask`: float32 [1, 2, 673, 384], 0..1: i 64 frame ai due lati sono gia' tolti. Vale per i frame 64..447 della finestra. Forme fisse.

Preparazione (UVR v5.6, `separate.py: SeperateVR`, `spec_utils.py`):

| Banda | sr | hop | nFft | bin presi [inizio, fine) | passa alto (start, stop) | passa basso (start, stop) |
|---|---|---|---|---|---|---|
| 1 | 7350 | 80 | 640 | 0..85 | - | 25, 53 |
| 2 | 7350 | 80 | 320 | 4..87 | 25, 12 | 31, 62 |
| 3 | 14700 | 160 | 512 | 17..216 | 48, 24 | 139, 210 |
| 4 | 44100 | 480 | 960 | 78..383 | 130, 86 | - |

1. Banda 4: audio a 44100. Banda 3: ricampionata da 44100 a 14700; banda 2: da 14700 a 7350; banda 1: uguale alla 2 (stesso sr). UVR usa "polyphase" (scipy resample_poly).
2. STFT per banda e canale: Hann periodica lunga nFft, centrata con riflessione, nessuna normalizzazione (librosa 0.9.2). Frame comuni = minimo fra le bande.
3. Spettro combinato X, 673 bin: si concatenano in ordine i bin presi di banda 1, 2, 3, 4 (85 + 83 + 199 + 305 = 672); il bin 672 resta zero.
   Poi si moltiplica per il passa basso lp(673, 668, 672).
4. M = |X|. Margine: 64 frame di zeri a sinistra; a destra 384 - (frame % 384) + 64. Dividere per il massimo globale (se 0, saltare).
   Finestre di 512 frame con passo 384; si concatenano le maschere e si tagliano al numero di frame.
5. Aggressivita' UVR predefinita (5): maschera^(1 + 0.1/3) per i bin < 85, maschera^1.1 dal bin 85 in su.
6. Senza riverbero: Y = maschera * X. Riverbero ed eco: (1 - maschera) * X.

Ricostruzione, per d = 1..4: si rimettono i bin di Y al loro posto nello spettro della banda (gli altri a zero), si applicano i filtri della banda, iSTFT con lo stesso hop.
   Banda 1: lp(321, 25, 53). Banda 2: hp(161, 25, 11) e lp(161, 31, 62). Banda 3: hp(257, 48, 23) e lp(257, 139, 210). Banda 4: hp(481, 130, 85).
   Attenzione: nel passa alto lo stop passato e' hpf_stop - 1, gia' scritto cosi' qui sopra.
   Somma progressiva: onda = banda1 ricampionata a 7350 (nessun cambio); + banda2, ricampionata a 14700; + banda3, ricampionata a 44100; + banda4. UVR usa "sinc_fastest".
- lp(n, a, b): 1 per i primi a-1 bin, poi linspace(1, 0, b-a+1), poi zeri (n-b).
- hp(n, a, b): 0 per i primi b+1 bin, poi linspace(0, 1, 1+a-b), poi uno (n-a-2).
La somma delle bande non ricostruisce esattamente l'originale: la perdita e' del metodo, non della rete.

Verifica su CPU contro la rete PyTorch originale (caricamento strict, 4 ingressi): errore massimo della maschera 1.3e-4 e 7.0e-5 su musica, 1.4e-4 su rumore, 7.1e-4 su silenzio.
Le interpolazioni bilineari (align_corners) sono riscritte come MatMul con matrici fisse; differenza dalla rete originale al massimo 9.7e-5.
Il grafo contiene 5 LSTM bidirezionali. GPU e CPU danno lo stesso risultato (114 dB).
Su CPU: circa 1 s per finestra (384 frame = 4,18 s di audio) sul PC di sviluppo.
Prova completa secondo i passi qui sopra (scripts/vr_e2e.py, con resample_poly anche in sintesi al posto di sinc_fastest): con maschera = 1 la ricostruzione ha SNR 44.5 dB
e l'uscita e' 120 campioni piu' corta (allungare con zeri fino alla lunghezza originale). Non e' stata confrontata con l'uscita di UVR o Replay.

## 4. Origine, impronte e licenze
Le pagine degli autori sono state lette il 22/12/2026. SHA-256 dei file originali e, sotto, dei file ONNX.

| Modello | Origine | SHA-256 del checkpoint | Licenza |
|---|---|---|---|
| Leap Xe voc | huggingface.co/pcunwa/BS-Roformer-Leap (4e47d66), Xe/bs_leap_xe_voc.ckpt | b739c1d2d87a81cd3dd3844ed9ad0bd678708c7a0a761a03a1aaff9af79a096d | nessuna licenza pubblicata: incluso con permesso, i diritti restano all'autore |
| Leap Xe inst | stessa pagina, Xe/bs_leap_xe_inst.ckpt | 33ee9415f491d257fa7a79f6e92a80d647bc71ed622bfef9a137b6e4250307d3 | nessuna licenza pubblicata: incluso con permesso, i diritti restano all'autore |
| Resurrection 2 | copia di terzi: huggingface.co/noblebarkrr/mvsepless_resources (2830252), bs_resurrection2_quality_test_unwa.ckpt; non trovata nelle pagine dell'autore | 02b935058ce77d3ed36d3834afcd8cc150a0c7dba1c27d3b1a35a92157b913ae (uguale a quella fissata da ugamii-vocal-ensemble) | nessuna licenza pubblicata: incluso con permesso, i diritti restano all'autore |
| FT1 | huggingface.co/anvuew/BS-RoFormer (24988f4), bs_roformer_ft1_anvuew_sdr_12.55.ckpt | 60347271e8493fdff28ef558c3b2297afb869a1f4462594ed548038264bec395 | GPL-3.0 |
| Deux | huggingface.co/becruily/mel-band-roformer-deux, becruily_deux.ckpt | 10255c02295bf3e3865d4ee50ff752d7b19b124ed5fd93b147babc4333eda3aa | CC BY-NC 4.0 (solo uso non commerciale) |
| KARA | github.com/TRvlvr/model_repo, release all_public_uvr_models, UVR_MDXNET_KARA.onnx | e3167c87333a48548413e972a286bf40bf5694001d2853861eb1435953f02d63 | il README di UVR v5.6 chiede di rispettare la licenza MIT citando UVR e i suoi sviluppatori; UVR 6 dice che ogni modello appartiene ai suoi autori |
| DeEcho-DeReverb | github.com/TRvlvr/model_repo, release all_public_uvr_models (223650277 byte) | e644028ec82865dc0fe082bc6fea85a43f7c71cfe375caee2da2d154aa661ee7 | come KARA |

Deux e' distribuito secondo CC BY-NC 4.0 (https://creativecommons.org/licenses/by-nc/4.0/): solo uso non commerciale. Modifica fatta: conversione da PyTorch a ONNX fp16.
Anche gli altri RoFormer sono i pesi originali convertiti in ONNX fp16, senza altro addestramento.

File ONNX (22/12):
- BS-RoFormer-FT1-Voc_fp16.onnx: 3ce836af60bb3e2e9b81869580b94fecfacea7f891db2780f015cbc8676e7b1a
- BS-RoFormer-Leap-Xe-Inst_fp16.onnx: e18eeb3729395818797219bd9ddabcdb0b735ede1201bc22fb9514bbec5afb8b
- BS-RoFormer-Leap-Xe-Voc_fp16.onnx: d0b2e085701484ab7c7e992bf89d5dd8c9797a344d34ab7a148467a8e5f10462
- BS-RoFormer-Resurrection2-Voc_fp16.onnx: dd879c258e135257459d3ddf5a9768f6c8c2015f66b7db8aef40f75d5cf9d2f4
- MelBand-RoFormer-Deux_fp16.onnx: b70049a2ad3a4991aa6596913e0e2ab7f3c1b3a5ed6de102004cf098e0f00ae0
- UVR-DeEcho-DeReverb.onnx: 401c9e3b6f0467af2a50e03069323d7954a171d49d838847f76239116a8ef9cc
- UVR-MDX-NET-Inst_HQ_1.onnx: 38a045c4ded87e3bf97b609ec5be7910e8a7cecec455f507227ab12b5e29f7f9
- UVR-MDX-NET-Voc_FT.onnx: 534b2070fcc7df514b13ef660dc8cbb328679c2374d04354a5c42bb14ecce111
- UVR_MDXNET_KARA.onnx: e3167c87333a48548413e972a286bf40bf5694001d2853861eb1435953f02d63

Risultati pubblicati sulla classifica Multisong di MVSep (dati degli autori, non misurati qui; SDR voce / strumentale): Leap Xe voc 11.79 / 18.10; Resurrection 2 11.66 / 17.97;
Deux 11.37 / 17.55 (scheda del modello). FT1 e Leap Xe inst: valore su questa classifica non trovato. I modelli in cima (BS Roformer 124 bands, SubRoformer: 12.2-12.3 / 18.5-18.6) sono indicati come di MVSep.com e non ne ho trovato i pesi.
Un insieme pubblico di 7 modelli (ugamii, 11.98 / 18.28) comprende i 4 della voce qui sopra piu' altri 3: idea utile per "Massima".

## 5. Rifare l'esportazione
Servono Python con torch, onnx e pyyaml, il checkpoint originale con il suo file .yaml e, per Deux, ZFTurbo/Music-Source-Separation-Training (dfb586a, MIT).
Script: export/roformer_directml.py (usa export/rofo.py). I checkpoint vengono caricati con weights_only=True.

**Non usare il grafo di rofo.py cosi' com'e' su DirectML**: da' un risultato SBAGLIATO senza errori (SDR voce circa 0 dB), in fp16 e in fp32, per
Split -> (a, Sigmoid(g)) -> a*Sigmoid(g) nella stima della maschera. Su CPU e' giusto, quindi un controllo su CPU non lo vede.
Inoltre i gruppi dell'attenzione restano tutti in memoria: 1201 colonne = 8,5 GB, 1723 = oltre 13 GB e valori NaN.
roformer_directml.py riscrive la GLU e mette i gruppi in catena: Leap Xe Voc a 1723 colonne usa 4,4 GB; contro la CPU (401 colonne) SNR 53 dB.
