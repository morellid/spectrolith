// Host di prova senza Live: istanzia il processore del plugin, gli manda note
// MIDI/MPE e un trasporto simulato, salva e richiama lo stato.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "Editor.h"
#include "Processore.h"

#include "spectrolith/lingua.h"
#include "spectrolith/sessione.h"
#include "spectrolith/wav.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>

using namespace ris;

namespace {

constexpr double SR = 48000.0;
constexpr int BLOCCO = 480;

// SDIF minimo con frame 1TRC ogni 10 ms e parziali di frequenza e ampiezza costanti.
std::vector<std::uint8_t> sdifCostante(const std::vector<std::pair<float, float>>& parziali, double durata) {
    std::vector<std::uint8_t> f;
    auto i32 = [&](std::uint32_t v) {
        for (int k = 3; k >= 0; --k) f.push_back(std::uint8_t((v >> (8 * k)) & 0xFF));
    };
    auto f32 = [&](float v) {
        std::uint32_t b;
        std::memcpy(&b, &v, 4);
        i32(b);
    };
    auto f64 = [&](double v) {
        std::uint64_t b;
        std::memcpy(&b, &v, 8);
        i32(std::uint32_t(b >> 32));
        i32(std::uint32_t(b & 0xFFFFFFFF));
    };
    auto testo = [&](const char* s) { f.insert(f.end(), s, s + 4); };
    testo("SDIF");
    i32(8);
    i32(3);
    i32(1);
    const int n = int(durata / 0.01) + 1;
    for (int fr = 0; fr < n; ++fr) {
        const std::uint32_t righe = std::uint32_t(parziali.size());
        testo("1TRC");
        i32(16 + 16 + righe * 16);
        f64(0.01 * fr);
        i32(0);
        i32(1);
        testo("1TRC");
        i32(4);
        i32(righe);
        i32(4);
        for (std::size_t k = 0; k < parziali.size(); ++k) {
            f32(float(k));
            f32(parziali[k].first);
            f32(parziali[k].second);
            f32(0.0f);
        }
    }
    return f;
}

struct TestinaFinta : juce::AudioPlayHead {
    juce::AudioPlayHead::PositionInfo pos;
    juce::Optional<PositionInfo> getPosition() const override { return pos; }
};

struct Uscita {
    // canali per bus: [bus][canale][campione]
    std::vector<std::vector<std::vector<float>>> bus;
    const std::vector<float>& sinistro(int b) const { return bus[std::size_t(b)][0]; }
};

struct Nota {
    double t;
    std::vector<std::uint8_t> byte;
};

// Elabora `secondi` di audio. `trasporto(blocco, testina)` aggiorna la testina prima di ogni blocco.
Uscita rendi(ProcessoreSpectrolith& p, double secondi, std::vector<Nota> eventi,
             std::function<void(long, TestinaFinta&)> trasporto = {}) {
    TestinaFinta th;
    p.setPlayHead(&th);
    p.setRateAndBufferSizeDetails(SR, BLOCCO);
    p.prepareToPlay(SR, BLOCCO);
    const int canali = p.getTotalNumOutputChannels();
    juce::AudioBuffer<float> buffer(canali, BLOCCO);
    Uscita u;
    const int nb = p.getBusCount(false);
    u.bus.resize(std::size_t(nb));
    const long n = long(secondi * SR);
    std::size_t prossimo = 0;
    for (long pos = 0; pos < n; pos += BLOCCO) {
        if (trasporto) trasporto(pos, th);
        juce::MidiBuffer midi;
        while (prossimo < eventi.size() && long(std::llround(eventi[prossimo].t * SR)) < pos + BLOCCO) {
            const auto& e = eventi[prossimo];
            midi.addEvent(e.byte.data(), int(e.byte.size()), int(std::max(0L, long(std::llround(e.t * SR)) - pos)));
            ++prossimo;
        }
        p.processBlock(buffer, midi);
        for (int b = 0; b < nb; ++b) {
            auto bb = p.getBusBuffer(buffer, false, b);
            auto& dest = u.bus[std::size_t(b)];
            dest.resize(std::size_t(bb.getNumChannels()));
            for (int c = 0; c < bb.getNumChannels(); ++c)
                dest[std::size_t(c)].insert(dest[std::size_t(c)].end(), bb.getReadPointer(c), bb.getReadPointer(c) + BLOCCO);
        }
    }
    p.releaseResources();
    p.setPlayHead(nullptr);
    return u;
}

Nota on(double t, int canale, int nota, int vel = 100) {
    return {t, {std::uint8_t(0x90 | (canale - 1)), std::uint8_t(nota), std::uint8_t(vel)}};
}
Nota off(double t, int canale, int nota) { return {t, {std::uint8_t(0x80 | (canale - 1)), std::uint8_t(nota), 0}}; }
Nota bend(double t, int canale, int valore14) {
    return {t, {std::uint8_t(0xE0 | (canale - 1)), std::uint8_t(valore14 & 0x7F), std::uint8_t((valore14 >> 7) & 0x7F)}};
}

double frequenzaZero(const std::vector<float>& x, double t0, double t1) {
    const long a = long(t0 * SR), b = long(t1 * SR);
    double primo = -1, ultimo = -1;
    int conta = 0;
    for (long i = a + 1; i < b; ++i) {
        const float p = x[std::size_t(i - 1)], q = x[std::size_t(i)];
        if (p < 0 && q >= 0) {
            const double t = double(i - 1) + p / (p - q);
            if (primo < 0) primo = t;
            ultimo = t;
            ++conta;
        }
    }
    return conta > 1 ? (conta - 1) * SR / (ultimo - primo) : 0.0;
}

double rms(const std::vector<float>& x, double t0, double t1) {
    double s = 0;
    const long a = long(t0 * SR), b = long(t1 * SR);
    for (long i = a; i < b; ++i) s += double(x[std::size_t(i)]) * x[std::size_t(i)];
    return std::sqrt(s / double(b - a));
}

void imposta(ProcessoreSpectrolith& p, int i, float valore) {
    auto* par = p.parametro(i);
    par->setValueNotifyingHost(par->convertTo0to1(valore));
}

std::string stato(ProcessoreSpectrolith& p) {
    juce::MemoryBlock m;
    p.getStateInformation(m);
    return m.toString().toStdString();
}

void richiama(ProcessoreSpectrolith& p, const std::string& s) { p.setStateInformation(s.data(), int(s.size())); }

// Cartella temporanea che si cancella da sola.
struct CartellaTemporanea {
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("spectrolith-prova", "");
    CartellaTemporanea() { dir.createDirectory(); }
    ~CartellaTemporanea() { dir.deleteRecursively(); }
};

void scriviFile(const juce::File& f, const std::vector<std::uint8_t>& dati) {
    f.getParentDirectory().createDirectory();
    REQUIRE(f.replaceWithData(dati.data(), dati.size()));
}

std::vector<std::uint8_t> wavProva(const juce::File& f, double hz) {
    AudioWav w;
    w.frequenza = 48000;
    w.canali.assign(1, std::vector<float>(48000));
    for (std::size_t i = 0; i < w.canali[0].size(); ++i) w.canali[0][i] = 0.25f * float(std::sin(2 * juce::MathConstants<double>::pi * hz * double(i) / 48000));
    f.getParentDirectory().createDirectory();
    scriviWav(f.getFullPathName().toStdString(), w, 24);
    juce::MemoryBlock m;
    f.loadFileAsData(m);
    return {static_cast<const std::uint8_t*>(m.getData()), static_cast<const std::uint8_t*>(m.getData()) + m.getSize()};
}

} // namespace

// Cambia la lingua per un test e la rimette com'era.
struct ScopedLingua {
    explicit ScopedLingua(const char* codice) : prima_(ris::lingua()) {
#if JUCE_WINDOWS
        _putenv_s("SPECTROLITH_LINGUA", codice);
#else
        setenv("SPECTROLITH_LINGUA", codice, 1);
#endif
    }
    ~ScopedLingua() {
#if JUCE_WINDOWS
        _putenv_s("SPECTROLITH_LINGUA", "it");
#else
        setenv("SPECTROLITH_LINGUA", "it", 1);
#endif
        ris::impostaLingua(prima_);
    }
    ris::Lingua prima_;
};

TEST_CASE("parametri esposti all'host nell'ordine e con gli id della tabella") {
    ProcessoreSpectrolith p;
    const auto& tutti = p.getParameters();
    REQUIRE(tutti.size() == N_PARAMETRI);
    for (int i = 0; i < N_PARAMETRI; ++i) {
        const auto& s = specifiche()[std::size_t(i)];
        auto* par = p.parametro(i);
        CHECK(tutti[i] == par);
        CHECK(par->getParameterID().toStdString() == s.id);
        CHECK(par->isAutomatable() == s.automatizzabile);
        const float def = par->convertFrom0to1(par->getDefaultValue());
        CHECK(def == doctest::Approx(s.predefinito).epsilon(1e-4));
    }
    // I parametri richiesti per l'automazione in Live ci sono e sono automatizzabili.
    for (const char* id : {"posizione", "velocita", "sosta", "ciclo", "ciclo_inizio", "ciclo_fine", "densita", "inclinazione",
                           "dispersione_s", "attacco_ms", "rilascio_ms", "rumore_db", "pulsazione", "larghezza"}) {
        const int i = indiceDaId(id);
        REQUIRE_MESSAGE(i >= 0, id);
        CHECK(p.parametro(i)->isAutomatable());
    }
}

TEST_CASE("bus: principale stereo obbligatorio, uscite separate stereo o spente") {
    ProcessoreSpectrolith p;
    CHECK(p.getBusCount(false) == 5);
    CHECK(p.getBusCount(true) == 0);
    CHECK(p.getTotalNumOutputChannels() == 10);
    auto layout = p.getBusesLayout();
    CHECK(p.checkBusesLayoutSupported(layout));
    for (int b = 1; b < 5; ++b) layout.outputBuses.getReference(b) = juce::AudioChannelSet::disabled();
    CHECK(p.checkBusesLayoutSupported(layout));
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::mono();
    CHECK_FALSE(p.checkBusesLayoutSupported(layout));
}

TEST_CASE("analisi incorporata: lo stato salvato e richiamato suona identico") {
    Sessione s;
    s.analisiDati = sdifCostante({{440.0f, 0.2f}, {660.0f, 0.1f}, {1320.0f, 0.05f}}, 6.0);
    s.analisi.nome = "prova.sdif";
    s.analisi.percorso = "C:\\Users\\Davide\\Pianeti\\analysis\\prova.sdif";
    s.accordatura = leggiAccordatura(std::string(CARTELLA_ACCORDATURE) + "/05-ganimede-juno.ascl");
    s.parametri[P_RIFERIMENTO_HZ] = 440;
    s.parametri[P_VELOCITA] = 0.5f;
    s.parametri[P_DENSITA] = 0.7f;
    s.parametri[P_PEDALE] = 1;
    const std::string json = sessioneInJson(s);

    ProcessoreSpectrolith a;
    richiama(a, json);
    CHECK(a.rapporto().analisiDisponibile);
    CHECK(a.rapporto().mancanti.empty());
    const std::vector<Nota> note = {on(0.1, 1, 60), on(0.4, 2, 62), off(1.2, 1, 60), off(1.5, 2, 62)};
    const Uscita ua = rendi(a, 2.0, note);
    CHECK(rms(ua.sinistro(0), 0.2, 1.0) > 0.01);

    const std::string salvato = stato(a);
    ProcessoreSpectrolith b;
    richiama(b, salvato);
    const Uscita ub = rendi(b, 2.0, note);
    for (int bus = 0; bus < 5; ++bus) CHECK(ua.bus[std::size_t(bus)] == ub.bus[std::size_t(bus)]);
    CHECK(stato(b) == salvato);
    CHECK(b.sessioneCorrente().accordatura.nome() == a.sessioneCorrente().accordatura.nome());
    // Uno stato illeggibile non cancella quello attuale.
    const std::string rotto = "{non è json";
    b.setStateInformation(rotto.data(), int(rotto.size()));
    CHECK(stato(b) == salvato);
}

TEST_CASE("MPE: due note sullo stesso tasto con bend diversi per canale") {
    Sessione s;
    s.analisiDati = sdifCostante({{440.0f, 0.2f}}, 4.0);
    s.parametri[P_RIFERIMENTO_HZ] = 440;
    s.parametri[P_NOTA_RIFERIMENTO] = 69;
    s.parametri[P_FONTE_INTONAZIONE] = INTONAZIONE_HOST;
    s.parametri[P_BEND_SEMITONI] = 48;
    ProcessoreSpectrolith p;
    richiama(p, sessioneInJson(s));
    const int piu7 = 8192 + int(std::lround(7.0 / 48.0 * 8192)); // +7 semitoni su 48
    const Uscita u = rendi(p, 2.0, {bend(0.0, 2, 8192), bend(0.0, 3, piu7), on(0.05, 2, 69), on(1.0, 3, 69), off(1.0, 2, 69)});
    CHECK(frequenzaZero(u.sinistro(ProcessoreSpectrolith::BUS_TONALE), 0.3, 0.9) == doctest::Approx(440.0).epsilon(5e-4));
    CHECK(frequenzaZero(u.sinistro(ProcessoreSpectrolith::BUS_TONALE), 1.4, 1.95) ==
          doctest::Approx(440.0 * std::pow(2.0, 7.0 / 12.0)).epsilon(5e-4));
}

TEST_CASE("uscite separate: pedale solo sul suo bus, principale come somma, bus spenti") {
    Sessione s;
    s.analisiDati = sdifCostante({{912.0f, 0.2f}}, 4.0);
    s.accordatura = leggiAccordatura(std::string(CARTELLA_ACCORDATURE) + "/05-ganimede-juno.ascl");
    s.parametri[P_RIFERIMENTO_HZ] = 228;
    s.parametri[P_PEDALE] = 1;
    s.parametri[P_RUMORE_DB] = -96;
    ProcessoreSpectrolith p;
    richiama(p, sessioneInJson(s));
    const Uscita u = rendi(p, 1.0, {on(0.0, 1, 61)});
    CHECK(frequenzaZero(u.sinistro(ProcessoreSpectrolith::BUS_PEDALE), 0.2, 0.9) == doctest::Approx(228.0).epsilon(1e-4));
    // 912 Hz letti dal tasto 61 (271/228): 1084 Hz sul bus tonale.
    CHECK(frequenzaZero(u.sinistro(ProcessoreSpectrolith::BUS_TONALE), 0.2, 0.9) ==
          doctest::Approx(912.0 * 271.0 / 228.0).epsilon(2e-4));
    // Principale = tonale + rumore + pedale (+ originale): stesso tempo, nessun ritardo fra le uscite.
    const auto& pr = u.sinistro(0);
    double errore = 0;
    for (std::size_t i = 0; i < pr.size(); ++i) {
        const float somma = u.sinistro(1)[i] + u.sinistro(2)[i] + u.sinistro(3)[i] + u.sinistro(4)[i];
        errore = std::max(errore, double(std::abs(pr[i] - somma)));
    }
    CHECK(errore < 1e-5);
    // Con il bus pedale spento il resto continua a funzionare.
    auto layout = p.getBusesLayout();
    layout.outputBuses.getReference(ProcessoreSpectrolith::BUS_PEDALE) = juce::AudioChannelSet::disabled();
    REQUIRE(p.setBusesLayout(layout));
    const Uscita u2 = rendi(p, 0.5, {on(0.0, 1, 61)});
    CHECK(u2.bus[ProcessoreSpectrolith::BUS_PEDALE].empty());
    CHECK(rms(u2.sinistro(0), 0.2, 0.45) > 0.01);
}

TEST_CASE("trasporto simulato: testina che segue l'host e il suo loop, impulsi sulla griglia") {
    Sessione s;
    s.analisiDati = sdifCostante({{1000.0f, 0.3f}}, 20.0);
    s.parametri[P_MODO_TESTINA] = TESTINA_TRASPORTO;
    s.parametri[P_VELOCITA] = 0.5f;
    s.parametri[P_RACCORDO_MS] = 1;
    ProcessoreSpectrolith p;
    richiama(p, sessioneInJson(s));
    // Host a 120 BPM partito da 4 s; al secondo 1 della prova il loop di Live salta a 2 s.
    double ultimaTesta = 0;
    rendi(p, 1.0, {on(0.0, 1, 60)}, [&](long pos, TestinaFinta& th) {
        const double t = 4.0 + double(pos) / SR;
        th.pos.setIsPlaying(true);
        th.pos.setBpm(120.0);
        th.pos.setTimeInSeconds(t);
        th.pos.setPpqPosition(t * 2.0);
        if (pos == long(0.5 * SR)) ultimaTesta = p.motore().stato().testa[0].load();
    });
    CHECK(ultimaTesta == doctest::Approx(0.5 * (4.0 + 0.5)).epsilon(2e-3));
    double dopoLoop = 0;
    rendi(p, 0.5, {on(0.0, 1, 60)}, [&](long pos, TestinaFinta& th) {
        const double t = 2.0 + double(pos) / SR;
        th.pos.setIsPlaying(true);
        th.pos.setBpm(120.0);
        th.pos.setTimeInSeconds(t);
        th.pos.setPpqPosition(t * 2.0);
        if (pos == long(0.25 * SR)) dopoLoop = p.motore().stato().testa[0].load();
    });
    CHECK(dopoLoop == doctest::Approx(0.5 * (2.0 + 0.25)).epsilon(2e-3));

    // Impulsi in 1/16 a 100 BPM, nota fuori griglia: attacchi solo sulle sedicesime dell'host.
    ProcessoreSpectrolith q;
    s.parametri[P_MODO_TESTINA] = TESTINA_LIBERA;
    s.parametri[P_PULSAZIONE] = PULSAZIONE_IMPULSI_GATE;
    s.parametri[P_SINCRONIZZA] = 1;
    s.parametri[P_IMP_ATTACCO_MS] = 1;
    s.parametri[P_IMP_DURATA_MS] = 20;
    s.parametri[P_IMP_CODA_MS] = 20;
    s.parametri[P_ATTACCO_MS] = 0;
    s.parametri[P_RUMORE_DB] = -96;
    int sedicesimo = -1;
    for (int k = 0; k < 20; ++k)
        if (std::abs(battitiDivisione(k) - 0.25) < 1e-9) sedicesimo = k;
    REQUIRE(sedicesimo >= 0);
    s.parametri[P_DIVISIONE] = float(sedicesimo);
    richiama(q, sessioneInJson(s));
    const Uscita u = rendi(q, 2.0, {on(0.137, 1, 60)}, [](long pos, TestinaFinta& th) {
        const double t = 10.0 + double(pos) / SR;
        th.pos.setIsPlaying(true);
        th.pos.setBpm(100.0);
        th.pos.setTimeInSeconds(t);
        th.pos.setPpqPosition(t * 100.0 / 60.0);
    });
    const auto& x = u.sinistro(ProcessoreSpectrolith::BUS_TONALE);
    std::vector<double> attacchi;
    long silenzio = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        if (std::abs(x[i]) > 0.05f) {
            if (silenzio > 480) attacchi.push_back(double(i) / SR);
            silenzio = 0;
        } else {
            ++silenzio;
        }
    }
    REQUIRE(attacchi.size() >= 10);
    for (double t : attacchi) {
        const double ppq = (10.0 + t) * 100.0 / 60.0;
        const double fase = std::fmod(ppq, 0.25);
        CHECK((fase < 0.006 || fase > 0.25 - 0.006));
    }
}

TEST_CASE("senza trasporto, come nell'app Standalone: si suona e la sincronizzazione usa 120 BPM interni") {
    Sessione s;
    s.analisiDati = sdifCostante({{1000.0f, 0.3f}}, 20.0);
    s.accordatura = leggiAccordatura(std::string(CARTELLA_ACCORDATURE) + "/05-ganimede-juno.ascl");
    s.parametri[P_RIFERIMENTO_HZ] = 228;
    s.parametri[P_PULSAZIONE] = PULSAZIONE_IMPULSI_GATE;
    s.parametri[P_SINCRONIZZA] = 1;
    s.parametri[P_IMP_ATTACCO_MS] = 1;
    s.parametri[P_IMP_DURATA_MS] = 20;
    s.parametri[P_IMP_CODA_MS] = 20;
    s.parametri[P_ATTACCO_MS] = 0;
    s.parametri[P_RUMORE_DB] = -96;
    int sedicesimo = -1;
    for (int k = 0; k < 20; ++k)
        if (std::abs(battitiDivisione(k) - 0.25) < 1e-9) sedicesimo = k;
    REQUIRE(sedicesimo >= 0);
    s.parametri[P_DIVISIONE] = float(sedicesimo);
    ProcessoreSpectrolith p;
    richiama(p, sessioneInJson(s));
    // La testina dell'app Standalone di JUCE dà solo il tempo in secondi: niente BPM, niente play.
    const Uscita u = rendi(p, 2.0, {on(0.3, 1, 61)}, [](long pos, TestinaFinta& th) {
        th.pos = {};
        th.pos.setTimeInSeconds(double(pos) / SR);
    });
    const auto& x = u.sinistro(ProcessoreSpectrolith::BUS_TONALE);
    // L'accordatura vale lo stesso: il tasto 61 suona 1000 × 271/228 Hz.
    CHECK(frequenzaZero(x, 0.3, 0.32) == doctest::Approx(1000.0 * 271.0 / 228.0).epsilon(2e-3));
    std::vector<double> attacchi;
    long silenzio = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        if (std::abs(x[i]) > 0.05f) {
            if (silenzio > 480) attacchi.push_back(double(i) / SR);
            silenzio = 0;
        } else {
            ++silenzio;
        }
    }
    REQUIRE(attacchi.size() >= 10);
    // Sedicesimi a 120 BPM = 125 ms, contati dalla nota.
    for (std::size_t k = 1; k < attacchi.size(); ++k) CHECK(attacchi[k] - attacchi[k - 1] == doctest::Approx(0.125).epsilon(2e-3));
}

TEST_CASE("Set salvato su Windows riaperto qui: dipendenze per percorso relativo o SHA-256, mancanti segnalate") {
    CartellaTemporanea tmp;
    const juce::File progetto = tmp.dir.getChildFile("Altro Mac").getChildFile("pianeti");
    const auto sdif = sdifCostante({{440.0f, 0.2f}}, 2.0);
    scriviFile(progetto.getChildFile("analysis/05-ganimede.sdif"), sdif);
    const auto wav = wavProva(progetto.getChildFile("Sources/Archivio/05-GANIMEDE.WAV"), 330.0);

    // Sessione come la scriverebbe il plugin su Windows, con l'analisi solo per riferimento.
    Sessione s;
    s.cartellaProgetto = "C:\\Users\\Davide\\Documents\\pianeti";
    s.analisi.percorso = "C:\\Users\\Davide\\Documents\\pianeti\\analysis\\05-ganimede.sdif";
    s.analisi.relativo = "analysis/05-ganimede.sdif";
    s.analisi.nome = "05-ganimede.sdif";
    s.analisi.sha256 = sha256(sdif.data(), sdif.size());
    s.sorgente.percorso = "C:\\Users\\Davide\\Documents\\pianeti\\sources\\edits\\05-ganimede.wav";
    s.sorgente.relativo = "sources/edits/05-ganimede.wav";
    s.sorgente.nome = "05-ganimede.wav";
    s.sorgente.sha256 = sha256(wav.data(), wav.size());
    s.parametri[P_ORIGINALE_DB] = 0;
    const std::string json = sessioneInJson(s, false);

    ProcessoreSpectrolith p;
    p.impostaCartellaProgetto(juce::File(), false);
    richiama(p, json);
    CHECK_FALSE(p.rapporto().analisiDisponibile);
    CHECK(p.rapporto().mancanti.size() == 2);

    p.impostaCartellaProgetto(progetto, false);
    const auto r = p.rapporto();
    CHECK(r.analisiDisponibile);
    CHECK(r.sorgenteDisponibile);
    CHECK(r.mancanti.empty());
    CHECK(r.sorgenteDa.find("05-GANIMEDE.WAV") != std::string::npos);
    // L'uscita «originale» suona la sorgente ritrovata.
    const Uscita u = rendi(p, 0.6, {on(0.0, 1, 60)});
    CHECK(frequenzaZero(u.sinistro(ProcessoreSpectrolith::BUS_ORIGINALE), 0.2, 0.55) == doctest::Approx(330.0).epsilon(1e-3));

    // Risalvato qui, l'analisi diventa incorporata e il percorso resta relativo al progetto.
    const Sessione dopo = sessioneDaJson(stato(p));
    CHECK(dopo.analisi.relativo == "analysis/05-ganimede.sdif");
    CHECK(dopo.sorgente.sha256 == s.sorgente.sha256);
}

TEST_CASE("caricamento per trascinamento: analisi, sorgente dai metadati, accordatura, varianti") {
    CartellaTemporanea tmp;
    ProcessoreSpectrolith p;
    p.impostaCartellaProgetto(tmp.dir, false);
    scriviFile(tmp.dir.getChildFile("a.sdif"), sdifCostante({{500.0f, 0.2f}}, 1.0));
    CHECK(p.caricaFile(tmp.dir.getChildFile("a.sdif")).rfind("analisi caricata", 0) == 0);
    CHECK(p.caricaFile(juce::File(std::string(CARTELLA_ACCORDATURE) + "/01-sole-soho.kbm")).rfind("accordatura", 0) == 0);
    CHECK(p.sessioneCorrente().accordatura.tipo() == Accordatura::Tipo::SclKbm);
    CHECK(p.caricaFile(tmp.dir.getChildFile("x.mp3")).rfind("tipo di file non riconosciuto", 0) == 0);
    CHECK(p.caricaFile(tmp.dir.getChildFile("manca.sdif")).rfind("analisi non caricata", 0) == 0);

    imposta(p, P_DENSITA, 0.3f);
    p.salvaVariante(0);
    imposta(p, P_DENSITA, 0.9f);
    p.salvaVariante(1);
    CHECK(p.richiamaVariante(0));
    CHECK(p.parametro(P_DENSITA)->convertFrom0to1(p.parametro(P_DENSITA)->getValue()) == doctest::Approx(0.3f).epsilon(1e-3));
    CHECK_FALSE(p.richiamaVariante(2));
    const juce::File esportata = tmp.dir.getChildFile("sessione.json");
    CHECK(p.esportaSessione(esportata).rfind("sessione esportata", 0) == 0);
    ProcessoreSpectrolith q;
    CHECK(q.caricaSessione(esportata).rfind("sessione caricata", 0) == 0);
    CHECK(q.haVariante(1));
    CHECK(q.rapporto().analisiDisponibile);
}

namespace {

// Ampiezza della componente a `hz` fra t0 e t1 (proiezione su seno e coseno).
double ampiezzaA(const std::vector<float>& x, double hz, double t0, double t1) {
    const long a = long(t0 * SR), b = long(t1 * SR);
    double c = 0, s = 0;
    for (long i = a; i < b; ++i) {
        const double w = 2 * juce::MathConstants<double>::pi * hz * double(i) / SR;
        c += x[std::size_t(i)] * std::cos(w);
        s += x[std::size_t(i)] * std::sin(w);
    }
    return 2.0 * std::hypot(c, s) / double(b - a);
}

// WAV stereo: 500 Hz a sinistra, 1500 Hz a destra.
juce::File wavDueToni(const juce::File& cartella, double secondi = 3.0) {
    AudioWav w;
    w.frequenza = SR;
    const std::size_t n = std::size_t(secondi * SR);
    w.canali.assign(2, std::vector<float>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const double t = double(i) / SR;
        w.canali[0][i] = 0.25f * float(std::sin(2 * juce::MathConstants<double>::pi * 500.0 * t));
        w.canali[1][i] = 0.25f * float(std::sin(2 * juce::MathConstants<double>::pi * 1500.0 * t));
    }
    const juce::File f = cartella.getChildFile("due toni.wav");
    scriviWav(f.getFullPathName().toStdString(), w, 24);
    return f;
}

std::vector<float> frequenzeMediane(const ProcessoreSpectrolith& p) {
    std::vector<float> f;
    if (auto m = p.motore().modello())
        for (const auto& pz : m->analisi.parziali)
            if (!pz.esclusa && pz.ampMedia > 0.05f) f.push_back(pz.freqMediana);
    std::sort(f.begin(), f.end());
    return f;
}

} // namespace

TEST_CASE("analisi dal plugin: il WAV si analizza in background e l'SDIF finisce nello stato") {
    CartellaTemporanea tmp;
    const juce::File wav = wavDueToni(tmp.dir);
    ProcessoreSpectrolith p;
    CHECK(p.impostaOpzioneAnalisi("banda-max", "3000").empty());
    CHECK_FALSE(p.impostaOpzioneAnalisi("finestra-ms", "ottantacinque").empty());
    CHECK(p.opzioniAnalisi().finestraMs == 85.0);
    CHECK(p.analizza(wav).rfind("analisi di due toni.wav in corso", 0) == 0);
    REQUIRE(p.attendiAnalisi(30000));
    CHECK(p.ultimoMessaggio().rfind("analisi pronta", 0) == 0);
    const auto f = frequenzeMediane(p);
    REQUIRE(f.size() == 2);
    CHECK(f[0] == doctest::Approx(500.0).epsilon(1e-3));
    CHECK(f[1] == doctest::Approx(1500.0).epsilon(1e-3));

    // Stessa analisi della CLI con le stesse opzioni.
    OpzioniAnalisi op;
    op.bandaMax = 3000;
    const Analisi diretta = leggiSdif(scriviSdif(analizzaFile(wav.getFullPathName().toStdString(), op)));
    CHECK(p.motore().modello()->analisi.parziali.size() == diretta.parziali.size());

    // Nello stato: SDIF incorporato, sorgente e opzioni. Richiamato altrove suona senza file.
    const std::string salvato = stato(p);
    const Sessione s = sessioneDaJson(salvato);
    CHECK_FALSE(s.analisiDati.empty());
    CHECK(s.sorgente.nome == "due toni.wav");
    CHECK(s.opzioniAnalisi.at("banda-max") == "3000.0");
    ProcessoreSpectrolith q;
    richiama(q, salvato);
    CHECK(q.opzioniAnalisi().bandaMax == 3000.0);
    CHECK(q.rapporto().analisiDisponibile);
    CHECK(frequenzeMediane(q) == f);

    // Su richiesta, l'analisi si salva come .sdif accanto alla sorgente.
    CHECK(p.salvaAnalisiAccanto().rfind("analisi salvata", 0) == 0);
    const juce::File sdif = tmp.dir.getChildFile("due toni.sdif");
    REQUIRE(sdif.existsAsFile());
    CHECK(leggiSdif(leggiFileBinario(sdif.getFullPathName().toStdString())).parziali.size() == diretta.parziali.size());
    CHECK(p.sessioneCorrente().analisi.nome == "due toni.sdif");
}

TEST_CASE("rianalisi durante il play: si sente la precedente finché la nuova non è pronta, poi si passa senza scatti") {
    CartellaTemporanea tmp;
    const juce::File wav = wavDueToni(tmp.dir);
    ProcessoreSpectrolith p;
    p.analizza(wav);
    REQUIRE(p.attendiAnalisi(30000));
    REQUIRE(frequenzeMediane(p).size() == 2);

    // Lettura ferma: la voce suona finché serve, qualunque sia la durata dell'analisi su questa macchina.
    imposta(p, P_VELOCITA, 0.0f);
    p.setRateAndBufferSizeDetails(SR, BLOCCO);
    p.prepareToPlay(SR, BLOCCO);
    juce::AudioBuffer<float> buffer(p.getTotalNumOutputChannels(), BLOCCO);
    std::vector<float> l;
    long inizioRianalisi = -1, fineRianalisi = -1;
    for (long pos = 0; pos < long(60 * SR) && (fineRianalisi < 0 || pos < fineRianalisi + long(1.0 * SR)); pos += BLOCCO) {
        juce::MidiBuffer midi;
        if (pos == 0) {
            const auto n = on(0.0, 1, 60, 127);
            midi.addEvent(n.byte.data(), 3, 0);
        }
        if (inizioRianalisi < 0 && pos >= long(0.5 * SR)) {
            // Solo sopra i 1000 Hz: dopo la rianalisi il tono a 500 Hz sparisce.
            REQUIRE(p.impostaOpzioneAnalisi("banda-min", "1000").empty());
            p.rianalizza();
            inizioRianalisi = pos;
        }
        p.processBlock(buffer, midi);
        l.insert(l.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + BLOCCO);
        if (inizioRianalisi >= 0 && fineRianalisi < 0) {
            if (!p.analisiInCorso()) fineRianalisi = pos;
            else juce::Thread::sleep(2); // il thread audio non aspetta: qui si lascia lavorare l'analisi
        }
    }
    REQUIRE(fineRianalisi > inizioRianalisi);
    CHECK(frequenzeMediane(p).size() == 1);
    const double tA = double(inizioRianalisi) / SR, tB = double(fineRianalisi) / SR, tFine = double(l.size()) / SR;
    MESSAGE("rianalisi in corso da " << tA << " a " << tB << " s");
    // Prima: entrambi i toni. Dopo: solo 1500 Hz, con la stessa voce.
    CHECK(ampiezzaA(l, 500, 0.1, tA) > 0.02);
    CHECK(ampiezzaA(l, 1500, 0.1, tA) > 0.02);
    CHECK(ampiezzaA(l, 500, tB + 0.1, tFine) < 0.002);
    CHECK(ampiezzaA(l, 1500, tB + 0.1, tFine) > 0.02);
    CHECK(p.motore().stato().vociAttive.load() == 1);
    // Nessuno scatto: la variazione fra campioni non supera quella del suono stabile.
    float stabile = 0.0f, ovunque = 0.0f;
    for (long i = long(0.1 * SR); i < long(l.size()); ++i) {
        const float d = std::abs(l[std::size_t(i)] - l[std::size_t(i - 1)]);
        ovunque = std::max(ovunque, d);
        if (i < inizioRianalisi) stabile = std::max(stabile, d);
    }
    CHECK(ovunque <= stabile * 1.05f);
    // Il suono non si interrompe durante l'analisi: tace al massimo la sfumatura dello scambio.
    int finestreMute = 0;
    for (long i = long(0.1 * SR); i + 480 < long(l.size()); i += 480)
        if (rms(l, double(i) / SR, double(i + 480) / SR) < 1e-4) ++finestreMute;
    CHECK(finestreMute <= 2);
}

TEST_CASE("analisi annullata: si ferma subito e resta l'analisi di prima") {
    CartellaTemporanea tmp;
    ProcessoreSpectrolith p;
    p.analizza(wavDueToni(tmp.dir));
    REQUIRE(p.attendiAnalisi(30000));
    const auto prima = p.motore().modello();

    // Un minuto di rumore stereo: l'analisi dura abbastanza da annullarla a metà.
    AudioWav w;
    w.frequenza = SR;
    juce::Random caso(4);
    w.canali.assign(2, std::vector<float>(std::size_t(60 * SR)));
    for (auto& c : w.canali)
        for (auto& v : c) v = 0.1f * (caso.nextFloat() * 2.0f - 1.0f);
    const juce::File lungo = tmp.dir.getChildFile("lungo.wav");
    scriviWav(lungo.getFullPathName().toStdString(), w, 16);
    REQUIRE(p.impostaOpzioneAnalisi("canale", "LR").empty());
    p.analizza(lungo);
    while (p.avanzamentoAnalisi() < 0.05 && p.analisiInCorso()) juce::Thread::sleep(1);
    REQUIRE(p.analisiInCorso());
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    p.annullaAnalisi();
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    MESSAGE("annullamento in " << ms << " ms");
    CHECK(ms < 500.0);
    CHECK_FALSE(p.analisiInCorso());
    CHECK(p.motore().modello() == prima);
    CHECK(p.ultimoMessaggio().find("annullata") != std::string::npos);
    CHECK(p.sessioneCorrente().sorgente.nome == "due toni.wav");

    // Un'analisi caricata da file mentre un'altra lavora vince: quella in corso si ferma da sola.
    p.analizza(lungo);
    while (p.avanzamentoAnalisi() < 0.05 && p.analisiInCorso()) juce::Thread::sleep(1);
    REQUIRE(p.analisiInCorso());
    scriviFile(tmp.dir.getChildFile("a.sdif"), sdifCostante({{700.0f, 0.2f}}, 1.0));
    CHECK(p.caricaAnalisi(tmp.dir.getChildFile("a.sdif")).rfind("analisi caricata", 0) == 0);
    CHECK_FALSE(p.analisiInCorso());
    juce::Thread::sleep(300);
    REQUIRE(p.motore().modello() != nullptr);
    REQUIRE(p.motore().modello()->analisi.parziali.size() == 1);
    CHECK(p.motore().modello()->analisi.parziali[0].freqMediana == 700.0f);
    CHECK(p.sessioneCorrente().analisi.nome == "a.sdif");
}

TEST_CASE("interfaccia: l'editor si apre con le schede Parametri e Analisi, anche durante un'analisi") {
    CartellaTemporanea tmp;
    ProcessoreSpectrolith p;
    p.segnaTutorialVisto(); // la guida ha un test suo
    p.analizza(wavDueToni(tmp.dir));
    REQUIRE(p.attendiAnalisi(30000));
    p.impostaOpzioneAnalisi("banda-min", "300");
    std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
    REQUIRE(e != nullptr);
    e->setSize(1100, 820);
    const juce::Image immagine = e->createComponentSnapshot(e->getLocalBounds());
    CHECK(immagine.getWidth() == 1100);
    // Con SPECTROLITH_SCHERMATA=cartella salva le schermate, per controllarle a occhio.
    const juce::String cartella = juce::SystemStats::getEnvironmentVariable("SPECTROLITH_SCHERMATA", {});
    auto salva = [&](const juce::Image& im, const char* nome) {
        if (cartella.isEmpty()) return;
        juce::FileOutputStream out(juce::File(cartella).getChildFile(nome));
        out.setPosition(0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream(im, out);
    };
    salva(immagine, "editor-parametri.png");
    if (auto* schede = e->findChildWithID("schede")) {
        if (auto* t = dynamic_cast<juce::TabbedComponent*>(schede)) t->setCurrentTabIndex(1);
    }
    salva(e->createComponentSnapshot(e->getLocalBounds()), "editor-analisi.png");
    e.reset();
}

TEST_CASE("guida: si apre da sola la prima volta, riprende dal passo, poi solo dal pulsante «?»") {
    ProcessoreSpectrolith p;
    p.segnaTutorialVisto(false);
    p.impostaPassoTutorial(0);
    const juce::String cartella = juce::SystemStats::getEnvironmentVariable("SPECTROLITH_SCHERMATA", {});
    auto salva = [&](juce::Component& c, const juce::String& nome) {
        if (cartella.isEmpty()) return;
        juce::FileOutputStream out(juce::File(cartella).getChildFile(nome));
        out.setPosition(0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()), out);
    };
    {
        std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
        auto* ed = dynamic_cast<EditorSpectrolith*>(e.get());
        REQUIRE(ed != nullptr);
        REQUIRE(ed->tutorial() != nullptr);
        Tutorial& t = *ed->tutorial();
        CHECK(t.passo() == 0);
        CHECK(t.numeroPassi() >= 8);
        CHECK(t.evidenza().isEmpty()); // benvenuto: nessun controllo in evidenza
        CHECK(!t.indietro_.isEnabled());
        salva(*e, "guida-0.png");
        // Ogni passo con un bersaglio lo mette in evidenza dentro l'editor, il riquadro
        // del testo non lo copre e resta dentro la finestra.
        for (int i = 1; i < t.numeroPassi(); ++i) {
            t.avanti_.onClick();
            CHECK(t.passo() == i);
            CHECK(p.passoTutorial() == i);
            if (t.passoCorrente().bersaglio) {
                CHECK(!t.evidenza().isEmpty());
                CHECK(!t.riquadro().intersects(t.evidenza()));
                // Il controllo in evidenza resta cliccabile, il resto è coperto.
                CHECK(!t.hitTest(t.evidenza().getCentreX(), t.evidenza().getCentreY()));
            }
            CHECK(e->getLocalBounds().contains(t.riquadro()));
            salva(*e, "guida-" + juce::String(i) + ".png");
        }
        CHECK(t.avanti_.getButtonText() == trUi("Fine"));
        // La finestra si chiude a guida aperta: alla riapertura riprende dallo stesso passo.
        t.vaiA(3);
    }
    CHECK(!p.tutorialVisto());
    {
        std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
        auto* ed = dynamic_cast<EditorSpectrolith*>(e.get());
        REQUIRE(ed->tutorial() != nullptr);
        CHECK(ed->tutorial()->passo() == 3);
        ed->tutorial()->chiudi_.onClick();
        CHECK(ed->tutorial() == nullptr);
        CHECK(p.tutorialVisto());
    }
    {
        // Già vista: non si apre da sola, ma il pulsante «?» la riapre dall'inizio.
        std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
        auto* ed = dynamic_cast<EditorSpectrolith*>(e.get());
        CHECK(ed->tutorial() == nullptr);
        auto* guida = dynamic_cast<juce::Button*>(e->findChildWithID("guida"));
        REQUIRE(guida != nullptr);
        guida->onClick();
        REQUIRE(ed->tutorial() != nullptr);
        CHECK(ed->tutorial()->passo() == 0);
    }
}

TEST_CASE("lingua: inglese per default, italiano se il sistema è in italiano, nessun testo senza traduzione") {
    CHECK(ris::linguaDaCodice("it") == ris::Lingua::Italiano);
    CHECK(ris::linguaDaCodice("it_IT.UTF-8") == ris::Lingua::Italiano);
    CHECK(ris::linguaDaCodice("it-CH") == ris::Lingua::Italiano);
    CHECK(ris::linguaDaCodice("Italian") == ris::Lingua::Italiano);
    CHECK(ris::linguaDaCodice("en") == ris::Lingua::Inglese);
    CHECK(ris::linguaDaCodice("de_DE") == ris::Lingua::Inglese);
    CHECK(ris::linguaDaCodice("") == ris::Lingua::Inglese);
    CHECK(ris::linguaDaCodice("C") == ris::Lingua::Inglese);

    // In inglese: si apre l'editor, si percorre la guida e si provocano i messaggi
    // principali. Ogni testo passato per tr() deve avere la traduzione.
    CartellaTemporanea tmp;
    ScopedLingua inglese("en");
    ris::azzeraTestiSenzaTraduzione();
    ProcessoreSpectrolith p;
    CHECK(ris::lingua() == ris::Lingua::Inglese);
    CHECK(p.parametro(ris::P_VELOCITA)->getName(100) == "Playback speed");
    CHECK(p.parametro(ris::P_G1_LIVELLO_DB)->getName(100) == "Level (low)");
    CHECK(p.getBus(false, 0)->getName() == "Main");
    p.segnaTutorialVisto(false);
    p.analizza(wavDueToni(tmp.dir));
    REQUIRE(p.attendiAnalisi(30000));
    CHECK(p.ultimoMessaggio().rfind("analysis ready", 0) == 0);
    p.caricaFile(tmp.dir.getChildFile("manca.sdif"));
    p.caricaFile(tmp.dir.getChildFile("x.txt"));
    p.salvaVariante(0);
    p.richiamaVariante(0);
    CHECK(!p.impostaOpzioneAnalisi("finestra-ms", "1").empty());
    {
        std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());
        auto* ed = dynamic_cast<EditorSpectrolith*>(e.get());
        REQUIRE(ed->tutorial() != nullptr);
        Tutorial& t = *ed->tutorial();
        CHECK(t.avanti_.getButtonText() == "Next");
        for (int i = 1; i < t.numeroPassi(); ++i) t.avanti_.onClick();
        CHECK(t.avanti_.getButtonText() == "Finish");
        const juce::String cartella = juce::SystemStats::getEnvironmentVariable("SPECTROLITH_SCHERMATA", {});
        if (cartella.isNotEmpty()) {
            t.vaiA(0);
            juce::FileOutputStream out(juce::File(cartella).getChildFile("guida-en-0.png"));
            out.setPosition(0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream(e->createComponentSnapshot(e->getLocalBounds()), out);
        }
    }
    const auto mancanti = ris::testiSenzaTraduzione();
    for (const auto& m : mancanti) MESSAGE("senza traduzione: " << m);
    CHECK(mancanti.empty());
}

int main(int argc, char** argv) {
    // Le impostazioni della macchina (cartella progetto, guida vista) restano fuori dai test.
#if JUCE_WINDOWS
    _putenv_s("SPECTROLITH_SENZA_IMPOSTAZIONI", "1");
#else
    setenv("SPECTROLITH_SENZA_IMPOSTAZIONI", "1", 1);
#endif
    // I test leggono i messaggi in italiano; l'inglese ha un test suo.
#if JUCE_WINDOWS
    _putenv_s("SPECTROLITH_LINGUA", "it");
#else
    setenv("SPECTROLITH_LINGUA", "it", 1);
#endif
    juce::ScopedJuceInitialiser_GUI juce;
    doctest::Context c(argc, argv);
    return c.run();
}
