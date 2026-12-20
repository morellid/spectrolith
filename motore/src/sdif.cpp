#include "spectrolith/analisi.h"
#include "spectrolith/lingua.h"
#include "spectrolith/percorsi.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <unordered_map>

namespace ris {

namespace {

class Lettore {
public:
    explicit Lettore(const std::vector<std::uint8_t>& d) : dati(d) {}

    bool fine() const { return pos >= dati.size(); }
    std::size_t posizione() const { return pos; }
    void vai(std::size_t p) { pos = p; }

    void richiedi(std::size_t n) const {
        if (pos + n > dati.size()) throw std::runtime_error(tr("file SDIF troncato"));
    }
    std::string firma() {
        richiedi(4);
        std::string s(reinterpret_cast<const char*>(&dati[pos]), 4);
        pos += 4;
        return s;
    }
    std::uint32_t u32() {
        richiedi(4);
        std::uint32_t v = (std::uint32_t(dati[pos]) << 24) | (std::uint32_t(dati[pos + 1]) << 16) |
                          (std::uint32_t(dati[pos + 2]) << 8) | std::uint32_t(dati[pos + 3]);
        pos += 4;
        return v;
    }
    std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
    std::string testo(std::size_t n) {
        richiedi(n);
        std::string s(reinterpret_cast<const char*>(&dati[pos]), n);
        pos += n;
        return s;
    }
    std::uint64_t u64() {
        std::uint64_t hi = u32();
        return (hi << 32) | u32();
    }
    float f32() {
        std::uint32_t b = u32();
        float f;
        std::memcpy(&f, &b, 4);
        return f;
    }
    double f64() {
        std::uint64_t b = u64();
        double d;
        std::memcpy(&d, &b, 8);
        return d;
    }

private:
    const std::vector<std::uint8_t>& dati;
    std::size_t pos = 0;
};

struct Matrice {
    std::string firma;
    int righe = 0, colonne = 0;
    std::vector<double> valori; // vuoto per i testi
    std::string testo;
    double at(int r, int c) const { return valori[static_cast<std::size_t>(r * colonne + c)]; }
};

std::size_t pad8(std::size_t n) { return (8 - n % 8) % 8; }

Matrice leggiMatrice(Lettore& l) {
    Matrice m;
    m.firma = l.firma();
    const std::int32_t tipo = l.i32();
    m.righe = l.i32();
    m.colonne = l.i32();
    if (m.righe < 0 || m.colonne < 0) throw std::runtime_error(tr("matrice SDIF non valida"));
    const std::size_t larghezza = static_cast<std::size_t>(tipo & 0xFF);
    const std::size_t n = static_cast<std::size_t>(m.righe) * static_cast<std::size_t>(m.colonne);
    const std::size_t inizio = l.posizione();
    if (tipo == 0x0301 || tipo == 0x0101) { // testo
        m.testo = l.testo(n);
    } else if (tipo == 0x0004 || tipo == 0x0008) {
        m.valori.resize(n);
        for (std::size_t i = 0; i < n; ++i) m.valori[i] = (tipo == 0x0004) ? l.f32() : l.f64();
    } else if (tipo == 0x0104 || tipo == 0x0204) {
        m.valori.resize(n);
        for (std::size_t i = 0; i < n; ++i) m.valori[i] = (tipo == 0x0104) ? double(l.i32()) : double(l.u32());
    }
    const std::size_t byte = n * larghezza;
    l.vai(inizio + byte + pad8(byte));
    return m;
}

std::map<std::string, std::string> analizzaNvt(const std::string& testo) {
    std::map<std::string, std::string> meta;
    std::size_t a = 0;
    while (a < testo.size()) {
        std::size_t b = testo.find('\n', a);
        if (b == std::string::npos) b = testo.size();
        std::string riga = testo.substr(a, b - a);
        a = b + 1;
        const std::size_t tab = riga.find('\t');
        if (tab == std::string::npos) continue;
        auto pulisci = [](std::string s) {
            while (!s.empty() && (s.back() == '\0' || s.back() == ' ' || s.back() == '\r' || s.back() == ';'))
                s.pop_back();
            std::size_t i = 0;
            while (i < s.size() && (s[i] == ' ' || s[i] == '{')) ++i;
            return s.substr(i);
        };
        meta[pulisci(riga.substr(0, tab))] = pulisci(riga.substr(tab + 1));
    }
    return meta;
}

} // namespace

std::vector<std::uint8_t> leggiFileBinario(const std::string& percorso) {
    std::ifstream f(percorsoFs(percorso), std::ios::binary);
    if (!f) throw std::runtime_error(trf("impossibile aprire {}", {percorso}));
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

double Analisi::metaNumero(const std::string& chiave, double predefinito) const {
    auto it = meta.find(chiave);
    if (it == meta.end() || it->second.empty()) return predefinito;
    try {
        return std::stod(it->second);
    } catch (...) {
        return predefinito;
    }
}

std::string Analisi::metaTesto(const std::string& chiave) const {
    auto it = meta.find(chiave);
    return it == meta.end() ? std::string() : it->second;
}

void Analisi::completa() {
    for (auto& p : parziali) {
        std::vector<float> f = p.freq;
        std::nth_element(f.begin(), f.begin() + static_cast<long>(f.size() / 2), f.end());
        p.freqMediana = f.empty() ? 0.0f : f[f.size() / 2];
        double somma = 0.0;
        for (float a : p.amp) somma += a;
        p.ampMedia = p.amp.empty() ? 0.0f : static_cast<float>(somma / static_cast<double>(p.amp.size()));
    }
    for (int c = 0; c < canali; ++c) {
        std::vector<Parziale*> lista;
        for (auto& p : parziali)
            if (p.canale == c && !p.esclusa) lista.push_back(&p);
        std::sort(lista.begin(), lista.end(), [](const Parziale* a, const Parziale* b) {
            const double ea = double(a->ampMedia) * a->ampMedia * double(a->amp.size());
            const double eb = double(b->ampMedia) * b->ampMedia * double(b->amp.size());
            return ea > eb;
        });
        for (std::size_t i = 0; i < lista.size(); ++i) lista[i]->rango = static_cast<int>(i);
    }
}

Analisi leggiSdif(const std::vector<std::uint8_t>& dati) {
    Lettore l(dati);
    if (dati.size() < 16 || l.firma() != "SDIF") throw std::runtime_error(tr("non è un file SDIF"));
    const std::int32_t dimTesta = l.i32();
    l.vai(8 + static_cast<std::size_t>(std::max(dimTesta, 8)));

    std::vector<std::pair<double, std::pair<int, Matrice>>> trc;
    std::map<int, std::vector<std::pair<double, std::pair<Matrice, Matrice>>>> residuo;
    Analisi a;

    while (!l.fine()) {
        if (dati.size() - l.posizione() < 8) break;
        const std::string firma = l.firma();
        const std::int32_t dimensione = l.i32();
        const std::size_t inizioCorpo = l.posizione();
        if (dimensione < 16 || inizioCorpo + static_cast<std::size_t>(dimensione) > dati.size())
            throw std::runtime_error(trf("frame SDIF non valido: {}", {firma}));
        const double tempo = l.f64();
        const int stream = l.i32();
        const int nMatrici = l.i32();
        std::vector<Matrice> matrici;
        for (int i = 0; i < nMatrici; ++i) matrici.push_back(leggiMatrice(l));
        l.vai(inizioCorpo + static_cast<std::size_t>(dimensione));

        if (firma == "1NVT") {
            for (const auto& m : matrici)
                if (m.firma == "1NVT") {
                    auto nvt = analizzaNvt(m.testo);
                    a.meta.insert(nvt.begin(), nvt.end());
                }
        } else if (firma == "1TRC" || firma == "1HRM" || firma == "RBEP") {
            for (auto& m : matrici)
                if ((m.firma == "1TRC" || m.firma == "1HRM" || m.firma == "RBEP") && m.colonne >= 3)
                    trc.push_back({tempo, {stream, std::move(m)}});
        } else if (firma == "XRES") {
            Matrice noi, env;
            for (auto& m : matrici) {
                if (m.firma == "XNOI") noi = std::move(m);
                else if (m.firma == "XENV") env = std::move(m);
            }
            residuo[stream].push_back({tempo, {std::move(noi), std::move(env)}});
        } else if (firma == "XEVT") {
            for (const auto& m : matrici)
                if (m.firma == "XEVT" && m.righe > 0 && m.colonne >= 4)
                    a.eventi.push_back({m.at(0, 0), float(m.at(0, 1)), float(m.at(0, 2)), float(m.at(0, 3))});
        } else if (firma == "XPAU") {
            for (const auto& m : matrici)
                if (m.firma == "XPAU" && m.righe > 0 && m.colonne >= 2) a.pause.push_back({m.at(0, 0), m.at(0, 1)});
        }
    }

    // Griglia dei frame: dai metadati di Spectrolith o dai tempi dei frame 1TRC.
    std::vector<double> tempi;
    for (const auto& t : trc) tempi.push_back(t.first);
    std::sort(tempi.begin(), tempi.end());
    tempi.erase(std::unique(tempi.begin(), tempi.end()), tempi.end());
    if (a.meta.count("t0") && a.meta.count("passo_s")) {
        a.t0 = a.metaNumero("t0", 0.0);
        a.passo = a.metaNumero("passo_s", 0.01);
        a.nFrame = static_cast<int>(a.metaNumero("n_frame", 0.0));
        a.canali = static_cast<int>(a.metaNumero("canali_analisi", 1.0));
    } else {
        if (tempi.empty()) throw std::runtime_error(tr("il file SDIF non contiene parziali 1TRC"));
        a.t0 = tempi.front();
        std::vector<double> passi;
        for (std::size_t i = 1; i < tempi.size(); ++i) passi.push_back(tempi[i] - tempi[i - 1]);
        if (passi.empty()) passi.push_back(0.01);
        std::nth_element(passi.begin(), passi.begin() + static_cast<long>(passi.size() / 2), passi.end());
        a.passo = std::max(1e-4, passi[passi.size() / 2]);
        a.nFrame = static_cast<int>(std::lround((tempi.back() - a.t0) / a.passo)) + 1;
        a.canali = 1;
    }
    if (a.nFrame <= 0 || a.passo <= 0.0) throw std::runtime_error(tr("griglia dei frame non valida"));

    // Ricostruisce i parziali: stream 0/1 inclusi, 2/3 esclusi. Un indice che
    // ricompare dopo un vuoto apre un nuovo parziale.
    std::map<std::pair<int, int>, std::size_t> aperti; // (stream, indice) -> parziale
    std::sort(trc.begin(), trc.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    for (const auto& [tempo, sm] : trc) {
        const int stream = sm.first;
        const Matrice& m = sm.second;
        if (stream < 0 || stream > 3) continue;
        const int frame = static_cast<int>(std::lround((tempo - a.t0) / a.passo));
        if (frame < 0 || frame >= a.nFrame) continue;
        for (int r = 0; r < m.righe; ++r) {
            const int indice = static_cast<int>(std::lround(m.at(r, 0)));
            const auto chiave = std::make_pair(stream, indice);
            auto it = aperti.find(chiave);
            if (it == aperti.end() || a.parziali[it->second].ultimo() != frame - 1) {
                Parziale p;
                p.indice = indice;
                p.canale = stream % 2;
                p.esclusa = stream >= 2;
                p.primo = frame;
                a.parziali.push_back(std::move(p));
                aperti[chiave] = a.parziali.size() - 1;
                it = aperti.find(chiave);
            }
            Parziale& p = a.parziali[it->second];
            p.freq.push_back(float(m.at(r, 1)));
            p.amp.push_back(float(m.at(r, 2)));
            p.fase.push_back(m.colonne >= 4 ? float(m.at(r, 3)) : 0.0f);
        }
    }
    a.parziali.erase(std::remove_if(a.parziali.begin(), a.parziali.end(),
                                    [](const Parziale& p) { return p.freq.size() < 2; }),
                     a.parziali.end());

    a.rumore.assign(static_cast<std::size_t>(a.canali), {});
    a.energia.assign(static_cast<std::size_t>(a.canali), std::vector<float>(static_cast<std::size_t>(a.nFrame), 0.0f));
    for (int c = 0; c < a.canali; ++c) {
        auto it = residuo.find(4 + c);
        if (it == residuo.end() || it->second.empty()) continue;
        const Matrice& primo = it->second.front().second.first;
        if (c == 0) {
            for (int b = 0; b < primo.righe; ++b) {
                a.bandeBasso.push_back(float(primo.at(b, 0)));
                a.bandeAlto.push_back(float(primo.at(b, 1)));
            }
        }
        const std::size_t nb = a.bandeBasso.size();
        a.rumore[static_cast<std::size_t>(c)].assign(static_cast<std::size_t>(a.nFrame) * nb, 0.0f);
        for (const auto& [tempo, me] : it->second) {
            const int frame = static_cast<int>(std::lround((tempo - a.t0) / a.passo));
            if (frame < 0 || frame >= a.nFrame) continue;
            for (std::size_t b = 0; b < nb && static_cast<int>(b) < me.first.righe; ++b)
                a.rumore[static_cast<std::size_t>(c)][static_cast<std::size_t>(frame) * nb + b] =
                    float(me.first.at(static_cast<int>(b), 2));
            if (me.second.righe > 0 && !me.second.valori.empty())
                a.energia[static_cast<std::size_t>(c)][static_cast<std::size_t>(frame)] = float(me.second.at(0, 0));
        }
    }
    std::sort(a.eventi.begin(), a.eventi.end(), [](const auto& x, const auto& y) { return x.tempo < y.tempo; });
    a.completa();
    return a;
}

} // namespace ris
