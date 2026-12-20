// spectrolith-render: crea sessioni, verifica dipendenze e produce render offline
// con lo stesso motore del plugin. Vedi README.md per gli esempi.

#include "spectrolith/analizzatore.h"
#include "spectrolith/lingua.h"
#include "spectrolith/motore.h"
#include "spectrolith/sessione.h"
#include "spectrolith/wav.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

using json = nlohmann::json;
using namespace ris;

namespace {

void uso() {
    std::cout << tr("Uso:") <<
        R"(

  spectrolith-render sessione --analisi FILE.sdif [--accordatura FILE.ascl|.scl] [--kbm FILE.kbm]
                   [--sorgente FILE.wav] [--radice CARTELLA] [--param id=valore]...
                   [--variante A|B|C|D id=valore,id=valore] [--non-incorporare] --uscita SESSIONE.json
  spectrolith-render render --sessione SESSIONE.json [--partitura PARTITURA.json] --uscita FILE.wav
                   [--stem] [--radice CARTELLA]... [--frequenza 48000] [--bit 24] [--durata SECONDI]
                   [--rapporto RAPPORTO.json] [--salva-sessione SESSIONE.json]
  spectrolith-render verifica --sessione SESSIONE.json [--radice CARTELLA]...
  spectrolith-render parametri
  spectrolith-render analizza SORGENTE.wav [-o FILE.sdif] [--canale auto|L|R|somma|LR] [--inizio S] [--fine S]
                   [--banda MIN_HZ MAX_HZ] [--finestra-ms 85] [--passo-ms MS] [--tipo-finestra blackmanharris|hann]
                   [--zero-padding 2] [--soglia-db -80] [--dinamica-db 60] [--separazione-hz 0]
                   [--tolleranza-cent 50] [--durata-minima-ms 50] [--capacita 128] [--riferimento-hz 0]
                   [--bande-per-ottava 3] [--eventi-salita-db 12] [--eventi-soglia-db -40]
                   [--eventi-distanza-ms 50] [--eventi-coda-db 30] [--pausa-db -40] [--pausa-minima-ms 200]
                   )" << tr("Stesse opzioni e valori predefiniti di `uv run spectrolith analizza` (vedi README).")
              << "\n";
}

struct Argomenti {
    std::string comando;
    std::multimap<std::string, std::string> valori;
    std::vector<std::string> interruttori;
    std::vector<std::string> posizionali;
    bool ha(const std::string& k) const {
        return valori.count(k) > 0 || std::find(interruttori.begin(), interruttori.end(), k) != interruttori.end();
    }
    std::string uno(const std::string& k, const std::string& predefinito = {}) const {
        auto it = valori.find(k);
        return it == valori.end() ? predefinito : it->second;
    }
    std::vector<std::string> tutti(const std::string& k) const {
        std::vector<std::string> v;
        auto r = valori.equal_range(k);
        for (auto it = r.first; it != r.second; ++it) v.push_back(it->second);
        return v;
    }
};

Argomenti analizzaArgomenti(int argc, char** argv) {
    Argomenti a;
    if (argc < 2) return a;
    a.comando = argv[1];
    static const std::vector<std::string> senzaValore = {"--stem", "--non-incorporare", "--png"};
    for (int i = 2; i < argc; ++i) {
        const std::string k = argv[i];
        if (std::find(senzaValore.begin(), senzaValore.end(), k) != senzaValore.end()) {
            a.interruttori.push_back(k);
        } else if ((k == "--variante" || k == "--banda") && i + 2 < argc) {
            a.valori.emplace(k, std::string(argv[i + 1]) + " " + argv[i + 2]);
            i += 2;
        } else if (k == "-o" && i + 1 < argc) {
            a.valori.emplace("--uscita", argv[++i]);
        } else if (k.rfind("--", 0) == 0 && i + 1 < argc) {
            a.valori.emplace(k, argv[++i]);
        } else if (k.rfind("-", 0) != 0) {
            a.posizionali.push_back(k);
        } else {
            throw std::runtime_error(trf("argomento non riconosciuto: {}", {k}));
        }
    }
    return a;
}

std::string cartellaDi(const std::string& percorso) {
    const std::string n = normalizza(percorso);
    const std::size_t i = n.find_last_of('/');
    return i == std::string::npos ? std::string(".") : n.substr(0, i);
}

std::string assoluto(const std::string& percorso) {
    return normalizza(percorsoUtf8(std::filesystem::absolute(percorsoFs(percorso))));
}

void impostaParametro(ValoriParametri& v, const std::string& coppia) {
    const std::size_t uguale = coppia.find('=');
    if (uguale == std::string::npos) throw std::runtime_error(trf("serve id=valore: {}", {coppia}));
    const std::string id = coppia.substr(0, uguale);
    const int i = indiceDaId(id);
    if (i < 0) throw std::runtime_error(trf("parametro sconosciuto: {}", {id}));
    v[std::size_t(i)] = limita(i, std::stof(coppia.substr(uguale + 1)));
}

int comandoSessione(const Argomenti& a) {
    Sessione s;
    const FileSystem fs = FileSystem::reale();
    std::vector<std::string> radici;
    if (a.ha("--radice")) {
        s.cartellaProgetto = assoluto(a.uno("--radice"));
        radici.push_back(s.cartellaProgetto);
    }
    const std::string analisi = a.uno("--analisi");
    if (analisi.empty()) throw std::runtime_error(trf("serve {}", {"--analisi"}));
    s.analisiDati = leggiFileBinario(analisi);
    leggiSdif(s.analisiDati); // verifica
    s.analisi = descriviDipendenza(assoluto(analisi), radici, fs);
    if (a.ha("--sorgente")) s.sorgente = descriviDipendenza(assoluto(a.uno("--sorgente")), radici, fs);
    if (a.ha("--accordatura")) {
        s.accordatura = leggiAccordatura(a.uno("--accordatura"), a.uno("--kbm"));
        s.accordaturaPercorso = assoluto(a.uno("--accordatura"));
    }
    for (const auto& p : a.tutti("--param")) impostaParametro(s.parametri, p);
    for (const auto& v : a.tutti("--variante")) {
        const std::size_t spazio = v.find(' ');
        const std::string nome = v.substr(0, spazio);
        const int indice = nome == "A" ? 0 : nome == "B" ? 1 : nome == "C" ? 2 : nome == "D" ? 3 : -1;
        if (indice < 0) throw std::runtime_error(trf("variante sconosciuta: {}", {nome}));
        ValoriParametri valori = s.parametri;
        std::string resto = v.substr(spazio + 1);
        std::size_t inizio = 0;
        while (inizio <= resto.size()) {
            const std::size_t virgola = resto.find(',', inizio);
            const std::string coppia = resto.substr(inizio, virgola == std::string::npos ? std::string::npos : virgola - inizio);
            if (!coppia.empty()) impostaParametro(valori, coppia);
            if (virgola == std::string::npos) break;
            inizio = virgola + 1;
        }
        s.varianti[std::size_t(indice)] = valori;
    }
    const std::string uscita = a.uno("--uscita");
    if (uscita.empty()) throw std::runtime_error(trf("serve {}", {"--uscita"}));
    std::ofstream f(percorsoFs(uscita), std::ios::binary);
    f << sessioneInJson(s, !a.ha("--non-incorporare"));
    if (!f) throw std::runtime_error(trf("impossibile scrivere {}", {uscita}));
    std::cout << trf("scritto {}", {uscita}) << "\n";
    return 0;
}

struct Rampa {
    int parametro;
    double t0, t1;
    float da, a;
};

int comandoRender(const Argomenti& a) {
    const std::string percorsoSessione = a.uno("--sessione");
    if (percorsoSessione.empty()) throw std::runtime_error(trf("serve {}", {"--sessione"}));
    Sessione s = sessioneDaJson(leggiTesto(percorsoSessione));
    std::vector<std::string> radici;
    for (const auto& r : a.tutti("--radice")) radici.push_back(assoluto(r));
    radici.push_back(assoluto(cartellaDi(percorsoSessione)));
    RapportoDipendenze rapporto;
    auto modello = caricaModello(s, radici, FileSystem::reale(), rapporto);
    std::cerr << rapporto.comeTesto();
    if (!modello) throw std::runtime_error(tr("analisi non disponibile: impossibile fare il render"));

    const double sr = std::stod(a.uno("--frequenza", "48000"));
    const int bit = std::stoi(a.uno("--bit", "24"));
    json partitura = json::object();
    if (a.ha("--partitura")) partitura = json::parse(leggiTesto(a.uno("--partitura")));
    double durata = partitura.value("durata", 10.0);
    if (a.ha("--durata")) durata = std::stod(a.uno("--durata"));

    Motore motore;
    motore.prepara(sr, BLOCCO_CONTROLLO);
    motore.impostaModello(modello);
    motore.impostaAccordatura(s.accordatura);
    motore.parametri() = s.parametri;

    // Eventi della partitura in campioni.
    struct Evento {
        long campione;
        int tipo; // 0 midi, 1 parametro, 2 variante, 3 rampa
        EventoMidi midi;
        int parametro = -1;
        float valore = 0;
        int variante = -1;
        Rampa rampa{};
    };
    std::vector<Evento> eventi;
    auto campioneDi = [&](double t) { return long(std::llround(t * sr)); };
    auto midi = [&](double t, std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) {
        Evento e{campioneDi(t), 0, {}, -1, 0, -1, {}};
        e.midi.byte[0] = b0;
        e.midi.byte[1] = b1;
        e.midi.byte[2] = b2;
        eventi.push_back(e);
    };
    for (const auto& e : partitura.value("eventi", json::array())) {
        const double t = e.value("t", 0.0);
        const std::uint8_t ch = std::uint8_t(std::clamp(e.value("canale", 1), 1, 16) - 1);
        if (e.contains("nota")) {
            const int nota = e["nota"].get<int>();
            midi(t, std::uint8_t(0x90 | ch), std::uint8_t(nota), std::uint8_t(e.value("velocity", 100)));
            if (e.contains("durata")) midi(t + e["durata"].get<double>(), std::uint8_t(0x80 | ch), std::uint8_t(nota), 0);
        } else if (e.contains("nota_off")) {
            midi(t, std::uint8_t(0x80 | ch), std::uint8_t(e["nota_off"].get<int>()), 0);
        } else if (e.contains("bend")) {
            const int v = std::clamp(int(std::lround((e["bend"].get<double>() + 1.0) * 8192.0)), 0, 16383);
            midi(t, std::uint8_t(0xE0 | ch), std::uint8_t(v & 0x7F), std::uint8_t(v >> 7));
        } else if (e.contains("cc")) {
            midi(t, std::uint8_t(0xB0 | ch), std::uint8_t(e["cc"].get<int>()), std::uint8_t(e.value("valore", 0)));
        } else if (e.contains("pressione")) {
            midi(t, std::uint8_t(0xD0 | ch), std::uint8_t(std::lround(e["pressione"].get<double>() * 127)), 0);
        } else if (e.contains("param")) {
            const int i = indiceDaId(e["param"].get<std::string>());
            if (i < 0) throw std::runtime_error(trf("parametro sconosciuto nella partitura: {}", {e["param"].get<std::string>()}));
            if (e.contains("a")) {
                Evento r{campioneDi(t), 3, {}, i, 0, -1, {}};
                r.rampa = {i, t, t + e.value("durata", 1.0), e.value("da", motore.parametri()[std::size_t(i)]), e["a"].get<float>()};
                eventi.push_back(r);
            } else {
                eventi.push_back({campioneDi(t), 1, {}, i, e["valore"].get<float>(), -1, {}});
            }
        } else if (e.contains("variante")) {
            const std::string n = e["variante"].get<std::string>();
            const int v = n == "A" ? 0 : n == "B" ? 1 : n == "C" ? 2 : n == "D" ? 3 : -1;
            if (v < 0 || !s.varianti[std::size_t(v)]) throw std::runtime_error(trf("variante non presente: {}", {n}));
            eventi.push_back({campioneDi(t), 2, {}, -1, 0, v, {}});
        }
    }
    std::stable_sort(eventi.begin(), eventi.end(), [](const Evento& x, const Evento& y) { return x.campione < y.campione; });

    Trasporto trasporto;
    double bpm = 120.0, inizioPpq = 0.0;
    if (partitura.contains("trasporto")) {
        const json& t = partitura["trasporto"];
        trasporto.valido = true;
        trasporto.inRiproduzione = t.value("in_riproduzione", true);
        bpm = t.value("bpm", 120.0);
        inizioPpq = t.value("inizio_ppq", 0.0);
        trasporto.bpm = bpm;
    }

    const long totale = long(std::llround(durata * sr));
    AudioWav principale, tonale, rumore, pedale, originale;
    for (AudioWav* w : {&principale, &tonale, &rumore, &pedale, &originale}) {
        w->frequenza = sr;
        w->canali.assign(2, std::vector<float>(std::size_t(totale), 0.0f));
    }
    std::vector<Rampa> rampe;
    std::vector<EventoMidi> midiBlocco;
    std::size_t prossimo = 0;
    int maxEsclusi = 0, maxOscillatori = 0;
    for (long pos = 0; pos < totale; pos += BLOCCO_CONTROLLO) {
        const int n = int(std::min<long>(BLOCCO_CONTROLLO, totale - pos));
        midiBlocco.clear();
        while (prossimo < eventi.size() && eventi[prossimo].campione < pos + n) {
            const Evento& e = eventi[prossimo++];
            if (e.tipo == 0) {
                EventoMidi m = e.midi;
                m.campione = int(std::max<long>(0, e.campione - pos));
                midiBlocco.push_back(m);
            } else if (e.tipo == 1) {
                motore.parametri()[std::size_t(e.parametro)] = limita(e.parametro, e.valore);
            } else if (e.tipo == 2) {
                motore.parametri() = *s.varianti[std::size_t(e.variante)];
            } else {
                rampe.push_back(e.rampa);
            }
        }
        const double t = double(pos) / sr;
        for (auto it = rampe.begin(); it != rampe.end();) {
            const double x = std::clamp((t - it->t0) / std::max(1e-9, it->t1 - it->t0), 0.0, 1.0);
            motore.parametri()[std::size_t(it->parametro)] = limita(it->parametro, float(it->da + (it->a - it->da) * x));
            it = x >= 1.0 ? rampe.erase(it) : it + 1;
        }
        trasporto.secondi = t;
        trasporto.ppq = inizioPpq + t * bpm / 60.0;
        Uscite u;
        for (int c = 0; c < 2; ++c) {
            u.principale[c] = principale.canali[std::size_t(c)].data() + pos;
            u.tonale[c] = tonale.canali[std::size_t(c)].data() + pos;
            u.rumore[c] = rumore.canali[std::size_t(c)].data() + pos;
            u.pedale[c] = pedale.canali[std::size_t(c)].data() + pos;
            u.originale[c] = originale.canali[std::size_t(c)].data() + pos;
        }
        motore.elabora(u, n, midiBlocco.data(), int(midiBlocco.size()), trasporto);
        maxEsclusi = std::max(maxEsclusi, motore.stato().esclusiPerCapacita.load());
        maxOscillatori = std::max(maxOscillatori, motore.stato().oscillatori.load());
    }

    const std::string uscita = a.uno("--uscita");
    if (uscita.empty()) throw std::runtime_error(trf("serve {}", {"--uscita"}));
    float picco = 0.0f;
    for (const auto& c : principale.canali)
        for (float x : c) picco = std::max(picco, std::abs(x));
    scriviWav(uscita, principale, bit);
    std::cout << trf("scritto {}", {uscita}) << "\n";
    if (a.ha("--stem")) {
        const std::string base = uscita.size() > 4 && uscita.substr(uscita.size() - 4) == ".wav" ? uscita.substr(0, uscita.size() - 4) : uscita;
        const std::pair<const char*, AudioWav*> stem[] = {{"-tonale.wav", &tonale}, {"-rumore.wav", &rumore},
                                                          {"-pedale.wav", &pedale}, {"-originale.wav", &originale}};
        for (const auto& [suffisso, w] : stem) {
            scriviWav(base + suffisso, *w, bit);
            std::cout << trf("scritto {}", {base + suffisso}) << "\n";
        }
    }
    if (picco > 1.0f) std::cerr << trf("attenzione: picco {} oltre 0 dBFS, il WAV è stato limitato", {std::to_string(picco)}) << "\n";
    if (a.ha("--rapporto")) {
        json r = {{"analisi_disponibile", rapporto.analisiDisponibile},
                  {"analisi_da", rapporto.analisiDa},
                  {"sorgente_disponibile", rapporto.sorgenteDisponibile},
                  {"sorgente_da", rapporto.sorgenteDa},
                  {"mancanti", rapporto.mancanti},
                  {"messaggi", rapporto.messaggi},
                  {"picco", picco},
                  {"oscillatori_max", maxOscillatori},
                  {"esclusi_per_capacita_max", maxEsclusi},
                  {"frequenza", sr},
                  {"bit", bit}};
        std::ofstream f(percorsoFs(a.uno("--rapporto")));
        f << r.dump(1);
    }
    if (a.ha("--salva-sessione")) {
        std::ofstream f(percorsoFs(a.uno("--salva-sessione")), std::ios::binary);
        Sessione copia = s;
        copia.parametri = motore.parametri();
        f << sessioneInJson(copia, true);
    }
    return 0;
}

int comandoVerifica(const Argomenti& a) {
    const std::string percorsoSessione = a.uno("--sessione");
    Sessione s = sessioneDaJson(leggiTesto(percorsoSessione));
    std::vector<std::string> radici;
    for (const auto& r : a.tutti("--radice")) radici.push_back(assoluto(r));
    radici.push_back(assoluto(cartellaDi(percorsoSessione)));
    RapportoDipendenze r;
    caricaModello(s, radici, FileSystem::reale(), r);
    std::cout << r.comeTesto();
    return r.analisiDisponibile ? (r.mancanti.empty() ? 0 : 3) : 2;
}

int comandoParametri() {
    std::cout << "| id | nome | intervallo | predefinito | automatizzabile |\n| --- | --- | --- | --- | --- |\n";
    for (const auto& s : specifiche()) {
        std::string intervallo;
        if (s.tipo == TipoParametro::Scelta) {
            for (std::size_t i = 0; i < s.scelte.size(); ++i) intervallo += (i ? ", " : "") + std::to_string(i) + " " + s.scelte[i];
        } else if (s.tipo == TipoParametro::Interruttore) {
            intervallo = "0 / 1";
        } else {
            char b[64];
            std::snprintf(b, sizeof b, "%g ... %g %s", double(s.minimo), double(s.massimo), s.unita.c_str());
            intervallo = b;
        }
        char d[32];
        std::snprintf(d, sizeof d, "%g", double(s.predefinito));
        std::cout << "| `" << s.id << "` | " << s.nome << " | " << intervallo << " | " << d << " | "
                  << (s.automatizzabile ? "sì" : "no") << " |\n";
    }
    return 0;
}

int comandoAnalizza(const Argomenti& a) {
    if (a.posizionali.size() != 1) throw std::runtime_error(tr("serve un file sorgente .wav"));
    if (a.ha("--png")) throw std::runtime_error(tr("il grafico PNG lo disegna il Python: uv run spectrolith grafico FILE.sdif"));
    OpzioniAnalisi op;
    std::vector<std::string> usate = {"--uscita"};
    if (a.ha("--banda")) {
        const std::string b = a.uno("--banda");
        const std::size_t spazio = b.find(' ');
        impostaOpzione(op, "banda-min", b.substr(0, spazio));
        impostaOpzione(op, "banda-max", b.substr(spazio + 1));
        usate.push_back("--banda");
    }
    for (const auto& d : descrizioneOpzioni()) {
        const std::string chiave = "--" + d.nome;
        if (d.nome == "banda-min" || d.nome == "banda-max" || !a.ha(chiave)) continue;
        impostaOpzione(op, d.nome, a.uno(chiave));
        usate.push_back(chiave);
    }
    for (const auto& [k, v] : a.valori)
        if (std::find(usate.begin(), usate.end(), k) == usate.end()) throw std::runtime_error(trf("opzione sconosciuta: {}", {k}));
    const std::string sorgente = a.posizionali[0];
    std::string uscita = a.uno("--uscita");
    if (uscita.empty()) uscita = percorsoUtf8(percorsoFs(sorgente).replace_extension(".sdif"));

    const auto t0 = std::chrono::steady_clock::now();
    const Analisi r = analizzaFile(sorgente, op);
    const double secondi = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    scriviFileSdif(uscita, r);
    std::cout << trf("scritto {}", {uscita}) << "\n";

    int inclusi = 0, esclusi = 0;
    std::vector<const Parziale*> forti;
    for (const auto& p : r.parziali) {
        (p.esclusa ? esclusi : inclusi)++;
        if (!p.esclusa) forti.push_back(&p);
    }
    auto energia = [](const Parziale* p) {
        double e = 0.0;
        for (float x : p->amp) e += double(x) * x;
        return e;
    };
    std::stable_sort(forti.begin(), forti.end(), [&](const Parziale* x, const Parziale* y) { return energia(x) > energia(y); });
    char riga[256];
    auto fmt = [&riga](const char* formato, auto... valori) {
        std::snprintf(riga, sizeof riga, formato, valori...);
        return std::string(riga);
    };
    std::cout << trf("canale {}, {} flusso/i, {} frame ogni {} ms", {r.metaTesto("canale"), std::to_string(r.canali),
                                                                    std::to_string(r.nFrame), fmt("%.2f", r.passo * 1000)})
              << "\n";
    std::cout << trf("intervallo {}-{} s dall'inizio del file", {fmt("%.3f", r.t0), fmt("%.3f", r.fine())}) << "\n";
    std::cout << trf("parziali {}, esclusi per capacità {}", {std::to_string(inclusi), std::to_string(esclusi)}) << "\n";
    if (!forti.empty()) {
        std::cout << tr("parziali più energetici (Hz mediani): ");
        for (std::size_t i = 0; i < forti.size() && i < 8; ++i) {
            std::snprintf(riga, sizeof riga, "%s%.1f", i ? ", " : "", double(forti[i]->freqMediana));
            std::cout << riga;
        }
        std::cout << "\n";
    }
    std::cout << trf("bande di rumore {}, eventi {}, pause {}",
                     {std::to_string(r.nBande()), std::to_string(r.eventi.size()), std::to_string(r.pause.size())})
              << "\n";
    std::cout << trf("tempo d'analisi {} s", {fmt("%.3f", secondi)}) << "\n";
    return 0;
}

// Gli argomenti in UTF-8, come li usa tutto il motore. Su Windows argv arriva
// nella code page ANSI e un percorso come "città.wav" non si aprirebbe: si
// rileggono dalla riga di comando in UTF-16.
std::vector<std::string> argomentiUtf8(int argc, char** argv) {
#ifdef _WIN32
    int n = 0;
    if (LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n)) {
        std::vector<std::string> v;
        for (int i = 0; i < n; ++i) {
            const int byte = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<std::size_t>(byte > 0 ? byte - 1 : 0), '\0');
            if (byte > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), byte, nullptr, nullptr);
            v.push_back(std::move(s));
        }
        LocalFree(w);
        return v;
    }
#endif
    return {argv, argv + argc};
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    impostaLingua(linguaDaAmbiente());
    try {
        std::vector<std::string> testi = argomentiUtf8(argc, argv);
        std::vector<char*> puntatori;
        for (auto& t : testi) puntatori.push_back(t.data());
        const Argomenti a = analizzaArgomenti(static_cast<int>(puntatori.size()), puntatori.data());
        if (a.comando == "sessione") return comandoSessione(a);
        if (a.comando == "render") return comandoRender(a);
        if (a.comando == "verifica") return comandoVerifica(a);
        if (a.comando == "parametri") return comandoParametri();
        if (a.comando == "analizza") return comandoAnalizza(a);
        uso();
        return a.comando.empty() || a.comando == "--aiuto" || a.comando == "-h" ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << trf("errore: {}", {e.what()}) << "\n";
        return 1;
    }
}
