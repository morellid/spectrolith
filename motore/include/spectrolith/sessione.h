// Sessione: tutto ciò che serve per richiamare uno stato dello strumento.
// È lo stesso documento JSON che il plugin salva nel Set di Live e che la CLI
// legge e scrive. Lo schema è descritto in FORMATO.md.
#pragma once

#include "spectrolith/accordatura.h"
#include "spectrolith/motore.h"
#include "spectrolith/parametri.h"
#include "spectrolith/percorsi.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ris {

constexpr int N_VARIANTI = 4; // A, B, C, D

struct Sessione {
    ValoriParametri parametri = valoriPredefiniti();
    Dipendenza analisi;
    std::vector<std::uint8_t> analisiDati; // SDIF incorporato; vuoto se solo per riferimento
    Dipendenza sorgente;
    Accordatura accordatura;
    std::string accordaturaPercorso;
    std::array<std::optional<ValoriParametri>, N_VARIANTI> varianti;
    int varianteAttiva = -1;
    std::string cartellaProgetto; // cartella usata per i percorsi relativi al salvataggio
    std::string note;
    // Opzioni dell'analisi fatta dal plugin, con i nomi della CLI (vedi
    // analizzatore.h): servono a rianalizzare con le stesse impostazioni.
    std::map<std::string, std::string> opzioniAnalisi;
};

std::string sessioneInJson(const Sessione& s, bool incorporaAnalisi = true);
// Lancia std::runtime_error se il testo non è una sessione valida. I parametri
// sconosciuti vengono ignorati, quelli mancanti restano al valore predefinito.
Sessione sessioneDaJson(const std::string& testo);

std::string base64(const std::vector<std::uint8_t>& dati);
std::vector<std::uint8_t> daBase64(const std::string& testo);

struct RapportoDipendenze {
    bool analisiDisponibile = false;
    std::string analisiDa;          // "incorporata" o percorso
    bool sorgenteDisponibile = false;
    std::string sorgenteDa;
    std::vector<std::string> mancanti;  // descrizioni in italiano
    std::vector<std::string> messaggi;
    std::string comeTesto() const;
};

// Carica analisi (incorporata o dal file) e audio della sorgente, se si trova.
// Non lancia per dipendenze mancanti: le descrive nel rapporto.
std::shared_ptr<Modello> caricaModello(const Sessione& s, const std::vector<std::string>& radici,
                                       const FileSystem& fs, RapportoDipendenze& rapporto);

// Legge un file di accordatura dall'estensione: .ascl, .scl o .kbm (con l'SCL accanto).
Accordatura leggiAccordatura(const std::string& percorso, const std::string& percorsoKbm = {});

// Testo UTF-8 di un file.
std::string leggiTesto(const std::string& percorso);

} // namespace ris
