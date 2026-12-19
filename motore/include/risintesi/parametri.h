// Tabella unica dei parametri: la usano motore, sessioni, CLI e plugin.
// Gli identificatori sono stabili: si salvano nelle sessioni e nei Set di Live.
#pragma once

#include <array>
#include <string>
#include <vector>

namespace ris {

enum P : int {
    // Lettura
    P_MODO_TESTINA, P_VELOCITA, P_POSIZIONE, P_SOSTA, P_RACCORDO_MS, P_CICLO, P_CICLO_INIZIO, P_CICLO_FINE,
    P_RILASCIO_CODA, P_RIPARTENZA, P_DISPERSIONE_S, P_RIALLINEA,
    // Gruppi di parziali
    P_DIVISIONE_1_HZ, P_DIVISIONE_2_HZ,
    P_G1_LIVELLO_DB, P_G1_MUTO, P_G1_SOLO, P_G1_PAN, P_G1_VELOCITA, P_G1_SCARTO_S, P_G1_TRASPOSIZIONE_ST,
    P_G1_SPOSTAMENTO_HZ, P_G1_RITARDO_MS, P_G1_CODA, P_G1_PULSA,
    P_G2_LIVELLO_DB, P_G2_MUTO, P_G2_SOLO, P_G2_PAN, P_G2_VELOCITA, P_G2_SCARTO_S, P_G2_TRASPOSIZIONE_ST,
    P_G2_SPOSTAMENTO_HZ, P_G2_RITARDO_MS, P_G2_CODA, P_G2_PULSA,
    P_G3_LIVELLO_DB, P_G3_MUTO, P_G3_SOLO, P_G3_PAN, P_G3_VELOCITA, P_G3_SCARTO_S, P_G3_TRASPOSIZIONE_ST,
    P_G3_SPOSTAMENTO_HZ, P_G3_RITARDO_MS, P_G3_CODA, P_G3_PULSA,
    // Spettro
    P_DENSITA, P_INCLINAZIONE, P_PARI_DISPARI, P_TONO_RUMORE, P_RUMORE_DB, P_PROFILO,
    // Intonazione
    P_RIFERIMENTO_HZ, P_NOTA_RIFERIMENTO, P_TRASPOSIZIONE_ST, P_FINE_CENT, P_FONTE_INTONAZIONE, P_BEND_SEMITONI,
    P_PEDALE, P_PEDALE_MODO, P_PEDALE_DB, P_PEDALE_ST,
    // Inviluppo
    P_ATTACCO_MS, P_DECADIMENTO_MS, P_SOSTEGNO, P_RILASCIO_MS, P_VELOCITY,
    // Pulsazione
    P_PULSAZIONE, P_INTERVALLO_MS, P_SINCRONIZZA, P_DIVISIONE, P_QUANTIZZAZIONE, P_NUMERO_IMPULSI,
    P_IMP_ATTACCO_MS, P_IMP_DURATA_MS, P_IMP_CODA_MS, P_IMP_INTENSITA, P_IMP_ACCENTO,
    // Spazio e uscite
    P_LARGHEZZA, P_MONO, P_LIVELLO_DB, P_ORIGINALE_DB,
    // Modulazione
    P_LFO1_FORMA, P_LFO1_HZ, P_LFO1_SYNC, P_LFO1_DIVISIONE,
    P_LFO2_FORMA, P_LFO2_HZ, P_LFO2_SYNC, P_LFO2_DIVISIONE,
    P_M1_SORGENTE, P_M1_DESTINAZIONE, P_M1_QUANTITA,
    P_M2_SORGENTE, P_M2_DESTINAZIONE, P_M2_QUANTITA,
    P_M3_SORGENTE, P_M3_DESTINAZIONE, P_M3_QUANTITA,
    P_M4_SORGENTE, P_M4_DESTINAZIONE, P_M4_QUANTITA,
    // Voci
    P_VOCI, P_CAPACITA,
    N_PARAMETRI
};

constexpr int PARAMETRI_PER_GRUPPO = P_G2_LIVELLO_DB - P_G1_LIVELLO_DB;
constexpr int N_GRUPPI = 3;
constexpr int N_SLOT_MODULAZIONE = 4;

enum class TipoParametro { Continuo, Intero, Interruttore, Scelta };

struct SpecParametro {
    std::string id;    // stabile, ASCII
    std::string nome;  // italiano, mostrato in Live
    std::string unita;
    TipoParametro tipo = TipoParametro::Continuo;
    float minimo = 0.0f, massimo = 1.0f, predefinito = 0.0f;
    float inclinazione = 1.0f; // >1 dà più risoluzione ai valori bassi (es. tempi)
    std::vector<std::string> scelte;
    bool automatizzabile = true;
};

const std::vector<SpecParametro>& specifiche();
int indiceDaId(const std::string& id); // -1 se sconosciuto

// Valori di scelta usati dal motore.
enum ModoTestina { TESTINA_LIBERA = 0, TESTINA_POSIZIONE, TESTINA_TRASPORTO };
enum Ripartenza { RIPARTI_A_OGNI_NOTA = 0, RIPARTI_PROSEGUI };
enum ModoPedale { PEDALE_CON_LE_VOCI = 0, PEDALE_SEMPRE };
enum FonteIntonazione { INTONAZIONE_INTERNA = 0, INTONAZIONE_HOST };
enum Pulsazione { PULSAZIONE_SPENTA = 0, PULSAZIONE_EVENTI_SORGENTE, PULSAZIONE_IMPULSI_GATE, PULSAZIONE_IMPULSI_LETTURE };
enum FormaLfo { LFO_SENO = 0, LFO_TRIANGOLO, LFO_RAMPA_SU, LFO_RAMPA_GIU, LFO_CASUALE_SMUSSATO, LFO_CAMPIONA };
enum SorgenteMod { MOD_NESSUNA = 0, MOD_LFO1, MOD_LFO2, MOD_VELOCITY, MOD_PRESSIONE, MOD_SLIDE, MOD_RUOTA, MOD_INVILUPPO };
enum DestinazioneMod {
    DEST_POSIZIONE = 0, DEST_VELOCITA, DEST_ALTEZZA, DEST_DENSITA, DEST_INCLINAZIONE, DEST_RUMORE,
    DEST_DISPERSIONE, DEST_SPAZIO, DEST_LIVELLO, N_DESTINAZIONI
};

// Durata in battiti (quarti) delle divisioni ritmiche, nell'ordine delle scelte.
double battitiDivisione(int scelta);
double battitiDivisioneLfo(int scelta);

using ValoriParametri = std::array<float, N_PARAMETRI>;
ValoriParametri valoriPredefiniti();
// Converte fra valore reale e valore normalizzato 0-1 (per l'host).
float valoreNormalizzato(int indice, float valore);
float valoreReale(int indice, float normalizzato);
float limita(int indice, float valore);

} // namespace ris
