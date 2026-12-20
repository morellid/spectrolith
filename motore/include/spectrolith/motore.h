// Motore di risintesi additiva in tempo reale.
//
// Thread: impostaModello, impostaAccordatura e prepara si chiamano dal thread di
// controllo; elabora dal thread audio. Il thread audio non attende mai: se un
// caricamento è in corso, quel blocco esce in silenzio.
#pragma once

#include "spectrolith/accordatura.h"
#include "spectrolith/analisi.h"
#include "spectrolith/parametri.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace ris {

constexpr int MAX_VOCI = 16;
constexpr int LETTORI_PER_VOCE = 4;
constexpr int BLOCCO_CONTROLLO = 32; // campioni fra due aggiornamenti dei parametri di sintesi

struct Trasporto {
    bool valido = false;          // false: l'host non fornisce il trasporto
    bool inRiproduzione = false;
    double bpm = 120.0;
    double ppq = 0.0;             // quarti dall'inizio della sessione, al primo campione del blocco
    double secondi = 0.0;         // secondi dall'inizio della sessione, al primo campione del blocco
};

struct EventoMidi {
    int campione = 0; // posizione nel blocco
    std::uint8_t byte[3] = {0, 0, 0};
};

// Puntatori alle uscite stereo. Solo principale è obbligatoria.
struct Uscite {
    float* principale[2] = {nullptr, nullptr};
    float* tonale[2] = {nullptr, nullptr};
    float* rumore[2] = {nullptr, nullptr};
    float* pedale[2] = {nullptr, nullptr};
    float* originale[2] = {nullptr, nullptr};
};

// Analisi più audio della sorgente (facoltativo, per l'uscita "originale").
struct Modello {
    Analisi analisi;
    std::vector<std::vector<float>> sorgente;
    double sorgenteHz = 0.0;
};

struct StatoVisibile {
    std::array<std::atomic<float>, MAX_VOCI> testa{};   // secondi nel file; < -1e8 se la voce è spenta
    std::atomic<int> vociAttive{0};
    std::atomic<int> oscillatori{0};
    std::atomic<int> esclusiPerCapacita{0};             // nell'ultimo blocco
    StatoVisibile();
};

class Motore {
public:
    Motore();
    ~Motore();
    Motore(const Motore&) = delete;
    Motore& operator=(const Motore&) = delete;

    void prepara(double frequenzaCampionamento, int bloccoMassimo);
    // Sostituzione immediata: le voci si spengono. Per caricare a strumento fermo.
    void impostaModello(std::shared_ptr<const Modello> modello);
    // Sostituzione senza scatti mentre si suona: il thread audio sfuma l'uscita
    // in 10 ms, il modello cambia, l'uscita risale in 10 ms. Le voci restano
    // attive e continuano dalla stessa posizione nel nuovo modello. Se lo
    // strumento tace la sostituzione è immediata. Attende il thread audio al
    // massimo `attesaMassimaMs` (se l'host non elabora, cambia comunque).
    void sostituisciModello(std::shared_ptr<const Modello> modello, int attesaMassimaMs = 300);
    void impostaAccordatura(const Accordatura& accordatura);
    std::shared_ptr<const Modello> modello() const;
    Accordatura accordatura() const;

    // Valori reali dei parametri, letti a ogni blocco di controllo.
    ValoriParametri& parametri() { return parametri_; }
    const ValoriParametri& parametri() const { return parametri_; }

    void elabora(const Uscite& uscite, int campioni, const EventoMidi* eventi, int nEventi, const Trasporto& trasporto);
    void azzera();
    const StatoVisibile& stato() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    ValoriParametri parametri_;
};

} // namespace ris
