#pragma once
#include "../Core/Types.h"

namespace es::demo
{

/** Servizi finti per --screenshot: brani inventati, tracce sintetiche in folder, nessun file dell'utente letto o scritto.
    stato: "normale", "vuoto", "errori", "riprese". */
AppServices createServices (const juce::String& state, const juce::File& folder);

/** Vista gia' portata nello stato richiesto (definita in MainView.cpp). Oltre agli stati qui sopra: "trascina". */
std::unique_ptr<MainView> createView (AppServices&, const juce::String& state);

/** Avanzamento finto del brano delle riprese (state "riprese"): 0..1, a 1 finisce in libreria. */
void setRecordingProgress (AppServices&, double fraction);

/** Riprese per il README: esegue una scena ("completa", "ascolto", "scelte") e salva un PNG ogni 1/20 di secondo in folder. */
void record (MainView&, const juce::String& scene, const juce::File& folder, std::function<void (bool ok)> done);

/** Prova i comandi della vista in una finestra vera: ascolto dalla scheda audio, cambio traccia, pausa, volume, ordine del focus.
    La vista deve usare i servizi di createServices ("normale"). check riceve ogni controllo; done arriva alla fine. */
void driveInterface (MainView&, const juce::File& focusPng, std::function<void (const juce::String& name, bool ok, const juce::String& detail)> check,
                     std::function<void()> done);

/** Prova completa con servizi veri (motore, coda, scaricamento, libreria) in una finestra vera; schermate in folder. link puo' mancare. */
void driveRealApp (MainView&, const juce::File& song, const juce::String& link, const juce::File& folder,
                   std::function<void (const juce::String& name, bool ok, const juce::String& detail)> check, std::function<void()> done);

/** Messaggi: "link", "rimuovi", "chiudi", "link-errato"; immagine vuota se il nome non e' uno di questi (definita in MainView.cpp). */
juce::Image renderDialog (const juce::String& name, float scale);

/** Controlla StemPlayer senza scheda audio: cambio traccia in sincrono, spostamento, fine del brano.
    Da un thread di lavoro: mentre aspetta, il message thread deve poter consegnare i caricamenti. */
bool checkPlayer (const juce::File& folder, juce::String& report);

} // namespace es::demo
