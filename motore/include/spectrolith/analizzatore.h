// Analizzatore sinusoidale: la stessa analisi del pacchetto Python
// `analisi/` (vedi FORMATO.md), senza dipendenze esterne. Lo usano il plugin,
// l'app Standalone, `spectrolith-render analizza` e i test.
//
// Thread: le funzioni non hanno stato condiviso; si possono chiamare da
// qualsiasi thread tranne quello audio, perché allocano e durano secondi.
#pragma once

#include "spectrolith/analisi.h"
#include "spectrolith/wav.h"

#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace ris {

// Nomi e valori predefiniti identici alla CLI Python (`spectrolith analizza`).
struct OpzioniEventi {
    double salitaDb = 12.0;
    double sogliaDb = -40.0;
    double distanzaMs = 50.0;
    double codaDb = 30.0;
    double pausaDb = -40.0;
    double pausaMinimaMs = 200.0;
};

struct OpzioniAnalisi {
    std::string canale = "auto"; // auto, L, R, somma, LR
    double inizio = 0.0;         // secondi dall'inizio del file
    double fine = -1.0;          // secondi; negativo = fino alla fine
    double bandaMin = 20.0;
    double bandaMax = 20000.0;
    double finestraMs = 85.0;
    double passoMs = 0.0;        // 0 = un quarto della finestra
    std::string tipoFinestra = "blackmanharris"; // blackmanharris, hann
    int zeroPadding = 2;
    double sogliaDb = -80.0;
    double dinamicaDb = 60.0;
    double separazioneHz = 0.0;
    double tolleranzaCent = 50.0;
    double durataMinimaMs = 50.0;
    int capacita = 128;
    double riferimentoHz = 0.0;
    int bandePerOttava = 3;
    OpzioniEventi eventi;
};

// Descrizione delle opzioni per la CLI e per il pannello del plugin: un'unica
// tabella, così nomi e valori predefiniti restano gli stessi ovunque. Il nome
// è quello dell'opzione della CLI senza "--" (la CLI scrive --banda MIN MAX,
// qui sono banda-min e banda-max).
struct DescrizioneOpzione {
    std::string nome;
    std::string etichetta;            // breve, in italiano
    std::string unita;
    std::vector<std::string> scelte;  // non vuoto per canale e tipo-finestra
    double minimo = 0.0, massimo = 0.0;
    bool intero = false;
    bool facoltativo = false;         // vuoto = automatico (fine, passo-ms)
    std::string aiuto;
};
const std::vector<DescrizioneOpzione>& descrizioneOpzioni();
// Valore come testo ("" per un facoltativo non impostato). Lancia
// std::invalid_argument per un nome sconosciuto o un valore non valido.
std::string opzioneComeTesto(const OpzioniAnalisi& op, const std::string& nome);
void impostaOpzione(OpzioniAnalisi& op, const std::string& nome, const std::string& valore);

// Avanzamento da 0 a 1. Restituisce false per annullare l'analisi.
using Avanzamento = std::function<bool(double)>;

struct AnalisiAnnullata : std::runtime_error {
    AnalisiAnnullata() : std::runtime_error("analisi annullata") {}
};

// Analizza un segnale già in memoria. `metaSorgente` si aggiunge ai metadati
// (sorgente_percorso, sorgente_nome, sorgente_sha256). Lancia
// std::invalid_argument per opzioni non valide e AnalisiAnnullata se
// `avanzamento` restituisce false. Il risultato è già completato (completa()).
Analisi analizzaSegnale(const AudioWav& audio, const OpzioniAnalisi& op,
                        const std::map<std::string, std::string>& metaSorgente = {},
                        const Avanzamento& avanzamento = {});

// Legge il WAV, lo analizza e aggiunge percorso, nome e SHA-256 della sorgente.
Analisi analizzaFile(const std::string& percorso, const OpzioniAnalisi& op, const Avanzamento& avanzamento = {});

// Serializza nel formato di FORMATO.md, con la stessa disposizione dei frame
// dello scrittore Python. leggiSdif(scriviSdif(a)) ridà l'analisi.
std::vector<std::uint8_t> scriviSdif(const Analisi& analisi);
void scriviFileSdif(const std::string& percorso, const Analisi& analisi);

// Bande a frazione d'ottava centrate sulla serie che passa per 1 kHz.
std::vector<std::pair<double, double>> bandeRumore(double fmin, double fmax, int perOttava);

// Numero come lo scrive Python con repr(): la cifra più corta che si rilegge uguale.
std::string numeroComePython(double x);

} // namespace ris
