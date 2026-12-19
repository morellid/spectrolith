#include "Editor.h"

#include <cmath>

namespace {

constexpr double F_MIN = 20.0, F_MAX = 20000.0;

const juce::Colour SFONDO{0xff15171c};
const juce::Colour TESTO{0xffd8dce3};
const juce::Colour ACCENTO{0xfff0b030};
const juce::Colour ERRORE{0xffff6060};

bool estensioneAccettata(const juce::String& percorso) {
    const auto est = juce::File(percorso).getFileExtension().toLowerCase();
    return est == ".sdif" || est == ".wav" || est == ".wave" || est == ".ascl" || est == ".scl" || est == ".kbm" ||
           est == ".json";
}

} // namespace

// --- Traiettorie ---

Traiettorie::Traiettorie(ProcessoreRisintesi& p) : p_(p) { startTimerHz(30); }

float Traiettorie::xDaTempo(double t) const {
    if (!modello_ || modello_->analisi.durata() <= 0) return 0.0f;
    const auto& a = modello_->analisi;
    return float((t - a.t0) / a.durata() * getWidth());
}

void Traiettorie::ridisegnaImmagine() {
    const int w = std::max(1, getWidth()), h = std::max(1, getHeight());
    immagine_ = juce::Image(juce::Image::ARGB, w, h, true);
    juce::Graphics g(immagine_);
    g.fillAll(juce::Colour(0xff0d0f12));
    // Righe delle ottave da 20 Hz.
    g.setColour(juce::Colour(0xff262a31));
    for (double f = 20.0; f <= F_MAX; f *= 2.0) {
        const float y = float(h * (1.0 - std::log(f / F_MIN) / std::log(F_MAX / F_MIN)));
        g.drawHorizontalLine(int(y), 0.0f, float(w));
    }
    immagineValida_ = true;
    if (!modello_) return;
    const auto& a = modello_->analisi;
    if (a.nFrame < 2 || a.durata() <= 0) return;
    float ampMax = 1e-9f;
    for (const auto& pz : a.parziali)
        for (float v : pz.amp) ampMax = std::max(ampMax, v);
    const int passoFrame = std::max(1, a.nFrame / (w * 2));
    for (const auto& pz : a.parziali) {
        for (std::size_t k = 0; k + 1 < pz.freq.size(); k += std::size_t(passoFrame)) {
            const std::size_t k2 = std::min(pz.freq.size() - 1, k + std::size_t(passoFrame));
            const double f1 = pz.freq[k], f2 = pz.freq[k2];
            if (f1 <= F_MIN || f2 <= F_MIN) continue;
            const float db = 20.0f * std::log10(std::max(1e-9f, pz.amp[k] / ampMax));
            const float l = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
            const juce::Colour c = pz.esclusa ? juce::Colours::grey.withAlpha(0.35f)
                                              : juce::Colour::fromHSV(0.62f - 0.5f * l, 0.8f, 0.35f + 0.65f * l, 0.9f);
            g.setColour(c);
            const double t1 = a.t0 + (pz.primo + int(k)) * a.passo, t2 = a.t0 + (pz.primo + int(k2)) * a.passo;
            const float x1 = float((t1 - a.t0) / a.durata() * w), x2 = float((t2 - a.t0) / a.durata() * w);
            const float y1 = float(h * (1.0 - std::log(f1 / F_MIN) / std::log(F_MAX / F_MIN)));
            const float y2 = float(h * (1.0 - std::log(f2 / F_MIN) / std::log(F_MAX / F_MIN)));
            g.drawLine(x1, y1, x2, y2, 1.0f);
        }
    }
    g.setColour(ACCENTO.withAlpha(0.5f));
    for (const auto& e : a.eventi) {
        const float x = float((e.tempo - a.t0) / a.durata() * w);
        g.drawVerticalLine(int(x), float(h - 8), float(h));
    }
}

void Traiettorie::timerCallback() {
    if (p_.versione() != versione_) {
        versione_ = p_.versione();
        auto m = p_.motore().modello();
        if (m != modello_) {
            modello_ = std::move(m);
            immagineValida_ = false;
        }
    }
    repaint();
}

void Traiettorie::paint(juce::Graphics& g) {
    if (!immagineValida_) ridisegnaImmagine();
    g.drawImageAt(immagine_, 0, 0);
    if (!modello_) {
        g.setColour(TESTO.withAlpha(0.6f));
        g.drawText(juce::String::fromUTF8("Trascina qui un'analisi .sdif (o una sessione, una sorgente, un'accordatura)"),
                   getLocalBounds(), juce::Justification::centred);
        return;
    }
    // Regione ciclica (frazioni della durata dell'analisi).
    if (p_.parametro(ris::P_CICLO)->getValue() > 0.5f) {
        const float da = p_.parametro(ris::P_CICLO_INIZIO)->convertFrom0to1(p_.parametro(ris::P_CICLO_INIZIO)->getValue());
        const float a = p_.parametro(ris::P_CICLO_FINE)->convertFrom0to1(p_.parametro(ris::P_CICLO_FINE)->getValue());
        g.setColour(juce::Colours::white.withAlpha(0.07f));
        g.fillRect(juce::Rectangle<float>(std::min(da, a) * getWidth(), 0.0f, std::abs(a - da) * getWidth(), float(getHeight())));
    }
    g.setColour(ACCENTO);
    for (int v = 0; v < ris::MAX_VOCI; ++v) {
        const float t = p_.motore().stato().testa[std::size_t(v)].load(std::memory_order_relaxed);
        if (t < -1e8f) continue;
        g.drawVerticalLine(int(xDaTempo(t)), 0.0f, float(getHeight()));
    }
    g.setColour(TESTO.withAlpha(0.5f));
    g.setFont(11.0f);
    for (double f : {100.0, 1000.0, 10000.0}) {
        const float y = float(getHeight() * (1.0 - std::log(f / F_MIN) / std::log(F_MAX / F_MIN)));
        g.drawText(f >= 1000 ? juce::String(int(f / 1000)) + " kHz" : juce::String(int(f)) + " Hz", 4, int(y) - 12, 60, 12,
                   juce::Justification::left);
    }
}

// --- Editor ---

EditorRisintesi::EditorRisintesi(ProcessoreRisintesi& p) : juce::AudioProcessorEditor(p), p_(p), traiettorie_(p) {
    for (auto* b : {&analisi_, &sorgente_, &accordatura_, &dodiciTet_, &sessione_, &esporta_, &cartella_}) addAndMakeVisible(*b);
    analisi_.setTooltip("File .sdif prodotto da risintesi analizza");
    analisi_.onClick = [this] { scegliFile("Analisi", "*.sdif", [this](const juce::File& f) { p_.caricaAnalisi(f); }); };
    sorgente_.onClick = [this] { scegliFile("Sorgente", "*.wav;*.wave", [this](const juce::File& f) { p_.caricaSorgente(f); }); };
    accordatura_.onClick = [this] {
        scegliFile("Accordatura", "*.ascl;*.scl;*.kbm", [this](const juce::File& f) { p_.caricaAccordatura(f); });
    };
    dodiciTet_.onClick = [this] { p_.togliAccordatura(); };
    sessione_.onClick = [this] { scegliFile("Sessione", "*.json", [this](const juce::File& f) { p_.caricaSessione(f); }); };
    esporta_.onClick = [this] {
        scegliFile("Esporta sessione", "*.json", [this](const juce::File& f) { p_.esportaSessione(f.withFileExtension("json")); },
                   false, true);
    };
    cartella_.onClick = [this] {
        scegliFile("Cartella del progetto", {}, [this](const juce::File& f) { p_.impostaCartellaProgetto(f); }, true);
    };

    addAndMakeVisible(etichettaVarianti_);
    for (int i = 0; i < ris::N_VARIANTI; ++i) {
        const juce::String nome = juce::String::charToString(juce::juce_wchar('A' + i));
        richiama_[std::size_t(i)].setButtonText(nome);
        richiama_[std::size_t(i)].setTooltip("Richiama la variante " + nome);
        richiama_[std::size_t(i)].onClick = [this, i] { p_.richiamaVariante(i); };
        salva_[std::size_t(i)].setButtonText("salva " + nome);
        salva_[std::size_t(i)].onClick = [this, i] { p_.salvaVariante(i); };
        addAndMakeVisible(richiama_[std::size_t(i)]);
        addAndMakeVisible(salva_[std::size_t(i)]);
    }

    stato_.setMultiLine(true);
    stato_.setReadOnly(true);
    stato_.setCaretVisible(false);
    stato_.setScrollbarsShown(true);
    stato_.setFont(juce::FontOptions(13.0f));
    addAndMakeVisible(stato_);
    contatori_.setFont(juce::FontOptions(13.0f));
    addAndMakeVisible(contatori_);
    addAndMakeVisible(traiettorie_);

    parametri_ = std::make_unique<juce::GenericAudioProcessorEditor>(p);
    addAndMakeVisible(*parametri_);

    setResizable(true, true);
    setResizeLimits(760, 560, 2400, 1800);
    setSize(980, 760);
    aggiornaStato();
    startTimerHz(10);
}

EditorRisintesi::~EditorRisintesi() { stopTimer(); }

void EditorRisintesi::paint(juce::Graphics& g) {
    g.fillAll(SFONDO);
    if (trascinamento_) {
        g.setColour(ACCENTO);
        g.drawRect(getLocalBounds(), 3);
    }
}

void EditorRisintesi::resized() {
    auto r = getLocalBounds().reduced(8);
    auto riga = r.removeFromTop(28);
    for (auto* b : {&analisi_, &sorgente_, &accordatura_, &dodiciTet_, &sessione_, &esporta_, &cartella_}) {
        b->setBounds(riga.removeFromLeft(b == &dodiciTet_ ? 60 : 128).reduced(2, 0));
    }
    r.removeFromTop(6);
    auto varianti = r.removeFromTop(26);
    etichettaVarianti_.setBounds(varianti.removeFromLeft(70));
    for (auto& b : richiama_) b.setBounds(varianti.removeFromLeft(36).reduced(2, 0));
    varianti.removeFromLeft(12);
    for (auto& b : salva_) b.setBounds(varianti.removeFromLeft(64).reduced(2, 0));
    contatori_.setBounds(varianti);
    r.removeFromTop(6);
    auto alto = r.removeFromTop(r.getHeight() * 2 / 5);
    stato_.setBounds(alto.removeFromRight(360));
    alto.removeFromRight(6);
    traiettorie_.setBounds(alto);
    r.removeFromTop(6);
    parametri_->setBounds(r);
}

bool EditorRisintesi::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files)
        if (estensioneAccettata(f)) return true;
    return false;
}

void EditorRisintesi::filesDropped(const juce::StringArray& files, int, int) {
    trascinamento_ = false;
    // Prima l'analisi, poi sorgente e accordatura: così la sorgente trascinata
    // insieme all'analisi non viene sostituita da quella indicata nei metadati.
    // Con .scl e .kbm insieme basta il .kbm, che legge l'.scl con lo stesso nome accanto.
    bool conKbm = false;
    for (const auto& f : files) conKbm = conKbm || f.endsWithIgnoreCase(".kbm");
    juce::StringArray ordinati;
    for (const auto& est : {".json", ".sdif", ".wav", ".wave", ".scl", ".ascl", ".kbm"}) {
        if (conKbm && juce::String(est) == ".scl") continue;
        for (const auto& f : files)
            if (juce::File(f).getFileExtension().equalsIgnoreCase(est)) ordinati.add(f);
    }
    for (const auto& f : ordinati) p_.caricaFile(juce::File(f));
    repaint();
}

void EditorRisintesi::scegliFile(const juce::String& titolo, const juce::String& filtri,
                                 std::function<void(const juce::File&)> poi, bool cartella, bool salva) {
    juce::File iniziale = p_.cartellaProgetto();
    scelta_ = std::make_unique<juce::FileChooser>(titolo, iniziale, filtri);
    int flag = cartella ? juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories
               : salva  ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::warnAboutOverwriting
                        : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    scelta_->launchAsync(flag, [poi](const juce::FileChooser& c) {
        const juce::File f = c.getResult();
        if (f != juce::File()) poi(f);
    });
}

void EditorRisintesi::timerCallback() {
    if (p_.versione() != versione_) aggiornaStato();
    const auto& s = p_.motore().stato();
    contatori_.setText("voci " + juce::String(s.vociAttive.load()) + "   oscillatori " + juce::String(s.oscillatori.load()) +
                           juce::String::fromUTF8("   esclusi per capacità ") + juce::String(s.esclusiPerCapacita.load()),
                       juce::dontSendNotification);
    contatori_.setColour(juce::Label::textColourId, s.esclusiPerCapacita.load() > 0 ? ACCENTO : TESTO);
}

void EditorRisintesi::aggiornaStato() {
    versione_ = p_.versione();
    const ris::Sessione s = p_.sessioneCorrente();
    const ris::RapportoDipendenze r = p_.rapporto();
    juce::String t;
    auto riga = [&t](const std::string& x) { t << juce::String::fromUTF8(x.c_str()) << "\n"; };
    riga("analisi: " + (r.analisiDisponibile ? (s.analisi.nome.empty() ? std::string("(senza nome)") : s.analisi.nome) +
                                                   " — " + r.analisiDa
                                             : std::string(s.analisi.vuota() && s.analisiDati.empty() ? "nessuna" : "MANCANTE")));
    riga("sorgente: " + (s.sorgente.vuota() ? std::string("nessuna")
                         : r.sorgenteDisponibile ? s.sorgente.nome + " — " + r.sorgenteDa
                                                 : s.sorgente.nome + " — NON TROVATA (l'uscita «originale» tace)"));
    riga("accordatura: " + s.accordatura.nome() + " — " + s.accordatura.descrizione());
    riga("cartella progetto: " + (p_.cartellaProgetto() == juce::File() ? std::string("non impostata")
                                                                        : p_.cartellaProgetto().getFullPathName().toStdString()));
    for (const auto& m : r.mancanti) riga("MANCA: " + m);
    for (const auto& m : r.messaggi) riga(m);
    std::string varianti;
    for (int i = 0; i < ris::N_VARIANTI; ++i)
        varianti += p_.haVariante(i) ? std::string(1, char('A' + i)) + (s.varianteAttiva == i ? "* " : " ") : "- ";
    riga("varianti: " + varianti);
    if (!p_.ultimoMessaggio().empty()) riga("» " + p_.ultimoMessaggio());
    stato_.setText(t, false);
    stato_.setColour(juce::TextEditor::textColourId, r.mancanti.empty() ? TESTO : ERRORE);
    stato_.applyColourToAllText(r.mancanti.empty() ? TESTO : ERRORE);
    for (int i = 0; i < ris::N_VARIANTI; ++i) richiama_[std::size_t(i)].setEnabled(p_.haVariante(i));
}
