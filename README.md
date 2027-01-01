<p align="center">
  <img src="assets/logo.png" alt="" width="180">
</p>

<h1 align="center">ESTRATTORE STRUMENTALE</h1>

<p align="center">
  <a href="https://github.com/Spike848/ESTRATTORE-STRUMENTALE/releases/latest"><img src="https://img.shields.io/github/v/release/Spike848/ESTRATTORE-STRUMENTALE?style=flat-square&color=d4122e&label=versione" alt="versione"></a>
  <a href="#inizia"><img src="https://img.shields.io/badge/Windows-10%20%7C%2011-8a0f22?style=flat-square" alt="Windows 10 / 11"></a>
  <img src="https://img.shields.io/badge/100%25-sul%20tuo%20PC-d4122e?style=flat-square" alt="tutto sul tuo PC">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licenza-AGPLv3-555555?style=flat-square" alt="licenza AGPLv3"></a>
</p>

<h3 align="center">Trascini una canzone. Ottieni la base e la voce.</h3>

<p align="center">
  Fino a tre reti neurali lavorano insieme sulla tua scheda grafica.<br>
  Niente abbonamenti, niente code online: <b>i tuoi brani non lasciano il PC</b>.
</p>

<p align="center">
  <a href="https://github.com/Spike848/ESTRATTORE-STRUMENTALE/releases/latest/download/ESTRATTORE-STRUMENTALE.zip">
    <img src="assets/download.svg" alt="Scarica ESTRATTORE STRUMENTALE per Windows" width="460">
  </a>
</p>

<p align="center">
  <img src="assets/gif/separazione.gif" alt="Una canzone trascinata nella finestra viene separata, poi si ascoltano originale, voce e strumentale" width="100%">
</p>

Dalla 1.1.0 è nero e sangue: il cuore batte con la musica e mentre separa. Sta fermo quando non fai niente, o se hai spento le animazioni di Windows.

## Senti subito la differenza

<p align="center">
  <img src="assets/gif/ascolto.gif" alt="Il lettore passa da Originale a Voce a Strumentale senza perdere il punto" width="100%">
  <br>
  <sub>Originale, voce, strumentale: cambi con i tasti <b>1</b>, <b>2</b>, <b>3</b> e la musica non si ferma.</sub>
</p>

## Scegli tu quanto spingere

<table>
  <tr>
    <td width="36%" valign="top"><img src="assets/gif/scelte.gif" alt="Scelta della qualità, karaoke, togli eco, prova da 30 secondi e formato"></td>
    <td valign="top">
      <br>
      <b>Massima Plus</b><br>Due passaggi, per le voci larghe e delicate in cui resta musica.<br><br>
      <b>Massima qualità</b><br>Tre modelli RoFormer insieme. È la scelta predefinita.<br><br>
      <b>Alta</b> e <b>Veloce</b><br>Un solo RoFormer, oppure una canzone intera in meno di un minuto.<br><br>
      <b>Karaoke</b><br>Via la voce principale, restano i cori.<br><br>
      <b>Togli eco e riverbero</b><br>Voce più asciutta, e l'originale resta disponibile.<br><br>
      <b>Prova da 30 secondi</b><br>Confronti le qualità prima di elaborare tutto il brano.<br><br>
      <b>WAV, FLAC, MP3</b><br>Più canzoni in coda, link di YouTube e una libreria con tutto quello che hai separato.
    </td>
  </tr>
</table>

<p align="center"><sub>Interfaccia vera, brani inventati e attesa accorciata.</sub></p>

## I numeri

| | Voce | Strumentale | Brano di 3:48 |
|---|---|---|---|
| **Massima Plus** | 11,97 dB | 17,20 dB | circa 8 min |
| **Massima qualità** | **12,05 dB** | **17,29 dB** | circa 5 min |
| **Alta** | 11,77 dB | 17,01 dB | non misurato |
| **Veloce** | 10,19 dB | 15,43 dB | circa 45 s |
| *UVR MDX-NET Voc FT, da solo* | 10,10 dB | 15,34 dB | |

<sub>SDR medio su 50 clip di MUSDB18, più alto è meglio. Tempi con una RTX 4080 SUPER. [Metodo e limiti →](docs/QUALITA.md)</sub>

## Inizia

1. [Scarica lo zip](https://github.com/Spike848/ESTRATTORE-STRUMENTALE/releases/latest/download/ESTRATTORE-STRUMENTALE.zip) ed estrailo tutto. Non c'è niente da installare.
2. Apri `ESTRATTORE STRUMENTALE.exe` e trascina una canzone nella finestra.
3. Trovi le tracce in `Musica\Estrattore Strumentale`. Il file di partenza non viene toccato.

Per Massima e Alta conviene una scheda grafica con almeno 8 GB liberi. Senza, usa **Veloce**.

> [!NOTE]
> L'app non è firmata, quindi Windows può avvisare: **Ulteriori informazioni → Esegui comunque**.
> Separa e scarica solo musica che hai il diritto di usare.

<details>
<summary><b>Compilare dai sorgenti</b></summary>

Servono Visual Studio 2022 (C++), CMake 3.26 o superiore e Git. JUCE 9.0.6 viene scaricato da solo.
Copia le cartelle `models` e `tools` dallo zip accanto a `CMakeLists.txt`, poi:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target dist
```

L'app pronta è in `dist/`.

</details>

## Licenza e crediti

Il codice è **GNU AGPLv3** ([LICENSE](LICENSE)). Usa [JUCE](https://juce.com), [ONNX Runtime](https://onnxruntime.ai), DirectML, [FFmpeg](https://ffmpeg.org) e parti della libreria del linguaggio [Blood](https://blood-lang.org). Stessa famiglia di [BACKQUALIZER](https://github.com/Spike848/BACKQUALIZER).

I modelli sono opera dei loro autori e mantengono le loro condizioni: BS-RoFormer Leap Xe (pcunwa), Resurrection 2 (unwa), FT1 (anvuew, GPL-3.0),
Mel-Band RoFormer Deux (becruily, [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/)), MDX-NET e DeEcho ([Ultimate Vocal Remover](https://github.com/Anjok07/ultimatevocalremovergui)).
Lo zip è gratuito e **solo per uso non commerciale**. [Origine, impronte e licenze →](docs/MODELLI.md)
