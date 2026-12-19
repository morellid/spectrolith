#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "risintesi/accordatura.h"
#include "risintesi/analisi.h"
#include "risintesi/motore.h"
#include "risintesi/percorsi.h"
#include "risintesi/sessione.h"

#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <thread>
#include <atomic>
#include <chrono>

using namespace ris;

#ifndef CARTELLA_ACCORDATURE
#error "CARTELLA_ACCORDATURE deve puntare a tunings/"
#endif

namespace {

std::string accordatura(const std::string& nome) { return std::string(CARTELLA_ACCORDATURE) + "/" + nome; }

// Analisi sintetica: parziali a frequenza e ampiezza costanti per `durata` secondi.
std::shared_ptr<Modello> modelloCostante(const std::vector<std::pair<float, float>>& parziali, double durata = 4.0,
                                         double passo = 0.01) {
    auto m = std::make_shared<Modello>();
    Analisi& a = m->analisi;
    a.t0 = 0.0;
    a.passo = passo;
    a.nFrame = int(durata / passo) + 1;
    a.canali = 1;
    int indice = 0;
    for (auto [f, amp] : parziali) {
        Parziale p;
        p.indice = indice++;
        p.primo = 0;
        p.freq.assign(std::size_t(a.nFrame), f);
        p.amp.assign(std::size_t(a.nFrame), amp);
        p.fase.assign(std::size_t(a.nFrame), 0.0f);
        a.parziali.push_back(p);
    }
    a.rumore.assign(1, {});
    a.energia.assign(1, std::vector<float>(std::size_t(a.nFrame), 0.1f));
    a.completa();
    return m;
}

struct Render {
    std::vector<float> l, r, tonale, pedale;
};

Render rendi(Motore& m, double secondi, std::vector<std::pair<double, std::array<std::uint8_t, 3>>> midi,
             Trasporto tr = {}, int blocco = 512) {
    Render out;
    const long n = long(secondi * 48000);
    out.l.assign(std::size_t(n), 0.0f);
    out.r = out.l;
    out.tonale = out.l;
    out.pedale = out.l;
    std::vector<float> scarto(static_cast<std::size_t>(blocco));
    std::size_t prossimo = 0;
    for (long pos = 0; pos < n; pos += blocco) {
        const int k = int(std::min<long>(blocco, n - pos));
        std::vector<EventoMidi> ev;
        while (prossimo < midi.size() && long(std::llround(midi[prossimo].first * 48000)) < pos + k) {
            EventoMidi e;
            e.campione = int(std::max<long>(0, long(std::llround(midi[prossimo].first * 48000)) - pos));
            std::memcpy(e.byte, midi[prossimo].second.data(), 3);
            ev.push_back(e);
            ++prossimo;
        }
        Uscite u;
        u.principale[0] = out.l.data() + pos;
        u.principale[1] = out.r.data() + pos;
        u.tonale[0] = out.tonale.data() + pos;
        u.tonale[1] = scarto.data();
        u.pedale[0] = out.pedale.data() + pos;
        u.pedale[1] = scarto.data();
        Trasporto t = tr;
        t.secondi = tr.secondi + double(pos) / 48000.0;
        t.ppq = tr.ppq + double(pos) / 48000.0 * tr.bpm / 60.0;
        m.elabora(u, k, ev.data(), int(ev.size()), t);
    }
    return out;
}

// Frequenza media dai passaggi per lo zero ascendenti fra t0 e t1.
double frequenzaZero(const std::vector<float>& x, double t0, double t1) {
    const long a = long(t0 * 48000), b = long(t1 * 48000);
    double primo = -1, ultimo = -1;
    int conta = 0;
    for (long i = a + 1; i < b; ++i) {
        if (x[std::size_t(i - 1)] < 0 && x[std::size_t(i)] >= 0) {
            const double t = double(i - 1) + x[std::size_t(i - 1)] / (x[std::size_t(i - 1)] - x[std::size_t(i)]);
            if (primo < 0) primo = t;
            ultimo = t;
            ++conta;
        }
    }
    return conta > 1 ? (conta - 1) * 48000.0 / (ultimo - primo) : 0.0;
}

double rms(const std::vector<float>& x, double t0, double t1) {
    double s = 0;
    const long a = long(t0 * 48000), b = long(t1 * 48000);
    for (long i = a; i < b; ++i) s += double(x[std::size_t(i)]) * x[std::size_t(i)];
    return std::sqrt(s / double(b - a));
}

std::array<std::uint8_t, 3> nota(int canale, int n, int vel) {
    return {std::uint8_t((vel > 0 ? 0x90 : 0x80) | (canale - 1)), std::uint8_t(n), std::uint8_t(vel)};
}

} // namespace

TEST_CASE("SHA-256 sui vettori di prova FIPS 180-4") {
    CHECK(sha256(nullptr, 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::string abc = "abc";
    CHECK(sha256(reinterpret_cast<const std::uint8_t*>(abc.data()), abc.size()) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string lungo = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CHECK(sha256(reinterpret_cast<const std::uint8_t*>(lungo.data()), lungo.size()) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST_CASE("percorsi normalizzati e relativi senza distinguere le maiuscole") {
    CHECK(normalizza("C:\\Utenti\\Davide\\Pianeti\\") == "C:/Utenti/Davide/Pianeti");
    CHECK(normalizza("/Users/davide//Pianeti/") == "/Users/davide/Pianeti");
    CHECK(nomeFile("C:\\a\\b\\05-ganimede.wav") == "05-ganimede.wav");
    CHECK(relativo("C:\\Utenti\\Davide\\Pianeti\\sources\\edits\\05.wav", "c:/utenti/davide/pianeti") == "sources/edits/05.wav");
    CHECK(relativo("/Users/davide/Pianeti/sources/x.wav", "/Users/davide/Altro") == "");
    CHECK(unisci("/Volumes/Studio/Pianeti/", "sources/edits/05.wav") == "/Volumes/Studio/Pianeti/sources/edits/05.wav");
}

namespace {

// File system finto: percorsi in stile POSIX o Windows con il loro contenuto.
FileSystem finto(const std::map<std::string, std::string>& file) {
    FileSystem fs;
    fs.esiste = [file](const std::string& p) { return file.count(normalizza(p)) > 0; };
    fs.sha256 = [file](const std::string& p) {
        const std::string& c = file.at(normalizza(p));
        return sha256(reinterpret_cast<const std::uint8_t*>(c.data()), c.size());
    };
    fs.elenca = [file](const std::string& radice, int) {
        std::vector<std::string> v;
        for (const auto& [p, c] : file)
            if (!relativo(p, radice).empty()) v.push_back(p);
        return v;
    };
    return fs;
}

std::string hash(const std::string& s) { return sha256(reinterpret_cast<const std::uint8_t*>(s.data()), s.size()); }

} // namespace

TEST_CASE("sessione salvata su Windows si riapre su macOS e viceversa") {
    SUBCASE("da Windows a POSIX") {
        const FileSystem windows = finto({{"C:/Users/Davide/Pianeti/sources/edits/05-ganimede.wav", "audio"}});
        const Dipendenza d = descriviDipendenza("C:\\Users\\Davide\\Pianeti\\sources\\edits\\05-ganimede.wav",
                                                {"C:\\Users\\Davide\\Pianeti"}, windows);
        CHECK(d.relativo == "sources/edits/05-ganimede.wav");
        CHECK(d.sha256 == hash("audio"));
        const FileSystem mac = finto({{"/Users/davide/Pianeti/sources/edits/05-ganimede.wav", "audio"}});
        const Risoluzione r = risolvi(d, {"/Users/davide/Pianeti"}, mac);
        CHECK(r.trovata);
        CHECK(r.percorso == "/Users/davide/Pianeti/sources/edits/05-ganimede.wav");
        CHECK(r.come == "relativo alla cartella progetto");
    }
    SUBCASE("da POSIX a Windows, con maiuscole diverse e file spostato") {
        const FileSystem mac = finto({{"/Users/davide/Pianeti/sources/edits/05-ganimede.wav", "audio"}});
        const Dipendenza d = descriviDipendenza("/Users/davide/Pianeti/sources/edits/05-ganimede.wav",
                                                {"/Users/davide/Pianeti"}, mac);
        const FileSystem windows = finto({{"D:/Progetti/PIANETI/Sources/Archivio/05-GANIMEDE.WAV", "audio"},
                                          {"D:/Progetti/PIANETI/Sources/Archivio/05-ganimede-copia.wav", "altro"}});
        const Risoluzione r = risolvi(d, {"D:\\Progetti\\PIANETI"}, windows);
        CHECK(r.trovata);
        CHECK(r.percorso == "D:/Progetti/PIANETI/Sources/Archivio/05-GANIMEDE.WAV");
        CHECK(r.come == "trovato per nome e SHA-256");
    }
    SUBCASE("stesso nome ma contenuto diverso: non si usa e si segnala") {
        Dipendenza d;
        d.percorso = "/Users/davide/Pianeti/sources/edits/05-ganimede.wav";
        d.relativo = "sources/edits/05-ganimede.wav";
        d.nome = "05-ganimede.wav";
        d.sha256 = hash("audio");
        const FileSystem windows = finto({{"C:/Pianeti/sources/edits/05-ganimede.wav", "un altro taglio"}});
        const Risoluzione r = risolvi(d, {"C:/Pianeti"}, windows);
        CHECK_FALSE(r.trovata);
        CHECK(r.shaDiverso);
    }
}

TEST_CASE("accordature del repository: 05 Ganimede in ASCL") {
    const Accordatura a = leggiAccordatura(accordatura("05-ganimede-juno.ascl"));
    CHECK(a.tipo() == Accordatura::Tipo::Ascl);
    CHECK(a.gradi() == 5);
    CHECK(a.asclFrequenza() == doctest::Approx(228.0));
    // Valori della scheda 05: 228, 271, 305,5, 341, 365,5 Hz.
    const double attese[] = {228.0, 271.0, 305.5, 341.0, 365.5, 456.0};
    for (int k = 0; k < 6; ++k) CHECK(a.frequenza(60 + k, 0.0, 60, 0.0) == doctest::Approx(attese[k]).epsilon(1e-4));
    CHECK(a.frequenza(55, 0.0, 60, 0.0) == doctest::Approx(114.0).epsilon(1e-6));
    // La nota di riferimento sposta il grado 0 sulla tastiera.
    CHECK(a.frequenza(48, 0.0, 48, 0.0) == doctest::Approx(228.0).epsilon(1e-6));
    // Bend: +1 semitono equabile sopra il grado.
    CHECK(a.frequenza(61, 1.0, 60, 0.0) == doctest::Approx(271.0 * std::pow(2.0, 1.0 / 12)).epsilon(1e-4));
}

TEST_CASE("accordature del repository: 01 Sole in SCL+KBM e in ASCL") {
    const Accordatura kbm = leggiAccordatura(accordatura("01-sole-soho.kbm"));
    CHECK(kbm.tipo() == Accordatura::Tipo::SclKbm);
    const double attese[] = {142.25, 171.83333, 189.66667, 213.375, 257.75, 284.5};
    for (int k = 0; k < 6; ++k) CHECK(kbm.frequenza(60 + k, 0.0, 0, 0.0) == doctest::Approx(attese[k]).epsilon(1e-5));
    const Accordatura ascl = leggiAccordatura(accordatura("01-sole-soho.ascl"));
    for (int k = 0; k < 6; ++k) CHECK(ascl.frequenza(60 + k, 0.0, 60, 0.0) == doctest::Approx(attese[k]).epsilon(1e-5));
    // Tutte le 16 accordature si leggono.
    for (const char* n : {"02-venere-parker-fields", "03-giove-juno-toni", "04-urano-voyager2-2684754",
                          "06-saturno-cassini-aurore", "07-giove-juno-aurore", "08-nettuno-voyager2-1139038",
                          "09-terra-injun3-chorus", "10-terra-van-allen-earthsong", "11-terra-van-allen-whistlers",
                          "12-marte-perseverance-vento", "13-marte-perseverance-vortice", "14-marte-perseverance-laser",
                          "15-saturno-cassini-fulmini", "16-tempel-1-stardust"}) {
        const Accordatura x = leggiAccordatura(accordatura(std::string(n) + ".ascl"));
        const Accordatura y = leggiAccordatura(accordatura(std::string(n) + ".kbm"));
        for (int k = 0; k < 8; ++k)
            CHECK(x.frequenza(60 + k, 0.0, 60, 0.0) == doctest::Approx(y.frequenza(60 + k, 0.0, 0, 0.0)).epsilon(1e-6));
    }
}

TEST_CASE("Scala: rapporti, cent, righe CRLF e 12-TET") {
    const std::string scl = "! prova.scl\r\nQuinta e ottava\r\n 2\r\n!\r\n3/2\r\n2/1\r\n";
    const Accordatura a = Accordatura::daScl(scl);
    CHECK(a.gradi() == 2);
    CHECK(a.frequenza(61, 0.0, 60, 100.0) == doctest::Approx(150.0));
    CHECK(a.frequenza(62, 0.0, 60, 100.0) == doctest::Approx(200.0));
    CHECK(a.frequenza(59, 0.0, 60, 100.0) == doctest::Approx(75.0));
    const Accordatura e;
    CHECK(e.frequenza(69, 0.0, 60, 0.0) == doctest::Approx(440.0));
    CHECK(e.frequenza(57, 0.0, 60, 0.0) == doctest::Approx(220.0));
    CHECK_THROWS(Accordatura::daScl("titolo\n3\n100.0\n"));
}

TEST_CASE("SDIF di un altro programma: 1TRC senza metadati, indice riusato dopo un vuoto") {
    std::vector<std::uint8_t> f;
    auto i32 = [&](std::int32_t v) {
        for (int k = 3; k >= 0; --k) f.push_back(std::uint8_t((std::uint32_t(v) >> (8 * k)) & 0xFF));
    };
    auto f32 = [&](float v) {
        std::uint32_t b;
        std::memcpy(&b, &v, 4);
        i32(std::int32_t(b));
    };
    auto f64 = [&](double v) {
        std::uint64_t b;
        std::memcpy(&b, &v, 8);
        i32(std::int32_t(b >> 32));
        i32(std::int32_t(b & 0xFFFFFFFF));
    };
    auto testo = [&](const char* s) { f.insert(f.end(), s, s + 4); };
    testo("SDIF");
    i32(8);
    i32(3);
    i32(1);
    // Frame ogni 10 ms. L'indice 1 c'è nei frame 0-2 e di nuovo nei frame 5-7.
    for (int fr = 0; fr < 8; ++fr) {
        std::vector<std::array<float, 4>> righe;
        righe.push_back({0.0f, 440.0f + fr, 0.1f, 0.0f});
        if (fr <= 2 || fr >= 5) righe.push_back({1.0f, 660.0f, 0.05f, 0.0f});
        const std::int32_t byteMatrice = 16 + std::int32_t(righe.size()) * 16;
        testo("1TRC");
        i32(16 + byteMatrice);
        f64(0.5 + 0.01 * fr);
        i32(0);
        i32(1);
        testo("1TRC");
        i32(4);
        i32(std::int32_t(righe.size()));
        i32(4);
        for (const auto& r : righe)
            for (float v : r) f32(v);
    }
    const Analisi a = leggiSdif(f);
    CHECK(a.t0 == doctest::Approx(0.5));
    CHECK(a.passo == doctest::Approx(0.01));
    CHECK(a.nFrame == 8);
    REQUIRE(a.parziali.size() == 3);
    std::multiset<int> lunghezze;
    for (const auto& p : a.parziali) lunghezze.insert(int(p.freq.size()));
    CHECK(lunghezze == std::multiset<int>{3, 3, 8});
    CHECK_THROWS(leggiSdif(std::vector<std::uint8_t>{'R', 'I', 'F', 'F'}));
}

TEST_CASE("sessione: andata e ritorno del JSON") {
    Sessione s;
    s.parametri[P_VELOCITA] = 0.5f;
    s.parametri[P_PULSAZIONE] = 3;
    s.analisi.percorso = "C:/Utenti/Davide/Pianeti/analysis/città.sdif";
    s.analisi.nome = "città.sdif";
    s.analisiDati = {0, 1, 2, 250, 251, 252, 253};
    s.sorgente.relativo = "sources/edits/05.wav";
    s.accordatura = leggiAccordatura(accordatura("05-ganimede-juno.ascl"));
    ValoriParametri b = s.parametri;
    b[P_DENSITA] = 0.25f;
    s.varianti[1] = b;
    s.varianteAttiva = 1;
    const Sessione r = sessioneDaJson(sessioneInJson(s));
    CHECK(r.parametri == s.parametri);
    CHECK(r.analisiDati == s.analisiDati);
    CHECK(r.analisi.percorso == s.analisi.percorso);
    CHECK(r.sorgente.relativo == s.sorgente.relativo);
    CHECK(r.accordatura.tipo() == Accordatura::Tipo::Ascl);
    CHECK(r.accordatura.frequenza(61, 0, 60, 0) == doctest::Approx(271.0).epsilon(1e-4));
    CHECK_FALSE(r.varianti[0].has_value());
    REQUIRE(r.varianti[1].has_value());
    CHECK((*r.varianti[1])[P_DENSITA] == doctest::Approx(0.25f));
    CHECK(r.varianteAttiva == 1);
    CHECK_FALSE(sessioneInJson(s, false).find("incorporata") != std::string::npos);
    // Parametri sconosciuti ignorati, mancanti predefiniti; versioni future rifiutate.
    const Sessione v = sessioneDaJson(R"({"formato":"risintesi-sessione","versione":1,"parametri":{"inesistente":3,"velocita":9}})");
    CHECK(v.parametri[P_VELOCITA] == doctest::Approx(4.0f));
    CHECK(v.parametri[P_DENSITA] == doctest::Approx(1.0f));
    CHECK_THROWS(sessioneDaJson(R"({"formato":"risintesi-sessione","versione":2})"));
    CHECK_THROWS(sessioneDaJson("non json"));
}

TEST_CASE("motore: altezza dalla nota, dal bend e dall'host") {
    Motore m;
    m.prepara(48000, 512);
    m.impostaModello(modelloCostante({{440.0f, 0.3f}}));
    m.parametri()[P_RIFERIMENTO_HZ] = 440.0f;
    m.parametri()[P_NOTA_RIFERIMENTO] = 69;
    m.parametri()[P_BEND_SEMITONI] = 2;
    // Nota 69 = materiale originale; 81 = un'ottava sopra; bend +1 (=+2 st) sul canale 2.
    auto out = rendi(m, 3.0, {{0.0, nota(1, 69, 100)}, {1.0, nota(1, 69, 0)}, {1.0, nota(2, 81, 100)},
                             {2.0, {0xE1, 0x7F, 0x7F}}});
    CHECK(frequenzaZero(out.tonale, 0.2, 0.9) == doctest::Approx(440.0).epsilon(1e-4));
    CHECK(frequenzaZero(out.tonale, 1.3, 1.9) == doctest::Approx(880.0).epsilon(1e-4));
    CHECK(frequenzaZero(out.tonale, 2.3, 2.9) == doctest::Approx(880.0 * std::pow(2.0, 2.0 * 8191.0 / 8192.0 / 12.0)).epsilon(2e-4));

    // Intonazione dall'host: nota 70 con bend -1 semitono (MPE, 48 st) suona come la 69.
    m.azzera();
    m.parametri()[P_FONTE_INTONAZIONE] = INTONAZIONE_HOST;
    m.parametri()[P_BEND_SEMITONI] = 48;
    const int bend = int(std::lround(8192 - 8192.0 / 48.0));
    auto host = rendi(m, 1.0, {{0.0, {0xE2, std::uint8_t(bend & 0x7F), std::uint8_t(bend >> 7)}}, {0.0, nota(3, 70, 100)}});
    CHECK(frequenzaZero(host.tonale, 0.2, 0.9) == doctest::Approx(440.0).epsilon(5e-4));
}

TEST_CASE("motore: polifonia con voci indipendenti e pedale separato") {
    Motore m;
    m.prepara(48000, 512);
    m.impostaModello(modelloCostante({{912.0f, 0.2f}}));
    m.impostaAccordatura(leggiAccordatura(accordatura("05-ganimede-juno.ascl")));
    m.parametri()[P_RIFERIMENTO_HZ] = 228;
    m.parametri()[P_PEDALE] = 1;
    auto out = rendi(m, 1.0, {{0.0, nota(1, 60, 127)}, {0.0, nota(2, 61, 127)}});
    CHECK(frequenzaZero(out.pedale, 0.2, 0.9) == doctest::Approx(228.0).epsilon(1e-4));
    CHECK(m.stato().vociAttive.load() == 2);
    // Le due voci sommate: picco ben oltre la singola ampiezza (0,2 * 0,707).
    float picco = 0;
    for (long i = 24000; i < 48000; ++i) picco = std::max(picco, std::abs(out.tonale[std::size_t(i)]));
    CHECK(picco > 0.2f);
}

TEST_CASE("motore: capacità, sosta, regione ciclica e determinismo") {
    std::vector<std::pair<float, float>> dieci;
    for (int k = 1; k <= 10; ++k) dieci.push_back({200.0f * k, 0.3f / k});
    Motore m;
    m.prepara(48000, 512);
    m.impostaModello(modelloCostante(dieci));
    m.parametri()[P_CAPACITA] = 4;
    rendi(m, 0.2, {{0.0, nota(1, 60, 100)}});
    CHECK(m.stato().esclusiPerCapacita.load() == 6);
    CHECK(m.stato().oscillatori.load() == 4);

    // Sosta: la testina si ferma dopo il raccordo.
    Motore s;
    s.prepara(48000, 512);
    s.impostaModello(modelloCostante({{500.0f, 0.2f}}, 10.0));
    s.parametri()[P_SOSTA] = 1;
    rendi(s, 1.0, {{0.0, nota(1, 60, 100)}});
    CHECK(s.stato().testa[0].load() == doctest::Approx(0.0).epsilon(1e-6));
    s.parametri()[P_SOSTA] = 0;
    s.parametri()[P_RACCORDO_MS] = 1;
    s.parametri()[P_CICLO] = 1;
    s.parametri()[P_CICLO_INIZIO] = 0.1f;
    s.parametri()[P_CICLO_FINE] = 0.2f;
    rendi(s, 3.5, {});
    const float t = s.stato().testa[0].load();
    CHECK(t >= 1.0f - 1e-3f);
    CHECK(t <= 2.0f + 1e-3f);

    // Stessi ingressi, stesso risultato bit per bit (rumore incluso).
    auto prova = [](void) {
        Motore x;
        x.prepara(48000, 256);
        auto mod = modelloCostante({{300.0f, 0.1f}, {700.0f, 0.05f}});
        auto& an = mod->analisi;
        an.bandeBasso = {400.0f, 800.0f};
        an.bandeAlto = {800.0f, 1600.0f};
        an.rumore[0].assign(std::size_t(an.nFrame) * 2, 0.01f);
        x.impostaModello(mod);
        x.parametri()[P_LFO1_FORMA] = LFO_CASUALE_SMUSSATO;
        x.parametri()[P_M1_SORGENTE] = MOD_LFO1;
        x.parametri()[P_M1_DESTINAZIONE] = DEST_INCLINAZIONE;
        x.parametri()[P_M1_QUANTITA] = 0.5f;
        return rendi(x, 1.0, {{0.0, nota(1, 60, 100)}, {0.3, nota(2, 64, 80)}}).l;
    };
    CHECK(prova() == prova());
}

TEST_CASE("motore: impulsi sincronizzati alla griglia del trasporto, anche in terzine") {
    Motore m;
    m.prepara(48000, 512);
    m.impostaModello(modelloCostante({{1000.0f, 0.3f}}, 10.0));
    m.parametri()[P_PULSAZIONE] = PULSAZIONE_IMPULSI_GATE;
    m.parametri()[P_SINCRONIZZA] = 1;
    m.parametri()[P_DIVISIONE] = 7; // 1/4T
    m.parametri()[P_IMP_ATTACCO_MS] = 1;
    m.parametri()[P_IMP_DURATA_MS] = 20;
    m.parametri()[P_IMP_CODA_MS] = 20;
    m.parametri()[P_ATTACCO_MS] = 0;
    Trasporto tr;
    tr.valido = true;
    tr.inRiproduzione = true;
    tr.bpm = 90.0;
    tr.ppq = 0.3; // la nota cade fuori griglia
    auto out = rendi(m, 3.0, {{0.1, nota(1, 60, 100)}}, tr);
    // Attacchi: primo campione sopra 0,05 dopo almeno 10 ms di silenzio.
    std::vector<double> attacchi;
    long silenzio = 0;
    for (std::size_t i = 0; i < out.tonale.size(); ++i) {
        if (std::abs(out.tonale[i]) > 0.05f) {
            if (silenzio > 480) attacchi.push_back(double(i) / 48000.0);
            silenzio = 0;
        } else {
            ++silenzio;
        }
    }
    REQUIRE(attacchi.size() >= 5);
    const double terzina = 60.0 / 90.0 * 2.0 / 3.0; // 1/4T a 90 BPM
    for (double t : attacchi) {
        const double ppq = 0.3 + t * 90.0 / 60.0;
        const double fase = std::fmod(ppq, 2.0 / 3.0);
        CHECK((fase < 0.01 || fase > 2.0 / 3.0 - 0.01));
    }
    for (std::size_t k = 1; k < attacchi.size(); ++k)
        CHECK(attacchi[k] - attacchi[k - 1] == doctest::Approx(terzina).epsilon(2e-3));
}

TEST_CASE("pedale: dopo il rilascio delle voci tace, a meno che non sia impostato per suonare sempre") {
    auto prova = [](int modo) {
        Motore m;
        m.prepara(48000, 512);
        m.impostaModello(modelloCostante({{912.0f, 0.2f}}, 10.0));
        m.parametri()[P_RIFERIMENTO_HZ] = 228;
        m.parametri()[P_PEDALE] = 1;
        m.parametri()[P_PEDALE_MODO] = float(modo);
        m.parametri()[P_RILASCIO_MS] = 1000;
        return rendi(m, 4.0, {{0.0, nota(1, 60, 127)}, {1.0, nota(1, 60, 0)}});
    };
    const Render voci = prova(PEDALE_CON_LE_VOCI);
    CHECK(rms(voci.pedale, 0.3, 0.9) > 0.01);
    // Rilascio di 1000 ms: a 3 s la voce è finita da un pezzo e con lei il pedale.
    CHECK(rms(voci.pedale, 3.0, 4.0) < 1e-5);
    CHECK(rms(voci.tonale, 3.0, 4.0) < 1e-5);
    // Durante il rilascio il pedale scende insieme alla voce.
    CHECK(rms(voci.pedale, 1.4, 1.5) < 0.7 * rms(voci.pedale, 0.8, 0.9));

    const Render sempre = prova(PEDALE_SEMPRE);
    CHECK(rms(sempre.pedale, 3.0, 4.0) == doctest::Approx(rms(sempre.pedale, 0.3, 0.9)).epsilon(0.01));
}

TEST_CASE("pedale: il livello predefinito sta 8 dB sotto i toni, qualunque sia il livello del materiale") {
    for (float ampiezza : {0.02f, 0.2f}) {
        Motore m;
        m.prepara(48000, 512);
        m.impostaModello(modelloCostante({{912.0f, ampiezza}, {1368.0f, ampiezza / 2}}, 10.0));
        m.parametri()[P_RIFERIMENTO_HZ] = 228;
        m.parametri()[P_PEDALE] = 1;
        CHECK(m.parametri()[P_PEDALE_DB] == doctest::Approx(-8.0f));
        const Render r = rendi(m, 2.0, {{0.0, nota(1, 60, 127)}});
        const double rapportoDb = 20.0 * std::log10(rms(r.pedale, 0.5, 1.9) / rms(r.tonale, 0.5, 1.9));
        CHECK(rapportoDb == doctest::Approx(-8.0).epsilon(0.06)); // ±0,5 dB
    }
}

TEST_CASE("modello sostituito mentre si suona: nessuno scatto, la voce continua con il nuovo") {
    Motore m;
    m.prepara(48000, 64);
    m.impostaModello(modelloCostante({{1000.0f, 0.3f}}, 4.0));
    const auto nuovo = modelloCostante({{1500.0f, 0.3f}}, 4.0);
    const long n = 2 * 48000;
    std::vector<float> l(std::size_t(n), 0.0f), r = l;
    std::atomic<bool> fatto{false};
    std::thread controllo;
    long inizioSostituzione = -1;
    for (long pos = 0; pos < n; pos += 64) {
        std::vector<EventoMidi> ev;
        if (pos == 0) {
            EventoMidi e;
            const auto b = nota(1, 60, 127);
            std::memcpy(e.byte, b.data(), 3);
            ev.push_back(e);
        }
        if (pos == 24000) {
            inizioSostituzione = pos;
            // Dal thread di controllo, come il plugin a fine analisi.
            controllo = std::thread([&] {
                m.sostituisciModello(nuovo);
                fatto = true;
            });
        }
        Uscite u;
        u.principale[0] = l.data() + pos;
        u.principale[1] = r.data() + pos;
        m.elabora(u, 64, ev.data(), int(ev.size()), Trasporto{});
        // Il thread audio non aspetta: qui si simula solo il passare del tempo.
        if (inizioSostituzione >= 0 && !fatto) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    controllo.join();
    REQUIRE(fatto);
    CHECK(m.stato().vociAttive.load() == 1);
    // Prima 1000 Hz, dopo 1500 Hz, senza ripartire da capo.
    CHECK(std::abs(frequenzaZero(l, 0.2, 0.45) - 1000.0) < 2.0);
    CHECK(std::abs(frequenzaZero(l, 1.5, 1.9) - 1500.0) < 2.0);
    // Nessuno scatto: la differenza fra campioni consecutivi resta quella di un
    // seno di ampiezza ~0.3 a 1500 Hz (2π·1500/48000·0.3 ≈ 0.06), mai un salto.
    float salto = 0.0f;
    for (long i = 1; i < n; ++i) salto = std::max(salto, std::abs(l[std::size_t(i)] - l[std::size_t(i - 1)]));
    CHECK(salto < 0.08f);
    // Il buco è breve: sfumatura di 10 ms, sostituzione, risalita di 10 ms.
    long silenzio = 0, piuLungo = 0;
    for (long i = 24000; i < n; ++i) {
        silenzio = std::abs(l[std::size_t(i)]) < 1e-4f ? silenzio + 1 : 0;
        piuLungo = std::max(piuLungo, silenzio);
    }
    CHECK(piuLungo < 48 * 15);
    CHECK(rms(l, 0.3, 0.45) > 0.1);
    CHECK(rms(l, 1.0, 1.9) > 0.1);
}

TEST_CASE("modello sostituito a strumento fermo: immediato, senza attendere il thread audio") {
    Motore m;
    m.prepara(48000, 64);
    m.impostaModello(modelloCostante({{1000.0f, 0.3f}}));
    const auto t0 = std::chrono::steady_clock::now();
    m.sostituisciModello(modelloCostante({{1500.0f, 0.3f}}));
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(50));
    CHECK(m.modello()->analisi.parziali[0].freq[0] == 1500.0f);
}
