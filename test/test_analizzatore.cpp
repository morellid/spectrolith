// Test dell'analizzatore C++. La parità con il Python è in
// analisi/tests/test_parita.py; qui si verificano API, annullamento,
// andata e ritorno in SDIF e tempi.
#include <doctest/doctest.h>

#include "spectrolith/analizzatore.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

using namespace ris;

namespace {

constexpr double SR = 48000.0;
constexpr double PI = 3.14159265358979323846;

// Banda che sale con velocità costante in cent, come tests/segnali.py.
std::vector<float> glissando(double f0, double f1, double durata, double ampiezza = 0.3) {
    const std::size_t n = std::size_t(std::lround(durata * SR));
    std::vector<float> x(n);
    double fase = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        fase += 2 * PI * f0 * std::pow(f1 / f0, double(i) / SR / durata) / SR;
        x[i] = float(ampiezza * std::sin(fase));
    }
    return x;
}

AudioWav mono(std::vector<float> x) {
    AudioWav a;
    a.frequenza = SR;
    a.canali.push_back(std::move(x));
    return a;
}

} // namespace

TEST_CASE("analizzatore: una banda che sale resta un solo parziale e segue la frequenza") {
    OpzioniAnalisi op;
    op.bandaMin = 500;
    op.bandaMax = 3000;
    const Analisi a = analizzaSegnale(mono(glissando(912, 1462, 4.0)), op);
    REQUIRE(a.parziali.size() == 1);
    const Parziale& p = a.parziali[0];
    CHECK(p.freq.size() >= std::size_t(a.nFrame - 4));
    for (std::size_t k = 2; k + 2 < p.freq.size(); k += 20) {
        const double t = a.t0 + (p.primo + int(k)) * a.passo;
        CHECK(std::abs(p.freq[k] - 912.0 * std::pow(1462.0 / 912.0, t / 4.0)) < 3.0);
        CHECK(std::abs(p.amp[k] - 0.3) < 0.02);
    }
    CHECK(a.metaTesto("canale") == "mono");
    CHECK(a.metaTesto("fft") == "8192");
    CHECK(a.metaTesto("finestra_campioni") == "4080");
}

TEST_CASE("analizzatore: SDIF scritto e riletto dà la stessa analisi") {
    OpzioniAnalisi op;
    op.finestraMs = 20;
    op.passoMs = 5;
    std::vector<float> x = glissando(700, 900, 2.0, 0.05);
    std::mt19937 rng(3);
    std::normal_distribution<float> g(0.0f, 0.01f);
    for (std::size_t i = 0; i < x.size(); ++i) {
        x[i] += g(rng);
        const std::size_t q = (i + 12000) % 24000; // colpi a 0.25, 0.75, 1.25 e 1.75 s
        if (q < 2400) x[i] += 0.4f * std::exp(-float(q) / 480.0f) * float(std::sin(2 * PI * 2000 * double(i) / SR));
    }
    const Analisi a = analizzaSegnale(mono(x), op, {{"sorgente_nome", "città.wav"}});
    const Analisi b = leggiSdif(scriviSdif(a));
    CHECK(b.nFrame == a.nFrame);
    CHECK(b.canali == a.canali);
    CHECK(b.t0 == a.t0);
    CHECK(b.passo == a.passo);
    CHECK(b.metaTesto("sorgente_nome") == "città.wav");
    CHECK(b.metaTesto("formato") == "spectrolith-analisi");
    REQUIRE(b.parziali.size() == a.parziali.size());
    std::map<int, const Parziale*> perIndice;
    for (const auto& p : a.parziali) perIndice[p.indice] = &p;
    for (const auto& q : b.parziali) {
        const Parziale& p = *perIndice.at(q.indice);
        CHECK(q.primo == p.primo);
        CHECK(q.esclusa == p.esclusa);
        CHECK(q.freq == p.freq);
        CHECK(q.amp == p.amp);
    }
    CHECK(b.rumore == a.rumore);
    CHECK(b.energia == a.energia);
    CHECK(b.bandeBasso == a.bandeBasso);
    REQUIRE(b.eventi.size() == a.eventi.size());
    CHECK(a.eventi.size() == 4);
    for (std::size_t i = 0; i < a.eventi.size(); ++i) CHECK(std::abs(b.eventi[i].tempo - a.eventi[i].tempo) < 1e-6);
}

TEST_CASE("analizzatore: l'avanzamento sale fino a 1 e false annulla l'analisi") {
    OpzioniAnalisi op;
    std::vector<double> visti;
    analizzaSegnale(mono(glissando(912, 1462, 2.0)), op, {}, [&](double v) {
        visti.push_back(v);
        return true;
    });
    REQUIRE(visti.size() > 5);
    CHECK(std::is_sorted(visti.begin(), visti.end()));
    CHECK(visti.back() == 1.0);

    int chiamate = 0;
    CHECK_THROWS_AS(analizzaSegnale(mono(glissando(912, 1462, 2.0)), op, {},
                                    [&](double) { return ++chiamate < 3; }),
                    AnalisiAnnullata);
    CHECK(chiamate == 3);
}

TEST_CASE("analizzatore: canali e opzioni non validi danno un errore chiaro") {
    OpzioniAnalisi op;
    op.canale = "R";
    CHECK_THROWS_AS(analizzaSegnale(mono(glissando(912, 1462, 0.5)), op), std::invalid_argument);
    op.canale = "auto";
    op.inizio = 2.0;
    CHECK_THROWS_AS(analizzaSegnale(mono(glissando(912, 1462, 0.5)), op), std::invalid_argument);
    op.inizio = 0.0;
    op.tipoFinestra = "kaiser";
    CHECK_THROWS_AS(analizzaSegnale(mono(glissando(912, 1462, 0.5)), op), std::invalid_argument);
}

TEST_CASE("opzioni d'analisi: stessi nomi e valori predefiniti della CLI Python") {
    const OpzioniAnalisi op;
    const std::map<std::string, std::string> attesi = {
        {"canale", "auto"}, {"inizio", "0.0"}, {"fine", ""}, {"banda-min", "20.0"}, {"banda-max", "20000.0"},
        {"finestra-ms", "85.0"}, {"passo-ms", ""}, {"tipo-finestra", "blackmanharris"}, {"zero-padding", "2"},
        {"soglia-db", "-80.0"}, {"dinamica-db", "60.0"}, {"separazione-hz", "0.0"}, {"tolleranza-cent", "50.0"},
        {"durata-minima-ms", "50.0"}, {"capacita", "128"}, {"riferimento-hz", "0.0"}, {"bande-per-ottava", "3"},
        {"eventi-salita-db", "12.0"}, {"eventi-soglia-db", "-40.0"}, {"eventi-distanza-ms", "50.0"},
        {"eventi-coda-db", "30.0"}, {"pausa-db", "-40.0"}, {"pausa-minima-ms", "200.0"},
    };
    CHECK(descrizioneOpzioni().size() == attesi.size());
    for (const auto& d : descrizioneOpzioni()) {
        INFO(d.nome);
        REQUIRE(attesi.count(d.nome) == 1);
        CHECK(opzioneComeTesto(op, d.nome) == attesi.at(d.nome));
    }

    OpzioniAnalisi m;
    impostaOpzione(m, "finestra-ms", "40");
    impostaOpzione(m, "canale", "LR");
    impostaOpzione(m, "fine", "3.5");
    impostaOpzione(m, "passo-ms", "5");
    CHECK(m.finestraMs == 40.0);
    CHECK(m.canale == "LR");
    CHECK(m.fine == 3.5);
    CHECK(m.passoMs == 5.0);
    impostaOpzione(m, "fine", "");
    impostaOpzione(m, "passo-ms", " ");
    CHECK(m.fine < 0);
    CHECK(m.passoMs == 0.0);
    CHECK_THROWS_AS(impostaOpzione(m, "canale", "centro"), std::invalid_argument);
    CHECK_THROWS_AS(impostaOpzione(m, "capacita", "2.5"), std::invalid_argument);
    CHECK_THROWS_AS(impostaOpzione(m, "finestra-ms", "85ms"), std::invalid_argument);
    CHECK_THROWS_AS(impostaOpzione(m, "finestra-ms", "0"), std::invalid_argument);
    CHECK_THROWS_AS(impostaOpzione(m, "sconosciuta", "1"), std::invalid_argument);
}

TEST_CASE("numeri nei metadati scritti come repr() di Python") {
    CHECK(numeroComePython(0.01) == "0.01");
    CHECK(numeroComePython(20000.0) == "20000.0");
    CHECK(numeroComePython(1e-05) == "1e-05");
    CHECK(numeroComePython(0.0001) == "0.0001");
    CHECK(numeroComePython(1e16) == "1e+16");
    CHECK(numeroComePython(1234567890123456.0) == "1234567890123456.0");
    CHECK(numeroComePython(0.1 + 0.2) == "0.30000000000000004");
    CHECK(numeroComePython(-2.5) == "-2.5");
    CHECK(numeroComePython(1020.0 / 48000.0) == "0.02125");
    CHECK(numeroComePython(0.0) == "0.0");
}

TEST_CASE("prestazioni: 10 s di audio stereo a 48 kHz") {
    // Il tempo viene stampato e riportato nella PR; il limite è largo per non
    // fallire su macchine di CI lente, il requisito è "pochi secondi".
    AudioWav a;
    a.frequenza = SR;
    std::mt19937 rng(1);
    std::normal_distribution<float> g(0.0f, 0.01f);
    std::vector<float> l = glissando(912, 1462, 10.0), r = glissando(456, 731, 10.0, 0.2);
    for (std::size_t i = 0; i < l.size(); ++i) {
        l[i] += g(rng);
        r[i] += g(rng) + 0.1f * float(std::sin(2 * PI * 1368.0 * double(i) / SR));
    }
    a.canali = {l, r};
    for (const char* canale : {"auto", "LR"}) {
        OpzioniAnalisi op;
        op.canale = canale;
        const auto t0 = std::chrono::steady_clock::now();
        const Analisi an = analizzaSegnale(a, op);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("[prestazioni] analisi di 10 s stereo 48 kHz, canale %s: %.3f s, %zu parziali\n", canale, s,
                    an.parziali.size());
        CHECK(s < 30.0);
    }
}
