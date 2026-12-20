#include "spectrolith/accordatura.h"
#include "spectrolith/lingua.h"

#include <cmath>
#include <sstream>
#include <stdexcept>

namespace ris {

namespace {

std::vector<std::string> righe(const std::string& testo) {
    std::vector<std::string> out;
    std::string r;
    std::istringstream in(testo);
    while (std::getline(in, r)) {
        if (!r.empty() && r.back() == '\r') r.pop_back();
        out.push_back(r);
    }
    if (!out.empty() && out.front().size() >= 3 && static_cast<unsigned char>(out.front()[0]) == 0xEF &&
        static_cast<unsigned char>(out.front()[1]) == 0xBB && static_cast<unsigned char>(out.front()[2]) == 0xBF)
        out.front().erase(0, 3);
    return out;
}

std::string pulisci(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}

// Righe significative: senza commenti "!" (le direttive ASCL "! @ABL" sono lette a parte).
std::vector<std::string> significative(const std::string& testo) {
    std::vector<std::string> out;
    for (const auto& r : righe(testo)) {
        if (!r.empty() && r[0] == '!') continue;
        out.push_back(r);
    }
    return out;
}

double valoreGrado(const std::string& riga) {
    std::string t = pulisci(riga);
    const std::size_t spazio = t.find_first_of(" \t");
    if (spazio != std::string::npos) t = t.substr(0, spazio);
    if (t.empty()) throw std::runtime_error(tr("grado vuoto nel file Scala"));
    if (t.find('.') != std::string::npos) return std::stod(t);
    const std::size_t barra = t.find('/');
    double rapporto = 0.0;
    if (barra != std::string::npos) {
        const double n = std::stod(t.substr(0, barra));
        const double d = std::stod(t.substr(barra + 1));
        if (n <= 0 || d <= 0) throw std::runtime_error(trf("rapporto non valido: {}", {t}));
        rapporto = n / d;
    } else {
        rapporto = std::stod(t);
        if (rapporto <= 0) throw std::runtime_error(trf("rapporto non valido: {}", {t}));
    }
    return 1200.0 * std::log2(rapporto);
}

std::vector<double> leggiScl(const std::string& testo, std::string& descrizione) {
    const auto r = significative(testo);
    if (r.size() < 2) throw std::runtime_error(tr("file Scala incompleto"));
    descrizione = pulisci(r[0]);
    const int n = std::stoi(pulisci(r[1]));
    if (n <= 0) throw std::runtime_error(tr("il file Scala non ha gradi"));
    std::vector<double> cent;
    for (std::size_t i = 2; i < r.size() && static_cast<int>(cent.size()) < n; ++i) {
        if (pulisci(r[i]).empty()) continue;
        cent.push_back(valoreGrado(r[i]));
    }
    if (static_cast<int>(cent.size()) != n) throw std::runtime_error(tr("il file Scala dichiara più gradi di quelli presenti"));
    return cent;
}

} // namespace

Accordatura Accordatura::daScl(const std::string& testoScl, const std::string& nome) {
    Accordatura a;
    a.tipo_ = Tipo::Scl;
    a.cent_ = leggiScl(testoScl, a.descrizione_);
    a.testoScl_ = testoScl;
    a.nome_ = nome.empty() ? a.descrizione_ : nome;
    return a;
}

Accordatura Accordatura::daSclKbm(const std::string& testoScl, const std::string& testoKbm, const std::string& nome) {
    Accordatura a = daScl(testoScl, nome);
    a.tipo_ = Tipo::SclKbm;
    a.testoKbm_ = testoKbm;
    std::vector<std::string> r;
    for (const auto& riga : significative(testoKbm))
        if (!pulisci(riga).empty()) r.push_back(pulisci(riga));
    if (r.size() < 7) throw std::runtime_error(tr("file KBM incompleto"));
    a.kbmDimensione_ = std::stoi(r[0]);
    a.kbmPrimo_ = std::stoi(r[1]);
    a.kbmUltimo_ = std::stoi(r[2]);
    a.kbmMedio_ = std::stoi(r[3]);
    a.kbmRiferimento_ = std::stoi(r[4]);
    a.kbmFrequenza_ = std::stod(r[5]);
    a.kbmGradoOttava_ = std::stoi(r[6]);
    for (int i = 0; i < a.kbmDimensione_; ++i) {
        const std::size_t k = 7 + static_cast<std::size_t>(i);
        if (k >= r.size() || r[k] == "x" || r[k] == "X") a.kbmMappa_.push_back(-1);
        else a.kbmMappa_.push_back(std::stoi(r[k]));
    }
    if (a.kbmFrequenza_ <= 0) throw std::runtime_error(tr("frequenza di riferimento KBM non valida"));
    return a;
}

Accordatura Accordatura::daAscl(const std::string& testoAscl, const std::string& nome) {
    Accordatura a = daScl(testoAscl, nome);
    a.tipo_ = Tipo::Ascl;
    bool trovato = false;
    for (const auto& riga : righe(testoAscl)) {
        const std::string t = pulisci(riga);
        const std::string chiave = "@ABL REFERENCE_PITCH";
        const std::size_t p = t.find(chiave);
        if (t.empty() || t[0] != '!' || p == std::string::npos) continue;
        std::istringstream in(t.substr(p + chiave.size()));
        in >> a.asclOttava_ >> a.asclGrado_ >> a.asclFrequenza_;
        if (!in || a.asclFrequenza_ <= 0) throw std::runtime_error(tr("direttiva REFERENCE_PITCH non valida"));
        trovato = true;
    }
    if (!trovato) {
        // Senza direttiva Live usa Do3 = 261,63 Hz come grado 0 (valore dichiarato, da verificare in Live).
        a.asclOttava_ = 3;
        a.asclGrado_ = 0;
        a.asclFrequenza_ = 261.6255653005986;
    }
    return a;
}

double Accordatura::rapportoGrado(long grado) const {
    const long n = static_cast<long>(cent_.size());
    const double periodo = cent_.back();
    long ottava = grado / n;
    long resto = grado % n;
    if (resto < 0) {
        resto += n;
        --ottava;
    }
    const double c = (resto == 0 ? 0.0 : cent_[static_cast<std::size_t>(resto - 1)]) + periodo * double(ottava);
    return std::pow(2.0, c / 1200.0);
}

double Accordatura::frequenzaTasto(int tasto, int notaRiferimento, double frequenzaRiferimento) const {
    switch (tipo_) {
    case Tipo::EqualeDodici:
        return 440.0 * std::pow(2.0, (tasto - 69) / 12.0);
    case Tipo::Scl:
        return frequenzaRiferimento * rapportoGrado(tasto - notaRiferimento);
    case Tipo::Ascl: {
        // Il tasto di riferimento suona il grado 0 dell'ottava del file; il grado
        // dichiarato nella direttiva ha la frequenza dichiarata.
        const double fGrado0 = asclFrequenza_ / rapportoGrado(asclGrado_);
        return fGrado0 * rapportoGrado(tasto - notaRiferimento);
    }
    case Tipo::SclKbm: {
        const int n = gradi();
        if (kbmDimensione_ == 0) {
            // Mappa lineare: un tasto per grado, a partire dalla nota centrale.
            const double fMedio = kbmFrequenza_ / rapportoGrado(kbmRiferimento_ - kbmMedio_);
            return fMedio * rapportoGrado(tasto - kbmMedio_);
        }
        auto gradoDi = [&](int t, bool& mappato) -> long {
            const int d = t - kbmMedio_;
            int giro = d / kbmDimensione_;
            int pos = d % kbmDimensione_;
            if (pos < 0) {
                pos += kbmDimensione_;
                --giro;
            }
            const int g = kbmMappa_[static_cast<std::size_t>(pos)];
            mappato = g >= 0;
            const int ottavaKbm = kbmGradoOttava_ > 0 ? kbmGradoOttava_ : n;
            return static_cast<long>(giro) * ottavaKbm + g;
        };
        bool m = true;
        const long gRif = gradoDi(kbmRiferimento_, m);
        const double fMedio = kbmFrequenza_ / rapportoGrado(gRif);
        bool mappato = true;
        const long g = gradoDi(tasto, mappato);
        if (!mappato || tasto < kbmPrimo_ || tasto > kbmUltimo_) return 0.0;
        return fMedio * rapportoGrado(g);
    }
    }
    return 0.0;
}

double Accordatura::frequenza(int tasto, double bendSemitoni, int notaRiferimento, double frequenzaRiferimento) const {
    return frequenzaTasto(tasto, notaRiferimento, frequenzaRiferimento) * std::pow(2.0, bendSemitoni / 12.0);
}

} // namespace ris
