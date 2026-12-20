// Lettura e scrittura di file WAV PCM senza dipendenze.
#pragma once

#include <string>
#include <vector>

namespace ris {

struct AudioWav {
    double frequenza = 48000.0;
    std::vector<std::vector<float>> canali;
    std::size_t campioni() const { return canali.empty() ? 0 : canali[0].size(); }
};

// Legge PCM a 16, 24 e 32 bit e float a 32 bit, anche WAVE_FORMAT_EXTENSIBLE.
AudioWav leggiWav(const std::string& percorso);
// Scrive PCM intero a 16 o 24 bit, oppure float a 32 bit (bit = 32). I valori oltre ±1 vengono limitati.
void scriviWav(const std::string& percorso, const AudioWav& audio, int bit);

} // namespace ris
