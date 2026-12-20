#include "spectrolith/motore.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstring>
#include <mutex>

namespace ris {

namespace {

constexpr double DUE_PI = 6.283185307179586;
constexpr double LN_1000 = 6.907755278982137; // decadimento esponenziale fino a -60 dB
constexpr float TESTA_SPENTA = -1.0e9f;

float dbAGuadagno(float db) { return db <= -60.0f ? 0.0f : std::pow(10.0f, db / 20.0f); }

// Generatore pseudo-casuale deterministico (xorshift32): rende ripetibili i render.
struct Casuale {
    std::uint32_t s = 0x9E3779B9u;
    void semina(std::uint32_t v) { s = v ? v : 0x9E3779B9u; }
    std::uint32_t prossimo() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    // Uniforme in [-1, 1).
    float bipolare() { return float(prossimo() >> 8) * (2.0f / 16777216.0f) - 1.0f; }
};

struct Inviluppo {
    enum Fase { SPENTO, RITARDO, ATTACCO, DECADIMENTO, SOSTEGNO, RILASCIO };
    Fase fase = SPENTO;
    double v = 0.0, t = 0.0, da = 0.0;

    void avvia() {
        fase = RITARDO;
        t = 0.0;
        v = 0.0;
    }
    void rilascia() {
        if (fase == SPENTO || fase == RILASCIO) return;
        if (fase == RITARDO) {
            fase = SPENTO;
            v = 0.0;
            return;
        }
        fase = RILASCIO;
        t = 0.0;
        da = v;
    }
    bool attivo() const { return fase != SPENTO; }
    double passo(double dt, double ritardo, double att, double dec, double sus, double ril) {
        t += dt;
        for (int giri = 0; giri < 4; ++giri) {
            switch (fase) {
            case SPENTO:
                v = 0.0;
                return v;
            case RITARDO:
                if (t < ritardo) {
                    v = 0.0;
                    return v;
                }
                t -= ritardo;
                fase = ATTACCO;
                continue;
            case ATTACCO:
                if (att > 0.0 && t < att) {
                    v = t / att;
                    return v;
                }
                t -= att;
                fase = DECADIMENTO;
                continue;
            case DECADIMENTO:
                if (dec > 0.0 && t < dec) {
                    v = 1.0 - (1.0 - sus) * (t / dec);
                    return v;
                }
                fase = SOSTEGNO;
                continue;
            case SOSTEGNO:
                v = sus;
                return v;
            case RILASCIO:
                if (ril <= 0.0 || t >= ril) {
                    fase = SPENTO;
                    v = 0.0;
                    return v;
                }
                v = da * std::exp(-LN_1000 * t / ril);
                return v;
            }
        }
        return v;
    }
};

// Inviluppo di un impulso: attacco lineare, tenuta, coda esponenziale fino a -60 dB.
struct Impulso {
    bool attivo = false;
    double eta = 0.0;
    float picco = 1.0f, attacco = 0.001f, durata = 0.1f, coda = 0.03f;

    double valore() const {
        if (!attivo) return 0.0;
        if (eta < 0.0) return 0.0;
        if (eta < attacco) return picco * eta / attacco;
        if (eta < attacco + durata) return picco;
        return picco * std::exp(-LN_1000 * (eta - attacco - durata) / coda);
    }
    void avanza(double dt) {
        if (!attivo) return;
        eta += dt;
        if (eta > double(attacco) + durata + coda) attivo = false;
    }
};

struct Oscillatore {
    float c = 1.0f, s = 0.0f;
    float gl = 0.0f, gr = 0.0f; // ampiezza per canale, all'ultimo campione
    bool attivo = false;
};

struct FiltroRumore {
    float z1 = 0.0f, z2 = 0.0f;
    float gl = 0.0f, gr = 0.0f;
};

struct Lettore {
    bool attivo = false;
    double testa = 0.0;
    std::array<double, N_GRUPPI> deriva{};
    int ritardo = 0;   // campioni di silenzio all'inizio del blocco corrente
    bool chicco = false; // lettura avviata da un impulso, con inviluppo proprio
    Impulso inviluppo;
    double inviluppoPrecedente = 0.0;
    std::vector<Oscillatore> osc;
    std::vector<FiltroRumore> filtri;
    Casuale rumore;
};

struct Voce {
    bool attiva = false;
    int canale = 0, nota = 60;
    float velocity = 1.0f;
    std::uint64_t ordine = 0;
    bool rilasciata = false, sostenuta = false, cicloDisattivato = false;
    Inviluppo invVoce;
    std::array<Inviluppo, N_GRUPPI> invGruppi;
    std::array<double, N_GRUPPI> gruppiPrecedenti{};
    std::array<Lettore, LETTORI_PER_VOCE> lettori;
    double velocitaEffettiva = 1.0;
    double posizioneLisciata = 0.0;
    double testa = 0.0;                    // testina continua della voce
    std::array<double, N_GRUPPI> deriva{}; // scarto accumulato dai gruppi con velocità diversa
    // Pulsazione
    double tempo = 0.0;      // secondi dalla nota
    double ppqNota = 0.0;
    double ppqInterno = 0.0; // quarti dalla nota quando l'host è fermo
    int impulsi = 0;
    int prossimoEvento = 0;
    std::array<Impulso, 8> gate;
    double gatePrecedente = 0.0;
    double testaPrecedente = 0.0;
};

struct Lfo {
    double fase = 0.0;
    float valore = 0.0f, da = 0.0f, a = 0.0f;
    Casuale caso;
};

float formaLfo(int forma, double fase, Lfo& l, bool nuovoCiclo) {
    if (nuovoCiclo) {
        l.da = l.a;
        l.a = l.caso.bipolare();
    }
    switch (forma) {
    case LFO_SENO: return float(std::sin(DUE_PI * fase));
    case LFO_TRIANGOLO: return float(fase < 0.5 ? 4.0 * fase - 1.0 : 3.0 - 4.0 * fase);
    case LFO_RAMPA_SU: return float(2.0 * fase - 1.0);
    case LFO_RAMPA_GIU: return float(1.0 - 2.0 * fase);
    case LFO_CASUALE_SMUSSATO: {
        const double k = 0.5 - 0.5 * std::cos(3.141592653589793 * fase);
        return float(l.da + (l.a - l.da) * k);
    }
    case LFO_CAMPIONA: return l.a;
    default: return 0.0f;
    }
}

} // namespace

StatoVisibile::StatoVisibile() {
    for (auto& t : testa) t.store(TESTA_SPENTA);
}

struct Motore::Impl {
    mutable std::mutex blocco;
    double sr = 48000.0;
    std::shared_ptr<const Modello> modello;
    Accordatura accordatura;
    std::array<Voce, MAX_VOCI> voci;
    std::uint64_t contatore = 0;
    std::array<float, 16> bend{}, pressione{}, slide{};
    std::array<bool, 16> pedaleSostegno{};
    float ruota = 0.0f;
    double ultimaTesta = 0.0;
    bool ultimaTestaValida = false;
    std::array<Lfo, 2> lfo;
    float pedaleGuadagno = 0.0f;
    // RMS tipico dei toni dell'analisi su un canale, a impostazioni neutre: base del livello del pedale.
    double livelloToni = 0.0;
    double pedaleFase = 0.0;
    double testaOriginale = 0.0;
    bool riallineaPrecedente = false;
    StatoVisibile stato;
    // Dissolvenza per sostituire il modello senza scatti (vedi sostituisciModello).
    float dissolvenza = 1.0f;                // guadagno attuale, solo thread audio
    std::atomic<bool> silenzia{false};       // richiesta del thread di controllo
    std::atomic<bool> silenziato{false};     // risposta del thread audio: uscita a zero
    std::atomic<bool> suona{false};          // nell'ultimo blocco qualcosa suonava

    // Dati per parziale ricalcolati quando cambia il modello.
    std::vector<float> posizioneLog; // 0-1 per la dispersione
    std::vector<int> inclusiPerCanale;
    float fMinLog = 0.0f, fMaxLog = 1.0f;

    // Accumulatori del blocco di controllo.
    std::array<float, BLOCCO_CONTROLLO> tonL{}, tonR{}, rumL{}, rumR{};
    std::vector<int> candidati;
    std::vector<float> obiettivi;
    std::vector<float> freqObiettivo;
    std::vector<float> panObiettivo;
    int esclusiBlocco = 0, oscillatoriBlocco = 0;

    // conservaVoci: le voci e le loro letture restano attive (sostituzione
    // senza scatti); gli oscillatori ripartono da ampiezza zero.
    void preparaModello(bool conservaVoci = false) {
        posizioneLog.clear();
        livelloToni = 0.0;
        inclusiPerCanale.assign(2, 0);
        if (!modello) return;
        const Analisi& a = modello->analisi;
        float fmin = 1e9f, fmax = 0.0f;
        for (const auto& p : a.parziali) {
            if (p.esclusa || p.freqMediana <= 0) continue;
            fmin = std::min(fmin, p.freqMediana);
            fmax = std::max(fmax, p.freqMediana);
            inclusiPerCanale[static_cast<std::size_t>(std::clamp(p.canale, 0, 1))]++;
        }
        if (fmax <= fmin) {
            fmin = 20.0f;
            fmax = 20000.0f;
        }
        fMinLog = std::log2(fmin);
        fMaxLog = std::log2(fmax);
        // Media di potenza sui frame in cui suona qualcosa. Ogni parziale ha potenza amp²/2,
        // divisa fra i due canali dal pan a potenza costante.
        {
            std::vector<double> potenza(static_cast<std::size_t>(std::max(0, a.nFrame)), 0.0);
            for (const auto& p : a.parziali) {
                if (p.esclusa) continue;
                for (std::size_t k = 0; k < p.amp.size(); ++k) {
                    const std::size_t f = static_cast<std::size_t>(p.primo) + k;
                    if (f < potenza.size()) potenza[f] += 0.25 * double(p.amp[k]) * double(p.amp[k]);
                }
            }
            double somma = 0.0;
            int frame = 0;
            for (double w : potenza)
                if (w > 0.0) {
                    somma += w;
                    ++frame;
                }
            livelloToni = frame > 0 ? std::sqrt(somma / frame) : 0.0;
        }
        posizioneLog.resize(a.parziali.size());
        for (std::size_t i = 0; i < a.parziali.size(); ++i) posizioneLog[i] = posizioneLogaritmica(a.parziali[i].freqMediana);
        const std::size_t nf = std::size_t(a.canali) * std::size_t(a.nBande());
        for (auto& v : voci)
            for (auto& l : v.lettori) {
                l.osc.assign(a.parziali.size(), Oscillatore{});
                l.filtri.assign(nf, FiltroRumore{});
                if (!conservaVoci) l.attivo = false;
            }
        candidati.reserve(a.parziali.size());
        obiettivi.assign(a.parziali.size(), 0.0f);
        freqObiettivo.assign(a.parziali.size(), 0.0f);
        panObiettivo.assign(a.parziali.size(), 0.0f);
    }

    float posizioneLogaritmica(float f) const {
        if (f <= 0) return 0.0f;
        return std::clamp((std::log2(f) - fMinLog) / std::max(1e-6f, fMaxLog - fMinLog), 0.0f, 1.0f);
    }

    void azzeraVoci() {
        for (auto& v : voci) {
            v.attiva = false;
            for (auto& l : v.lettori) l.attivo = false;
        }
        for (auto& t : stato.testa) t.store(TESTA_SPENTA);
    }
};

Motore::Motore() : impl_(std::make_unique<Impl>()), parametri_(valoriPredefiniti()) {}
Motore::~Motore() = default;

void Motore::prepara(double frequenzaCampionamento, int) {
    std::lock_guard<std::mutex> g(impl_->blocco);
    impl_->sr = frequenzaCampionamento;
    impl_->azzeraVoci();
}

void Motore::impostaModello(std::shared_ptr<const Modello> modello) {
    std::lock_guard<std::mutex> g(impl_->blocco);
    impl_->modello = std::move(modello);
    impl_->azzeraVoci();
    impl_->preparaModello();
}

void Motore::sostituisciModello(std::shared_ptr<const Modello> modello, int attesaMassimaMs) {
    Impl& m = *impl_;
    if (m.suona.load()) {
        m.silenziato.store(false);
        m.silenzia.store(true);
        const auto limite = std::chrono::steady_clock::now() + std::chrono::milliseconds(attesaMassimaMs);
        while (!m.silenziato.load() && std::chrono::steady_clock::now() < limite)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    {
        std::lock_guard<std::mutex> g(m.blocco);
        m.modello = std::move(modello);
        // Senza modello le voci non hanno da dove leggere.
        if (!m.modello) m.azzeraVoci();
        m.preparaModello(true);
        m.silenziato.store(false);
        m.silenzia.store(false);
    }
}

void Motore::impostaAccordatura(const Accordatura& accordatura) {
    std::lock_guard<std::mutex> g(impl_->blocco);
    impl_->accordatura = accordatura;
}

std::shared_ptr<const Modello> Motore::modello() const {
    std::lock_guard<std::mutex> g(impl_->blocco);
    return impl_->modello;
}

Accordatura Motore::accordatura() const {
    std::lock_guard<std::mutex> g(impl_->blocco);
    return impl_->accordatura;
}

void Motore::azzera() {
    std::lock_guard<std::mutex> g(impl_->blocco);
    impl_->azzeraVoci();
}

const StatoVisibile& Motore::stato() const { return impl_->stato; }

namespace {

struct Contesto {
    // Valori validi per un blocco di controllo.
    const ValoriParametri* p = nullptr;
    const Analisi* a = nullptr;
    double sr = 48000.0, dt = 0.0;
    int n = 0;
    float lfo[2] = {0, 0};
    float ruota = 0.0f;
    double riferimentoMateriale = 0.0;
    bool solo = false;
    float guadagnoGruppo[N_GRUPPI] = {1, 1, 1};
    float rapportoGruppo[N_GRUPPI] = {1, 1, 1};
    double ppqBlocco = 0.0, secondiBlocco = 0.0;
    bool trasportoAttivo = false;
    double bpm = 120.0;
    int capacita = 256;
    bool riallinea = false;
    float pv(int i) const { return (*p)[static_cast<std::size_t>(i)]; }
    float pg(int g, int k) const { return pv(P_G1_LIVELLO_DB + g * PARAMETRI_PER_GRUPPO + k); }
};

int gruppoDi(const Contesto& c, float freq) {
    const float d1 = std::min(c.pv(P_DIVISIONE_1_HZ), c.pv(P_DIVISIONE_2_HZ));
    const float d2 = std::max(c.pv(P_DIVISIONE_1_HZ), c.pv(P_DIVISIONE_2_HZ));
    return freq < d1 ? 0 : (freq < d2 ? 1 : 2);
}

double avvolgi(double t, double inizio, double fine) {
    const double l = fine - inizio;
    if (l <= 0) return t;
    double x = std::fmod(t - inizio, l);
    if (x < 0) x += l;
    return inizio + x;
}

} // namespace

void Motore::elabora(const Uscite& u, int campioni, const EventoMidi* eventi, int nEventi, const Trasporto& tr) {
    auto pulisci = [&](float* const* coppia, int da, int n) {
        for (int ch = 0; ch < 2; ++ch)
            if (coppia[ch]) std::memset(coppia[ch] + da, 0, sizeof(float) * static_cast<std::size_t>(n));
    };
    std::unique_lock<std::mutex> lk(impl_->blocco, std::try_to_lock);
    if (!lk.owns_lock()) {
        pulisci(u.principale, 0, campioni);
        pulisci(u.tonale, 0, campioni);
        pulisci(u.rumore, 0, campioni);
        pulisci(u.pedale, 0, campioni);
        pulisci(u.originale, 0, campioni);
        return;
    }
    Impl& m = *impl_;
    const ValoriParametri& P = parametri_;
    const bool silenzia = m.silenzia.load();
    const float passoDissolvenza = float(1.0 / (0.01 * m.sr)); // 10 ms
    auto pv = [&](int i) { return P[static_cast<std::size_t>(i)]; };
    const Analisi* an = m.modello ? &m.modello->analisi : nullptr;
    // Contatori per blocco di controllo: allo stato va il massimo del buffer dell'host.
    int esclusiMax = 0, oscillatoriMax = 0;

    int ev = 0;
    int pos = 0;
    while (pos < campioni) {
        m.esclusiBlocco = 0;
        m.oscillatoriBlocco = 0;
        // Eventi MIDI che cadono all'inizio di questo tratto.
        while (ev < nEventi && eventi[ev].campione <= pos) {
            const EventoMidi& e = eventi[ev++];
            const int tipo = e.byte[0] & 0xF0;
            const int ch = e.byte[0] & 0x0F;
            const int d1 = e.byte[1], d2 = e.byte[2];
            const std::size_t c = static_cast<std::size_t>(ch);
            if (tipo == 0x90 && d2 > 0) {
                // Nuova voce: libera, altrimenti la più vecchia fra le rilasciate, altrimenti la più vecchia.
                const int nv = std::clamp(int(pv(P_VOCI)), 1, MAX_VOCI);
                int scelta = -1;
                for (int i = 0; i < nv && scelta < 0; ++i)
                    if (!m.voci[static_cast<std::size_t>(i)].attiva) scelta = i;
                if (scelta < 0) {
                    std::uint64_t minimo = ~0ull;
                    for (int pass = 0; pass < 2 && scelta < 0; ++pass)
                        for (int i = 0; i < nv; ++i) {
                            const Voce& v = m.voci[static_cast<std::size_t>(i)];
                            if ((pass == 0 && !v.rilasciata) || v.ordine >= minimo) continue;
                            minimo = v.ordine;
                            scelta = i;
                        }
                }
                Voce& v = m.voci[static_cast<std::size_t>(scelta)];
                v.attiva = true;
                v.canale = ch;
                v.nota = d1;
                v.velocity = float(d2) / 127.0f;
                v.ordine = ++m.contatore;
                v.rilasciata = v.sostenuta = v.cicloDisattivato = false;
                v.invVoce.avvia();
                for (auto& g : v.invGruppi) g.avvia();
                v.gruppiPrecedenti.fill(0.0);
                v.tempo = 0.0;
                v.impulsi = 0;
                v.prossimoEvento = -1;
                for (auto& g : v.gate) g.attivo = false;
                v.gatePrecedente = 0.0;
                const double sec = double(pos) / m.sr;
                v.ppqNota = (tr.valido && tr.inRiproduzione) ? tr.ppq + sec * tr.bpm / 60.0 : 0.0;
                v.ppqInterno = 0.0;
                double inizio = 0.0;
                if (an) {
                    inizio = an->t0 + double(pv(P_POSIZIONE)) * an->durata();
                    if (int(pv(P_MODO_TESTINA)) == TESTINA_TRASPORTO && tr.valido)
                        inizio += (tr.secondi + sec) * double(pv(P_VELOCITA));
                    if (int(pv(P_RIPARTENZA)) == RIPARTI_PROSEGUI && m.ultimaTestaValida) inizio = m.ultimaTesta;
                }
                for (auto& l : v.lettori) {
                    l.attivo = false;
                    for (auto& o : l.osc) o = Oscillatore{};
                    for (auto& f : l.filtri) f = FiltroRumore{};
                }
                Lettore& l0 = v.lettori[0];
                l0.attivo = int(pv(P_PULSAZIONE)) != PULSAZIONE_IMPULSI_LETTURE;
                l0.chicco = false;
                l0.testa = inizio;
                l0.deriva.fill(0.0);
                l0.ritardo = 0;
                l0.rumore.semina(static_cast<std::uint32_t>(0x1234567u + 7919u * std::uint32_t(scelta) +
                                                            104729u * std::uint32_t(m.contatore)));
                v.posizioneLisciata = inizio;
                v.testaPrecedente = inizio;
                v.testa = inizio;
                v.deriva.fill(0.0);
                v.velocitaEffettiva = pv(P_SOSTA) > 0.5f ? 0.0 : double(pv(P_VELOCITA));
            } else if (tipo == 0x80 || (tipo == 0x90 && d2 == 0)) {
                for (auto& v : m.voci) {
                    if (!v.attiva || v.rilasciata || v.canale != ch || v.nota != d1) continue;
                    if (m.pedaleSostegno[c]) {
                        v.sostenuta = true;
                        continue;
                    }
                    v.rilasciata = true;
                    v.invVoce.rilascia();
                    for (auto& g : v.invGruppi) g.rilascia();
                    if (pv(P_RILASCIO_CODA) > 0.5f) v.cicloDisattivato = true;
                }
            } else if (tipo == 0xE0) {
                m.bend[c] = float((d2 << 7) | d1) / 8192.0f - 1.0f;
            } else if (tipo == 0xD0) {
                m.pressione[c] = float(d1) / 127.0f;
            } else if (tipo == 0xA0) {
                for (auto& v : m.voci)
                    if (v.attiva && v.canale == ch && v.nota == d1) m.pressione[c] = float(d2) / 127.0f;
            } else if (tipo == 0xB0) {
                if (d1 == 1) m.ruota = float(d2) / 127.0f;
                else if (d1 == 74) m.slide[c] = float(d2) / 127.0f;
                else if (d1 == 64) {
                    m.pedaleSostegno[c] = d2 >= 64;
                    if (!m.pedaleSostegno[c])
                        for (auto& v : m.voci)
                            if (v.attiva && v.sostenuta && v.canale == ch) {
                                v.sostenuta = false;
                                v.rilasciata = true;
                                v.invVoce.rilascia();
                                for (auto& g : v.invGruppi) g.rilascia();
                                if (pv(P_RILASCIO_CODA) > 0.5f) v.cicloDisattivato = true;
                            }
                } else if (d1 == 120 || d1 == 123) {
                    for (auto& v : m.voci)
                        if (v.attiva && v.canale == ch) {
                            v.rilasciata = true;
                            v.invVoce.rilascia();
                            for (auto& g : v.invGruppi) g.rilascia();
                            if (d1 == 120) v.attiva = false;
                        }
                }
            }
        }
        int n = std::min(BLOCCO_CONTROLLO, campioni - pos);
        if (ev < nEventi) n = std::min(n, std::max(1, eventi[ev].campione - pos));

        // --- Contesto del blocco di controllo ---
        Contesto cx;
        cx.p = &P;
        cx.a = an;
        cx.sr = m.sr;
        cx.n = n;
        cx.dt = double(n) / m.sr;
        cx.ruota = m.ruota;
        cx.bpm = tr.valido && tr.bpm > 0 ? tr.bpm : 120.0;
        cx.trasportoAttivo = tr.valido && tr.inRiproduzione;
        cx.secondiBlocco = tr.secondi + double(pos) / m.sr;
        cx.ppqBlocco = tr.ppq + double(pos) / m.sr * cx.bpm / 60.0;
        cx.capacita = std::max(1, int(pv(P_CAPACITA)));
        cx.riallinea = pv(P_RIALLINEA) > 0.5f;
        for (int g = 0; g < N_GRUPPI; ++g) {
            cx.solo = cx.solo || cx.pg(g, 2) > 0.5f;
            cx.rapportoGruppo[g] = std::pow(2.0f, cx.pg(g, 6) / 12.0f);
        }
        for (int g = 0; g < N_GRUPPI; ++g) {
            const bool muto = cx.pg(g, 1) > 0.5f || (cx.solo && cx.pg(g, 2) < 0.5f);
            cx.guadagnoGruppo[g] = muto ? 0.0f : dbAGuadagno(cx.pg(g, 0));
        }
        cx.riferimentoMateriale = pv(P_RIFERIMENTO_HZ) > 0 ? double(pv(P_RIFERIMENTO_HZ))
                                  : an                     ? an->metaNumero("riferimento_hz", 0.0)
                                                           : 0.0;
        // LFO globali.
        for (int l = 0; l < 2; ++l) {
            const int b = l == 0 ? P_LFO1_FORMA : P_LFO2_FORMA;
            Lfo& o = m.lfo[static_cast<std::size_t>(l)];
            const double prima = o.fase;
            bool nuovo = false;
            if (pv(b + 2) > 0.5f && cx.trasportoAttivo) {
                const double fase = cx.ppqBlocco / battitiDivisioneLfo(int(pv(b + 3)));
                o.fase = fase - std::floor(fase);
                nuovo = o.fase < prima;
            } else {
                const double hz = pv(b + 2) > 0.5f ? cx.bpm / 60.0 / battitiDivisioneLfo(int(pv(b + 3)))
                                                   : double(pv(b + 1));
                o.fase += hz * cx.dt;
                if (o.fase >= 1.0) {
                    o.fase -= std::floor(o.fase);
                    nuovo = true;
                }
            }
            o.valore = formaLfo(int(pv(b)), o.fase, o, nuovo);
            cx.lfo[l] = o.valore;
        }

        std::fill(m.tonL.begin(), m.tonL.begin() + n, 0.0f);
        std::fill(m.tonR.begin(), m.tonR.begin() + n, 0.0f);
        std::fill(m.rumL.begin(), m.rumL.begin() + n, 0.0f);
        std::fill(m.rumR.begin(), m.rumR.begin() + n, 0.0f);

        double testaRecente = 0.0;
        double velocitaRecente = 0.0;
        std::uint64_t ordineRecente = 0;
        int attive = 0;
        double inviluppoVoci = 0.0; // il più alto fra gli inviluppi delle voci, per il pedale

        if (an && an->nFrame > 0) {
            const double ts = an->t0, te = an->fine(), dur = std::max(an->passo, an->durata());
            double ls = ts + double(pv(P_CICLO_INIZIO)) * dur;
            double le = ts + double(pv(P_CICLO_FINE)) * dur;
            if (le < ls) std::swap(ls, le);
            const bool cicloValido = pv(P_CICLO) > 0.5f && le - ls >= an->passo;
            const double alfa = 1.0 - std::exp(-cx.dt / std::max(1e-3, double(pv(P_RACCORDO_MS)) * 1e-3));

            for (int vi = 0; vi < MAX_VOCI; ++vi) {
                Voce& v = m.voci[static_cast<std::size_t>(vi)];
                if (!v.attiva) {
                    m.stato.testa[static_cast<std::size_t>(vi)].store(TESTA_SPENTA, std::memory_order_relaxed);
                    continue;
                }
                const std::size_t ch = static_cast<std::size_t>(v.canale);

                // Sorgenti e destinazioni di modulazione della voce.
                float sorgenti[8] = {0.0f, cx.lfo[0], cx.lfo[1], v.velocity, m.pressione[ch], m.slide[ch], cx.ruota,
                                     float(v.invVoce.v)};
                float mod[N_DESTINAZIONI] = {};
                for (int s = 0; s < N_SLOT_MODULAZIONE; ++s) {
                    const int src = int(pv(P_M1_SORGENTE + 3 * s));
                    const int dst = int(pv(P_M1_DESTINAZIONE + 3 * s));
                    if (src <= MOD_NESSUNA || src > MOD_INVILUPPO || dst < 0 || dst >= N_DESTINAZIONI) continue;
                    mod[dst] += pv(P_M1_QUANTITA + 3 * s) * sorgenti[src];
                }

                // Inviluppi.
                const double att = pv(P_ATTACCO_MS) * 1e-3, dec = pv(P_DECADIMENTO_MS) * 1e-3;
                const double sus = pv(P_SOSTEGNO), ril = pv(P_RILASCIO_MS) * 1e-3;
                v.invVoce.passo(cx.dt, 0.0, att, dec, sus, ril);
                inviluppoVoci = std::max(inviluppoVoci, v.invVoce.v);
                double gruppiOra[N_GRUPPI];
                bool qualcheGruppo = false;
                for (int g = 0; g < N_GRUPPI; ++g) {
                    gruppiOra[g] = v.invGruppi[static_cast<std::size_t>(g)].passo(
                        cx.dt, cx.pg(g, 8) * 1e-3, att, dec, sus, ril * cx.pg(g, 9));
                    qualcheGruppo = qualcheGruppo || v.invGruppi[static_cast<std::size_t>(g)].attivo();
                }

                // Velocità e testina principale.
                const double velocitaObiettivo =
                    pv(P_SOSTA) > 0.5f ? 0.0 : double(pv(P_VELOCITA)) * std::pow(2.0, 2.0 * mod[DEST_VELOCITA]);
                v.velocitaEffettiva += (velocitaObiettivo - v.velocitaEffettiva) * alfa;
                const int modo = int(pv(P_MODO_TESTINA));
                const bool ciclo = cicloValido && !v.cicloDisattivato;
                Lettore& l0 = v.lettori[0];
                const double prima = v.testa;
                double delta = 0.0;
                const double posizione = std::clamp(double(pv(P_POSIZIONE)) + 0.5 * mod[DEST_POSIZIONE], 0.0, 1.0);
                if (modo == TESTINA_LIBERA) {
                    delta = v.velocitaEffettiva * cx.dt;
                    v.testa += delta;
                } else {
                    double obiettivo = ts + posizione * dur;
                    if (modo == TESTINA_TRASPORTO) {
                        obiettivo = cx.trasportoAttivo ? ts + posizione * dur + cx.secondiBlocco * double(pv(P_VELOCITA))
                                                       : v.posizioneLisciata;
                        if (cicloValido) obiettivo = avvolgi(obiettivo, ls, le);
                    }
                    v.posizioneLisciata += (obiettivo - v.posizioneLisciata) * alfa;
                    delta = v.posizioneLisciata - v.testa;
                    v.testa = v.posizioneLisciata;
                }
                if (ciclo) v.testa = avvolgi(v.testa, ls, le);
                for (int g = 0; g < N_GRUPPI; ++g) {
                    double& d = v.deriva[static_cast<std::size_t>(g)];
                    d += (double(cx.pg(g, 4)) - 1.0) * delta;
                    if (cx.riallinea) d *= (1.0 - alfa);
                }
                if (!l0.chicco) {
                    l0.testa = v.testa;
                    l0.deriva = v.deriva;
                }

                // Pulsazione: eventi della sorgente o impulsi.
                const int pulsazione = int(pv(P_PULSAZIONE));
                auto nuovoImpulso = [&](Impulso& imp, float durataPredefinita, float accento) {
                    imp.attivo = true;
                    imp.eta = 0.0;
                    imp.attacco = std::max(1e-4f, pv(P_IMP_ATTACCO_MS) * 1e-3f);
                    imp.durata = pv(P_IMP_DURATA_MS) > 0 ? pv(P_IMP_DURATA_MS) * 1e-3f : durataPredefinita;
                    imp.coda = std::max(1e-3f, pv(P_IMP_CODA_MS) * 1e-3f);
                    imp.picco = pv(P_IMP_INTENSITA) * (1.0f + pv(P_IMP_ACCENTO) * (accento - 1.0f));
                };
                auto gateLibero = [&]() -> Impulso& {
                    Impulso* scelto = &v.gate[0];
                    for (auto& g : v.gate) {
                        if (!g.attivo) return g;
                        if (g.eta > scelto->eta) scelto = &g;
                    }
                    return *scelto;
                };
                if (pulsazione == PULSAZIONE_EVENTI_SORGENTE && std::abs(delta) < 0.5 * dur) {
                    // Eventi attraversati dalla testina; con la regione ciclica anche dopo il ritorno all'inizio.
                    const double a = std::min(prima, prima + delta), b = std::max(prima, prima + delta);
                    const double giro = ciclo ? le - ls : 0.0;
                    for (const auto& e : an->eventi) {
                        const bool dentro = (e.tempo > a && e.tempo <= b) ||
                                            (giro > 0 && ((e.tempo > a - giro && e.tempo <= b - giro) ||
                                                          (e.tempo > a + giro && e.tempo <= b + giro)));
                        if (dentro) nuovoImpulso(gateLibero(), e.attacco + e.coda, e.accento);
                    }
                }
                // Tempi degli impulsi in questo blocco: posizione in campioni.
                int offsetImpulso[2] = {-1, -1};
                int nImpulsi = 0;
                if (pulsazione == PULSAZIONE_IMPULSI_GATE || pulsazione == PULSAZIONE_IMPULSI_LETTURE) {
                    const int limite = int(pv(P_NUMERO_IMPULSI));
                    const bool sincronizza = pv(P_SINCRONIZZA) > 0.5f;
                    for (int k = 0; k < 2; ++k) {
                        if (limite > 0 && v.impulsi >= limite) break;
                        double t = 0.0; // secondi dalla nota del prossimo impulso
                        if (sincronizza) {
                            const double griglia = battitiDivisione(int(pv(P_DIVISIONE)));
                            const double ppqOra = cx.trasportoAttivo ? cx.ppqBlocco : v.ppqNota + v.ppqInterno;
                            const double primo = std::ceil(v.ppqNota / griglia - 1e-9) * griglia;
                            const double ppqImpulso = primo + griglia * v.impulsi;
                            t = v.tempo + (ppqImpulso - ppqOra) * 60.0 / cx.bpm;
                        } else {
                            t = double(v.impulsi) * double(pv(P_INTERVALLO_MS)) * 1e-3;
                            const double q = pv(P_QUANTIZZAZIONE);
                            if (q > 0.0) {
                                const double griglia = battitiDivisione(int(pv(P_DIVISIONE)));
                                const double ppq = v.ppqNota + t * cx.bpm / 60.0;
                                const double vicino = std::round(ppq / griglia) * griglia;
                                t = (ppq + q * (vicino - ppq) - v.ppqNota) * 60.0 / cx.bpm;
                            }
                        }
                        const double off = (t - v.tempo) * m.sr;
                        if (off >= double(n)) break;
                        offsetImpulso[nImpulsi++] = std::clamp(int(std::lround(std::max(0.0, off))), 0, n - 1);
                        v.impulsi++;
                    }
                    for (int k = 0; k < nImpulsi; ++k) {
                        if (pulsazione == PULSAZIONE_IMPULSI_GATE) {
                            Impulso& g = gateLibero();
                            nuovoImpulso(g, float(pv(P_INTERVALLO_MS)) * 0.5e-3f, 1.0f);
                            g.eta = -double(offsetImpulso[k]) / m.sr;
                            continue;
                        }
                        // Nuova lettura dal prossimo evento della sorgente nella regione.
                        double inizio = v.testa;
                        float durata = float(pv(P_INTERVALLO_MS)) * 1e-3f, accento = 1.0f;
                        if (!an->eventi.empty()) {
                            const double a = ciclo ? ls : ts, b = ciclo ? le : te + an->passo;
                            int primo = -1, conta = 0;
                            for (int e = 0; e < int(an->eventi.size()); ++e) {
                                const double te0 = an->eventi[static_cast<std::size_t>(e)].tempo;
                                if (te0 < a || te0 >= b) continue;
                                if (primo < 0) primo = e;
                                ++conta;
                            }
                            if (conta > 0) {
                                if (v.prossimoEvento < primo || v.prossimoEvento >= primo + conta) {
                                    // Primo evento alla posizione di partenza o dopo.
                                    v.prossimoEvento = primo;
                                    const double partenza = ts + posizione * dur;
                                    for (int e = primo; e < primo + conta; ++e)
                                        if (an->eventi[static_cast<std::size_t>(e)].tempo >= partenza - 1e-6) {
                                            v.prossimoEvento = e;
                                            break;
                                        }
                                }
                                const auto& e = an->eventi[static_cast<std::size_t>(v.prossimoEvento)];
                                inizio = e.tempo;
                                durata = e.attacco + e.coda;
                                accento = e.accento;
                                v.prossimoEvento = v.prossimoEvento + 1 >= primo + conta ? primo : v.prossimoEvento + 1;
                            }
                        }
                        // Lettore libero, altrimenti quello avviato da più tempo.
                        Lettore* scelto = nullptr;
                        for (auto& l : v.lettori)
                            if (!l.attivo) {
                                scelto = &l;
                                break;
                            }
                        if (!scelto) {
                            scelto = &v.lettori[0];
                            for (auto& l : v.lettori)
                                if (l.inviluppo.eta > scelto->inviluppo.eta) scelto = &l;
                        }
                        Lettore& l = *scelto;
                        l.attivo = true;
                        l.chicco = true;
                        l.testa = inizio;
                        l.deriva.fill(0.0);
                        l.ritardo = offsetImpulso[k];
                        nuovoImpulso(l.inviluppo, durata, accento);
                        l.inviluppoPrecedente = 0.0;
                        for (auto& o : l.osc) o = Oscillatore{};
                        for (auto& f : l.filtri) f = FiltroRumore{};
                        l.rumore.semina(static_cast<std::uint32_t>(0xABCDEFu + 31337u * std::uint32_t(v.impulsi) +
                                                                    7u * std::uint32_t(vi)));
                    }
                }
                double gateOra = 1.0;
                const bool usaGate = pulsazione == PULSAZIONE_EVENTI_SORGENTE || pulsazione == PULSAZIONE_IMPULSI_GATE;
                if (usaGate) {
                    gateOra = 0.0;
                    for (auto& g : v.gate) {
                        g.avanza(cx.dt);
                        gateOra = std::max(gateOra, g.valore());
                    }
                }

                // Rapporto di trasposizione della voce.
                const bool host = int(pv(P_FONTE_INTONAZIONE)) == INTONAZIONE_HOST;
                const double bendSt = double(m.bend[ch]) * double(pv(P_BEND_SEMITONI));
                const int notaRif = int(pv(P_NOTA_RIFERIMENTO));
                const double fRifScala = cx.riferimentoMateriale > 0 ? cx.riferimentoMateriale : 261.6255653005986;
                const double fNota = host ? 440.0 * std::pow(2.0, (v.nota + bendSt - 69.0) / 12.0)
                                          : m.accordatura.frequenza(v.nota, bendSt, notaRif, fRifScala);
                const double rif = cx.riferimentoMateriale > 0 ? cx.riferimentoMateriale
                                   : host ? 440.0 * std::pow(2.0, (notaRif - 69.0) / 12.0)
                                          : m.accordatura.frequenza(notaRif, 0.0, notaRif, fRifScala);
                const double altezzaSt = pv(P_TRASPOSIZIONE_ST) + pv(P_FINE_CENT) / 100.0 + 12.0 * mod[DEST_ALTEZZA];
                const double rapporto = (rif > 0 && fNota > 0) ? fNota / rif * std::pow(2.0, altezzaSt / 12.0) : 0.0;

                const float densita = std::clamp(pv(P_DENSITA) + mod[DEST_DENSITA], 0.0f, 1.0f);
                const float inclinazione = pv(P_INCLINAZIONE) + 24.0f * mod[DEST_INCLINAZIONE];
                const float rumoreDb = pv(P_RUMORE_DB) + 24.0f * mod[DEST_RUMORE];
                const double dispersione = pv(P_DISPERSIONE_S) + 2.0 * mod[DEST_DISPERSIONE];
                const float larghezza = std::clamp(pv(P_LARGHEZZA) + mod[DEST_SPAZIO], 0.0f, 1.0f);
                const float livello = dbAGuadagno(pv(P_LIVELLO_DB) + 24.0f * mod[DEST_LIVELLO]) *
                                      (1.0f - pv(P_VELOCITY) * (1.0f - v.velocity));
                const float tono = std::min(1.0f, 1.0f - pv(P_TONO_RUMORE));
                const float soffio = std::min(1.0f, 1.0f + pv(P_TONO_RUMORE)) * dbAGuadagno(rumoreDb);
                const float pariDispari = pv(P_PARI_DISPARI);
                const float profilo = pv(P_PROFILO);
                const double riferimentoInclinazione = cx.riferimentoMateriale > 0 ? cx.riferimentoMateriale : 1000.0;

                bool lettoreAttivo = false;
                for (Lettore& l : v.lettori) {
                    if (!l.attivo) continue;
                    if (l.chicco) {
                        const double d = v.velocitaEffettiva * cx.dt;
                        l.testa += d;
                        for (int g = 0; g < N_GRUPPI; ++g)
                            l.deriva[static_cast<std::size_t>(g)] += (double(cx.pg(g, 4)) - 1.0) * d;
                        l.inviluppo.avanza(cx.dt - double(l.ritardo) / m.sr);
                    }
                    const double invLettore = l.chicco ? l.inviluppo.valore() : 1.0;
                    if (l.chicco && !l.inviluppo.attivo) {
                        // Ultimo blocco: sfuma a zero e poi spegne il lettore.
                        bool tutto = true;
                        for (const auto& o : l.osc)
                            if (o.attivo) tutto = false;
                        if (tutto) {
                            l.attivo = false;
                            continue;
                        }
                    }
                    lettoreAttivo = true;
                    double testaGruppo[N_GRUPPI];
                    for (int g = 0; g < N_GRUPPI; ++g) {
                        double t = l.testa + cx.pg(g, 5) + l.deriva[static_cast<std::size_t>(g)];
                        if (ciclo && !l.chicco) t = avvolgi(t, ls, le);
                        testaGruppo[g] = t;
                    }
                    if (!l.chicco || l.inviluppo.eta >= 0) {
                        if (v.ordine >= ordineRecente) {
                            ordineRecente = v.ordine;
                            testaRecente = l.testa;
                            velocitaRecente = v.velocitaEffettiva;
                        }
                    }

                    // --- Parziali ---
                    m.candidati.clear();
                    const auto& parziali = an->parziali;
                    for (std::size_t i = 0; i < parziali.size(); ++i) {
                        const Parziale& pa = parziali[i];
                        Oscillatore& o = l.osc[i];
                        float obiettivo = 0.0f;
                        float freq = 0.0f;
                        if (!pa.esclusa && rapporto > 0) {
                            const int g = gruppoDi(cx, pa.freqMediana);
                            double t = testaGruppo[g] - dispersione * double(m.posizioneLog[i]);
                            if (ciclo && !l.chicco) t = avvolgi(t, ls, le);
                            const double fi = (t - an->t0) / an->passo - double(pa.primo);
                            const int len = static_cast<int>(pa.freq.size());
                            if (fi > -1.0 && fi < double(len)) {
                                const int j0 = static_cast<int>(std::floor(fi));
                                const float fr = float(fi - j0);
                                auto ampA = [&](int j) { return (j < 0 || j >= len) ? 0.0f : pa.amp[static_cast<std::size_t>(j)]; };
                                auto presenza = [&](int j) { return (j < 0 || j >= len) ? 0.0f : 1.0f; };
                                auto freqA = [&](int j) { return pa.freq[static_cast<std::size_t>(std::clamp(j, 0, len - 1))]; };
                                const float aSrc = ampA(j0) + (ampA(j0 + 1) - ampA(j0)) * fr;
                                const float pres = presenza(j0) + (presenza(j0 + 1) - presenza(j0)) * fr;
                                const float fSrc = freqA(j0) + (freqA(j0 + 1) - freqA(j0)) * fr;
                                float a = aSrc * profilo + pa.ampMedia * (1.0f - profilo) * pres;
                                // Selezione spettrale.
                                a *= cx.guadagnoGruppo[g] * float(gruppiOra[g]);
                                if (usaGate && cx.pg(g, 10) > 0.5f) a *= float(gateOra);
                                if (inclinazione != 0.0f)
                                    a *= std::pow(10.0f, inclinazione * float(std::log2(std::max(1.0, double(pa.freqMediana)) /
                                                                                        riferimentoInclinazione)) / 20.0f);
                                if (pariDispari != 0.0f && cx.riferimentoMateriale > 0) {
                                    const long h = std::max(1L, std::lround(pa.freqMediana / cx.riferimentoMateriale));
                                    a *= (h % 2 == 0) ? (1.0f - std::max(0.0f, pariDispari)) : (1.0f + std::min(0.0f, pariDispari));
                                }
                                const int nCanale = m.inclusiPerCanale[static_cast<std::size_t>(std::clamp(pa.canale, 0, 1))];
                                a *= std::clamp(densita * float(nCanale) - float(pa.rango), 0.0f, 1.0f);
                                a *= tono * livello * float(invLettore);
                                freq = float(double(fSrc) * cx.rapportoGruppo[g] * rapporto) + cx.pg(g, 7);
                                if (freq <= 0.0f || freq >= 0.48f * float(m.sr)) a = 0.0f;
                                obiettivo = a;
                                if (a > 0.0f && !o.attivo) {
                                    const float ph = pa.fase[static_cast<std::size_t>(std::clamp(j0, 0, len - 1))];
                                    o.c = std::cos(ph);
                                    o.s = std::sin(ph);
                                }
                                // Panorama: gruppo, canale analizzato e spazio.
                                float pan = cx.pg(g, 3);
                                if (an->canali == 2) pan += pa.canale == 0 ? -1.0f : 1.0f;
                                m.panObiettivo[i] = std::clamp(pan, -1.0f, 1.0f) * larghezza;
                            }
                        }
                        m.obiettivi[i] = obiettivo;
                        m.freqObiettivo[i] = freq;
                        if (obiettivo > 0.0f || o.attivo) m.candidati.push_back(static_cast<int>(i));
                    }
                    // Capacità: i più deboli sfumano.
                    int conteggioSonanti = 0;
                    for (int i : m.candidati)
                        if (m.obiettivi[static_cast<std::size_t>(i)] > 0.0f) ++conteggioSonanti;
                    if (conteggioSonanti > cx.capacita) {
                        std::sort(m.candidati.begin(), m.candidati.end(), [&](int x, int y) {
                            return m.obiettivi[static_cast<std::size_t>(x)] > m.obiettivi[static_cast<std::size_t>(y)];
                        });
                        for (std::size_t k = static_cast<std::size_t>(cx.capacita); k < m.candidati.size(); ++k) {
                            if (m.obiettivi[static_cast<std::size_t>(m.candidati[k])] > 0.0f) ++m.esclusiBlocco;
                            m.obiettivi[static_cast<std::size_t>(m.candidati[k])] = 0.0f;
                        }
                    }
                    const int inizioCampione = std::clamp(l.ritardo, 0, n);
                    const int nn = n - inizioCampione;
                    for (int i : m.candidati) {
                        const std::size_t ii = static_cast<std::size_t>(i);
                        Oscillatore& o = l.osc[ii];
                        const float a = m.obiettivi[ii];
                        const float angolo = (m.panObiettivo[ii] + 1.0f) * 0.7853981633974483f;
                        const float gl = a * std::cos(angolo), gr = a * std::sin(angolo);
                        if (nn <= 0) continue;
                        if (a > 0.0f) {
                            o.attivo = true;
                            ++m.oscillatoriBlocco;
                        }
                        const float w = float(DUE_PI * double(m.freqObiettivo[ii] > 0 ? m.freqObiettivo[ii] : 0.0f) / m.sr);
                        const float cw = std::cos(w), sw = std::sin(w);
                        const float dl = (gl - o.gl) / float(nn), dr = (gr - o.gr) / float(nn);
                        float c = o.c, s = o.s, al = o.gl, ar = o.gr;
                        float* L = m.tonL.data() + inizioCampione;
                        float* R = m.tonR.data() + inizioCampione;
                        for (int k = 0; k < nn; ++k) {
                            al += dl;
                            ar += dr;
                            L[k] += al * s;
                            R[k] += ar * s;
                            const float c2 = c * cw - s * sw;
                            s = s * cw + c * sw;
                            c = c2;
                        }
                        const float r = 1.0f / std::sqrt(c * c + s * s);
                        o.c = c * r;
                        o.s = s * r;
                        o.gl = gl;
                        o.gr = gr;
                        if (a <= 0.0f) o.attivo = false;
                    }

                    // --- Rumore a bande ---
                    const int nb = an->nBande();
                    if (nb > 0 && nn > 0 && rapporto > 0) {
                        for (int c = 0; c < an->canali; ++c) {
                            const auto& tab = an->rumore[static_cast<std::size_t>(c)];
                            if (tab.empty()) continue;
                            for (int b = 0; b < nb; ++b) {
                                FiltroRumore& f = l.filtri[static_cast<std::size_t>(c * nb + b)];
                                const float lo = an->bandeBasso[static_cast<std::size_t>(b)];
                                const float hi = an->bandeAlto[static_cast<std::size_t>(b)];
                                const float fc = std::sqrt(lo * hi);
                                const int g = gruppoDi(cx, fc);
                                double t = testaGruppo[g] - dispersione * double(m.posizioneLogaritmica(fc));
                                if (ciclo && !l.chicco) t = avvolgi(t, ls, le);
                                const double fi = (t - an->t0) / an->passo;
                                float r = 0.0f;
                                if (fi > -1.0 && fi < double(an->nFrame)) {
                                    const int j0 = static_cast<int>(std::floor(fi));
                                    const float fr = float(fi - j0);
                                    auto val = [&](int j) {
                                        return (j < 0 || j >= an->nFrame) ? 0.0f
                                                                          : tab[static_cast<std::size_t>(j) * std::size_t(nb) + std::size_t(b)];
                                    };
                                    r = val(j0) + (val(j0 + 1) - val(j0)) * fr;
                                }
                                const double fcT = double(fc) * cx.rapportoGruppo[g] * rapporto + cx.pg(g, 7);
                                const double bwT = double(hi - lo) * cx.rapportoGruppo[g] * rapporto;
                                float a = r * soffio * livello * float(invLettore) * cx.guadagnoGruppo[g] * float(gruppiOra[g]);
                                if (usaGate && cx.pg(g, 10) > 0.5f) a *= float(gateOra);
                                if (inclinazione != 0.0f)
                                    a *= std::pow(10.0f, inclinazione * float(std::log2(double(fc) / riferimentoInclinazione)) / 20.0f);
                                if (fcT <= 10.0 || fcT >= 0.45 * m.sr || bwT <= 0) a = 0.0f;
                                float pan = cx.pg(g, 3);
                                if (an->canali == 2) pan += c == 0 ? -1.0f : 1.0f;
                                const float angolo = (std::clamp(pan, -1.0f, 1.0f) * larghezza + 1.0f) * 0.7853981633974483f;
                                // Normalizzazione: rumore bianco a varianza 1 filtrato ha potenza
                                // pari alla banda equivalente (pi/2 * B) divisa per sr/2.
                                const double norm = a > 0 ? 1.0 / std::sqrt(1.5707963267948966 * bwT / (0.5 * m.sr)) : 0.0;
                                const float gl = float(a * norm) * std::cos(angolo), gr = float(a * norm) * std::sin(angolo);
                                if (gl == 0.0f && gr == 0.0f && f.gl == 0.0f && f.gr == 0.0f) continue;
                                const double w0 = DUE_PI * std::min(fcT, 0.45 * m.sr) / m.sr;
                                const double q = std::max(0.1, fcT / std::max(1.0, bwT));
                                const double alfaF = std::sin(w0) / (2.0 * q);
                                const double a0 = 1.0 + alfaF;
                                const float b0 = float(alfaF / a0), b2 = float(-alfaF / a0);
                                const float a1 = float(-2.0 * std::cos(w0) / a0), a2 = float((1.0 - alfaF) / a0);
                                const float dl = (gl - f.gl) / float(nn), dr = (gr - f.gr) / float(nn);
                                float al = f.gl, ar = f.gr, z1 = f.z1, z2 = f.z2;
                                float* L = m.rumL.data() + inizioCampione;
                                float* R = m.rumR.data() + inizioCampione;
                                for (int k = 0; k < nn; ++k) {
                                    const float x = l.rumore.bipolare() * 1.7320508f;
                                    const float y = b0 * x + z1;
                                    z1 = -a1 * y + z2;
                                    z2 = b2 * x - a2 * y;
                                    al += dl;
                                    ar += dr;
                                    L[k] += al * y;
                                    R[k] += ar * y;
                                }
                                f.z1 = z1;
                                f.z2 = z2;
                                f.gl = gl;
                                f.gr = gr;
                            }
                        }
                    }
                    l.ritardo = 0;
                }

                v.tempo += cx.dt;
                if (!cx.trasportoAttivo) v.ppqInterno += cx.dt * cx.bpm / 60.0;
                if (v.rilasciata && !qualcheGruppo) {
                    v.attiva = false;
                    for (auto& l : v.lettori) l.attivo = false;
                }
                if (v.attiva) {
                    ++attive;
                    m.ultimaTesta = v.testa;
                    m.ultimaTestaValida = true;
                    const bool continua = l0.attivo && !l0.chicco;
                    m.stato.testa[static_cast<std::size_t>(vi)].store(
                        float(continua || !lettoreAttivo ? v.testa : testaRecente), std::memory_order_relaxed);
                } else {
                    m.stato.testa[static_cast<std::size_t>(vi)].store(TESTA_SPENTA, std::memory_order_relaxed);
                }
            }
        }

        // --- Pedale: oscillatore indipendente al riferimento del materiale ---
        // Senza riferimento usa la frequenza della nota di riferimento nell'accordatura.
        const double rifPedale = cx.riferimentoMateriale > 0
                                     ? cx.riferimentoMateriale
                                     : m.accordatura.frequenza(int(pv(P_NOTA_RIFERIMENTO)), 0.0, int(pv(P_NOTA_RIFERIMENTO)), 261.6255653005986);
        // Livello relativo ai toni dell'analisi: RMS del seno = livelloToni × guadagno.
        // Senza analisi (o senza toni) il riferimento è -20 dBFS.
        // Con le voci segue l'inviluppo più alto delle voci attive e tace quando finiscono.
        const double baseLivello = m.livelloToni > 0 ? m.livelloToni : 0.1;
        const double apertura = int(pv(P_PEDALE_MODO)) == PEDALE_SEMPRE ? 1.0 : inviluppoVoci;
        const float pedaleObiettivo = (pv(P_PEDALE) > 0.5f && rifPedale > 0)
                                          ? float(baseLivello * std::sqrt(2.0) * apertura) * dbAGuadagno(pv(P_PEDALE_DB)) *
                                                dbAGuadagno(pv(P_LIVELLO_DB))
                                          : 0.0f;
        const double fPedale = rifPedale * std::pow(2.0, double(pv(P_PEDALE_ST)) / 12.0);
        const float coefPedale = float(1.0 - std::exp(-1.0 / (0.02 * m.sr)));
        // --- Originale ---
        const bool haOriginale = m.modello && !m.modello->sorgente.empty() && m.modello->sorgenteHz > 0;
        const float originaleMix = dbAGuadagno(pv(P_ORIGINALE_DB));
        const double testaOriginaleObiettivo = ordineRecente > 0 ? testaRecente : m.testaOriginale;
        const double passoOriginale = (testaOriginaleObiettivo - m.testaOriginale) / double(n);
        (void) velocitaRecente;
        const float guadagnoMaster = 1.0f; // il livello è già applicato per voce
        const bool mono = pv(P_MONO) > 0.5f;

        for (int k = 0; k < n; ++k) {
            const int i = pos + k;
            m.pedaleGuadagno += (pedaleObiettivo - m.pedaleGuadagno) * coefPedale;
            const float ped = m.pedaleGuadagno > 1e-7f ? m.pedaleGuadagno * float(std::sin(DUE_PI * m.pedaleFase)) : 0.0f;
            m.pedaleFase += fPedale / m.sr;
            m.pedaleFase -= std::floor(m.pedaleFase);
            float oL = 0.0f, oR = 0.0f;
            if (haOriginale) {
                const double t = m.testaOriginale + passoOriginale * double(k);
                const double x = t * m.modello->sorgenteHz;
                const auto& src = m.modello->sorgente;
                const long j = static_cast<long>(std::floor(x));
                const float fr = float(x - double(j));
                auto campione = [&](std::size_t c, long idx) {
                    const auto& v = src[std::min(c, src.size() - 1)];
                    return (idx < 0 || idx >= static_cast<long>(v.size())) ? 0.0f : v[static_cast<std::size_t>(idx)];
                };
                oL = campione(0, j) + (campione(0, j + 1) - campione(0, j)) * fr;
                oR = campione(1, j) + (campione(1, j + 1) - campione(1, j)) * fr;
                if (ordineRecente == 0) oL = oR = 0.0f;
            }
            const float tl = m.tonL[static_cast<std::size_t>(k)] * guadagnoMaster, trr = m.tonR[static_cast<std::size_t>(k)] * guadagnoMaster;
            const float rl = m.rumL[static_cast<std::size_t>(k)] * guadagnoMaster, rr = m.rumR[static_cast<std::size_t>(k)] * guadagnoMaster;
            float pl = tl + rl + ped + oL * originaleMix;
            float pr = trr + rr + ped + oR * originaleMix;
            if (mono) pl = pr = 0.5f * (pl + pr);
            if (silenzia) m.dissolvenza = std::max(0.0f, m.dissolvenza - passoDissolvenza);
            else if (m.dissolvenza < 1.0f) m.dissolvenza = std::min(1.0f, m.dissolvenza + passoDissolvenza);
            const float g = m.dissolvenza;
            u.principale[0][i] = pl * g;
            u.principale[1][i] = pr * g;
            if (u.tonale[0]) { u.tonale[0][i] = tl * g; u.tonale[1][i] = trr * g; }
            if (u.rumore[0]) { u.rumore[0][i] = rl * g; u.rumore[1][i] = rr * g; }
            if (u.pedale[0]) { u.pedale[0][i] = ped * g; u.pedale[1][i] = ped * g; }
            if (u.originale[0]) { u.originale[0][i] = oL * g; u.originale[1][i] = oR * g; }
        }
        m.testaOriginale = testaOriginaleObiettivo;
        m.stato.vociAttive.store(attive, std::memory_order_relaxed);
        esclusiMax = std::max(esclusiMax, m.esclusiBlocco);
        oscillatoriMax = std::max(oscillatoriMax, m.oscillatoriBlocco);
        pos += n;
    }
    m.stato.esclusiPerCapacita.store(esclusiMax, std::memory_order_relaxed);
    m.stato.oscillatori.store(oscillatoriMax, std::memory_order_relaxed);
    m.suona.store(m.stato.vociAttive.load(std::memory_order_relaxed) > 0 || m.pedaleGuadagno > 1e-6f || m.dissolvenza < 1.0f);
    if (silenzia && m.dissolvenza <= 0.0f) m.silenziato.store(true);
}

} // namespace ris
