#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Processore.h"
#include "Tutorial.h"


#include <array>
#include <functional>
#include <string>
#include <vector>
#include <memory>

// Traiettorie delle parziali (tempo × frequenza logaritmica), regione ciclica e
// posizione delle testine delle voci attive.
// Trascinando un rettangolo si scelgono intervallo e banda della prossima analisi.
class Traiettorie : public juce::Component, private juce::Timer {
public:
    explicit Traiettorie(ProcessoreSpectrolith& p);
    void paint(juce::Graphics& g) override;
    void resized() override { immagineValida_ = false; }
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    // Secondi dall'inizio del file e Hz del rettangolo trascinato.
    std::function<void(double inizio, double fine, double fMin, double fMax)> onSelezione;

private:
    void timerCallback() override;
    void ridisegnaImmagine();
    float xDaTempo(double t) const;
    double tempoDaX(float x) const;

    ProcessoreSpectrolith& p_;
    std::shared_ptr<const ris::Modello> modello_;
    juce::Image immagine_;
    bool immagineValida_ = false;
    int versione_ = -1;
    juce::Rectangle<float> selezione_;
    bool trascina_ = false;
};

// Opzioni dell'analisi con gli stessi nomi e valori predefiniti della CLI,
// avanzamento, annullamento e rianalisi.
class PannelloAnalisi : public juce::Component, private juce::Timer {
public:
    explicit PannelloAnalisi(ProcessoreSpectrolith& p);
    void resized() override;
    void paint(juce::Graphics& g) override;
    void avviso(const juce::String& testo, bool errore = false);
    void aggiornaValori();
    std::function<void()> onAnalizza; // l'editor apre la scelta del WAV

private:
    void timerCallback() override;
    void conferma(std::size_t indice);

    struct Riga {
        std::string nome;
        std::vector<std::string> scelte; // valori della CLI; il menu mostra la traduzione
        std::unique_ptr<juce::Label> etichetta;
        std::unique_ptr<juce::TextEditor> testo;
        std::unique_ptr<juce::ComboBox> scelta;
    };
    ProcessoreSpectrolith& p_;
    juce::TextButton analizza_{trUi("Analizza…")}, rianalizza_{trUi("Rianalizza")}, annulla_{trUi("Annulla")},
        tutto_{trUi("Tutto il file")}, predefiniti_{trUi("Valori predefiniti")},
        salva_{trUi("Salva .sdif accanto alla sorgente")};
    double avanzamento_ = 0.0;
    juce::ProgressBar barra_{avanzamento_};
    juce::Label avviso_;
    juce::Component contenuto_;
    juce::Viewport vista_;
    std::vector<Riga> righe_;
    int versione_ = -1;
};

class EditorSpectrolith : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit EditorSpectrolith(ProcessoreSpectrolith& p);
    ~EditorSpectrolith() override;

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

    ProcessoreSpectrolith& p_;
    void scegliWavDaAnalizzare();
    std::vector<PassoTutorial> passiTutorial();

public:
    // Apre la guida al passo indicato (la prima volta si apre da sola).
    void apriTutorial(int passo = 0);
    void chiudiTutorial(bool finita);
    Tutorial* tutorial() const { return tutorial_.get(); }

private:

    juce::TextButton analizza_{trUi("Analizza…")}, analisi_{trUi("Apri analisi…")},
        sorgente_{trUi("Sorgente…")}, accordatura_{trUi("Accordatura…")},
        dodiciTet_{"12-TET"}, sessione_{trUi("Apri sessione…")},
        esporta_{trUi("Esporta sessione…")}, cartella_{trUi("Cartella progetto…")},
        guida_{"?"};
    std::array<juce::TextButton, ris::N_VARIANTI> richiama_, salva_;
    juce::Label etichettaVarianti_{{}, trUi("Varianti")};
    juce::TextEditor stato_;
    juce::Label contatori_;
    Traiettorie traiettorie_;
    std::unique_ptr<juce::GenericAudioProcessorEditor> parametri_;
    PannelloAnalisi pannelloAnalisi_;
    juce::TabbedComponent schede_{juce::TabbedButtonBar::TabsAtTop};
    std::unique_ptr<juce::FileChooser> scelta_;
    bool trascinamento_ = false;
    int versione_ = -1;
    std::unique_ptr<Tutorial> tutorial_, daEliminare_;
    bool notaSuonata_ = false; // per il passo «Suona» della guida

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EditorSpectrolith)
};
