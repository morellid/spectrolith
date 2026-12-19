#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Processore.h"

#include <array>
#include <memory>

// Traiettorie delle parziali (tempo × frequenza logaritmica), regione ciclica e
// posizione delle testine delle voci attive.
class Traiettorie : public juce::Component, private juce::Timer {
public:
    explicit Traiettorie(ProcessoreRisintesi& p);
    void paint(juce::Graphics& g) override;
    void resized() override { immagineValida_ = false; }

private:
    void timerCallback() override;
    void ridisegnaImmagine();
    float xDaTempo(double t) const;

    ProcessoreRisintesi& p_;
    std::shared_ptr<const ris::Modello> modello_;
    juce::Image immagine_;
    bool immagineValida_ = false;
    int versione_ = -1;
};

class EditorRisintesi : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit EditorRisintesi(ProcessoreRisintesi& p);
    ~EditorRisintesi() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { trascinamento_ = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { trascinamento_ = false; repaint(); }

private:
    void timerCallback() override;
    void aggiornaStato();
    void scegliFile(const juce::String& titolo, const juce::String& filtri, std::function<void(const juce::File&)> poi,
                    bool cartella = false, bool salva = false);

    ProcessoreRisintesi& p_;
    juce::TextButton analisi_{"Analisi…"}, sorgente_{"Sorgente…"}, accordatura_{"Accordatura…"},
        dodiciTet_{"12-TET"}, sessione_{"Apri sessione…"}, esporta_{"Esporta sessione…"},
        cartella_{"Cartella progetto…"};
    std::array<juce::TextButton, ris::N_VARIANTI> richiama_, salva_;
    juce::Label etichettaVarianti_{{}, "Varianti"};
    juce::TextEditor stato_;
    juce::Label contatori_;
    Traiettorie traiettorie_;
    std::unique_ptr<juce::GenericAudioProcessorEditor> parametri_;
    std::unique_ptr<juce::FileChooser> scelta_;
    bool trascinamento_ = false;
    int versione_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EditorRisintesi)
};
