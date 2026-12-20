#include "spectrolith/wav.h"
#include "spectrolith/lingua.h"
#include "spectrolith/percorsi.h"
#include "spectrolith/analisi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace ris {

namespace {

std::uint32_t le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}
std::uint16_t le16(const std::uint8_t* p) { return std::uint16_t(p[0] | (p[1] << 8)); }

void scrivi32(std::ofstream& f, std::uint32_t v) {
    const char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
}
void scrivi16(std::ofstream& f, std::uint16_t v) {
    const char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
}

} // namespace

AudioWav leggiWav(const std::string& percorso) {
    const std::vector<std::uint8_t> d = leggiFileBinario(percorso);
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0)
        throw std::runtime_error(trf("non è un file WAV: {}", {percorso}));
    std::size_t pos = 12;
    int formato = 0, canali = 0, bit = 0;
    double frequenza = 0;
    const std::uint8_t* dati = nullptr;
    std::size_t byteDati = 0;
    while (pos + 8 <= d.size()) {
        const std::uint32_t dim = le32(&d[pos + 4]);
        const std::uint8_t* corpo = &d[pos + 8];
        const std::size_t disponibili = std::min<std::size_t>(dim, d.size() - pos - 8);
        if (std::memcmp(&d[pos], "fmt ", 4) == 0 && disponibili >= 16) {
            formato = le16(corpo);
            canali = le16(corpo + 2);
            frequenza = le32(corpo + 4);
            bit = le16(corpo + 14);
            if (formato == 0xFFFE && disponibili >= 26) formato = le16(corpo + 24);
        } else if (std::memcmp(&d[pos], "data", 4) == 0) {
            dati = corpo;
            byteDati = disponibili;
        }
        pos += 8 + dim + (dim & 1);
    }
    if (!dati || canali <= 0 || frequenza <= 0) throw std::runtime_error(trf("WAV senza formato o dati: {}", {percorso}));
    if (!((formato == 1 && (bit == 16 || bit == 24 || bit == 32)) || (formato == 3 && bit == 32)))
        throw std::runtime_error(trf("formato WAV non gestito (serve PCM 16/24/32 o float 32): {}", {percorso}));
    const std::size_t larghezza = std::size_t(bit / 8);
    const std::size_t n = byteDati / (larghezza * std::size_t(canali));
    AudioWav a;
    a.frequenza = frequenza;
    a.canali.assign(std::size_t(canali), std::vector<float>(n));
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t c = 0; c < std::size_t(canali); ++c) {
            const std::uint8_t* p = dati + (i * std::size_t(canali) + c) * larghezza;
            float v = 0;
            if (formato == 3) {
                std::uint32_t b = le32(p);
                std::memcpy(&v, &b, 4);
            } else if (bit == 16) {
                v = float(std::int16_t(le16(p))) / 32768.0f;
            } else if (bit == 24) {
                std::int32_t x = std::int32_t(p[0]) | (std::int32_t(p[1]) << 8) | (std::int32_t(p[2]) << 16);
                if (x & 0x800000) x -= 0x1000000;
                v = float(x) / 8388608.0f;
            } else {
                v = float(double(std::int32_t(le32(p))) / 2147483648.0);
            }
            a.canali[c][i] = v;
        }
    return a;
}

void scriviWav(const std::string& percorso, const AudioWav& a, int bit) {
    if (bit != 16 && bit != 24 && bit != 32) throw std::runtime_error(tr("profondità non gestita"));
    std::ofstream f(percorsoFs(percorso), std::ios::binary);
    if (!f) throw std::runtime_error(trf("impossibile scrivere {}", {percorso}));
    const std::uint16_t canali = std::uint16_t(a.canali.size());
    const std::uint32_t n = std::uint32_t(a.campioni());
    const std::uint16_t larghezza = std::uint16_t(bit / 8);
    const std::uint32_t byteDati = n * canali * larghezza;
    f.write("RIFF", 4);
    scrivi32(f, 36 + byteDati + (byteDati & 1));
    f.write("WAVEfmt ", 8);
    scrivi32(f, 16);
    scrivi16(f, bit == 32 ? 3 : 1);
    scrivi16(f, canali);
    scrivi32(f, std::uint32_t(std::lround(a.frequenza)));
    scrivi32(f, std::uint32_t(std::lround(a.frequenza)) * canali * larghezza);
    scrivi16(f, std::uint16_t(canali * larghezza));
    scrivi16(f, std::uint16_t(bit));
    f.write("data", 4);
    scrivi32(f, byteDati);
    std::vector<char> riga(std::size_t(canali) * larghezza);
    for (std::uint32_t i = 0; i < n; ++i) {
        for (std::size_t c = 0; c < canali; ++c) {
            const float v = std::clamp(a.canali[c][i], -1.0f, 1.0f);
            char* p = &riga[c * larghezza];
            if (bit == 32) {
                std::uint32_t b;
                std::memcpy(&b, &v, 4);
                for (int k = 0; k < 4; ++k) p[k] = char((b >> (8 * k)) & 0xFF);
            } else if (bit == 24) {
                const std::int32_t x = std::int32_t(std::lround(double(v) * 8388607.0));
                for (int k = 0; k < 3; ++k) p[k] = char((x >> (8 * k)) & 0xFF);
            } else {
                const std::int32_t x = std::int32_t(std::lround(double(v) * 32767.0));
                for (int k = 0; k < 2; ++k) p[k] = char((x >> (8 * k)) & 0xFF);
            }
        }
        f.write(riga.data(), std::streamsize(riga.size()));
    }
    if (byteDati & 1) f.put('\0');
    if (!f) throw std::runtime_error(trf("errore di scrittura: {}", {percorso}));
}

} // namespace ris
