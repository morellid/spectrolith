// Porting fedele di analisi/src/spectrolith_analisi/{analisi,eventi,sdif}.py.
// Le espressioni numeriche seguono l'ordine di quelle Python, così che i due
// analizzatori diano gli stessi risultati a meno degli arrotondamenti della FFT
// (vedi test/test_parita.py). Dove il Python arrotonda con round() si usa
// std::nearbyint, che come Python arrotonda i casi a metà al pari.

#include "spectrolith/analizzatore.h"
#include "spectrolith/lingua.h"
#include "spectrolith/percorsi.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <cctype>
#include <fstream>
#include <numeric>
#include <tuple>

#ifndef SPECTROLITH_VERSIONE
#define SPECTROLITH_VERSIONE "0.1.0"
#endif

namespace ris {

namespace {

constexpr double PI = 3.14159265358979323846;

long arrotonda(double x) { return static_cast<long>(std::nearbyint(x)); }

// FFT complessa radice 2 con tabella dei coefficienti calcolata una volta sola.
class Fft {
public:
    explicit Fft(std::size_t n) : n_(n), tw_(n / 2), inv_(n) {
        for (std::size_t k = 0; k < n / 2; ++k) {
            const double a = -2.0 * PI * double(k) / double(n);
            tw_[k] = {std::cos(a), std::sin(a)};
        }
        int bit = 0;
        while ((std::size_t(1) << bit) < n) ++bit;
        for (std::size_t i = 0; i < n; ++i) {
            std::size_t r = 0;
            for (int b = 0; b < bit; ++b)
                if (i & (std::size_t(1) << b)) r |= std::size_t(1) << (bit - 1 - b);
            inv_[i] = r;
        }
    }
    // Trasforma un segnale reale lungo al massimo n (il resto è zero) e
    // restituisce i bin da 0 a n/2.
    void reale(const std::vector<double>& x, std::vector<std::complex<double>>& uscita) {
        buf_.assign(n_, {0.0, 0.0});
        for (std::size_t i = 0; i < x.size() && i < n_; ++i) buf_[inv_[i]] = {x[i], 0.0};
        for (std::size_t lung = 2; lung <= n_; lung <<= 1) {
            const std::size_t meta = lung / 2, salto = n_ / lung;
            for (std::size_t i = 0; i < n_; i += lung)
                for (std::size_t j = 0; j < meta; ++j) {
                    const std::complex<double> t = tw_[j * salto] * buf_[i + j + meta];
                    buf_[i + j + meta] = buf_[i + j] - t;
                    buf_[i + j] += t;
                }
        }
        uscita.assign(buf_.begin(), buf_.begin() + static_cast<long>(n_ / 2 + 1));
    }

private:
    std::size_t n_;
    std::vector<std::complex<double>> tw_, buf_;
    std::vector<std::size_t> inv_;
};

// Finestra periodica come scipy.signal.get_window(tipo, n, fftbins=True).
std::vector<double> finestra(const std::string& tipo, std::size_t n) {
    std::vector<double> a;
    if (tipo == "blackmanharris") a = {0.35875, 0.48829, 0.14128, 0.01168};
    else if (tipo == "hann") a = {0.5, 0.5};
    else throw std::invalid_argument(trf("tipo di finestra sconosciuto: {} (blackmanharris o hann)", {tipo}));
    std::vector<double> w(n);
    for (std::size_t j = 0; j < n; ++j) {
        double v = 0.0;
        for (std::size_t k = 0; k < a.size(); ++k)
            v += (k % 2 ? -a[k] : a[k]) * std::cos(2.0 * PI * double(k) * double(j) / double(n));
        w[j] = v;
    }
    return w;
}

double semilobo(const std::string& tipo) { return tipo == "hann" ? 2.0 : 4.0; }

struct Picco {
    double freq, amp, fase;
};

std::vector<Picco> picchi(const std::vector<std::complex<double>>& spettro, std::vector<double>& db, double sr,
                          std::size_t nfft, double sommaW, const OpzioniAnalisi& op) {
    const std::size_t len = spettro.size();
    db.resize(len);
    for (std::size_t k = 0; k < len; ++k)
        db[k] = 20.0 * std::log10(std::max(std::hypot(spettro[k].real(), spettro[k].imag()), 1e-30));
    const long kMin = std::max(1L, long(std::ceil(op.bandaMin * double(nfft) / sr)));
    const long kMax = std::min(long(len) - 2, long(std::floor(op.bandaMax * double(nfft) / sr)));
    std::vector<Picco> p;
    if (kMax <= kMin) return p;
    for (long k = kMin; k <= kMax; ++k) {
        const double a = db[std::size_t(k - 1)], b = db[std::size_t(k)], c = db[std::size_t(k + 1)];
        if (!(b > a && b >= c)) continue;
        const double den = a - 2.0 * b + c;
        const double q = den != 0 ? 0.5 * (a - c) / den : 0.0;
        const double piccoDb = b - 0.25 * (a - c) * q;
        const double amp = 2.0 * std::pow(10.0, piccoDb / 20.0) / sommaW;
        p.push_back({(double(k) + q) * sr / double(nfft), amp, std::arg(spettro[std::size_t(k)])});
    }
    if (p.empty()) return p;
    double massimo = 0.0;
    for (const auto& x : p) massimo = std::max(massimo, x.amp);
    const double soglia = std::max(std::pow(10.0, op.sogliaDb / 20.0), massimo * std::pow(10.0, -op.dinamicaDb / 20.0));
    p.erase(std::remove_if(p.begin(), p.end(), [&](const Picco& x) { return !(x.amp >= soglia); }), p.end());
    if (op.separazioneHz > 0) {
        std::vector<Picco> ordinati = p, scelti;
        std::stable_sort(ordinati.begin(), ordinati.end(), [](const Picco& x, const Picco& y) { return -x.amp < -y.amp; });
        for (const auto& x : ordinati) {
            bool lontano = true;
            for (const auto& s : scelti)
                if (!(std::abs(x.freq - s.freq) >= op.separazioneHz)) { lontano = false; break; }
            if (lontano) scelti.push_back(x);
        }
        std::stable_sort(scelti.begin(), scelti.end(), [](const Picco& x, const Picco& y) { return x.freq < y.freq; });
        p = std::move(scelti);
    }
    return p;
}

struct TracciaInCorso {
    int primo = 0;
    std::vector<double> freq, amp, fase;
    double previsione() const {
        const std::size_t n = freq.size();
        if (n >= 2 && freq[n - 2] > 0) return freq[n - 1] * (freq[n - 1] / freq[n - 2]);
        return freq[n - 1];
    }
};

// Collega i picchi di frame successivi scegliendo prima gli accoppiamenti più
// vicini in cent. Per ogni traccia si guardano solo i picchi nell'intervallo di
// tolleranza (i picchi sono ordinati per frequenza), con un margine, e poi si
// applica lo stesso confronto esatto del Python: le coppie sono le stesse.
std::vector<TracciaInCorso> traccia(const std::vector<std::vector<Picco>>& framePicchi, double tolleranzaCent) {
    std::vector<TracciaInCorso> finite, attive;
    std::vector<std::tuple<double, int, int>> coppie;
    std::vector<double> frequenze;
    const double fattore = std::pow(2.0, tolleranzaCent / 1200.0) * 1.000001;
    for (std::size_t i = 0; i < framePicchi.size(); ++i) {
        const auto& pk = framePicchi[i];
        frequenze.resize(pk.size());
        for (std::size_t p = 0; p < pk.size(); ++p) frequenze[p] = pk[p].freq;
        const bool ordinati = std::is_sorted(frequenze.begin(), frequenze.end());
        coppie.clear();
        for (std::size_t a = 0; a < attive.size(); ++a) {
            const double prev = attive[a].previsione();
            std::size_t da = 0, a_ = pk.size();
            if (ordinati) {
                da = std::size_t(std::lower_bound(frequenze.begin(), frequenze.end(), prev / fattore) - frequenze.begin());
                a_ = std::size_t(std::upper_bound(frequenze.begin(), frequenze.end(), prev * fattore) - frequenze.begin());
            }
            for (std::size_t p = da; p < a_; ++p) {
                const double cent = std::abs(1200.0 * std::log2(pk[p].freq / prev));
                if (cent <= tolleranzaCent) coppie.emplace_back(cent, int(a), int(p));
            }
        }
        std::sort(coppie.begin(), coppie.end());
        std::vector<char> usataT(attive.size(), 0), usatoP(pk.size(), 0);
        for (const auto& [cent, a, p] : coppie) {
            (void)cent;
            if (usataT[std::size_t(a)] || usatoP[std::size_t(p)]) continue;
            usataT[std::size_t(a)] = usatoP[std::size_t(p)] = 1;
            auto& tr = attive[std::size_t(a)];
            tr.freq.push_back(pk[std::size_t(p)].freq);
            tr.amp.push_back(pk[std::size_t(p)].amp);
            tr.fase.push_back(pk[std::size_t(p)].fase);
        }
        std::vector<TracciaInCorso> nuove;
        for (std::size_t a = 0; a < attive.size(); ++a)
            (usataT[a] ? nuove : finite).push_back(std::move(attive[a]));
        for (std::size_t p = 0; p < pk.size(); ++p)
            if (!usatoP[p]) {
                TracciaInCorso t;
                t.primo = int(i);
                t.freq.push_back(pk[p].freq);
                t.amp.push_back(pk[p].amp);
                t.fase.push_back(pk[p].fase);
                nuove.push_back(std::move(t));
            }
        attive = std::move(nuove);
    }
    for (auto& t : attive) finite.push_back(std::move(t));
    return finite;
}

void applicaCapacita(std::vector<Parziale*>& tracce, int nFrame, int capacita) {
    std::vector<int> occupati(std::size_t(nFrame), 0);
    std::vector<std::pair<double, Parziale*>> ordine;
    for (Parziale* t : tracce) {
        double e = 0.0;
        for (float a : t->amp) e += double(a) * double(a);
        ordine.push_back({-e, t});
    }
    std::stable_sort(ordine.begin(), ordine.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    for (auto& [e, t] : ordine) {
        (void)e;
        bool libero = true;
        for (int f = t->primo; f <= t->ultimo(); ++f)
            if (!(occupati[std::size_t(f)] < capacita)) { libero = false; break; }
        if (libero) {
            for (int f = t->primo; f <= t->ultimo(); ++f) ++occupati[std::size_t(f)];
        } else {
            t->esclusa = true;
        }
    }
}

// RMS su finestre rettangolari centrate, un valore ogni passoS.
std::vector<double> inviluppoRms(const std::vector<double>& x, double sr, double finestraS, double passoS) {
    const long passo = std::max(1L, arrotonda(passoS * sr));
    const long meta = std::max(1L, arrotonda(finestraS * sr / 2));
    const long n = long(x.size());
    std::vector<double> quad(x.size() + 1, 0.0);
    for (std::size_t i = 0; i < x.size(); ++i) quad[i + 1] = quad[i] + x[i] * x[i];
    std::vector<double> v;
    for (long c = 0; c < n; c += passo) {
        const long a = std::clamp(c - meta, 0L, n), b = std::clamp(c + meta, 0L, n);
        v.push_back(std::sqrt(std::max(quad[std::size_t(b)] - quad[std::size_t(a)], 0.0) / double(std::max(b - a, 1L))));
    }
    return v;
}

std::vector<EventoSorgente> trovaEventi(const std::vector<double>& x, double sr, const OpzioniEventi& op, double scostamento) {
    const double passo = 1e-3;
    const std::vector<double> env = inviluppoRms(x, sr, 2e-3, passo);
    std::vector<EventoSorgente> eventi;
    if (env.empty()) return eventi;
    const double massimo = *std::max_element(env.begin(), env.end());
    if (massimo <= 0.0) return eventi;
    const std::size_t n = env.size();
    std::vector<double> db(n);
    for (std::size_t i = 0; i < n; ++i) db[i] = 20.0 * std::log10(std::max(env[i], 1e-12));
    const double soglia = massimo * std::pow(10.0, op.sogliaDb / 20.0);
    const std::size_t ritardo = 5;
    std::vector<double> salita(n, -INFINITY);
    for (std::size_t i = ritardo; i < n; ++i)
        salita[i] = db[i] - *std::min_element(db.begin() + long(i - ritardo), db.begin() + long(i));
    const std::size_t distanza = std::size_t(std::max(1L, arrotonda(op.distanzaMs * 1e-3 / passo)));
    std::vector<std::size_t> inizi;
    for (std::size_t i = 0; i < n;) {
        if (salita[i] >= op.salitaDb && env[i] >= soglia * 0.5) {
            inizi.push_back(i);
            i += distanza;
        } else {
            ++i;
        }
    }
    std::vector<std::size_t> picchi;
    for (std::size_t k = 0; k < inizi.size(); ++k) {
        const std::size_t i0 = inizi[k];
        const std::size_t fine = std::min({n, i0 + 30, k + 1 < inizi.size() ? inizi[k + 1] : n});
        picchi.push_back(std::size_t(std::max_element(env.begin() + long(i0), env.begin() + long(fine)) - env.begin()));
    }
    double accentoMax = 1.0;
    if (!picchi.empty()) {
        accentoMax = env[picchi[0]];
        for (std::size_t p : picchi) accentoMax = std::max(accentoMax, env[p]);
    }
    for (std::size_t k = 0; k < inizi.size(); ++k) {
        const std::size_t i0 = inizi[k], p = picchi[k];
        if (env[p] < soglia) continue;
        const std::size_t a = i0 >= ritardo ? i0 - ritardo : 0;
        std::size_t j = a;
        for (std::size_t q = a; q <= p; ++q)
            if (env[q] >= 0.5 * env[p]) { j = q; break; }
        double tInizio = double(j);
        if (j > 0 && env[j] > env[j - 1])
            tInizio = double(j - 1) + (0.5 * env[p] - env[j - 1]) / (env[j] - env[j - 1]);
        const std::size_t limite = k + 1 < inizi.size() ? inizi[k + 1] : n;
        const double livello = env[p] * std::pow(10.0, -op.codaDb / 20.0);
        std::size_t fine = limite;
        for (std::size_t q = p; q < limite; ++q)
            if (env[q] < livello) { fine = q; break; }
        EventoSorgente e;
        e.tempo = scostamento + tInizio * passo;
        e.accento = float(env[p] / accentoMax);
        e.coda = float(double(fine - p) * passo);
        e.attacco = float((double(p) - tInizio) * passo);
        eventi.push_back(e);
    }
    return eventi;
}

std::vector<Pausa> trovaPause(const std::vector<double>& x, double sr, const OpzioniEventi& op, double scostamento) {
    const double passo = 10e-3;
    const std::vector<double> env = inviluppoRms(x, sr, 50e-3, passo);
    std::vector<Pausa> pause;
    if (env.empty()) return pause;
    const double massimo = *std::max_element(env.begin(), env.end());
    if (massimo <= 0.0) return pause;
    const double soglia = massimo * std::pow(10.0, op.pausaDb / 20.0);
    for (std::size_t i = 0; i < env.size();) {
        if (env[i] < soglia) {
            std::size_t j = i;
            while (j < env.size() && env[j] < soglia) ++j;
            if (double(j - i) * passo >= op.pausaMinimaMs * 1e-3)
                pause.push_back({scostamento + double(i) * passo, scostamento + double(j) * passo});
            i = j;
        } else {
            ++i;
        }
    }
    return pause;
}

std::string dataUtc() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[40];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S+00:00", &tm);
    return buf;
}

// --- Scrittura SDIF, come sdif.py ---

void be32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) b.push_back(std::uint8_t((v >> s) & 0xFF));
}
void be64(std::vector<std::uint8_t>& b, std::uint64_t v) {
    for (int s = 56; s >= 0; s -= 8) b.push_back(std::uint8_t((v >> s) & 0xFF));
}
void firma(std::vector<std::uint8_t>& b, const char* f) { b.insert(b.end(), f, f + 4); }
void pad8(std::vector<std::uint8_t>& b, std::size_t n) { b.insert(b.end(), (8 - n % 8) % 8, 0); }

constexpr std::uint32_t TIPO_FLOAT4 = 0x0004;
constexpr std::uint32_t TIPO_TESTO = 0x0301;

void matriceTesto(std::vector<std::uint8_t>& b, const char* f, const std::string& testo) {
    firma(b, f);
    be32(b, TIPO_TESTO);
    be32(b, std::uint32_t(testo.size()));
    be32(b, 1);
    b.insert(b.end(), testo.begin(), testo.end());
    pad8(b, testo.size());
}

void matrice(std::vector<std::uint8_t>& b, const char* f, const std::vector<float>& dati, int colonne) {
    firma(b, f);
    be32(b, TIPO_FLOAT4);
    be32(b, std::uint32_t(dati.size() / std::size_t(colonne)));
    be32(b, std::uint32_t(colonne));
    for (float v : dati) {
        std::uint32_t u;
        std::memcpy(&u, &v, 4);
        be32(b, u);
    }
    pad8(b, dati.size() * 4);
}

// Un frame: firma, dimensione, tempo, stream, numero di matrici, matrici già serializzate.
std::vector<std::uint8_t> frame(const char* f, double tempo, int stream, int nMatrici, const std::vector<std::uint8_t>& matrici) {
    std::vector<std::uint8_t> b;
    firma(b, f);
    be32(b, std::uint32_t(16 + matrici.size()));
    std::uint64_t u;
    std::memcpy(&u, &tempo, 8);
    be64(b, u);
    be32(b, std::uint32_t(stream));
    be32(b, std::uint32_t(nMatrici));
    b.insert(b.end(), matrici.begin(), matrici.end());
    return b;
}

const char* DICHIARAZIONE_TIPI =
    "  1MTD  XNOI\t{LowHz, HighHz, RMSAmplitude}\n"
    "  1MTD  XENV\t{RMSAmplitude}\n"
    "  1MTD  XEVT\t{Time, Accent, Tail, Attack}\n"
    "  1MTD  XPAU\t{Start, End}\n"
    "  1FTD  XRES\n\t{\n\t  XNOI\tnoise;\n\t  XENV\tenergy;\n\t}\n"
    "  1FTD  XEVT\n\t{\n\t  XEVT\tevent;\n\t}\n"
    "  1FTD  XPAU\n\t{\n\t  XPAU\tpause;\n\t}\n";

} // namespace

std::string numeroComePython(double x) {
    if (std::isnan(x)) return "nan";
    if (std::isinf(x)) return x > 0 ? "inf" : "-inf";
    if (x == 0.0) return std::signbit(x) ? "-0.0" : "0.0";
    char buf[64];
    int cifre = 1;
    for (; cifre <= 17; ++cifre) {
        std::snprintf(buf, sizeof buf, "%.*e", cifre - 1, x);
        if (std::strtod(buf, nullptr) == x) break;
    }
    // buf = [-]d[.ddd]e±XX: cifre significative ed esponente decimale.
    std::string s(buf);
    const bool negativo = s[0] == '-';
    if (negativo) s.erase(0, 1);
    const std::size_t e = s.find('e');
    const int esponente = std::atoi(s.c_str() + e + 1);
    std::string m = s.substr(0, e);
    m.erase(std::remove(m.begin(), m.end(), '.'), m.end());
    while (m.size() > 1 && m.back() == '0') m.pop_back();
    std::string r;
    if (esponente < -4 || esponente >= 16) {
        r = m.substr(0, 1);
        if (m.size() > 1) r += "." + m.substr(1);
        char es[16];
        std::snprintf(es, sizeof es, "e%c%02d", esponente < 0 ? '-' : '+', std::abs(esponente));
        r += es;
    } else if (esponente < 0) {
        r = "0." + std::string(std::size_t(-esponente - 1), '0') + m;
    } else if (std::size_t(esponente) + 1 >= m.size()) {
        r = m + std::string(std::size_t(esponente) + 1 - m.size(), '0') + ".0";
    } else {
        r = m.substr(0, std::size_t(esponente) + 1) + "." + m.substr(std::size_t(esponente) + 1);
    }
    return negativo ? "-" + r : r;
}

namespace {

struct Accesso {
    DescrizioneOpzione d;
    std::function<std::string(const OpzioniAnalisi&)> leggi;
    std::function<void(OpzioniAnalisi&, const std::string&)> scrivi;
};

double numero(const std::string& nome, const std::string& testo) {
    std::size_t letti = 0;
    double v = 0.0;
    try {
        v = std::stod(testo, &letti);
    } catch (...) {
        letti = 0;
    }
    while (letti < testo.size() && std::isspace(static_cast<unsigned char>(testo[letti]))) ++letti;
    if (letti == 0 || letti != testo.size() || !std::isfinite(v))
        throw std::invalid_argument(trf("valore non numerico per {}: {}", {nome, testo}));
    return v;
}

const std::vector<Accesso>& accessi() {
    static const std::vector<Accesso> tabella = [] {
        std::vector<Accesso> t;
        auto reale = [&t](const char* nome, const char* etichetta, const char* unita, double mn, double mx,
                          double OpzioniAnalisi::*campo, const char* aiuto) {
            DescrizioneOpzione d{nome, etichetta, unita, {}, mn, mx, false, false, aiuto};
            t.push_back({d, [campo](const OpzioniAnalisi& o) { return numeroComePython(o.*campo); },
                         [campo, d](OpzioniAnalisi& o, const std::string& s) {
                             const double v = numero(d.nome, s);
                             if (v < d.minimo || v > d.massimo)
                                 throw std::invalid_argument(
                                     trf("{} deve stare fra {} e {}", {d.nome, numeroComePython(d.minimo), numeroComePython(d.massimo)}));
                             o.*campo = v;
                         }});
        };
        auto evento = [&t](const char* nome, const char* etichetta, const char* unita, double mn, double mx,
                           double OpzioniEventi::*campo, const char* aiuto) {
            DescrizioneOpzione d{nome, etichetta, unita, {}, mn, mx, false, false, aiuto};
            t.push_back({d, [campo](const OpzioniAnalisi& o) { return numeroComePython(o.eventi.*campo); },
                         [campo, d](OpzioniAnalisi& o, const std::string& s) {
                             const double v = numero(d.nome, s);
                             if (v < d.minimo || v > d.massimo)
                                 throw std::invalid_argument(
                                     trf("{} deve stare fra {} e {}", {d.nome, numeroComePython(d.minimo), numeroComePython(d.massimo)}));
                             o.eventi.*campo = v;
                         }});
        };
        auto intero = [&t](const char* nome, const char* etichetta, int mn, int mx, int OpzioniAnalisi::*campo,
                           const char* aiuto) {
            DescrizioneOpzione d{nome, etichetta, "", {}, double(mn), double(mx), true, false, aiuto};
            t.push_back({d, [campo](const OpzioniAnalisi& o) { return std::to_string(o.*campo); },
                         [campo, d](OpzioniAnalisi& o, const std::string& s) {
                             const double v = numero(d.nome, s);
                             if (v != std::floor(v) || v < d.minimo || v > d.massimo)
                                 throw std::invalid_argument(trf("{} deve essere un intero fra {} e {}",
                                     {d.nome, std::to_string(int(d.minimo)), std::to_string(int(d.massimo))}));
                             o.*campo = int(v);
                         }});
        };
        auto scelta = [&t](const char* nome, const char* etichetta, std::vector<std::string> scelte,
                           std::string OpzioniAnalisi::*campo, const char* aiuto) {
            DescrizioneOpzione d{nome, etichetta, "", scelte, 0, 0, false, false, aiuto};
            t.push_back({d, [campo](const OpzioniAnalisi& o) { return o.*campo; },
                         [campo, d](OpzioniAnalisi& o, const std::string& s) {
                             if (std::find(d.scelte.begin(), d.scelte.end(), s) == d.scelte.end())
                                 throw std::invalid_argument(trf("valore non ammesso per {}: {}", {d.nome, s}));
                             o.*campo = s;
                         }});
        };
        // Facoltativo: vuoto (o un valore <= 0 per passo-ms) vuol dire automatico.
        auto facoltativo = [&t](const char* nome, const char* etichetta, const char* unita, double mx,
                                double OpzioniAnalisi::*campo, double nessuno, const char* aiuto) {
            DescrizioneOpzione d{nome, etichetta, unita, {}, 0.0, mx, false, true, aiuto};
            t.push_back({d, [campo, nessuno](const OpzioniAnalisi& o) {
                             return o.*campo == nessuno || (nessuno == 0.0 && o.*campo <= 0.0) ? std::string() : numeroComePython(o.*campo);
                         },
                         [campo, d, nessuno](OpzioniAnalisi& o, const std::string& s) {
                             if (s.find_first_not_of(" \t") == std::string::npos) {
                                 o.*campo = nessuno;
                                 return;
                             }
                             const double v = numero(d.nome, s);
                             if (v < d.minimo || v > d.massimo)
                                 throw std::invalid_argument(
                                     trf("{} deve stare fra {} e {}", {d.nome, numeroComePython(d.minimo), numeroComePython(d.massimo)}));
                             o.*campo = v;
                         }});
        };
        scelta("canale", "Canale", {"auto", "L", "R", "somma", "LR"}, &OpzioniAnalisi::canale,
               "auto, L, R, somma o LR (due canali analizzati separatamente)");
        reale("inizio", "Inizio", "s", 0.0, 1e7, &OpzioniAnalisi::inizio, "secondi dall'inizio del file");
        facoltativo("fine", "Fine", "s", 1e7, &OpzioniAnalisi::fine, -1.0, "secondi dall'inizio del file; vuoto = fino alla fine");
        reale("banda-min", "Banda minima", "Hz", 0.0, 100000.0, &OpzioniAnalisi::bandaMin, "frequenza più bassa analizzata");
        reale("banda-max", "Banda massima", "Hz", 1.0, 100000.0, &OpzioniAnalisi::bandaMax, "frequenza più alta analizzata");
        reale("finestra-ms", "Finestra", "ms", 2.0, 2000.0, &OpzioniAnalisi::finestraMs,
              "più lunga separa toni vicini, più corta segue meglio i movimenti rapidi");
        facoltativo("passo-ms", "Passo", "ms", 1000.0, &OpzioniAnalisi::passoMs, 0.0, "vuoto = un quarto della finestra");
        scelta("tipo-finestra", "Tipo di finestra", {"blackmanharris", "hann"}, &OpzioniAnalisi::tipoFinestra,
               "blackmanharris separa meglio i deboli, hann ha il lobo più stretto");
        intero("zero-padding", "Zero padding", 1, 16, &OpzioniAnalisi::zeroPadding, "moltiplica la lunghezza della FFT");
        reale("soglia-db", "Soglia", "dBFS", -200.0, 0.0, &OpzioniAnalisi::sogliaDb, "ampiezza minima assoluta, dBFS");
        reale("dinamica-db", "Dinamica", "dB", 0.0, 200.0, &OpzioniAnalisi::dinamicaDb, "dB sotto il picco più forte del frame");
        reale("separazione-hz", "Separazione", "Hz", 0.0, 10000.0, &OpzioniAnalisi::separazioneHz,
              "distanza minima fra picchi simultanei");
        reale("tolleranza-cent", "Tolleranza", "cent", 0.0, 2400.0, &OpzioniAnalisi::tolleranzaCent,
              "salto massimo fra frame successivi");
        reale("durata-minima-ms", "Durata minima", "ms", 0.0, 100000.0, &OpzioniAnalisi::durataMinimaMs,
              "i parziali più brevi vengono scartati");
        intero("capacita", "Capacità", 0, 100000, &OpzioniAnalisi::capacita, "parziali simultanei per canale");
        reale("riferimento-hz", "Riferimento", "Hz", 0.0, 100000.0, &OpzioniAnalisi::riferimentoHz,
              "riferimento musicale del materiale");
        intero("bande-per-ottava", "Bande per ottava", 1, 24, &OpzioniAnalisi::bandePerOttava, "bande del residuo di rumore");
        evento("eventi-salita-db", "Salita eventi", "dB", 0.0, 120.0, &OpzioniEventi::salitaDb, "salita minima in 5 ms per un attacco");
        evento("eventi-soglia-db", "Soglia eventi", "dB", -200.0, 0.0, &OpzioniEventi::sogliaDb, "rispetto al picco del file");
        evento("eventi-distanza-ms", "Distanza eventi", "ms", 1.0, 10000.0, &OpzioniEventi::distanzaMs, "distanza minima fra due attacchi");
        evento("eventi-coda-db", "Coda eventi", "dB", 0.0, 200.0, &OpzioniEventi::codaDb, "la coda finisce questo sotto il picco");
        evento("pausa-db", "Soglia pause", "dB", -200.0, 0.0, &OpzioniEventi::pausaDb, "rispetto al picco del file");
        evento("pausa-minima-ms", "Pausa minima", "ms", 1.0, 100000.0, &OpzioniEventi::pausaMinimaMs, "durata minima di una pausa");
        return t;
    }();
    return tabella;
}

const Accesso& accesso(const std::string& nome) {
    for (const auto& a : accessi())
        if (a.d.nome == nome) return a;
    throw std::invalid_argument(trf("opzione d'analisi sconosciuta: {}", {nome}));
}

} // namespace

const std::vector<DescrizioneOpzione>& descrizioneOpzioni() {
    static const std::vector<DescrizioneOpzione> d = [] {
        std::vector<DescrizioneOpzione> v;
        for (const auto& a : accessi()) v.push_back(a.d);
        return v;
    }();
    return d;
}

std::string opzioneComeTesto(const OpzioniAnalisi& op, const std::string& nome) { return accesso(nome).leggi(op); }

void impostaOpzione(OpzioniAnalisi& op, const std::string& nome, const std::string& valore) {
    accesso(nome).scrivi(op, valore);
}

std::vector<std::pair<double, double>> bandeRumore(double fmin, double fmax, int perOttava) {
    if (perOttava < 1) throw std::invalid_argument(tr("servono almeno 1 banda per ottava"));
    fmin = std::max(fmin, 20.0);
    const int kMin = int(std::floor(perOttava * std::log2(fmin / 1000.0)));
    const int kMax = int(std::ceil(perOttava * std::log2(fmax / 1000.0)));
    std::vector<std::pair<double, double>> bordi;
    const double meta = std::pow(2.0, 0.5 / perOttava);
    for (int k = kMin; k <= kMax; ++k) {
        const double centro = 1000.0 * std::pow(2.0, double(k) / perOttava);
        const double basso = std::max(centro / meta, fmin), alto = std::min(centro * meta, fmax);
        if (alto > basso * 1.0001) bordi.push_back({basso, alto});
    }
    return bordi;
}

Analisi analizzaSegnale(const AudioWav& audio, const OpzioniAnalisi& opzioni,
                        const std::map<std::string, std::string>& metaSorgente, const Avanzamento& avanzamento) {
    OpzioniAnalisi op = opzioni;
    const double sr = audio.frequenza;
    const std::size_t nCanaliFile = audio.canali.size();
    if (nCanaliFile == 0 || sr <= 0) throw std::invalid_argument(tr("segnale vuoto"));

    // Scelta dei canali, come seleziona_canali().
    std::string canale = op.canale;
    if (canale == "auto") canale = nCanaliFile == 1 ? "mono" : "somma";
    std::vector<std::vector<double>> segnali;
    const std::size_t nTot = audio.campioni();
    auto copia = [&](std::size_t c) { return std::vector<double>(audio.canali[c].begin(), audio.canali[c].end()); };
    std::string nomeCanale = canale;
    if (nCanaliFile == 1) {
        if (canale != "mono" && canale != "L" && canale != "somma")
            throw std::invalid_argument(trf("il file è mono: il canale {} non esiste", {canale}));
        segnali.push_back(copia(0));
        nomeCanale = "mono";
    } else if (canale == "L") {
        segnali.push_back(copia(0));
    } else if (canale == "R") {
        segnali.push_back(copia(1));
    } else if (canale == "somma") {
        std::vector<double> s(nTot);
        for (std::size_t i = 0; i < nTot; ++i) s[i] = (double(audio.canali[0][i]) + double(audio.canali[1][i])) / 2.0;
        segnali.push_back(std::move(s));
    } else if (canale == "LR") {
        segnali.push_back(copia(0));
        segnali.push_back(copia(1));
    } else {
        throw std::invalid_argument(trf("canale sconosciuto: {} (auto, L, R, somma, LR)", {canale}));
    }

    const long i0 = arrotonda(op.inizio * sr);
    const long i1 = op.fine < 0 ? long(nTot) : std::min(long(nTot), arrotonda(op.fine * sr));
    if (!(0 <= i0 && i0 < i1)) throw std::invalid_argument(tr("intervallo temporale vuoto"));
    const double bandaMax = std::min(op.bandaMax, 0.5 * sr * 0.98);
    op.bandaMax = bandaMax;

    const long n = arrotonda(op.finestraMs * 1e-3 * sr) / 2 * 2;
    if (n < 4) throw std::invalid_argument(tr("finestra troppo corta"));
    const long passo = std::max(1L, arrotonda((op.passoMs > 0 ? op.passoMs : op.finestraMs / 4) * 1e-3 * sr));
    std::size_t nfft = std::size_t(1) << int(std::ceil(std::log2(double(n))));
    nfft *= std::size_t(std::max(1, op.zeroPadding));
    const std::vector<double> w = finestra(op.tipoFinestra, std::size_t(n));
    double sommaW = 0.0, sommaW2 = 0.0;
    for (double v : w) {
        sommaW += v;
        sommaW2 += v * v;
    }
    const double lobo = semilobo(op.tipoFinestra) * double(nfft) / double(n);

    std::vector<long> centri;
    for (long c = i0; c < i1; c += passo) centri.push_back(c);
    const int nFrame = int(centri.size());
    const auto bande = bandeRumore(op.bandaMin, bandaMax, op.bandePerOttava);
    std::vector<std::pair<long, long>> kBande;
    for (const auto& [lo, hi] : bande)
        kBande.push_back({long(std::ceil(lo * double(nfft) / sr)), long(std::floor(hi * double(nfft) / sr))});
    const int canali = int(segnali.size());

    Analisi a;
    a.t0 = double(i0) / sr;
    a.passo = double(passo) / sr;
    a.nFrame = nFrame;
    a.canali = canali;
    for (const auto& [lo, hi] : bande) {
        a.bandeBasso.push_back(float(lo));
        a.bandeAlto.push_back(float(hi));
    }
    const std::size_t nb = bande.size();
    const std::size_t nBin = nfft / 2 + 1;

    Fft fft(nfft);
    std::vector<double> seg(std::size_t(n), 0.0), db;
    std::vector<std::complex<double>> spettro;
    const double totale = double(canali) * double(nFrame) + 1.0;
    int indice = 0;
    for (int c = 0; c < canali; ++c) {
        std::vector<double> sig(std::size_t(n / 2), 0.0);
        sig.insert(sig.end(), segnali[std::size_t(c)].begin(), segnali[std::size_t(c)].end());
        sig.insert(sig.end(), std::size_t(n / 2), 0.0);
        std::vector<std::vector<Picco>> framePicchi(static_cast<std::size_t>(nFrame));
        std::vector<float> energie(std::size_t(nFrame), 0.0f);
        // Lo spettro si calcola due volte (picchi, poi residuo) invece di
        // tenerlo in memoria: per minuti di audio sarebbero centinaia di MB.
        auto spettroFrame = [&](int f) {
            const double* x = sig.data() + centri[std::size_t(f)];
            double quad = 0.0;
            for (long i = 0; i < n; ++i) {
                quad += x[i] * x[i];
                seg[std::size_t(i)] = x[i] * w[std::size_t(i)];
            }
            fft.reale(seg, spettro);
            return quad;
        };
        for (int f = 0; f < nFrame; ++f) {
            if (avanzamento && f % 8 == 0 && !avanzamento((double(c) * nFrame + 0.6 * f) / totale)) throw AnalisiAnnullata();
            const double quad = spettroFrame(f);
            energie[std::size_t(f)] = float(std::sqrt(quad / double(n)));
            framePicchi[std::size_t(f)] = picchi(spettro, db, sr, nfft, sommaW, op);
        }
        const auto grezze = traccia(framePicchi, op.tolleranzaCent);
        const long minFrame = std::max(2L, long(std::ceil(op.durataMinimaMs * 1e-3 * sr / double(passo))));
        const std::size_t primoDelCanale = a.parziali.size();
        for (const auto& g : grezze) {
            if (long(g.freq.size()) < minFrame) continue;
            Parziale p;
            p.indice = indice++;
            p.canale = c;
            p.primo = g.primo;
            for (std::size_t k = 0; k < g.freq.size(); ++k) {
                p.freq.push_back(float(g.freq[k]));
                p.amp.push_back(float(g.amp[k]));
                p.fase.push_back(float(g.fase[k]));
            }
            a.parziali.push_back(std::move(p));
        }
        std::vector<Parziale*> tracceC;
        for (std::size_t k = primoDelCanale; k < a.parziali.size(); ++k) tracceC.push_back(&a.parziali[k]);
        applicaCapacita(tracceC, nFrame, op.capacita);

        // Residuo: potenza fuori dai lobi principali dei parziali tenuti.
        std::vector<std::vector<float>> coperte(static_cast<std::size_t>(nFrame));
        for (const Parziale* t : tracceC) {
            if (t->esclusa) continue;
            for (std::size_t k = 0; k < t->freq.size(); ++k) coperte[std::size_t(t->primo) + k].push_back(t->freq[k]);
        }
        std::vector<float> r(std::size_t(nFrame) * nb, 0.0f);
        std::vector<char> maschera(nBin);
        std::vector<double> pot(nBin);
        for (int f = 0; f < nFrame; ++f) {
            if (avanzamento && f % 8 == 0 && !avanzamento((double(c) * nFrame + 0.6 * nFrame + 0.4 * f) / totale))
                throw AnalisiAnnullata();
            spettroFrame(f);
            for (std::size_t k = 0; k < nBin; ++k) pot[k] = std::norm(spettro[k]);
            std::fill(maschera.begin(), maschera.end(), 1);
            for (float fr : coperte[std::size_t(f)]) {
                const double kf = double(fr) * double(nfft) / sr;
                const long da = std::max(0L, long(std::floor(kf - lobo)));
                const long fino = std::min(long(nBin), long(std::ceil(kf + lobo)) + 1);
                for (long k = da; k < fino; ++k) maschera[std::size_t(k)] = 0;
            }
            for (std::size_t b = 0; b < nb; ++b) {
                const long ka = kBande[b].first, kb = std::min(kBande[b].second, long(nBin) - 1);
                if (kb < ka) continue;
                long liberi = 0;
                double somma = 0.0;
                for (long k = ka; k <= kb; ++k)
                    if (maschera[std::size_t(k)]) {
                        ++liberi;
                        somma += pot[std::size_t(k)];
                    }
                if (liberi == 0) continue;
                const double p = somma * double(kb - ka + 1) / double(liberi);
                r[std::size_t(f) * nb + b] = float(std::sqrt(2.0 * p / (double(nfft) * sommaW2)));
            }
        }
        a.rumore.push_back(std::move(r));
        a.energia.push_back(std::move(energie));
    }

    if (avanzamento && !avanzamento(double(canali) * nFrame / totale)) throw AnalisiAnnullata();
    std::vector<double> mix(std::size_t(i1 - i0));
    for (long i = i0; i < i1; ++i) {
        double s = 0.0;
        for (const auto& sc : segnali) s += sc[std::size_t(i)];
        mix[std::size_t(i - i0)] = s / double(segnali.size());
    }
    a.eventi = trovaEventi(mix, sr, op.eventi, double(i0) / sr);
    a.pause = trovaPause(mix, sr, op.eventi, double(i0) / sr);
    double quad = 0.0;
    for (double v : mix) quad += v * v;
    const double rms = mix.empty() ? 0.0 : std::sqrt(quad / double(mix.size()));

    auto& m = a.meta;
    m["formato"] = "spectrolith-analisi";
    m["versione_formato"] = "1";
    m["analizzatore"] = std::string("spectrolith-motore ") + SPECTROLITH_VERSIONE;
    m["data"] = dataUtc();
    m["canale"] = nomeCanale;
    m["inizio_s"] = numeroComePython(double(i0) / sr);
    m["fine_s"] = numeroComePython(double(i1) / sr);
    m["banda_min_hz"] = numeroComePython(op.bandaMin);
    m["banda_max_hz"] = numeroComePython(bandaMax);
    m["finestra_campioni"] = std::to_string(n);
    m["finestra_tipo"] = op.tipoFinestra;
    m["fft"] = std::to_string(nfft);
    m["passo_campioni"] = std::to_string(passo);
    m["soglia_db"] = numeroComePython(op.sogliaDb);
    m["dinamica_db"] = numeroComePython(op.dinamicaDb);
    m["separazione_hz"] = numeroComePython(op.separazioneHz);
    m["tolleranza_cent"] = numeroComePython(op.tolleranzaCent);
    m["durata_minima_ms"] = numeroComePython(op.durataMinimaMs);
    m["capacita"] = std::to_string(op.capacita);
    m["riferimento_hz"] = numeroComePython(op.riferimentoHz);
    m["rms_sorgente"] = numeroComePython(rms);
    m["sorgente_hz"] = numeroComePython(sr);
    m["sorgente_canali"] = std::to_string(nCanaliFile);
    for (const auto& [k, v] : metaSorgente) m[k] = v;
    a.completa();
    if (avanzamento) avanzamento(1.0);
    return a;
}

Analisi analizzaFile(const std::string& percorso, const OpzioniAnalisi& op, const Avanzamento& avanzamento) {
    const AudioWav audio = leggiWav(percorso);
    std::error_code ec;
    auto assoluto = std::filesystem::weakly_canonical(std::filesystem::absolute(percorsoFs(percorso)), ec);
    if (ec) assoluto = std::filesystem::absolute(percorsoFs(percorso));
    std::map<std::string, std::string> meta = {
        {"sorgente_percorso", percorsoUtf8(assoluto)},
        {"sorgente_nome", nomeFile(percorso)},
        {"sorgente_sha256", sha256File(percorso)},
    };
    return analizzaSegnale(audio, op, meta, avanzamento);
}

std::vector<std::uint8_t> scriviSdif(const Analisi& an) {
    struct Blocco {
        double tempo;
        int stream;
        std::vector<std::uint8_t> dati;
    };
    std::vector<Blocco> frames;
    auto tempoFrame = [&](int i) { return an.t0 + double(i) * an.passo; };
    const std::size_t nb = std::size_t(an.nBande());
    for (int canale = 0; canale < an.canali; ++canale) {
        for (int esclusi = 0; esclusi < 2; ++esclusi) {
            const int stream = (esclusi ? 2 : 0) + canale;
            std::vector<std::vector<float>> perFrame(std::size_t(an.nFrame));
            bool qualcuno = false;
            for (const auto& t : an.parziali) {
                if (t.canale != canale || int(t.esclusa) != esclusi) continue;
                for (std::size_t k = 0; k < t.freq.size(); ++k) {
                    auto& riga = perFrame[std::size_t(t.primo) + k];
                    riga.insert(riga.end(), {float(t.indice), t.freq[k], t.amp[k], t.fase[k]});
                    qualcuno = true;
                }
            }
            if (esclusi && !qualcuno) continue;
            for (int i = 0; i < an.nFrame; ++i) {
                std::vector<std::uint8_t> m;
                matrice(m, "1TRC", perFrame[std::size_t(i)], 4);
                frames.push_back({tempoFrame(i), stream, frame("1TRC", tempoFrame(i), stream, 1, m)});
            }
        }
        const int stream = 4 + canale;
        const auto& rumore = an.rumore[std::size_t(canale)];
        for (int i = 0; i < an.nFrame; ++i) {
            std::vector<float> noise;
            for (std::size_t b = 0; b < nb; ++b) {
                const std::size_t q = std::size_t(i) * nb + b;
                noise.insert(noise.end(), {an.bandeBasso[b], an.bandeAlto[b], q < rumore.size() ? rumore[q] : 0.0f});
            }
            std::vector<std::uint8_t> m;
            matrice(m, "XNOI", noise, 3);
            matrice(m, "XENV", {an.energia[std::size_t(canale)][std::size_t(i)]}, 1);
            frames.push_back({tempoFrame(i), stream, frame("XRES", tempoFrame(i), stream, 2, m)});
        }
    }
    for (const auto& e : an.eventi) {
        std::vector<std::uint8_t> m;
        matrice(m, "XEVT", {float(e.tempo), e.accento, e.coda, e.attacco}, 4);
        frames.push_back({e.tempo, 6, frame("XEVT", e.tempo, 6, 1, m)});
    }
    for (const auto& p : an.pause) {
        std::vector<std::uint8_t> m;
        matrice(m, "XPAU", {float(p.inizio), float(p.fine)}, 2);
        frames.push_back({p.inizio, 7, frame("XPAU", p.inizio, 7, 1, m)});
    }
    std::stable_sort(frames.begin(), frames.end(), [](const Blocco& x, const Blocco& y) {
        return std::tie(x.tempo, x.stream) < std::tie(y.tempo, y.stream);
    });

    std::map<std::string, std::string> meta = an.meta;
    meta["t0"] = numeroComePython(an.t0);
    meta["passo_s"] = numeroComePython(an.passo);
    meta["n_frame"] = std::to_string(an.nFrame);
    meta["canali_analisi"] = std::to_string(an.canali);
    std::string nvt;
    for (const auto& [k, v] : meta) {
        std::string pulito = v;
        std::replace(pulito.begin(), pulito.end(), '\n', ' ');
        std::replace(pulito.begin(), pulito.end(), '\t', ' ');
        nvt += k + "\t" + pulito + "\n";
    }

    std::vector<std::uint8_t> out;
    firma(out, "SDIF");
    be32(out, 8);
    be32(out, 3);
    be32(out, 1);
    std::vector<std::uint8_t> m;
    matriceTesto(m, "1NVT", nvt);
    auto f = frame("1NVT", -DBL_MAX, -3, 1, m);
    out.insert(out.end(), f.begin(), f.end());
    m.clear();
    matriceTesto(m, "1TYP", DICHIARAZIONE_TIPI);
    f = frame("1TYP", -DBL_MAX, -2, 1, m);
    out.insert(out.end(), f.begin(), f.end());
    for (const auto& b : frames) out.insert(out.end(), b.dati.begin(), b.dati.end());
    return out;
}

void scriviFileSdif(const std::string& percorso, const Analisi& analisi) {
    const auto dati = scriviSdif(analisi);
    std::ofstream f(percorsoFs(percorso), std::ios::binary);
    if (!f) throw std::runtime_error(trf("impossibile scrivere {}", {percorso}));
    f.write(reinterpret_cast<const char*>(dati.data()), std::streamsize(dati.size()));
    if (!f) throw std::runtime_error(trf("errore di scrittura: {}", {percorso}));
}

} // namespace ris
