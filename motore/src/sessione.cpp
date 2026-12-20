#include "spectrolith/sessione.h"
#include "spectrolith/lingua.h"
#include "spectrolith/wav.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <stdexcept>

namespace ris {

using json = nlohmann::json;

namespace {

const char* NOMI_VARIANTI[N_VARIANTI] = {"A", "B", "C", "D"};

json parametriInJson(const ValoriParametri& v) {
    json j = json::object();
    const auto& s = specifiche();
    for (int i = 0; i < N_PARAMETRI; ++i) j[s[std::size_t(i)].id] = v[std::size_t(i)];
    return j;
}

ValoriParametri parametriDaJson(const json& j) {
    ValoriParametri v = valoriPredefiniti();
    if (!j.is_object()) return v;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const int i = indiceDaId(it.key());
        if (i < 0 || !it.value().is_number()) continue;
        v[std::size_t(i)] = limita(i, it.value().get<float>());
    }
    return v;
}

json dipendenzaInJson(const Dipendenza& d) {
    return json{{"percorso", d.percorso}, {"relativo", d.relativo}, {"nome", d.nome}, {"sha256", d.sha256}};
}

Dipendenza dipendenzaDaJson(const json& j) {
    Dipendenza d;
    if (!j.is_object()) return d;
    d.percorso = j.value("percorso", "");
    d.relativo = j.value("relativo", "");
    d.nome = j.value("nome", "");
    d.sha256 = j.value("sha256", "");
    return d;
}

const char* nomeTipo(Accordatura::Tipo t) {
    switch (t) {
    case Accordatura::Tipo::EqualeDodici: return "12tet";
    case Accordatura::Tipo::Scl: return "scl";
    case Accordatura::Tipo::SclKbm: return "scl+kbm";
    case Accordatura::Tipo::Ascl: return "ascl";
    }
    return "12tet";
}

} // namespace

std::string base64(const std::vector<std::uint8_t>& d) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s;
    s.reserve((d.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < d.size(); i += 3) {
        const std::uint32_t v = (std::uint32_t(d[i]) << 16) | (i + 1 < d.size() ? std::uint32_t(d[i + 1]) << 8 : 0) |
                                (i + 2 < d.size() ? std::uint32_t(d[i + 2]) : 0);
        s.push_back(t[(v >> 18) & 63]);
        s.push_back(t[(v >> 12) & 63]);
        s.push_back(i + 1 < d.size() ? t[(v >> 6) & 63] : '=');
        s.push_back(i + 2 < d.size() ? t[v & 63] : '=');
    }
    return s;
}

std::vector<std::uint8_t> daBase64(const std::string& s) {
    auto valore = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<std::uint8_t> out;
    out.reserve(s.size() / 4 * 3);
    std::uint32_t acc = 0;
    int bit = 0;
    for (char c : s) {
        const int v = valore(c);
        if (v < 0) continue;
        acc = (acc << 6) | std::uint32_t(v);
        bit += 6;
        if (bit >= 8) {
            bit -= 8;
            out.push_back(std::uint8_t((acc >> bit) & 0xFF));
        }
    }
    return out;
}

std::string sessioneInJson(const Sessione& s, bool incorporaAnalisi) {
    json j;
    j["formato"] = "spectrolith-sessione";
    j["versione"] = 1;
    j["cartella_progetto"] = s.cartellaProgetto;
    json an = dipendenzaInJson(s.analisi);
    if (incorporaAnalisi && !s.analisiDati.empty()) an["incorporata"] = base64(s.analisiDati);
    j["analisi"] = an;
    j["sorgente"] = dipendenzaInJson(s.sorgente);
    j["accordatura"] = {{"tipo", nomeTipo(s.accordatura.tipo())},
                        {"nome", s.accordatura.nome()},
                        {"percorso", s.accordaturaPercorso},
                        {"scl", s.accordatura.testoScl()},
                        {"kbm", s.accordatura.testoKbm()}};
    j["parametri"] = parametriInJson(s.parametri);
    json varianti = json::object();
    for (int i = 0; i < N_VARIANTI; ++i)
        if (s.varianti[std::size_t(i)]) varianti[NOMI_VARIANTI[i]] = parametriInJson(*s.varianti[std::size_t(i)]);
    j["varianti"] = varianti;
    j["variante_attiva"] = s.varianteAttiva >= 0 ? NOMI_VARIANTI[s.varianteAttiva] : "";
    j["note"] = s.note;
    if (!s.opzioniAnalisi.empty()) j["opzioni_analisi"] = s.opzioniAnalisi;
    return j.dump(1);
}

Sessione sessioneDaJson(const std::string& testo) {
    json j;
    try {
        j = json::parse(testo);
    } catch (const std::exception& e) {
        throw std::runtime_error(trf("sessione non leggibile: {}", {e.what()}));
    }
    // «risintesi-sessione» è il nome del formato prima che lo strumento si chiamasse Spectrolith.
    const std::string formato = j.is_object() ? j.value("formato", "") : "";
    if (formato != "spectrolith-sessione" && formato != "risintesi-sessione")
        throw std::runtime_error(tr("il file non è una sessione di Spectrolith"));
    if (j.value("versione", 0) > 1) throw std::runtime_error(tr("sessione di una versione più recente di Spectrolith"));
    Sessione s;
    s.cartellaProgetto = j.value("cartella_progetto", "");
    if (j.contains("analisi")) {
        s.analisi = dipendenzaDaJson(j["analisi"]);
        if (j["analisi"].contains("incorporata")) s.analisiDati = daBase64(j["analisi"]["incorporata"].get<std::string>());
    }
    if (j.contains("sorgente")) s.sorgente = dipendenzaDaJson(j["sorgente"]);
    if (j.contains("accordatura") && j["accordatura"].is_object()) {
        const json& a = j["accordatura"];
        const std::string tipo = a.value("tipo", "12tet");
        const std::string nome = a.value("nome", "");
        s.accordaturaPercorso = a.value("percorso", "");
        if (tipo == "scl") s.accordatura = Accordatura::daScl(a.value("scl", ""), nome);
        else if (tipo == "scl+kbm") s.accordatura = Accordatura::daSclKbm(a.value("scl", ""), a.value("kbm", ""), nome);
        else if (tipo == "ascl") s.accordatura = Accordatura::daAscl(a.value("scl", ""), nome);
    }
    if (j.contains("parametri")) s.parametri = parametriDaJson(j["parametri"]);
    if (j.contains("varianti") && j["varianti"].is_object())
        for (int i = 0; i < N_VARIANTI; ++i)
            if (j["varianti"].contains(NOMI_VARIANTI[i]))
                s.varianti[std::size_t(i)] = parametriDaJson(j["varianti"][NOMI_VARIANTI[i]]);
    const std::string attiva = j.value("variante_attiva", "");
    for (int i = 0; i < N_VARIANTI; ++i)
        if (attiva == NOMI_VARIANTI[i]) s.varianteAttiva = i;
    s.note = j.value("note", "");
    if (j.contains("opzioni_analisi") && j["opzioni_analisi"].is_object())
        for (const auto& [k, v] : j["opzioni_analisi"].items())
            if (v.is_string()) s.opzioniAnalisi[k] = v.get<std::string>();
    return s;
}

std::string RapportoDipendenze::comeTesto() const {
    std::string t;
    t += trf("analisi: {}", {analisiDisponibile ? analisiDa : tr("MANCANTE")}) + "\n";
    t += trf("sorgente: {}", {sorgenteDisponibile ? sorgenteDa : tr("non trovata")}) + "\n";
    for (const auto& m : mancanti) t += trf("manca: {}", {m}) + "\n";
    for (const auto& m : messaggi) t += m + "\n";
    return t;
}

std::shared_ptr<Modello> caricaModello(const Sessione& s, const std::vector<std::string>& radiciIn,
                                       const FileSystem& fs, RapportoDipendenze& r) {
    std::vector<std::string> radici = radiciIn;
    if (!s.cartellaProgetto.empty()) radici.push_back(s.cartellaProgetto);
    auto modello = std::make_shared<Modello>();
    bool analisiOk = false;
    if (!s.analisiDati.empty()) {
        try {
            modello->analisi = leggiSdif(s.analisiDati);
            analisiOk = true;
            r.analisiDa = tr("incorporata");
            if (!s.analisi.sha256.empty() && sha256(s.analisiDati.data(), s.analisiDati.size()) != s.analisi.sha256)
                r.messaggi.push_back(tr("l'analisi incorporata non corrisponde allo SHA-256 registrato"));
        } catch (const std::exception& e) {
            r.messaggi.push_back(trf("analisi incorporata non valida: {}", {e.what()}));
        }
    }
    if (!analisiOk && !s.analisi.vuota()) {
        const Risoluzione ris = risolvi(s.analisi, radici, fs);
        if (ris.trovata) {
            try {
                modello->analisi = leggiSdif(leggiFileBinario(ris.percorso));
                analisiOk = true;
                r.analisiDa = ris.percorso + " (" + trDato(ris.come) + ")";
            } catch (const std::exception& e) {
                r.messaggi.push_back(trf("analisi non leggibile: {}", {e.what()}));
            }
        } else {
            r.mancanti.push_back(trf("analisi {}", {s.analisi.nome.empty() ? s.analisi.percorso : s.analisi.nome}) +
                                 (ris.shaDiverso ? tr(" (trovato un file con lo stesso nome ma contenuto diverso)") : ""));
        }
    }
    r.analisiDisponibile = analisiOk;
    if (!s.sorgente.vuota()) {
        const Risoluzione ris = risolvi(s.sorgente, radici, fs);
        if (ris.trovata) {
            try {
                AudioWav w = leggiWav(ris.percorso);
                modello->sorgente = std::move(w.canali);
                modello->sorgenteHz = w.frequenza;
                r.sorgenteDisponibile = true;
                r.sorgenteDa = ris.percorso + " (" + trDato(ris.come) + ")";
            } catch (const std::exception& e) {
                r.messaggi.push_back(trf("sorgente non leggibile: {}", {e.what()}));
            }
        } else {
            r.mancanti.push_back(trf("sorgente {}", {s.sorgente.nome.empty() ? s.sorgente.percorso : s.sorgente.nome}) +
                                 (ris.shaDiverso ? tr(" (trovato un file con lo stesso nome ma contenuto diverso)") : ""));
        }
    }
    if (!analisiOk) return nullptr;
    return modello;
}

std::string leggiTesto(const std::string& percorso) {
    const auto b = leggiFileBinario(percorso);
    return std::string(b.begin(), b.end());
}

Accordatura leggiAccordatura(const std::string& percorso, const std::string& percorsoKbm) {
    std::string est = percorso.substr(percorso.find_last_of('.') == std::string::npos ? percorso.size() : percorso.find_last_of('.'));
    for (auto& c : est) c = char(std::tolower(static_cast<unsigned char>(c)));
    const std::string nome = nomeFile(percorso);
    if (est == ".ascl") return Accordatura::daAscl(leggiTesto(percorso), nome);
    if (est == ".kbm") {
        // KBM da solo: cerca l'SCL con lo stesso nome nella stessa cartella.
        const std::string scl = percorso.substr(0, percorso.size() - 4) + ".scl";
        return Accordatura::daSclKbm(leggiTesto(scl), leggiTesto(percorso), nomeFile(scl));
    }
    if (est == ".scl") {
        if (!percorsoKbm.empty()) return Accordatura::daSclKbm(leggiTesto(percorso), leggiTesto(percorsoKbm), nome);
        return Accordatura::daScl(leggiTesto(percorso), nome);
    }
    throw std::runtime_error(trf("estensione di accordatura non riconosciuta: {}", {percorso}));
}

} // namespace ris
