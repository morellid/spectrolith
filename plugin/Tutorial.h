// Guida passo passo sopra l'editor: oscura tutto tranne il controllo di cui
// parla il passo, che resta cliccabile, e mostra un riquadro con spiegazione,
// stato del passo e i pulsanti Indietro / Avanti / Chiudi guida.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <string>
#include <vector>

// Testo dell'interfaccia nella lingua corrente (ris::tr), come juce::String.
juce::String trUi(const char* italiano);
juce::String trUi(const std::string& italiano);
// Testo già pronto (tradotto o dato), solo convertito.
juce::String ui(const std::string& testo);

struct PassoTutorial {
    juce::String titolo;
    juce::String testo;
    // Il controllo da mettere in evidenza; nullptr per un passo senza bersaglio.
    std::function<juce::Component*()> bersaglio;
    // Eseguito quando il passo si apre (per esempio per cambiare scheda).
    std::function<void()> apri;
    // Se c'è, il riquadro dice se il passo è già fatto e, se non lo è, cosa manca.
    std::function<bool()> fatto;
    juce::String daFare;
};

class Tutorial : public juce::Component, private juce::Timer {
public:
    Tutorial(std::vector<PassoTutorial> passi, int primo);
    ~Tutorial() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool hitTest(int x, int y) override;

    void vaiA(int indice);
    int passo() const { return indice_; }
    int numeroPassi() const { return int(passi_.size()); }
    const PassoTutorial& passoCorrente() const { return passi_[std::size_t(indice_)]; }
    // Rettangolo messo in evidenza e riquadro del testo, nelle coordinate della guida.
    juce::Rectangle<int> evidenza() const { return evidenza_; }
    juce::Rectangle<int> riquadro() const { return riquadro_; }

    std::function<void(int passo)> onCambioPasso;
    // finita = true con «Fine» all'ultimo passo, false con «Chiudi guida».
    std::function<void(bool finita)> onChiudi;

    juce::TextButton indietro_{trUi("Indietro")}, avanti_{trUi("Avanti")}, chiudi_{trUi("Chiudi guida")};

private:
    void timerCallback() override;
    void aggiorna();
    juce::AttributedString testoRiquadro() const;

    std::vector<PassoTutorial> passi_;
    int indice_ = 0;
    juce::Rectangle<int> evidenza_, riquadro_;
    bool eraFatto_ = false;
};
