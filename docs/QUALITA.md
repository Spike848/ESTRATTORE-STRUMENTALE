# Qualita' della separazione: misure del 22/12/2026

Strumento: Test/EngineBench.cpp (stesso codice di rete, STFT e sovrapposizione dell'app). PC: RTX 4080 SUPER 16 GB, DirectML.

## Scelta delle modalita'
| Modalita' | Modelli (media delle stime della voce) | SDR voce | SDR strumentale | Tempo per 30 s di musica* |
|---|---|---|---|---|
| Massima | leap_xe_voc + ft1_voc + deux (sovrapposizione 2, 4, 4) | 12,05 | 17,29 | 52,6 s |
| Alta | leap_xe_voc | 11,77 | 17,01 | 18,7 s |
| Veloce | inst_hq_1 + voc_ft | 10,19 | 15,43 | 4,5 s |
| Replay, Inst HQ 1 (per confronto) | inst_hq_1 | 9,64 | 14,88 | - |
| Replay, Voc FT (per confronto) | voc_ft | 10,10 | 15,34 | - |

*Comando --separa completo su Papa Roach 115-145 s, compresi caricamento e scrittura. Altri programmi usavano la scheda: i tempi cambiano da una prova all'altra.
Brani interi (22/12, dopo l'integrazione, exe di dist): Papa Roach 228,3 s in Massima 291,3 s, in Veloce 44,5 s; Drowning Pool 197,3 s in Massima 279,1 s, in Veloce 44,8 s.
Memoria video totale massima osservata, altri programmi compresi: 7,1 GB (misura ogni 5 s circa, solo da meta' prova in poi). Alta non e' stata provata su un brano intero.

Massima meno Inst HQ 1, clip per clip (voce, blocchi 801/801/931): +2,43 dB in media (errore standard 0,26), migliore in 48 clip su 50, peggiore -0,39 dB
(questo confronto usa un campione ogni cinque, le tabelle li usano tutti).
Massima meno Voc FT: +1,98 dB (0,28), migliore in 47 su 50, peggiore -1,72 dB. Massima meno Alta: +0,34 dB (0,07), migliore in 48 su 50.
Cinque modelli insieme danno solo 0,01 dB piu' di tre: non valgono il tempo in piu'.

## Massima Plus (due passaggi)
Massima sul brano, poi ancora Massima sulla voce ottenuta; strumentale = brano - voce finale. Aggiunta perche' all'ascolto ha vinto su una voce larga e delicata (Stan SB - Airwalk), tra otto versioni dello stesso tratto.
Stesse 50 clip, stessi blocchi della riga usata dall'app (leap_xe_voc_1201 + ft1_voc_1201@4 + deux_1201@4), secondo passaggio con gli stessi blocchi:

| | SDR voce | SDR strumentale | mediana voce | mediana strumentale | base nella voce* |
|---|---|---|---|---|---|
| Massima | 12,05 | 17,29 | 12,49 | 16,90 | -35,5 |
| Massima Plus | 11,97 | 17,20 | 12,49 | 16,68 | -36,1 |

*Mediana in dB, calcolo semplificato: non confrontabile con la colonna baseInVoc sotto.
Differenza sulla voce: -0,085 dB in media (errore standard 0,049); migliore in 22 clip su 50, peggiore di oltre 0,1 dB in 6; estremi -1,60 e +0,72 dB.
Quindi in media NON e' migliore di Massima: toglie poca musica in piu' e a volte un po' di voce. Per questo non e' la predefinita.
Tempi su brani interi: Airwalk 148 s in 405 s, Papa Roach 228 s in 483 s, Drowning Pool 197 s in 439 s. Altri programmi usavano il PC.

## Metodo
- 50 clip di circa 6,8 s: la parte "test" del campione pubblico di MUSDB18 (sigsep/sigsep-mus-db, v0.4.0; solo uso didattico, non distribuito con l'app).
- Brano = somma delle quattro tracce decodificate; voce vera = traccia vocals; base vera = brano - voce.
- SDR = 10 log10(energia vera / energia dell'errore) su tutta la clip, poi media e mediana sulle clip. Non e' la SDR di museval: i valori non si confrontano con altre tabelle.
- vocInBase / baseInVoc: quota di voce vera rimasta nella base e di base vera finita nella voce (minimi quadrati ogni 0,5 s, solo dove suonano entrambe; mediana, piu' basso = meglio).
- Nome_801, _931, _1201 = colonne del blocco; @4 = quattro blocchi su ogni istante invece di due. "a + b" = media.

| Ricetta | voce media | voce mediana | strum. media | strum. mediana | voce minima | vocInBase | baseInVoc |
|---|---|---|---|---|---|---|---|
| inst_hq_1 | 9.642 | 10.168 | 14.882 | 14.686 | -0.357 | -19.72 | -30.75 |
| voc_ft | 10.100 | 10.810 | 15.340 | 14.849 | -7.454 | -18.89 | -31.06 |
| inst_hq_1 + voc_ft | 10.189 | 10.717 | 15.428 | 15.252 | -3.176 | -19.87 | -30.83 |
| inst_hq_1@4 | 9.660 | 10.168 | 14.900 | 14.652 | -0.245 | -19.76 | -30.83 |
| voc_ft@4 | 10.125 | 10.804 | 15.365 | 15.050 | -7.001 | -18.90 | -31.28 |
| leap_xe_voc_801 | 11.735 | 12.139 | 16.975 | 16.814 | -0.000 | -21.50 | -33.62 |
| leap_xe_voc_801@4 | 11.764 | 12.203 | 17.004 | 16.653 | -0.000 | -21.55 | -33.61 |
| leap_xe_voc_1201 | 11.765 | 12.089 | 17.005 | 16.933 | -0.000 | -21.82 | -35.02 |
| leap_xe_inst_801 | 11.230 | 11.681 | 16.470 | 16.374 | -0.062 | -21.66 | -31.60 |
| res2_voc_801 | 11.630 | 12.027 | 16.870 | 16.471 | -0.000 | -22.24 | -34.97 |
| ft1_voc_801 | 11.631 | 12.237 | 16.871 | 16.521 | 0.000 | -22.23 | -34.45 |
| ft1_voc_801@4 | 11.699 | 12.267 | 16.939 | 16.577 | 0.000 | -22.31 | -34.43 |
| deux_931 | 11.627 | 11.952 | 16.867 | 16.322 | 0.178 | -22.41 | -31.39 |
| deux_931@4 | 11.808 | 12.040 | 17.048 | 16.464 | 1.562 | -22.47 | -31.19 |
| leap_xe_voc_801 + deux_931 | 11.996 | 12.359 | 17.236 | 16.791 | 0.090 | -21.94 | -32.04 |
| leap_xe_voc_801 + ft1_voc_801 | 11.883 | 12.315 | 17.123 | 16.785 | 0.000 | -21.84 | -34.68 |
| ft1_voc_801 + deux_931 | 11.910 | 12.389 | 17.149 | 16.701 | 0.090 | -22.31 | -32.48 |
| leap_xe_voc_801 + ft1_voc_801 + deux_931 | 12.022 | 12.451 | 17.262 | 16.858 | 0.061 | -22.03 | -33.91 |
| leap_xe_voc_801 + res2_voc_801 + deux_931 | 12.018 | 12.375 | 17.258 | 16.838 | 0.060 | -22.02 | -33.90 |
| leap_xe_voc_801 + ft1_voc_801 + res2_voc_801 + deux_931 | 12.022 | 12.418 | 17.262 | 16.858 | 0.046 | -22.06 | -34.33 |
| leap_xe_voc_801 + leap_xe_inst_801 + ft1_voc_801 + res2_voc_801 + deux_931 | 12.034 | 12.415 | 17.274 | 16.893 | 0.047 | -21.90 | -34.28 |
| leap_xe_voc_1201 + ft1_voc_801@4 + deux_931@4 | 12.095 | 12.468 | 17.335 | 16.924 | 0.511 | -22.22 | -33.96 |
| leap_xe_voc_801@4 + deux_931@4 | 12.060 | 12.373 | 17.299 | 16.860 | 0.770 | -21.93 | -32.07 |
| ft1_voc_1201@4 | 11.630 | 12.268 | 16.870 | 16.566 | 0.000 | -22.49 | -34.58 |
| deux_1201@4 | 11.676 | 11.951 | 16.915 | 16.351 | 0.007 | -22.24 | -31.10 |
| leap_xe_voc_1201 + ft1_voc_1201@4 + deux_1201@4 | 12.049 | 12.493 | 17.289 | 16.896 | 0.002 | -22.18 | -33.83 |

La riga leap_xe_voc_1201 + ft1_voc_1201@4 + deux_1201@4 e' quella che l'app usa davvero su clip cosi' corte.

## Limiti
- Clip di 7 secondi: non dicono quanto rendono i blocchi interi (13-22 s) usati sui brani normali. Si usano i valori degli autori dei modelli; il vantaggio non e' misurato.
- Non si sa se i brani di MUSDB18 facessero parte dell'addestramento di qualche modello: i valori assoluti potrebbero essere ottimistici.
- La composizione di Massima e' stata scelta sulle stesse 50 clip: le differenze di pochi centesimi tra insiemi non sono significative.
- In 3 clip leap_xe_voc da solo non riconosce la voce (SDR 0); deux nell'insieme attenua il problema senza eliminarlo.

## I due brani difficili (nessuna traccia vera: solo INDICATORI, non qualita')
Papa Roach - Stand Up, 115-145 s, e Drowning Pool - Step Up, 68-98 s: finestre con voce e base entrambe forti secondo voc_ft.
Un altro modello cerca voce nella base e base nella voce. dB rispetto al brano, piu' basso = meglio.

| Ricetta | Papa: voce nella base | Papa: base nella voce | Drowning: voce nella base | Drowning: base nella voce |
|---|---|---|---|---|
| inst_hq_1 | -27,96 | -36,60 | -38,46 | -39,12 |
| voc_ft (giudica se stesso) | -31,02 | -46,93 | -44,57 | -48,41 |
| Veloce: inst_hq_1 + voc_ft (in parte se stesso) | -30,28 | -41,71 | -43,11 | -44,14 |
| Alta: leap_xe_voc | -28,11 | -45,34 | -35,15 | -43,65 |
| Massima: leap_xe_voc + ft1_voc + deux | -27,71 | -45,21 | -37,45 | -43,49 |

Giudice: voc_ft. Il secondo giudice (res2_voc) trova la base quasi vuota di voce per tutti (sotto -63 dB) e non distingue le ricette.
Questi indicatori NON confermano sui due brani il vantaggio di Massima misurato sulle clip: rispetto a inst_hq_1 c'e' meno base nella voce, ma la voce nella base e'
quasi uguale (Papa, +0,3 dB) o piu' alta di 1 dB (Drowning); rispetto a Veloce la voce nella base e' piu' alta di 2,6 e 5,7 dB. Il giudice e' un modello di Replay e favorisce chi gli somiglia. Serve l'ascolto.

## Confronto con Replay (solo modelli MDX, 30 s a partire dai suoi originali)
Con lo stesso taglio a blocchi affiancati di Replay (EngineBench replica): SNR 46,8 dB (Inst HQ 1, strumentale) e 48,6 dB (Voc FT, voce).
STFT, parametri e compensazione sono quindi gli stessi. L'app sovrappone i blocchi, percio' le sue tracce differiscono di piu':

| Modello | Brano | SNR voce | livello voce | SNR strum. | livello strum. |
|---|---|---|---|---|---|
| inst_hq_1 | 8043e3, 30-60 s | 22,28 | -0,032 | 23,18 | +0,017 |
| inst_hq_1 | 0ca140, 60-90 s | 14,44 | -0,241 | 21,72 | +0,038 |
| inst_hq_1 | 8ff9cc, 60-90 s | 35,33 | +0,001 | 18,44 | -0,013 |
| inst_hq_1 | 150eac, 30-60 s (allineato) | 21,00 | +0,000 | 27,90 | -0,002 |
| voc_ft | 3316ff, 60-90 s | 23,38 | +0,006 | 27,26 | -0,006 |
| voc_ft | e13d0b, 60-90 s | 29,23 | -0,008 | 26,00 | +0,004 |
| kara | 8a60b0, 60-90 s (allineato) | 23,69 | +0,001 | 27,80 | -0,000 |

"Allineato": in due mp3 le tracce di Replay cominciano 1105 campioni (25 ms) dopo le nostre, compatibile con il silenzio iniziale dell'mp3 che ffmpeg toglie.

## Scheda grafica
- Memoria video in piu' durante il calcolo, blocco intero: leap_xe 5,2-7,2 GB, ft1 6,2, deux 5,5, res2 4,4, MDX 1,9 GB. Se non basta l'app usa blocchi piu' corti, poi il processore.
- DirectML contro processore, stesso blocco intero, 10 s di musica: 53,1 dB (leap_xe_voc), 53,0 (ft1_voc), 55,3 (deux); MDX Veloce 129,6 dB; de-eco 114,3 dB (ingresso casuale).
- L'esportazione normale dei RoFormer dava su DirectML un risultato sbagliato senza errori: usare solo export/roformer_directml.py e controllare con EngineBench.
- Sul processore Alta impiega 75,5 s per 10 s di musica. Massima sul processore non e' stata provata.

## Togli eco e riverbero
Voce vera delle 50 clip con riverbero sintetico (juce::Reverb): SDR verso la voce asciutta da 3,18 a 6,91 dB. Sulla voce senza riverbero aggiunto: 25,93 dB (qualcosa toglie comunque).
La sintesi delle bande e' nostra, non quella di UVR. Nessun confronto con Replay: nei suoi dati non ci sono uscite con questa opzione.
