// Dati di analisi caricati da un file SDIF (vedi FORMATO.md).
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ris {

struct Parziale {
    int indice = 0;
    int canale = 0;       // 0 = mono, somma o sinistro; 1 = destro
    int primo = 0;        // primo frame
    bool esclusa = false; // escluso dall'analizzatore per capacità
    std::vector<float> freq, amp, fase;
    float freqMediana = 0.0f;
    float ampMedia = 0.0f;
    int rango = 0;        // 0 = parziale più energetico del suo canale

    int ultimo() const { return primo + static_cast<int>(freq.size()) - 1; }
};

struct EventoSorgente {
    double tempo = 0.0;   // secondi dall'inizio del file sorgente
    float accento = 1.0f; // 0-1, rispetto all'evento più forte
    float coda = 0.0f;    // secondi dal picco fino alla soglia di coda
    float attacco = 0.0f; // secondi dall'attacco al picco
};

struct Pausa {
    double inizio = 0.0, fine = 0.0;
};

struct Analisi {
    std::map<std::string, std::string> meta;
    double t0 = 0.0;    // tempo del frame 0, secondi dall'inizio del file
    double passo = 0.01;
    int nFrame = 0;
    int canali = 1;
    std::vector<Parziale> parziali; // inclusi ed esclusi
    std::vector<float> bandeBasso, bandeAlto;
    std::vector<std::vector<float>> rumore;  // per canale: nFrame * nBande
    std::vector<std::vector<float>> energia; // per canale: nFrame
    std::vector<EventoSorgente> eventi;
    std::vector<Pausa> pause;

    double fine() const { return t0 + (nFrame > 0 ? (nFrame - 1) * passo : 0.0); }
    double durata() const { return fine() - t0; }
    int nBande() const { return static_cast<int>(bandeBasso.size()); }
    double metaNumero(const std::string& chiave, double predefinito) const;
    std::string metaTesto(const std::string& chiave) const;
    // Calcola mediane, medie e ranghi dopo il caricamento.
    void completa();
};

// Legge un file SDIF da memoria. Accetta i file di Spectrolith e i 1TRC/RBEP di
// altri programmi (SPEAR, Loris). Lancia std::runtime_error se il file non è valido.
Analisi leggiSdif(const std::vector<std::uint8_t>& dati);
std::vector<std::uint8_t> leggiFileBinario(const std::string& percorso);

} // namespace ris
