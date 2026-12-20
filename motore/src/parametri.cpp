#include "spectrolith/parametri.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace ris {

namespace {

SpecParametro continuo(std::string id, std::string nome, std::string unita, float mn, float mx, float pred,
                       float inclinazione = 1.0f) {
    SpecParametro s;
    s.id = std::move(id);
    s.nome = std::move(nome);
    s.unita = std::move(unita);
    s.minimo = mn;
    s.massimo = mx;
    s.predefinito = pred;
    s.inclinazione = inclinazione;
    return s;
}

SpecParametro intero(std::string id, std::string nome, float mn, float mx, float pred) {
    SpecParametro s = continuo(std::move(id), std::move(nome), "", mn, mx, pred);
    s.tipo = TipoParametro::Intero;
    return s;
}

SpecParametro interruttore(std::string id, std::string nome, bool pred) {
    SpecParametro s = continuo(std::move(id), std::move(nome), "", 0.0f, 1.0f, pred ? 1.0f : 0.0f);
    s.tipo = TipoParametro::Interruttore;
    return s;
}

SpecParametro scelta(std::string id, std::string nome, std::vector<std::string> scelte, int pred) {
    SpecParametro s = continuo(std::move(id), std::move(nome), "", 0.0f, float(scelte.size() - 1), float(pred));
    s.tipo = TipoParametro::Scelta;
    s.scelte = std::move(scelte);
    return s;
}

const std::vector<std::string> DIVISIONI = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                                            "1/2T", "1/4T", "1/8T", "1/16T", "1/32T"};
const std::vector<std::string> DIVISIONI_LFO = {"8/1", "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T"};
const std::vector<std::string> SORGENTI = {"nessuna", "LFO 1", "LFO 2", "velocity", "pressione",
                                           "slide (CC74)", "ruota (CC1)", "inviluppo"};
const std::vector<std::string> DESTINAZIONI = {"posizione", "velocità", "altezza", "densità", "equilibrio spettrale",
                                               "rumore", "dispersione", "spazio", "livello"};
const std::vector<std::string> FORME = {"seno", "triangolo", "rampa su", "rampa giù", "casuale smussato",
                                        "campiona e tieni"};

std::vector<SpecParametro> costruisci() {
    std::vector<SpecParametro> v(N_PARAMETRI);
    v[P_MODO_TESTINA] = scelta("modo_testina", "Testina", {"libera", "posizione", "trasporto"}, TESTINA_LIBERA);
    v[P_VELOCITA] = continuo("velocita", "Velocità di lettura", "x", -4.0f, 4.0f, 1.0f);
    v[P_POSIZIONE] = continuo("posizione", "Posizione", "", 0.0f, 1.0f, 0.0f);
    v[P_SOSTA] = interruttore("sosta", "Sosta", false);
    v[P_RACCORDO_MS] = continuo("raccordo_ms", "Raccordo", "ms", 1.0f, 5000.0f, 150.0f, 3.0f);
    v[P_CICLO] = interruttore("ciclo", "Regione ciclica", false);
    v[P_CICLO_INIZIO] = continuo("ciclo_inizio", "Inizio regione", "", 0.0f, 1.0f, 0.0f);
    v[P_CICLO_FINE] = continuo("ciclo_fine", "Fine regione", "", 0.0f, 1.0f, 1.0f);
    v[P_RILASCIO_CODA] = interruttore("rilascio_coda", "Al rilascio verso la coda", false);
    v[P_RIPARTENZA] = scelta("ripartenza", "Nuova nota", {"riparte", "prosegue"}, RIPARTI_A_OGNI_NOTA);
    v[P_DISPERSIONE_S] = continuo("dispersione_s", "Dispersione temporale", "s", -5.0f, 5.0f, 0.0f);
    v[P_RIALLINEA] = interruttore("riallinea", "Riallinea i gruppi", false);
    v[P_DIVISIONE_1_HZ] = continuo("divisione_1_hz", "Divisione basso/medio", "Hz", 20.0f, 20000.0f, 500.0f, 4.0f);
    v[P_DIVISIONE_2_HZ] = continuo("divisione_2_hz", "Divisione medio/alto", "Hz", 20.0f, 20000.0f, 2000.0f, 4.0f);
    const char* nomiGruppo[N_GRUPPI] = {"basso", "medio", "alto"};
    for (int g = 0; g < N_GRUPPI; ++g) {
        const int b = P_G1_LIVELLO_DB + g * PARAMETRI_PER_GRUPPO;
        const std::string pre = "g" + std::to_string(g + 1) + "_";
        const std::string nome = std::string(" ") + nomiGruppo[g];
        v[b + 0] = continuo(pre + "livello_db", "Livello" + nome, "dB", -60.0f, 12.0f, 0.0f);
        v[b + 1] = interruttore(pre + "muto", "Muto" + nome, false);
        v[b + 2] = interruttore(pre + "solo", "Solo" + nome, false);
        v[b + 3] = continuo(pre + "pan", "Pan" + nome, "", -1.0f, 1.0f, 0.0f);
        v[b + 4] = continuo(pre + "velocita", "Velocità" + nome, "x", -4.0f, 4.0f, 1.0f);
        v[b + 5] = continuo(pre + "scarto_s", "Scarto" + nome, "s", -10.0f, 10.0f, 0.0f);
        v[b + 6] = continuo(pre + "trasposizione_st", "Trasposizione" + nome, "st", -24.0f, 24.0f, 0.0f);
        v[b + 7] = continuo(pre + "spostamento_hz", "Spostamento" + nome, "Hz", -1000.0f, 1000.0f, 0.0f);
        v[b + 8] = continuo(pre + "ritardo_ms", "Ritardo ingresso" + nome, "ms", 0.0f, 10000.0f, 0.0f, 3.0f);
        v[b + 9] = continuo(pre + "coda", "Coda" + nome, "x", 0.1f, 10.0f, 1.0f, 2.0f);
        v[b + 10] = interruttore(pre + "pulsa", "Pulsazione" + nome, true);
    }
    v[P_DENSITA] = continuo("densita", "Densità", "", 0.0f, 1.0f, 1.0f);
    v[P_INCLINAZIONE] = continuo("inclinazione", "Equilibrio spettrale", "dB/ott", -24.0f, 24.0f, 0.0f);
    v[P_PARI_DISPARI] = continuo("pari_dispari", "Pari/dispari", "", -1.0f, 1.0f, 0.0f);
    v[P_TONO_RUMORE] = continuo("tono_rumore", "Toni/soffio", "", -1.0f, 1.0f, 0.0f);
    v[P_RUMORE_DB] = continuo("rumore_db", "Rumore", "dB", -60.0f, 12.0f, 0.0f);
    v[P_PROFILO] = continuo("profilo", "Profilo dinamico misurato", "", 0.0f, 1.0f, 1.0f);
    v[P_RIFERIMENTO_HZ] = continuo("riferimento_hz", "Riferimento del materiale", "Hz", 0.0f, 20000.0f, 0.0f, 4.0f);
    v[P_NOTA_RIFERIMENTO] = intero("nota_riferimento", "Nota di riferimento", 0.0f, 127.0f, 60.0f);
    v[P_TRASPOSIZIONE_ST] = continuo("trasposizione_st", "Trasposizione voce", "st", -48.0f, 48.0f, 0.0f);
    v[P_FINE_CENT] = continuo("fine_cent", "Intonazione fine", "cent", -100.0f, 100.0f, 0.0f);
    v[P_FONTE_INTONAZIONE] = scelta("fonte_intonazione", "Intonazione", {"interna", "dall'host (MPE)"}, INTONAZIONE_INTERNA);
    v[P_BEND_SEMITONI] = continuo("bend_semitoni", "Estensione bend", "st", 1.0f, 96.0f, 48.0f);
    v[P_PEDALE] = interruttore("pedale", "Pedale", false);
    v[P_PEDALE_MODO] = scelta("pedale_modo", "Il pedale suona", {"con le voci", "sempre"}, PEDALE_CON_LE_VOCI);
    // Relativo all'RMS dei toni dell'analisi su un canale: -8 dB lo tiene sotto la risintesi
    // qualunque sia il livello della registrazione.
    v[P_PEDALE_DB] = continuo("pedale_db", "Livello pedale rispetto ai toni", "dB", -60.0f, 12.0f, -8.0f);
    v[P_PEDALE_ST] = continuo("pedale_st", "Trasposizione pedale", "st", -48.0f, 48.0f, 0.0f);
    v[P_ATTACCO_MS] = continuo("attacco_ms", "Attacco", "ms", 0.0f, 20000.0f, 10.0f, 3.0f);
    v[P_DECADIMENTO_MS] = continuo("decadimento_ms", "Decadimento", "ms", 0.0f, 20000.0f, 200.0f, 3.0f);
    v[P_SOSTEGNO] = continuo("sostegno", "Sostegno", "", 0.0f, 1.0f, 1.0f);
    v[P_RILASCIO_MS] = continuo("rilascio_ms", "Rilascio", "ms", 0.0f, 30000.0f, 500.0f, 3.0f);
    v[P_VELOCITY] = continuo("velocity", "Sensibilità velocity", "", 0.0f, 1.0f, 0.5f);
    v[P_PULSAZIONE] = scelta("pulsazione", "Pulsazione",
                             {"spenta", "eventi della sorgente", "impulsi sul suono", "impulsi con nuove letture"},
                             PULSAZIONE_SPENTA);
    v[P_INTERVALLO_MS] = continuo("intervallo_ms", "Intervallo", "ms", 10.0f, 10000.0f, 333.4f, 3.0f);
    v[P_SINCRONIZZA] = interruttore("sincronizza", "Sincronizza al trasporto", false);
    v[P_DIVISIONE] = scelta("divisione", "Divisione", DIVISIONI, 8);
    v[P_QUANTIZZAZIONE] = continuo("quantizzazione", "Quantizzazione", "", 0.0f, 1.0f, 0.0f);
    v[P_NUMERO_IMPULSI] = intero("numero_impulsi", "Numero di impulsi (0 = senza fine)", 0.0f, 1024.0f, 0.0f);
    v[P_IMP_ATTACCO_MS] = continuo("imp_attacco_ms", "Attacco impulso", "ms", 0.0f, 1000.0f, 1.0f, 3.0f);
    v[P_IMP_DURATA_MS] = continuo("imp_durata_ms", "Durata impulso (0 = dalla sorgente)", "ms", 0.0f, 10000.0f, 0.0f, 3.0f);
    v[P_IMP_CODA_MS] = continuo("imp_coda_ms", "Coda impulso", "ms", 1.0f, 20000.0f, 30.0f, 3.0f);
    v[P_IMP_INTENSITA] = continuo("imp_intensita", "Intensità impulso", "", 0.0f, 1.0f, 1.0f);
    v[P_IMP_ACCENTO] = continuo("imp_accento", "Accenti della sorgente", "", 0.0f, 1.0f, 0.0f);
    v[P_LARGHEZZA] = continuo("larghezza", "Spazio", "", 0.0f, 1.0f, 1.0f);
    v[P_MONO] = interruttore("mono", "Controllo mono", false);
    v[P_LIVELLO_DB] = continuo("livello_db", "Livello", "dB", -60.0f, 12.0f, 0.0f);
    v[P_ORIGINALE_DB] = continuo("originale_db", "Originale nel mix (-60 = spento)", "dB", -60.0f, 12.0f, -60.0f);
    for (int l = 0; l < 2; ++l) {
        const int b = l == 0 ? P_LFO1_FORMA : P_LFO2_FORMA;
        const std::string pre = "lfo" + std::to_string(l + 1) + "_";
        const std::string nome = " LFO " + std::to_string(l + 1);
        v[b + 0] = scelta(pre + "forma", "Forma" + nome, FORME, LFO_SENO);
        v[b + 1] = continuo(pre + "hz", "Frequenza" + nome, "Hz", 0.01f, 20.0f, 0.25f, 3.0f);
        v[b + 2] = interruttore(pre + "sync", "Sincronizza" + nome, false);
        v[b + 3] = scelta(pre + "divisione", "Divisione" + nome, DIVISIONI_LFO, 3);
    }
    for (int m = 0; m < N_SLOT_MODULAZIONE; ++m) {
        const int b = P_M1_SORGENTE + 3 * m;
        const std::string pre = "m" + std::to_string(m + 1) + "_";
        const std::string nome = " mod " + std::to_string(m + 1);
        v[b + 0] = scelta(pre + "sorgente", "Sorgente" + nome, SORGENTI, MOD_NESSUNA);
        v[b + 1] = scelta(pre + "destinazione", "Destinazione" + nome, DESTINAZIONI, DEST_POSIZIONE);
        v[b + 2] = continuo(pre + "quantita", "Quantità" + nome, "", -1.0f, 1.0f, 0.0f);
    }
    v[P_VOCI] = intero("voci", "Voci", 1.0f, 16.0f, 8.0f);
    v[P_CAPACITA] = intero("capacita", "Oscillatori per lettura", 8.0f, 1024.0f, 256.0f);
    v[P_VOCI].automatizzabile = false;
    v[P_CAPACITA].automatizzabile = false;
    return v;
}

} // namespace

const std::vector<SpecParametro>& specifiche() {
    static const std::vector<SpecParametro> s = costruisci();
    return s;
}

int indiceDaId(const std::string& id) {
    static const std::unordered_map<std::string, int> mappa = [] {
        std::unordered_map<std::string, int> m;
        const auto& s = specifiche();
        for (int i = 0; i < N_PARAMETRI; ++i) m[s[static_cast<std::size_t>(i)].id] = i;
        return m;
    }();
    auto it = mappa.find(id);
    return it == mappa.end() ? -1 : it->second;
}

double battitiDivisione(int scelta) {
    static const double v[] = {4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 4.0 / 3, 2.0 / 3, 1.0 / 3, 1.0 / 6, 1.0 / 12};
    return v[std::clamp(scelta, 0, 10)];
}

double battitiDivisioneLfo(int scelta) {
    static const double v[] = {32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3, 1.0 / 3};
    return v[std::clamp(scelta, 0, 9)];
}

ValoriParametri valoriPredefiniti() {
    ValoriParametri v{};
    const auto& s = specifiche();
    for (int i = 0; i < N_PARAMETRI; ++i) v[static_cast<std::size_t>(i)] = s[static_cast<std::size_t>(i)].predefinito;
    return v;
}

float limita(int indice, float valore) {
    const auto& s = specifiche()[static_cast<std::size_t>(indice)];
    float v = std::clamp(valore, s.minimo, s.massimo);
    if (s.tipo != TipoParametro::Continuo) return std::round(v);
    // Cinque cifre significative: il passaggio per il valore normalizzato in float
    // (host, Set di Live) riporta 10 ms a 9,99999 ms; così salva e richiama è esatto.
    if (v != 0.0f && std::isfinite(v)) {
        const double q = std::pow(10.0, std::floor(std::log10(std::abs(double(v)))) - 4.0);
        v = std::clamp(float(std::round(double(v) / q) * q), s.minimo, s.massimo);
    }
    return v;
}

float valoreNormalizzato(int indice, float valore) {
    const auto& s = specifiche()[static_cast<std::size_t>(indice)];
    const float x = (limita(indice, valore) - s.minimo) / (s.massimo - s.minimo);
    return s.inclinazione == 1.0f ? x : std::pow(x, 1.0f / s.inclinazione);
}

float valoreReale(int indice, float normalizzato) {
    const auto& s = specifiche()[static_cast<std::size_t>(indice)];
    float x = std::clamp(normalizzato, 0.0f, 1.0f);
    if (s.inclinazione != 1.0f) x = std::pow(x, s.inclinazione);
    return limita(indice, s.minimo + x * (s.massimo - s.minimo));
}

} // namespace ris
