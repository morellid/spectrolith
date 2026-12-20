#include "spectrolith/percorsi.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <fstream>

namespace ris {

namespace fs = std::filesystem;

fs::path percorsoFs(const std::string& utf8) {
#if defined(_WIN32)
    // Su Windows il costruttore da std::string usa la code page locale.
    std::wstring w;
    for (std::size_t i = 0; i < utf8.size();) {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        std::uint32_t cp = 0;
        int n = 0;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; }
        else { cp = c & 0x07; n = 4; }
        for (int k = 1; k < n && i + static_cast<std::size_t>(k) < utf8.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + static_cast<std::size_t>(k)]) & 0x3F);
        i += static_cast<std::size_t>(n);
        if (cp >= 0x10000) {
            cp -= 0x10000;
            w.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            w.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        } else {
            w.push_back(static_cast<wchar_t>(cp));
        }
    }
    return fs::path(w);
#else
    return fs::path(utf8);
#endif
}

std::string percorsoUtf8(const fs::path& p) {
#if defined(_WIN32)
    const std::wstring w = p.wstring();
    std::string s;
    for (std::size_t i = 0; i < w.size(); ++i) {
        std::uint32_t cp = static_cast<std::uint32_t>(w[i]);
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < w.size()) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (static_cast<std::uint32_t>(w[++i]) - 0xDC00);
        }
        if (cp < 0x80) s.push_back(static_cast<char>(cp));
        else if (cp < 0x800) {
            s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return s;
#else
    return p.string();
#endif
}

std::string normalizza(const std::string& percorso) {
    std::string s;
    s.reserve(percorso.size());
    for (char c : percorso) {
        const char d = (c == '\\') ? '/' : c;
        if (d == '/' && !s.empty() && s.back() == '/' && s.size() > 1) continue;
        s.push_back(d);
    }
    while (s.size() > 1 && s.back() == '/' && !(s.size() == 3 && s[1] == ':')) s.pop_back();
    return s;
}

std::string nomeFile(const std::string& percorso) {
    const std::string n = normalizza(percorso);
    const std::size_t i = n.find_last_of('/');
    return i == std::string::npos ? n : n.substr(i + 1);
}

bool ugualiSenzaMaiuscole(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

std::string relativo(const std::string& percorso, const std::string& radice) {
    const std::string p = normalizza(percorso);
    std::string r = normalizza(radice);
    if (r.empty()) return {};
    if (r.back() != '/') r.push_back('/');
    if (p.size() <= r.size() || !ugualiSenzaMaiuscole(p.substr(0, r.size()), r)) return {};
    return p.substr(r.size());
}

std::string unisci(const std::string& radice, const std::string& rel) {
    std::string r = normalizza(radice);
    if (!r.empty() && r.back() != '/') r.push_back('/');
    return r + normalizza(rel);
}

// --- SHA-256 (FIPS 180-4) ---------------------------------------------------

namespace {

constexpr std::array<std::uint32_t, 64> K = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

std::uint32_t ror(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

struct Sha256 {
    std::array<std::uint32_t, 8> h = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<std::uint8_t, 64> blocco{};
    std::size_t riempito = 0;
    std::uint64_t totale = 0;

    void comprimi() {
        std::array<std::uint32_t, 64> w{};
        for (int i = 0; i < 16; ++i)
            w[static_cast<std::size_t>(i)] =
                (std::uint32_t(blocco[static_cast<std::size_t>(4 * i)]) << 24) |
                (std::uint32_t(blocco[static_cast<std::size_t>(4 * i + 1)]) << 16) |
                (std::uint32_t(blocco[static_cast<std::size_t>(4 * i + 2)]) << 8) |
                std::uint32_t(blocco[static_cast<std::size_t>(4 * i + 3)]);
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto v = h;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t S1 = ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25);
            const std::uint32_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
            const std::uint32_t t1 = v[7] + S1 + ch + K[i] + w[i];
            const std::uint32_t S0 = ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22);
            const std::uint32_t maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
            const std::uint32_t t2 = S0 + maj;
            v = {t1 + t2, v[0], v[1], v[2], v[3] + t1, v[4], v[5], v[6]};
        }
        for (std::size_t i = 0; i < 8; ++i) h[i] += v[i];
    }
    void aggiungi(const std::uint8_t* d, std::size_t n) {
        totale += n;
        for (std::size_t i = 0; i < n; ++i) {
            blocco[riempito++] = d[i];
            if (riempito == 64) {
                comprimi();
                riempito = 0;
            }
        }
    }
    std::string fine() {
        const std::uint64_t bit = totale * 8;
        const std::uint8_t uno = 0x80, zero = 0;
        aggiungi(&uno, 1);
        while (riempito != 56) aggiungi(&zero, 1);
        for (int i = 7; i >= 0; --i) {
            const std::uint8_t b = static_cast<std::uint8_t>(bit >> (8 * i));
            aggiungi(&b, 1);
        }
        static const char* esa = "0123456789abcdef";
        std::string s;
        for (std::uint32_t x : h)
            for (int i = 7; i >= 0; --i) s.push_back(esa[(x >> (4 * i)) & 0xF]);
        return s;
    }
};

} // namespace

std::string sha256(const std::uint8_t* dati, std::size_t n) {
    Sha256 s;
    s.aggiungi(dati, n);
    return s.fine();
}

std::string sha256File(const std::string& percorso) {
    std::ifstream f(percorsoFs(percorso), std::ios::binary);
    if (!f) return {};
    Sha256 s;
    std::array<char, 1 << 16> buf{};
    while (f) {
        f.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto n = f.gcount();
        if (n > 0) s.aggiungi(reinterpret_cast<const std::uint8_t*>(buf.data()), static_cast<std::size_t>(n));
    }
    return s.fine();
}

FileSystem FileSystem::reale() {
    FileSystem f;
    f.esiste = [](const std::string& p) {
        std::error_code ec;
        return fs::is_regular_file(percorsoFs(p), ec);
    };
    f.sha256 = [](const std::string& p) { return sha256File(p); };
    f.elenca = [](const std::string& radice, int profondita) {
        std::vector<std::string> trovati;
        std::error_code ec;
        fs::recursive_directory_iterator it(percorsoFs(radice), fs::directory_options::skip_permission_denied, ec);
        if (ec) return trovati;
        for (; it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it.depth() > profondita) {
                it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file(ec)) trovati.push_back(normalizza(percorsoUtf8(it->path())));
            if (trovati.size() > 50000) break;
        }
        return trovati;
    };
    return f;
}

Risoluzione risolvi(const Dipendenza& d, const std::vector<std::string>& radici, const FileSystem& fs) {
    Risoluzione r;
    auto valido = [&](const std::string& p) {
        if (!fs.esiste(p)) return false;
        if (d.sha256.empty()) return true;
        if (fs.sha256(p) == d.sha256) return true;
        r.shaDiverso = true;
        return false;
    };
    if (!d.percorso.empty() && valido(d.percorso)) {
        r = {true, d.percorso, "percorso originale", false};
        return r;
    }
    if (!d.relativo.empty()) {
        for (const auto& radice : radici) {
            const std::string p = unisci(radice, d.relativo);
            if (valido(p)) {
                r = {true, p, "relativo alla cartella progetto", false};
                return r;
            }
        }
    }
    const std::string nome = d.nome.empty() ? nomeFile(d.percorso) : d.nome;
    if (!nome.empty()) {
        for (const auto& radice : radici) {
            for (const auto& p : fs.elenca(radice, 8)) {
                if (!ugualiSenzaMaiuscole(nomeFile(p), nome)) continue;
                if (valido(p)) {
                    r = {true, p, d.sha256.empty() ? "trovato per nome" : "trovato per nome e SHA-256", false};
                    return r;
                }
            }
        }
    }
    r.trovata = false;
    return r;
}

Dipendenza descriviDipendenza(const std::string& percorso, const std::vector<std::string>& radici,
                              const FileSystem& fs) {
    Dipendenza d;
    d.percorso = normalizza(percorso);
    d.nome = nomeFile(percorso);
    d.sha256 = fs.esiste(percorso) ? fs.sha256(percorso) : std::string();
    for (const auto& radice : radici) {
        d.relativo = relativo(percorso, radice);
        if (!d.relativo.empty()) break;
    }
    return d;
}

} // namespace ris
