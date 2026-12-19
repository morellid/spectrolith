// Accordature: 12-TET, Scala (.scl), mappa di tastiera (.kbm) e ASCL di Ableton.
#pragma once

#include <string>
#include <vector>

namespace ris {

class Accordatura {
public:
    enum class Tipo { EqualeDodici, Scl, SclKbm, Ascl };

    // 12-TET con La4 (nota 69) a 440 Hz.
    Accordatura() = default;

    // Testi dei file. Lanciano std::runtime_error con un messaggio in italiano.
    static Accordatura daScl(const std::string& testoScl, const std::string& nome = {});
    static Accordatura daSclKbm(const std::string& testoScl, const std::string& testoKbm, const std::string& nome = {});
    static Accordatura daAscl(const std::string& testoAscl, const std::string& nome = {});

    // Frequenza in Hz del tasto MIDI `tasto`, poi trasportata di `bendSemitoni`
    // semitoni equabili (pitch bend). 0 se il tasto non è mappato.
    //
    // notaRiferimento: tasto su cui cade il grado 0 per SCL e ASCL (ignorata con un KBM).
    // frequenzaRiferimento: Hz del grado 0 per SCL senza KBM (ignorata con KBM e ASCL).
    double frequenza(int tasto, double bendSemitoni, int notaRiferimento, double frequenzaRiferimento) const;

    Tipo tipo() const { return tipo_; }
    const std::string& nome() const { return nome_; }
    const std::string& descrizione() const { return descrizione_; }
    int gradi() const { return static_cast<int>(cent_.size()); }
    const std::vector<double>& cent() const { return cent_; } // gradi 1..n, l'ultimo è il periodo
    const std::string& testoScl() const { return testoScl_; }
    const std::string& testoKbm() const { return testoKbm_; }
    // ASCL: ottava e grado del riferimento, come scritti nel file.
    int asclOttava() const { return asclOttava_; }
    int asclGrado() const { return asclGrado_; }
    double asclFrequenza() const { return asclFrequenza_; }

private:
    double frequenzaTasto(int tasto, int notaRiferimento, double frequenzaRiferimento) const;
    double rapportoGrado(long grado) const; // grado anche negativo o oltre il periodo

    Tipo tipo_ = Tipo::EqualeDodici;
    std::string nome_ = "12-TET";
    std::string descrizione_ = "Temperamento equabile a 12 note, La4 = 440 Hz";
    std::vector<double> cent_;
    std::string testoScl_, testoKbm_;
    // KBM
    int kbmDimensione_ = 0, kbmPrimo_ = 0, kbmUltimo_ = 127, kbmMedio_ = 60, kbmRiferimento_ = 69;
    double kbmFrequenza_ = 440.0;
    int kbmGradoOttava_ = 0;
    std::vector<int> kbmMappa_; // -1 = tasto non mappato
    // ASCL
    int asclOttava_ = 0, asclGrado_ = 0;
    double asclFrequenza_ = 0.0;
};

} // namespace ris
