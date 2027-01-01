# ESTRATTORE STRUMENTALE

Divide una canzone in **Strumentale** e **Voce**. Tutto avviene su questo PC: nessun brano viene caricato in rete.

## Uso
1. Apri `ESTRATTORE STRUMENTALE.exe`. Tieni sempre insieme tutta la cartella: `models`, `tools` e le DLL servono al programma. Windows può avvisare che l'app non è firmata: **Ulteriori informazioni → Esegui comunque**.
2. Scegli la qualità, poi trascina una o più canzoni nella finestra, oppure premi **Link** per un video di YouTube. La separazione parte da sola.
3. Alla fine il brano è nel lettore: passa da Originale a Voce o Strumentale (tasti 1, 2, 3) e salva una copia con Ctrl+S.

I risultati vanno in `Musica\Estrattore Strumentale`, una cartella per canzone. Il file di partenza non viene mai modificato.
**Prova da 30 secondi** serve a confrontare le qualità prima di elaborare il brano intero.

| Scelta | Modelli | Tempo per un brano di 3:48 (RTX 4080 SUPER) | SDR voce / strumentale |
|---|---|---|---|
| Massima Plus | gli stessi tre RoFormer, due passaggi: la voce ottenuta viene separata di nuovo | circa 8 minuti | 11,97 / 17,20 dB |
| Massima qualità (predefinita) | tre RoFormer insieme | circa 5 minuti | 12,05 / 17,29 dB |
| Alta | un RoFormer | non misurato su un brano intero | 11,77 / 17,01 dB |
| Veloce | i due modelli MDX usati anche da Replay | circa 45 secondi | 10,19 / 15,43 dB |

SDR: più alto è meglio; media su 50 clip di circa 7 secondi. Per confronto, i modelli di Replay da soli: Inst HQ 1 9,64 / 14,88 e Voc FT 10,10 / 15,34.
Su due brani rock difficili gli indicatori **non** confermano il vantaggio di Massima sulla voce rimasta nella base: decidi a orecchio.
Metodo e limiti: https://github.com/Spike848/ESTRATTORE-STRUMENTALE/blob/main/docs/QUALITA.md

**Massima Plus** è nata a orecchio, sulla voce larga e delicata di Stan SB - Airwalk. In media sulle 50 clip vale quanto Massima (0,09 dB in meno): conviene quando nella voce resta musica, non sempre.

Altre opzioni: **Karaoke** toglie la voce principale e lascia i cori; **Togli eco e riverbero** pulisce la voce e conserva anche quella originale.

## Da sapere
- Serve Windows 10 o 11 a 64 bit. Con Massima e Alta conviene una scheda grafica con almeno 8 GB liberi; se la memoria non basta il programma prova blocchi più corti, poi il processore.
- Con il solo processore usa **Veloce**: Alta impiega oltre un minuto per 10 secondi di musica.
- Al primo link il programma scarica `yt-dlp.exe` da GitHub (pagina ufficiale) e ne controlla l'impronta. Scarica solo ciò che hai il diritto di usare.
- In FLAC e MP3 il volume di tutte le tracce può scendere di qualche dB per evitare distorsioni; in WAV no.
- Le canzoni ancora in coda si perdono se chiudi il programma. Impostazioni e libreria sono in `%APPDATA%\Estrattore Strumentale`.

## Licenze
ESTRATTORE STRUMENTALE è distribuito con licenza GNU AGPLv3. Sorgenti: https://github.com/Spike848/ESTRATTORE-STRUMENTALE
Testi completi nella cartella `licenze`. I modelli sono opera dei loro autori, qui solo convertiti in ONNX dove serve.

| Componente | Licenza |
|---|---|
| ONNX Runtime 1.24.4 (Microsoft) | MIT |
| DirectML 1.15.4 (Microsoft) | licenza Microsoft per DirectML |
| Pezzi della libreria del linguaggio Blood (Anomaly), nell'FFT e nel sangue dell'interfaccia | MIT e altre, in `licenze/Blood-LICENZE.txt` |
| FFmpeg 6.0, build essentials di gyan.dev | GPL 3 (sorgenti: ffmpeg.org/releases/ffmpeg-6.0.tar.xz, build: gyan.dev/ffmpeg/builds) |
| JUCE 9 | AGPLv3 |
| UVR-MDX-NET Inst HQ 1, Voc FT, KARA; UVR-DeEcho-DeReverb | Ultimate Vocal Remover e autori dei modelli: il progetto UVR chiede di essere citato (MIT) |
| BS-RoFormer Leap Xe voce e strumentale (pcunwa) | nessuna licenza pubblicata: incluso con permesso, i diritti restano all'autore |
| BS-RoFormer Resurrection 2 (unwa) | nessuna licenza pubblicata: incluso con permesso, i diritti restano all'autore |
| BS-RoFormer FT1 (anvuew) | GPL 3 |
| Mel-Band RoFormer Deux (becruily) | CC BY-NC 4.0: **solo uso non commerciale** |

yt-dlp (Unlicense) non è incluso: viene scaricato solo se serve.

**Lo zip è gratuito e solo per uso non commerciale**, per la licenza di Deux.
Origine e impronte dei modelli: `models\README-export.md`.
