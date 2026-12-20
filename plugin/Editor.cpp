#include "Editor.h"

#include "spectrolith/lingua.h"

#include <algorithm>
#include <cmath>

#if defined(JUCE_WINDOWS) && defined(JUCE_ASIO) && defined(JucePlugin_Build_Standalone)
 #if JUCE_WINDOWS && JUCE_ASIO && JucePlugin_Build_Standalone
 #include <juce_audio_devices/juce_audio_devices.h>
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
 #define SPECTROLITH_ASIO_PREDEFINITO 1
 #endif
#endif

namespace {

// Standalone su Windows: alla prima apertura, se non c'è ancora una configurazione audio
// salvata e c'è un driver ASIO, usa ASIO invece di Windows Audio. Dopo, vale la scelta
// fatta dall'utente in Options > Audio/MIDI Settings.
void preferisciAsioSeNonConfigurato() {
#ifdef SPECTROLITH_ASIO_PREDEFINITO
    auto* h = juce::StandalonePluginHolder::getInstance();
    if (h == nullptr || h->settings == nullptr) return;
    if (h->settings->getXmlValue("audioSetup") != nullptr) return;
    auto& dm = h->deviceManager;
    const auto precedente = dm.getCurrentAudioDeviceType();
    if (precedente == "ASIO") return;
    for (auto* tipo : dm.getAvailableDeviceTypes()) {
        if (tipo->getTypeName() != "ASIO") continue;
        tipo->scanForDevices();
        if (tipo->getDeviceNames().isEmpty()) return;
        dm.setCurrentAudioDeviceType("ASIO", true);
        if (dm.getCurrentAudioDevice() == nullptr) {
            // Il driver ASIO predefinito non si apre: si torna al tipo precedente.
            dm.setCurrentAudioDeviceType(precedente, true);
            return;
        }
        if (auto xml = dm.createStateXml()) h->settings->setValue("audioSetup", xml.get());
        return;
    }
#endif
}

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

juce::String trUi(const std::string& italiano) { return juce::String::fromUTF8(ris::tr(italiano).c_str()); }
juce::String trUi(const char* italiano) { return trUi(std::string(italiano)); }
juce::String ui(const std::string& testo) { return juce::String::fromUTF8(testo.c_str()); }

// --- Traiettorie ---

Traiettorie::Traiettorie(ProcessoreSpectrolith& p) : p_(p), modello_(p.motore().modello()) { startTimerHz(30); }

float Traiettorie::xDaTempo(double t) const {
    if (!modello_ || modello_->analisi.durata() <= 0) return 0.0f;
    const auto& a = modello_->analisi;
    return float((t - a.t0) / a.durata() * getWidth());
}

double Traiettorie::tempoDaX(float x) const {
    if (!modello_) return 0.0;
    const auto& a = modello_->analisi;
    return a.t0 + double(juce::jlimit(0.0f, float(getWidth()), x)) / std::max(1, getWidth()) * a.durata();
}

namespace {
double frequenzaDaY(float y, int altezza) {
    const double q = 1.0 - double(juce::jlimit(0.0f, float(altezza), y)) / std::max(1, altezza);
    return F_MIN * std::pow(F_MAX / F_MIN, q);
}
} // namespace

void Traiettorie::mouseDown(const juce::MouseEvent& e) {
    if (!modello_) return;
    trascina_ = true;
    selezione_ = juce::Rectangle<float>(e.position, e.position);
}

void Traiettorie::mouseDrag(const juce::MouseEvent& e) {
    if (!trascina_) return;
    selezione_ = juce::Rectangle<float>(e.mouseDownPosition, e.position).getIntersection(getLocalBounds().toFloat());
    repaint();
}

void Traiettorie::mouseUp(const juce::MouseEvent&) {
    if (!trascina_) return;
    trascina_ = false;
    if (selezione_.getWidth() < 4.0f || selezione_.getHeight() < 4.0f) {
        selezione_ = {};
        repaint();
        return;
    }
    if (onSelezione)
        onSelezione(tempoDaX(selezione_.getX()), tempoDaX(selezione_.getRight()),
                    frequenzaDaY(selezione_.getBottom(), getHeight()), frequenzaDaY(selezione_.getY(), getHeight()));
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
            selezione_ = {};
        }
    }
    repaint();
}

void Traiettorie::paint(juce::Graphics& g) {
    if (!immagineValida_) ridisegnaImmagine();
    g.drawImageAt(immagine_, 0, 0);
    const double avanzamento = p_.avanzamentoAnalisi();
    if (avanzamento >= 0.0) {
        g.setColour(ACCENTO);
        g.setFont(13.0f);
        g.drawText(ui(ris::trf("Analisi in corso… {}%", {std::to_string(int(avanzamento * 100))})) +
                       (modello_ ? trUi(" — si sente quella di prima") : juce::String()),
                   getLocalBounds().reduced(6).removeFromTop(18), juce::Justification::right);
        g.fillRect(0.0f, float(getHeight() - 3), float(getWidth() * avanzamento), 3.0f);
    }
    if (!modello_) {
        g.setColour(TESTO.withAlpha(0.6f));
        g.drawText(trUi("Trascina qui un WAV da analizzare, o un'analisi .sdif (anche sessioni e accordature)"),
                   getLocalBounds(), juce::Justification::centred);
        return;
    }
    if (!selezione_.isEmpty()) {
        g.setColour(ACCENTO.withAlpha(0.15f));
        g.fillRect(selezione_);
        g.setColour(ACCENTO);
        g.drawRect(selezione_, 1.0f);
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

// --- Pannello dell'analisi ---

PannelloAnalisi::PannelloAnalisi(ProcessoreSpectrolith& p) : p_(p) {
    for (auto* b : {&analizza_, &rianalizza_, &annulla_, &tutto_, &predefiniti_, &salva_}) addAndMakeVisible(*b);
    analizza_.setTooltip(trUi("Sceglie un WAV e lo analizza con le opzioni qui sotto"));
    rianalizza_.setTooltip(trUi("Rianalizza la sorgente con le opzioni qui sotto"));
    tutto_.setTooltip(trUi("Torna a tutto il file e a tutta la banda (inizio, fine, banda)"));
    salva_.setTooltip(trUi("L'analisi è già nello stato del Set; questo la scrive anche come file"));
    analizza_.onClick = [this] {
        if (onAnalizza) onAnalizza();
    };
    rianalizza_.onClick = [this] { avviso(juce::String::fromUTF8(p_.rianalizza().c_str())); };
    annulla_.onClick = [this] { p_.annullaAnalisi(); };
    tutto_.onClick = [this] {
        ris::OpzioniAnalisi op = p_.opzioniAnalisi();
        const ris::OpzioniAnalisi predefinite;
        op.inizio = predefinite.inizio;
        op.fine = predefinite.fine;
        op.bandaMin = predefinite.bandaMin;
        op.bandaMax = predefinite.bandaMax;
        p_.impostaOpzioniAnalisi(op);
        avviso(trUi("tutto il file e tutta la banda: premi Rianalizza"));
    };
    predefiniti_.onClick = [this] {
        p_.impostaOpzioniAnalisi(ris::OpzioniAnalisi{});
        avviso(trUi("valori predefiniti della CLI: premi Rianalizza"));
    };
    salva_.onClick = [this] { avviso(juce::String::fromUTF8(p_.salvaAnalisiAccanto().c_str())); };
    addChildComponent(barra_);
    barra_.setPercentageDisplay(true);
    annulla_.setEnabled(false);
    avviso_.setFont(juce::FontOptions(13.0f));
    addAndMakeVisible(avviso_);
    avviso(trUi("Trascina un rettangolo sul grafico per scegliere intervallo e banda, poi Rianalizza."));

    for (const auto& d : ris::descrizioneOpzioni()) {
        Riga r;
        r.nome = d.nome;
        r.scelte = d.scelte;
        const juce::String unita = d.unita.empty() ? juce::String() : " (" + ui(ris::trDato(d.unita)) + ")";
        r.etichetta = std::make_unique<juce::Label>(juce::String(), trUi(d.etichetta) + unita);
        const juce::String aiuto = "--" + juce::String(d.nome) + ": " + trUi(d.aiuto);
        r.etichetta->setTooltip(aiuto);
        contenuto_.addAndMakeVisible(*r.etichetta);
        const std::size_t indice = righe_.size();
        if (!d.scelte.empty()) {
            r.scelta = std::make_unique<juce::ComboBox>();
            for (std::size_t k = 0; k < d.scelte.size(); ++k)
                r.scelta->addItem(ui(ris::trDato(d.scelte[k])), int(k) + 1);
            r.scelta->setTooltip(aiuto);
            r.scelta->onChange = [this, indice] { conferma(indice); };
            contenuto_.addAndMakeVisible(*r.scelta);
        } else {
            r.testo = std::make_unique<juce::TextEditor>();
            r.testo->setTooltip(aiuto);
            if (d.facoltativo) r.testo->setTextToShowWhenEmpty(trUi("automatico"), TESTO.withAlpha(0.4f));
            r.testo->onReturnKey = [this, indice] { conferma(indice); };
            r.testo->onFocusLost = [this, indice] { conferma(indice); };
            contenuto_.addAndMakeVisible(*r.testo);
        }
        righe_.push_back(std::move(r));
    }
    vista_.setViewedComponent(&contenuto_, false);
    vista_.setScrollBarsShown(true, false);
    addAndMakeVisible(vista_);
    aggiornaValori();
    startTimerHz(15);
}

void PannelloAnalisi::avviso(const juce::String& testo, bool errore) {
    avviso_.setText(testo, juce::dontSendNotification);
    avviso_.setColour(juce::Label::textColourId, errore ? ERRORE : TESTO);
}

void PannelloAnalisi::conferma(std::size_t indice) {
    Riga& r = righe_[indice];
    std::string valore;
    if (r.scelta) {
        const int k = r.scelta->getSelectedItemIndex();
        if (k < 0 || k >= int(r.scelte.size())) return;
        valore = r.scelte[std::size_t(k)];
    } else {
        valore = r.testo->getText().trim().toStdString();
    }
    const std::string errore = p_.impostaOpzioneAnalisi(r.nome, valore);
    if (!errore.empty()) {
        avviso(juce::String::fromUTF8(errore.c_str()), true);
        if (r.testo) r.testo->setColour(juce::TextEditor::outlineColourId, ERRORE);
        return;
    }
    if (r.testo) r.testo->removeColour(juce::TextEditor::outlineColourId);
}

void PannelloAnalisi::aggiornaValori() {
    versione_ = p_.versione();
    const ris::OpzioniAnalisi op = p_.opzioniAnalisi();
    for (auto& r : righe_) {
        const juce::String v = juce::String::fromUTF8(ris::opzioneComeTesto(op, r.nome).c_str());
        if (r.scelta) {
            const auto it = std::find(r.scelte.begin(), r.scelte.end(), v.toStdString());
            const int k = it == r.scelte.end() ? -1 : int(it - r.scelte.begin());
            if (r.scelta->getSelectedItemIndex() != k) r.scelta->setSelectedItemIndex(k, juce::dontSendNotification);
        } else if (!r.testo->hasKeyboardFocus(true) && r.testo->getText() != v) {
            r.testo->setText(v, false);
        }
    }
}

void PannelloAnalisi::timerCallback() {
    const double a = p_.avanzamentoAnalisi();
    const bool inCorso = a >= 0.0;
    avanzamento_ = inCorso ? a : 0.0;
    barra_.setVisible(inCorso);
    annulla_.setEnabled(inCorso);
    if (p_.versione() != versione_) {
        aggiornaValori();
        const auto tipo = p_.tipoUltimoMessaggio();
        if (tipo != ProcessoreSpectrolith::TipoMessaggio::Generico)
            avviso(juce::String::fromUTF8(p_.ultimoMessaggio().c_str()), tipo == ProcessoreSpectrolith::TipoMessaggio::ErroreAnalisi);
    }
}

void PannelloAnalisi::paint(juce::Graphics& g) { g.fillAll(SFONDO); }

void PannelloAnalisi::resized() {
    auto r = getLocalBounds().reduced(6);
    auto pulsanti = r.removeFromTop(26);
    for (auto* b : {&analizza_, &rianalizza_, &annulla_, &tutto_, &predefiniti_})
        b->setBounds(pulsanti.removeFromLeft(b == &predefiniti_ ? 130 : 100).reduced(2, 0));
    salva_.setBounds(pulsanti.removeFromLeft(240).reduced(2, 0));
    barra_.setBounds(pulsanti.reduced(2, 2));
    r.removeFromTop(4);
    avviso_.setBounds(r.removeFromTop(20));
    r.removeFromTop(4);
    vista_.setBounds(r);
    // Righe in colonne da 300 px.
    const int larghezza = std::max(300, vista_.getWidth() - vista_.getScrollBarThickness());
    const int colonne = std::max(1, larghezza / 300);
    const int perColonna = int((righe_.size() + std::size_t(colonne) - 1) / std::size_t(colonne));
    const int alto = 24, largCol = larghezza / colonne;
    contenuto_.setSize(larghezza, perColonna * alto + 4);
    for (std::size_t i = 0; i < righe_.size(); ++i) {
        const int c = int(i) / perColonna, k = int(i) % perColonna;
        juce::Rectangle<int> cella(c * largCol, k * alto, largCol, alto);
        cella = cella.reduced(4, 1);
        righe_[i].etichetta->setBounds(cella.removeFromLeft(cella.getWidth() * 55 / 100));
        if (righe_[i].scelta) righe_[i].scelta->setBounds(cella);
        else righe_[i].testo->setBounds(cella);
    }
}

// --- Editor ---

EditorSpectrolith::EditorSpectrolith(ProcessoreSpectrolith& p)
    : juce::AudioProcessorEditor(p), p_(p), traiettorie_(p), pannelloAnalisi_(p) {
    for (auto* b : {&analizza_, &analisi_, &sorgente_, &accordatura_, &dodiciTet_, &sessione_, &esporta_, &cartella_, &guida_})
        addAndMakeVisible(*b);
    guida_.setTooltip(trUi("Guida passo passo: come si usa Spectrolith"));
    guida_.setComponentID("guida");
    guida_.onClick = [this] { apriTutorial(0); };
    analizza_.setTooltip(trUi("Analizza un WAV qui, in background: le opzioni sono nella scheda Analisi"));
    analizza_.onClick = [this] { scegliWavDaAnalizzare(); };
    pannelloAnalisi_.onAnalizza = [this] { scegliWavDaAnalizzare(); };
    traiettorie_.onSelezione = [this](double t0, double t1, double f0, double f1) {
        ris::OpzioniAnalisi op = p_.opzioniAnalisi();
        op.inizio = std::max(0.0, std::round(t0 * 1000.0) / 1000.0);
        op.fine = std::round(t1 * 1000.0) / 1000.0;
        op.bandaMin = std::round(f0);
        op.bandaMax = std::round(f1);
        p_.impostaOpzioniAnalisi(op);
        pannelloAnalisi_.aggiornaValori();
        pannelloAnalisi_.avviso(ui(ris::trf("intervallo {}-{} s, banda {}-{} Hz: premi Rianalizza",
                                              {juce::String(op.inizio, 3).toStdString(), juce::String(op.fine, 3).toStdString(),
                                               std::to_string(int(op.bandaMin)), std::to_string(int(op.bandaMax))})));
        schede_.setCurrentTabIndex(1);
    };
    analisi_.setTooltip(trUi("File .sdif prodotto da Analizza o dalla CLI"));
    analisi_.onClick = [this] { scegliFile(trUi("Analisi"), "*.sdif", [this](const juce::File& f) { p_.caricaAnalisi(f); }); };
    sorgente_.onClick = [this] { scegliFile(trUi("Sorgente"), "*.wav;*.wave", [this](const juce::File& f) { p_.caricaSorgente(f); }); };
    accordatura_.onClick = [this] {
        scegliFile(trUi("Accordatura"), "*.ascl;*.scl;*.kbm", [this](const juce::File& f) { p_.caricaAccordatura(f); });
    };
    dodiciTet_.onClick = [this] { p_.togliAccordatura(); };
    sessione_.onClick = [this] { scegliFile(trUi("Sessione"), "*.json", [this](const juce::File& f) { p_.caricaSessione(f); }); };
    esporta_.onClick = [this] {
        scegliFile(trUi("Esporta sessione"), "*.json", [this](const juce::File& f) { p_.esportaSessione(f.withFileExtension("json")); },
                   false, true);
    };
    cartella_.onClick = [this] {
        scegliFile(trUi("Cartella del progetto"), {}, [this](const juce::File& f) { p_.impostaCartellaProgetto(f); }, true);
    };

    addAndMakeVisible(etichettaVarianti_);
    for (int i = 0; i < ris::N_VARIANTI; ++i) {
        const juce::String nome = juce::String::charToString(juce::juce_wchar('A' + i));
        richiama_[std::size_t(i)].setButtonText(nome);
        richiama_[std::size_t(i)].setTooltip(ui(ris::trf("Richiama la variante {}", {nome.toStdString()})));
        richiama_[std::size_t(i)].onClick = [this, i] { p_.richiamaVariante(i); };
        salva_[std::size_t(i)].setButtonText(ui(ris::trf("salva {}", {nome.toStdString()})));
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
    schede_.addTab(trUi("Parametri"), SFONDO, parametri_.get(), false);
    schede_.addTab(trUi("Analisi"), SFONDO, &pannelloAnalisi_, false);
    schede_.setTabBarDepth(26);
    schede_.setComponentID("schede");
    addAndMakeVisible(schede_);

    setResizable(true, true);
    setResizeLimits(760, 560, 2400, 1800);
    setSize(980, 760);
    aggiornaStato();
    startTimerHz(10);
    if (!p_.tutorialVisto()) apriTutorial(p_.passoTutorial());
    if (p_.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        juce::MessageManager::callAsync([] { preferisciAsioSeNonConfigurato(); });
}

EditorSpectrolith::~EditorSpectrolith() { stopTimer(); }

void EditorSpectrolith::paint(juce::Graphics& g) {
    g.fillAll(SFONDO);
    if (trascinamento_) {
        g.setColour(ACCENTO);
        g.drawRect(getLocalBounds(), 3);
    }
}

void EditorSpectrolith::resized() {
    auto r = getLocalBounds().reduced(8);
    auto riga = r.removeFromTop(28);
    guida_.setBounds(riga.removeFromRight(32).reduced(2, 0));
    const int larga = (riga.getWidth() - 60) / 7;
    for (auto* b : {&analizza_, &analisi_, &sorgente_, &accordatura_, &dodiciTet_, &sessione_, &esporta_, &cartella_}) {
        b->setBounds(riga.removeFromLeft(b == &dodiciTet_ ? 60 : larga).reduced(2, 0));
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
    schede_.setBounds(r);
    if (tutorial_) tutorial_->setBounds(getLocalBounds());
}

void EditorSpectrolith::scegliWavDaAnalizzare() {
    scegliFile(trUi("WAV da analizzare"), "*.wav;*.wave", [this](const juce::File& f) {
        pannelloAnalisi_.avviso(juce::String::fromUTF8(p_.analizza(f).c_str()));
    });
}

bool EditorSpectrolith::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files)
        if (estensioneAccettata(f)) return true;
    return false;
}

void EditorSpectrolith::filesDropped(const juce::StringArray& files, int, int) {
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
    // Un WAV senza un'analisi .sdif insieme si analizza qui; con l'.sdif è la sua sorgente.
    bool conSdif = false;
    for (const auto& f : files) conSdif = conSdif || f.endsWithIgnoreCase(".sdif");
    bool analizzato = false;
    for (const auto& f : ordinati) {
        const juce::File file(f);
        const auto est = file.getFileExtension().toLowerCase();
        if (!conSdif && (est == ".wav" || est == ".wave")) {
            if (!analizzato) pannelloAnalisi_.avviso(juce::String::fromUTF8(p_.analizza(file).c_str()));
            analizzato = true; // uno solo: un secondo WAV annullerebbe il primo
            continue;
        }
        p_.caricaFile(file);
    }
    repaint();
}

void EditorSpectrolith::scegliFile(const juce::String& titolo, const juce::String& filtri,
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

void EditorSpectrolith::timerCallback() {
    if (p_.versione() != versione_) aggiornaStato();
    const auto& s = p_.motore().stato();
    if (s.vociAttive.load() > 0) notaSuonata_ = true;
    daEliminare_.reset();
    contatori_.setText(ui(ris::trf("voci {}   oscillatori {}   esclusi per capacità {}",
                                     {std::to_string(s.vociAttive.load()), std::to_string(s.oscillatori.load()),
                                      std::to_string(s.esclusiPerCapacita.load())})),
                       juce::dontSendNotification);
    contatori_.setColour(juce::Label::textColourId, s.esclusiPerCapacita.load() > 0 ? ACCENTO : TESTO);
}

void EditorSpectrolith::aggiornaStato() {
    versione_ = p_.versione();
    const ris::Sessione s = p_.sessioneCorrente();
    const ris::RapportoDipendenze r = p_.rapporto();
    juce::String t;
    auto riga = [&t](const std::string& x) { t << juce::String::fromUTF8(x.c_str()) << "\n"; };
    using ris::tr;
    using ris::trf;
    const std::string nomeAnalisi = !s.analisi.nome.empty() ? s.analisi.nome
                                    : s.opzioniAnalisi.empty() ? tr("(senza nome)")
                                                               : trf("fatta qui da {}", {s.sorgente.nome});
    riga(trf("analisi: {}", {r.analisiDisponibile ? nomeAnalisi + " — " + r.analisiDa
                                                  : tr(s.analisi.vuota() && s.analisiDati.empty() ? "nessuna" : "MANCANTE")}));
    riga(trf("sorgente: {}", {s.sorgente.vuota()        ? tr("nessuna")
                              : r.sorgenteDisponibile ? s.sorgente.nome + " — " + r.sorgenteDa
                                                      : trf("{} — NON TROVATA (l'uscita «originale» tace)", {s.sorgente.nome})}));
    riga(trf("accordatura: {}", {s.accordatura.nome() + " — " + ris::trDato(s.accordatura.descrizione())}));
    riga(trf("cartella progetto: {}", {p_.cartellaProgetto() == juce::File() ? tr("non impostata")
                                                                           : p_.cartellaProgetto().getFullPathName().toStdString()}));
    for (const auto& m : r.mancanti) riga(trf("MANCA: {}", {m}));
    for (const auto& m : r.messaggi) riga(m);
    std::string varianti;
    for (int i = 0; i < ris::N_VARIANTI; ++i)
        varianti += p_.haVariante(i) ? std::string(1, char('A' + i)) + (s.varianteAttiva == i ? "* " : " ") : "- ";
    riga(trf("varianti: {}", {varianti}));
    if (!p_.ultimoMessaggio().empty()) riga("» " + p_.ultimoMessaggio());
    stato_.setText(t, false);
    stato_.setColour(juce::TextEditor::textColourId, r.mancanti.empty() ? TESTO : ERRORE);
    stato_.applyColourToAllText(r.mancanti.empty() ? TESTO : ERRORE);
    for (int i = 0; i < ris::N_VARIANTI; ++i) richiama_[std::size_t(i)].setEnabled(p_.haVariante(i));
}

// --- Guida passo passo ---

void EditorSpectrolith::apriTutorial(int passo) {
    notaSuonata_ = false;
    tutorial_ = std::make_unique<Tutorial>(passiTutorial(), passo);
    tutorial_->onCambioPasso = [this](int n) { p_.impostaPassoTutorial(n); };
    tutorial_->onChiudi = [this](bool finita) { chiudiTutorial(finita); };
    addAndMakeVisible(*tutorial_);
    tutorial_->setBounds(getLocalBounds());
    tutorial_->toFront(false);
    tutorial_->vaiA(tutorial_->passo());
}

void EditorSpectrolith::chiudiTutorial(bool) {
    // Finita o chiusa, non si riapre più da sola: resta il pulsante «?».
    p_.segnaTutorialVisto();
    p_.impostaPassoTutorial(0);
    // Si chiude dal clic di un suo pulsante: la si toglie ora e la si distrugge al
    // prossimo giro del timer, fuori dal suo stesso onClick.
    if (tutorial_) removeChildComponent(tutorial_.get());
    daEliminare_ = std::move(tutorial_);
    schede_.setCurrentTabIndex(0);
}

std::vector<PassoTutorial> EditorSpectrolith::passiTutorial() {
    auto u = [](const char* t) { return trUi(t); };
    const bool standalone = p_.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
    auto bersaglio = [](juce::Component& c) { return [&c] { return &c; }; };
    std::vector<PassoTutorial> v;

    v.push_back({u("Benvenuto in Spectrolith"),
                 u("Spectrolith analizza un suono registrato, lo scompone in parziali (le singole frequenze che "
                   "cambiano nel tempo) più un residuo di rumore, e lo risuona come strumento: ogni nota "
                   "traspone il materiale, e la lettura nel tempo è indipendente dall'altezza.\n\n"
                   "In pochi passi: cartella progetto, carica un suono, guarda il grafico, regola l'analisi, "
                   "scegli l'accordatura, suona, salva le varianti.\n\n"
                   "Durante la guida il controllo in evidenza si può usare. Puoi riaprirla quando vuoi con il "
                   "pulsante «?» in alto a destra."),
                 nullptr, nullptr, nullptr, {}});

    v.push_back({u("Cartella progetto"),
                 u("Premi «Cartella progetto…» e scegli la cartella in cui tieni i suoni e le accordature dei "
                   "tuoi progetti. Si imposta una volta per computer: i percorsi vengono salvati relativi a "
                   "questa cartella, così il progetto ritrova i file anche se lo apri su un altro computer o "
                   "sposti la cartella."),
                 bersaglio(cartella_), nullptr, [this] { return p_.cartellaProgetto() != juce::File(); },
                 u("Non è obbligatoria, ma senza i progetti non ritrovano i file spostati.")});

    v.push_back({u("Carica un suono"),
                 u("Trascina un file WAV su questa finestra, oppure premi «Analizza…». L'analisi parte in "
                   "background: puoi continuare a suonare con quella di prima e annullarla quando vuoi.\n\n"
                   "Se hai già un'analisi .sdif, trascinala o usa «Apri analisi…»: insieme al suo WAV, la "
                   "sorgente non viene rianalizzata."),
                 bersaglio(analizza_), nullptr, [this] { return p_.motore().modello() != nullptr; },
                 u("Manca ancora un'analisi: trascina un WAV per continuare con il tuo materiale.")});

    v.push_back({u("Il grafico tempo-frequenza"),
                 u("Ogni linea è una parziale: in orizzontale il tempo della sorgente, in verticale la "
                   "frequenza in scala logaritmica. Mentre suoni, le testine delle voci compaiono in giallo; "
                   "la regione ciclica, se attiva, è in chiaro.\n\n"
                   "Trascinando un rettangolo qui scegli l'intervallo di tempo e la banda di frequenza "
                   "della prossima analisi."),
                 bersaglio(traiettorie_), nullptr, nullptr, {}});

    v.push_back({u("La scheda Analisi"),
                 u("Qui ci sono le opzioni dell'analisi, con gli stessi nomi e valori della riga di comando: "
                   "passa con il mouse su un campo per la spiegazione. Dopo aver cambiato un'opzione o "
                   "trascinato un rettangolo sul grafico, premi «Rianalizza».\n\n"
                   "«Tutto il file» annulla intervallo e banda; «Valori predefiniti» riporta tutte le opzioni "
                   "ai valori iniziali. L'analisi resta salvata nel progetto: il .sdif accanto alla sorgente "
                   "serve solo se vuoi usarla altrove."),
                 bersaglio(pannelloAnalisi_), [this] { schede_.setCurrentTabIndex(1); }, nullptr, {}});

    v.push_back({u("Accordatura"),
                 u("Premi «Accordatura…» o trascina un file .ascl, oppure un .kbm con lo .scl accanto. "
                   "«12-TET» torna al temperamento equabile.\n\n"
                   "Con il 12-TET la nota 60 suona il materiale alla sua altezza originale (il «riferimento»). "
                   "Con un .ascl o un .kbm valgono le frequenze del file. Se l'host accorda già le note (per "
                   "esempio l'accordatura di Live 12 con MPE), lascia qui il 12-TET: altrimenti "
                   "l'intonazione si applica due volte."),
                 bersaglio(accordatura_), nullptr, nullptr, {}});

    v.push_back({u("Suona"),
                 standalone
                     ? u("Collega una tastiera MIDI: in «Options → Audio/MIDI Settings…» scegli la scheda "
                         "audio, la frequenza di campionamento e l'ingresso MIDI. Poi suona una nota.\n\n"
                         "Qui sotto vedi le voci attive, gli oscillatori e quelli esclusi per capacità: "
                         "in giallo quando il limite di oscillatori taglia qualcosa.")
                     : u("Spectrolith è uno strumento: mettilo su una traccia MIDI e suona la tastiera o una "
                         "clip.\n\n"
                         "Qui sotto vedi le voci attive, gli oscillatori e quelli esclusi per capacità: "
                         "in giallo quando il limite di oscillatori taglia qualcosa."),
                 bersaglio(contatori_), nullptr, [this] { return notaSuonata_; },
                 u("Suona una nota per vedere le voci attive.")});

    v.push_back({u("I parametri"),
                 u("Nella scheda «Parametri» ci sono tutti i controlli, gli stessi che l'host può "
                   "automatizzare. I primi da provare:\n"
                   "• Velocità di lettura: 0,5 raddoppia le durate senza trasporre; negativa legge al "
                   "contrario; Sosta congela lo spettro.\n"
                   "• Testina: libera (ogni nota parte da Posizione), posizione (la muovi tu) o trasporto "
                   "(segue il tempo dell'host).\n"
                   "• I gruppi basso, medio e alto: livello, velocità, ritardo e trasposizione separati.\n"
                   "• Densità, Equilibrio spettrale, Toni/soffio e il Pedale."),
                 bersaglio(schede_), [this] { schede_.setCurrentTabIndex(0); }, nullptr, {}});

    v.push_back({u("Varianti A-D"),
                 u("«salva A» memorizza tutti i parametri nella variante A; il pulsante «A» li richiama. "
                   "Le varianti si salvano nel progetto insieme all'analisi, alla sorgente e all'accordatura."),
                 bersaglio(salva_[0]), nullptr, nullptr, {}});

    v.push_back({u("Stato e file mancanti"),
                 u("Qui vedi analisi, sorgente, accordatura e cartella progetto in uso. Se riapri un progetto "
                   "e un file non si trova, compare in rosso: il resto suona lo stesso. Imposta la cartella "
                   "progetto o trascina di nuovo il file mancante."),
                 bersaglio(stato_), nullptr, nullptr, {}});

    v.push_back({u("Fatto"),
                 standalone
                     ? u("Per tenere più stati usa «Esporta sessione…» e «Apri sessione…»; l'app ricorda "
                         "l'ultimo stato alla chiusura.\n\nLa guida si riapre dal pulsante «?». I dettagli "
                         "sono nel README.")
                     : u("Quando salvi il progetto nell'host, Spectrolith salva con lui la sessione completa. "
                         "Le uscite separate (Tonale, Rumore, Pedale, Originale) si prendono come uscite "
                         "aggiuntive dello strumento nel mixer dell'host.\n\n"
                         "La guida si riapre dal pulsante «?». I dettagli sono nel README."),
                 bersaglio(guida_), nullptr, nullptr, {}});
    return v;
}
