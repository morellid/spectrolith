// Plugin strumento: avvolge ris::Motore per VST3 e AU.
//
// Lo stato salvato nel Set di Live è il documento JSON di sessione (FORMATO.md),
// con l'analisi incorporata: lo stesso che legge la CLI di render.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "spectrolith/analizzatore.h"
#include "spectrolith/motore.h"
#include "spectrolith/sessione.h"

#include <atomic>
#include <string>
#include <vector>

class ProcessoreSpectrolith : public juce::AudioProcessor {
public:
    // Ordine dei bus di uscita: 0 principale, poi le uscite separate.
    enum Bus { BUS_PRINCIPALE = 0, BUS_TONALE, BUS_RUMORE, BUS_PEDALE, BUS_ORIGINALE, N_BUS };

    ProcessoreSpectrolith();
    ~ProcessoreSpectrolith() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layout) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Spectrolith"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // --- Thread di controllo (editor, test) ---

    // Carica un file dall'estensione: .sdif analisi, .wav sorgente,
    // .ascl/.scl/.kbm accordatura, .json sessione. Restituisce un messaggio in italiano.
    std::string caricaFile(const juce::File& file);
    std::string caricaAnalisi(const juce::File& file);
    std::string caricaSorgente(const juce::File& file);
    std::string caricaAccordatura(const juce::File& file);
    std::string caricaSessione(const juce::File& file);
    std::string esportaSessione(const juce::File& file);
    void togliAccordatura();

    // Cartella del progetto su questa macchina: radice per i percorsi relativi
    // e per la ricerca delle dipendenze. Si ricorda fra un Set e l'altro.
    void impostaCartellaProgetto(const juce::File& cartella, bool ricorda = true);
    juce::File cartellaProgetto() const;

    // Guida passo passo dell'editor. «Vista» si ricorda per macchina, come la
    // cartella progetto: la guida si apre da sola solo la prima volta.
    // Con SPECTROLITH_SENZA_IMPOSTAZIONI resta in memoria (test, CI).
    bool tutorialVisto() const;
    void segnaTutorialVisto(bool visto = true);
    // Passo a cui riprendere se la finestra si chiude a guida aperta.
    int passoTutorial() const { return passoTutorial_.load(); }
    void impostaPassoTutorial(int passo) { passoTutorial_.store(passo); }

    // --- Analisi dal plugin: su un thread in background, mai su quello audio ---
    // Finché l'analisi non è pronta si sente la precedente; poi il modello
    // cambia senza scatti (Motore::sostituisciModello) e l'SDIF si incorpora
    // nello stato. Un'analisi in corso viene annullata da quella nuova.
    std::string analizza(const juce::File& wav);
    // Rianalizza la sorgente della sessione con le opzioni attuali.
    std::string rianalizza();
    void annullaAnalisi();
    // Da 0 a 1 durante l'analisi; negativo quando non ce n'è una in corso.
    double avanzamentoAnalisi() const { return avanzamento_.load(); }
    bool analisiInCorso() const { return avanzamento_.load() >= 0.0; }
    // Per i test: attende la fine dell'analisi. false allo scadere del tempo.
    bool attendiAnalisi(int millisecondi);
    ris::OpzioniAnalisi opzioniAnalisi() const;
    // Vuoto se il valore è valido, altrimenti il motivo. Nomi di ris::descrizioneOpzioni().
    std::string impostaOpzioneAnalisi(const std::string& nome, const std::string& valore);
    void impostaOpzioniAnalisi(const ris::OpzioniAnalisi& op);
    // Scrive l'analisi incorporata come .sdif accanto alla sorgente e la usa come dipendenza.
    std::string salvaAnalisiAccanto();

    void salvaVariante(int indice);
    bool richiamaVariante(int indice);
    bool haVariante(int indice) const;

    // Copia della sessione con i parametri attuali.
    ris::Sessione sessioneCorrente() const;
    ris::RapportoDipendenze rapporto() const;
    std::string ultimoMessaggio() const;
    // L'editor mostra nella scheda Analisi solo i messaggi dell'analisi.
    enum class TipoMessaggio { Generico, Analisi, ErroreAnalisi };
    TipoMessaggio tipoUltimoMessaggio() const;
    // Aumenta quando cambiano analisi, sorgente, accordatura o dipendenze.
    int versione() const { return versione_.load(); }

    const ris::Motore& motore() const { return motore_; }
    juce::AudioProcessorValueTreeState& stato() { return parametri_; }
    juce::RangedAudioParameter* parametro(int indice) const { return ranged_[static_cast<std::size_t>(indice)]; }

private:
    class LavoroAnalisi;
    friend class LavoroAnalisi;
    void installaAnalisi(std::vector<std::uint8_t> dati, const juce::File& wav, const ris::OpzioniAnalisi& op,
                         int generazione, const std::string& riassunto);
    std::vector<std::string> radiciConSessione() const;
    void superaAnalisi();

    static BusesProperties proprietaBus();
    void ricaricaModello();
    void applicaValori(const ris::ValoriParametri& valori);
    ris::ValoriParametri valoriAttuali() const;
    std::vector<std::string> radici() const;
    void imposta(std::string messaggio, TipoMessaggio tipo = TipoMessaggio::Generico);

    juce::AudioProcessorValueTreeState parametri_;
    std::vector<std::atomic<float>*> grezzi_;
    std::vector<juce::RangedAudioParameter*> ranged_;
    ris::Motore motore_;
    std::vector<ris::EventoMidi> eventi_;

    mutable juce::CriticalSection blocco_;
    ris::Sessione sessione_;
    ris::RapportoDipendenze rapporto_;
    std::string messaggio_;
    TipoMessaggio tipoMessaggio_ = TipoMessaggio::Generico;
    juce::File cartellaProgetto_;
    std::atomic<int> versione_{0};
    std::atomic<int> passoTutorial_{0};

    std::unique_ptr<LavoroAnalisi> lavoro_;
    std::atomic<double> avanzamento_{-1.0};
    std::atomic<int> generazione_{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProcessoreSpectrolith)
};
