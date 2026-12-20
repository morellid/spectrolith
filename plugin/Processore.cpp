#include "Processore.h"

#include "spectrolith/lingua.h"

#include "Editor.h"

#include "spectrolith/analisi.h"
#include "spectrolith/percorsi.h"

#include <chrono>
#include <map>

using namespace ris;

namespace {

struct GruppoParametri {
    const char* id;
    const char* nome;
    int da, a; // estremi inclusi, nell'ordine di ris::P
};

// L'ordine dei parametri per l'host è quello di ris::P: i gruppi lo seguono.
const GruppoParametri GRUPPI[] = {
    {"lettura", "Lettura", P_MODO_TESTINA, P_RIALLINEA},
    {"gruppi", "Gruppi di parziali", P_DIVISIONE_1_HZ, P_G3_PULSA},
    {"spettro", "Spettro", P_DENSITA, P_PROFILO},
    {"intonazione", "Intonazione", P_RIFERIMENTO_HZ, P_PEDALE_ST},
    {"inviluppo", "Inviluppo", P_ATTACCO_MS, P_VELOCITY},
    {"pulsazione", "Pulsazione", P_PULSAZIONE, P_IMP_ACCENTO},
    {"spazio", "Spazio e uscite", P_LARGHEZZA, P_ORIGINALE_DB},
    {"modulazione", "Modulazione", P_LFO1_FORMA, P_M4_QUANTITA},
    {"voci", "Voci", P_VOCI, P_CAPACITA},
};

// I nomi dei parametri dei gruppi e degli slot sono composti nel motore
// («Livello basso», «Forma LFO 1»): si traducono a pezzi.
std::string nomeParametro(const std::string& nome) {
    if (lingua() == Lingua::Italiano) return nome;
    for (const char* g : {"basso", "medio", "alto"}) {
        const std::string fine = std::string(" ") + g;
        if (nome.size() > fine.size() && nome.compare(nome.size() - fine.size(), fine.size(), fine) == 0)
            return tr(nome.substr(0, nome.size() - fine.size())) + " (" + tr(g) + ")";
    }
    for (const char* slot : {" LFO ", " mod "}) {
        const std::size_t k = nome.rfind(slot);
        if (k != std::string::npos && k > 0) return tr(nome.substr(0, k)) + nome.substr(k);
    }
    return tr(nome);
}

std::unique_ptr<juce::RangedAudioParameter> creaParametro(int i) {
    const SpecParametro& s = specifiche()[static_cast<std::size_t>(i)];
    const juce::ParameterID id{s.id, 1};
    const juce::String nome = juce::String::fromUTF8(nomeParametro(s.nome).c_str());
    const juce::String unita = juce::String::fromUTF8(trDato(s.unita).c_str());
    switch (s.tipo) {
        case TipoParametro::Scelta: {
            juce::StringArray scelte;
            for (const auto& c : s.scelte) scelte.add(juce::String::fromUTF8(trDato(c).c_str()));
            return std::make_unique<juce::AudioParameterChoice>(
                id, nome, scelte, int(s.predefinito),
                juce::AudioParameterChoiceAttributes().withAutomatable(s.automatizzabile));
        }
        case TipoParametro::Interruttore:
            return std::make_unique<juce::AudioParameterBool>(
                id, nome, s.predefinito > 0.5f, juce::AudioParameterBoolAttributes().withAutomatable(s.automatizzabile));
        case TipoParametro::Intero:
            return std::make_unique<juce::AudioParameterInt>(
                id, nome, int(s.minimo), int(s.massimo), int(s.predefinito),
                juce::AudioParameterIntAttributes().withLabel(unita).withAutomatable(s.automatizzabile));
        case TipoParametro::Continuo:
        default: {
            // La curva (inclinazione) è quella della tabella: host, sessioni e CLI vedono gli stessi valori.
            juce::NormalisableRange<float> intervallo(
                s.minimo, s.massimo, [i](float, float, float n) { return valoreReale(i, n); },
                [i](float, float, float v) { return valoreNormalizzato(i, v); },
                [i](float, float, float v) { return limita(i, v); });
            const bool intervalloAmpio = s.massimo - s.minimo >= 100.0f;
            return std::make_unique<juce::AudioParameterFloat>(
                id, nome, intervallo, s.predefinito,
                juce::AudioParameterFloatAttributes()
                    .withLabel(unita)
                    .withAutomatable(s.automatizzabile)
                    .withStringFromValueFunction([intervalloAmpio](float v, int) {
                        return juce::String(v, intervalloAmpio ? 1 : 3);
                    }));
        }
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout creaLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& g : GRUPPI) {
        auto gruppo = std::make_unique<juce::AudioProcessorParameterGroup>(g.id, juce::String::fromUTF8(tr(g.nome).c_str()), " | ");
        for (int i = g.da; i <= g.a; ++i) gruppo->addChild(creaParametro(i));
        layout.add(std::move(gruppo));
    }
    return layout;
}


std::unique_ptr<juce::PropertiesFile> impostazioni() {
    juce::PropertiesFile::Options o;
    o.applicationName = "Spectrolith";
    o.folderName = "Controtempo";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile>(o);
}

// Lingua dell'interfaccia: SPECTROLITH_LINGUA se c'è, altrimenti quella del sistema.
// Inglese per ogni lingua che non sia l'italiano.
void impostaLinguaDelSistema() {
    const juce::String scelta = juce::SystemStats::getEnvironmentVariable("SPECTROLITH_LINGUA", {});
    const juce::String codice = scelta.isNotEmpty() ? scelta : juce::SystemStats::getUserLanguage();
    impostaLingua(linguaDaCodice(codice.toStdString()));
}

bool senzaImpostazioni() {
    return juce::SystemStats::getEnvironmentVariable("SPECTROLITH_SENZA_IMPOSTAZIONI", {}).isNotEmpty();
}

// Senza file di impostazioni la guida vista vale per il processo.
std::atomic<bool> tutorialVistoInMemoria{false};

std::string utf8(const juce::File& f) { return f.getFullPathName().toStdString(); }

std::map<std::string, std::string> opzioniInMappa(const OpzioniAnalisi& op) {
    std::map<std::string, std::string> m;
    for (const auto& d : descrizioneOpzioni()) m[d.nome] = opzioneComeTesto(op, d.nome);
    return m;
}

// Valori sconosciuti o non validi (sessione di un'altra versione) restano al predefinito.
OpzioniAnalisi opzioniDaMappa(const std::map<std::string, std::string>& m) {
    OpzioniAnalisi op;
    for (const auto& [k, v] : m) {
        try {
            impostaOpzione(op, k, v);
        } catch (const std::exception&) {
        }
    }
    return op;
}

} // namespace

// Analisi di un WAV su un thread a bassa priorità. Controlla l'annullamento
// a ogni avanzamento (ogni 8 frame), quindi si ferma in pochi millisecondi.
class ProcessoreSpectrolith::LavoroAnalisi : public juce::Thread {
public:
    LavoroAnalisi(ProcessoreSpectrolith& p, juce::File wav, OpzioniAnalisi op, int generazione)
        : juce::Thread("Spectrolith: analisi"), p_(p), wav_(std::move(wav)), op_(std::move(op)), generazione_(generazione) {}
    ~LavoroAnalisi() override { stopThread(10000); }

    void run() override {
        const auto inizio = std::chrono::steady_clock::now();
        auto attuale = [this] { return p_.generazione_.load() == generazione_; };
        try {
            // Si ferma da sola anche se nel frattempo si è caricato altro (generazione cambiata).
            const Analisi a = analizzaFile(utf8(wav_), op_, [this, &attuale](double v) {
                if (!attuale()) return false;
                p_.avanzamento_.store(0.95 * v);
                return !threadShouldExit();
            });
            if (threadShouldExit()) throw AnalisiAnnullata();
            std::vector<std::uint8_t> dati = scriviSdif(a);
            int inclusi = 0;
            for (const auto& pz : a.parziali) inclusi += pz.esclusa ? 0 : 1;
            const double secondi = std::chrono::duration<double>(std::chrono::steady_clock::now() - inizio).count();
            const std::string riassunto =
                trf("analisi pronta: {}, {} parziali, {} s analizzati in {} s",
                    {wav_.getFileName().toStdString(), std::to_string(inclusi), juce::String(a.durata(), 2).toStdString(),
                     juce::String(secondi, 1).toStdString()});
            p_.installaAnalisi(std::move(dati), wav_, op_, generazione_, riassunto);
        } catch (const AnalisiAnnullata&) {
            if (attuale()) p_.imposta(tr("analisi annullata: resta quella di prima"), TipoMessaggio::Analisi);
        } catch (const std::exception& e) {
            if (attuale()) p_.imposta(trf("analisi non riuscita: {}", {e.what()}), TipoMessaggio::ErroreAnalisi);
        }
        if (attuale()) p_.avanzamento_.store(-1.0);
    }

private:
    ProcessoreSpectrolith& p_;
    juce::File wav_;
    OpzioniAnalisi op_;
    int generazione_;
};

juce::AudioProcessor::BusesProperties ProcessoreSpectrolith::proprietaBus() {
    const auto stereo = juce::AudioChannelSet::stereo();
    return juce::AudioProcessor::BusesProperties()
        .withOutput(juce::String::fromUTF8(tr("Principale").c_str()), stereo, true)
        .withOutput(juce::String::fromUTF8(tr("Tonale").c_str()), stereo, true)
        .withOutput(juce::String::fromUTF8(tr("Rumore").c_str()), stereo, true)
        .withOutput(juce::String::fromUTF8(tr("Pedale").c_str()), stereo, true)
        .withOutput(juce::String::fromUTF8(tr("Originale").c_str()), stereo, true);
}

ProcessoreSpectrolith::ProcessoreSpectrolith()
    : juce::AudioProcessor((impostaLinguaDelSistema(), proprietaBus())), parametri_(*this, nullptr, "risintesi", creaLayout()) {
    for (int i = 0; i < N_PARAMETRI; ++i) {
        const auto& id = specifiche()[static_cast<std::size_t>(i)].id;
        grezzi_.push_back(parametri_.getRawParameterValue(id));
        ranged_.push_back(parametri_.getParameter(id));
        jassert(grezzi_.back() != nullptr && ranged_.back() != nullptr);
    }
    eventi_.reserve(4096);
    if (!senzaImpostazioni()) {
        const juce::String c = impostazioni()->getValue("cartella_progetto");
        if (c.isNotEmpty() && juce::File::isAbsolutePath(c)) cartellaProgetto_ = juce::File(c);
    }
}

ProcessoreSpectrolith::~ProcessoreSpectrolith() { annullaAnalisi(); }

void ProcessoreSpectrolith::prepareToPlay(double sampleRate, int samplesPerBlock) {
    motore_.prepara(sampleRate, samplesPerBlock);
}

bool ProcessoreSpectrolith::isBusesLayoutSupported(const BusesLayout& layout) const {
    if (!layout.inputBuses.isEmpty()) return false;
    if (layout.outputBuses.size() != N_BUS) return false;
    if (layout.outputBuses[0] != juce::AudioChannelSet::stereo()) return false;
    for (int b = 1; b < layout.outputBuses.size(); ++b) {
        const auto& c = layout.outputBuses[b];
        if (!c.isDisabled() && c != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void ProcessoreSpectrolith::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals senzaDenormali;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n <= 0) return;

    auto& valori = motore_.parametri();
    for (std::size_t i = 0; i < grezzi_.size(); ++i) valori[i] = grezzi_[i]->load(std::memory_order_relaxed);

    eventi_.clear();
    for (const auto m : midi) {
        if (m.numBytes < 1 || m.numBytes > 3 || m.data[0] < 0x80 || m.data[0] >= 0xF0) continue;
        if (eventi_.size() == eventi_.capacity()) break; // niente allocazioni nel thread audio
        EventoMidi e;
        e.campione = juce::jlimit(0, n - 1, m.samplePosition);
        for (int k = 0; k < m.numBytes; ++k) e.byte[k] = m.data[k];
        eventi_.push_back(e);
    }

    Trasporto t;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            t.inRiproduzione = pos->getIsPlaying();
            if (const auto bpm = pos->getBpm()) t.bpm = *bpm > 0 ? *bpm : 120.0;
            const auto ppq = pos->getPpqPosition();
            const auto sec = pos->getTimeInSeconds();
            if (ppq || sec) {
                t.valido = true;
                t.ppq = ppq ? *ppq : *sec * t.bpm / 60.0;
                t.secondi = sec ? *sec : *ppq * 60.0 / t.bpm;
            }
        }
    }

    Uscite u;
    auto collega = [&](int b, float* (&destinazione)[2]) {
        if (b >= getBusCount(false) || !getBus(false, b)->isEnabled()) return;
        auto bb = getBusBuffer(buffer, false, b);
        if (bb.getNumChannels() < 2) return;
        destinazione[0] = bb.getWritePointer(0);
        destinazione[1] = bb.getWritePointer(1);
    };
    collega(BUS_PRINCIPALE, u.principale);
    collega(BUS_TONALE, u.tonale);
    collega(BUS_RUMORE, u.rumore);
    collega(BUS_PEDALE, u.pedale);
    collega(BUS_ORIGINALE, u.originale);
    if (u.principale[0] == nullptr) return;
    motore_.elabora(u, n, eventi_.data(), static_cast<int>(eventi_.size()), t);
}

juce::AudioProcessorEditor* ProcessoreSpectrolith::createEditor() { return new EditorSpectrolith(*this); }

// --- Stato ---

ValoriParametri ProcessoreSpectrolith::valoriAttuali() const {
    ValoriParametri v{};
    for (std::size_t i = 0; i < grezzi_.size(); ++i) v[i] = grezzi_[i]->load();
    return v;
}

void ProcessoreSpectrolith::applicaValori(const ValoriParametri& valori) {
    for (int i = 0; i < N_PARAMETRI; ++i) {
        auto* p = ranged_[static_cast<std::size_t>(i)];
        p->setValueNotifyingHost(p->convertTo0to1(limita(i, valori[static_cast<std::size_t>(i)])));
    }
}

Sessione ProcessoreSpectrolith::sessioneCorrente() const {
    const juce::ScopedLock g(blocco_);
    Sessione s = sessione_;
    s.parametri = valoriAttuali();
    return s;
}

RapportoDipendenze ProcessoreSpectrolith::rapporto() const {
    const juce::ScopedLock g(blocco_);
    return rapporto_;
}

std::string ProcessoreSpectrolith::ultimoMessaggio() const {
    const juce::ScopedLock g(blocco_);
    return messaggio_;
}

ProcessoreSpectrolith::TipoMessaggio ProcessoreSpectrolith::tipoUltimoMessaggio() const {
    const juce::ScopedLock g(blocco_);
    return tipoMessaggio_;
}

void ProcessoreSpectrolith::imposta(std::string messaggio, TipoMessaggio tipo) {
    {
        const juce::ScopedLock g(blocco_);
        messaggio_ = std::move(messaggio);
        tipoMessaggio_ = tipo;
    }
    ++versione_;
}

void ProcessoreSpectrolith::getStateInformation(juce::MemoryBlock& dest) {
    const std::string json = sessioneInJson(sessioneCorrente(), true);
    dest.append(json.data(), json.size());
}

void ProcessoreSpectrolith::setStateInformation(const void* data, int sizeInBytes) {
    if (data == nullptr || sizeInBytes <= 0) return;
    Sessione s;
    try {
        s = sessioneDaJson(std::string(static_cast<const char*>(data), static_cast<std::size_t>(sizeInBytes)));
    } catch (const std::exception& e) {
        imposta(trf("stato non leggibile, ignorato: {}", {e.what()}));
        return;
    }
    applicaValori(s.parametri);
    superaAnalisi();
    {
        const juce::ScopedLock g(blocco_);
        sessione_ = std::move(s);
        ricaricaModello();
    }
    imposta(tr("stato richiamato"));
}

std::vector<std::string> ProcessoreSpectrolith::radici() const {
    std::vector<std::string> r;
    if (cartellaProgetto_.isDirectory()) r.push_back(utf8(cartellaProgetto_));
    return r;
}

// Con blocco_ già preso.
void ProcessoreSpectrolith::ricaricaModello() {
    RapportoDipendenze r;
    std::shared_ptr<Modello> m;
    // Un'analisi trovata su disco viene incorporata: al prossimo salvataggio il Set la contiene.
    if (sessione_.analisiDati.empty() && !sessione_.analisi.vuota()) {
        std::vector<std::string> rad = radici();
        if (!sessione_.cartellaProgetto.empty()) rad.push_back(sessione_.cartellaProgetto);
        const Risoluzione ris = risolvi(sessione_.analisi, rad, FileSystem::reale());
        if (ris.trovata) {
            try {
                std::vector<std::uint8_t> dati = leggiFileBinario(ris.percorso);
                leggiSdif(dati);
                sessione_.analisiDati = std::move(dati);
                r.messaggi.push_back(trf("analisi letta da {} ({}) e incorporata", {ris.percorso, trDato(ris.come)}));
            } catch (const std::exception& e) {
                r.messaggi.push_back(trf("analisi non leggibile: {}", {e.what()}));
            }
        }
    }
    try {
        m = caricaModello(sessione_, radici(), FileSystem::reale(), r);
    } catch (const std::exception& e) {
        r.messaggi.push_back(e.what());
    }
    motore_.sostituisciModello(m);
    motore_.impostaAccordatura(sessione_.accordatura);
    rapporto_ = std::move(r);
    ++versione_;
}

// --- Caricamenti ---

std::string ProcessoreSpectrolith::caricaFile(const juce::File& file) {
    const juce::String est = file.getFileExtension().toLowerCase();
    if (est == ".sdif") return caricaAnalisi(file);
    if (est == ".wav" || est == ".wave") return caricaSorgente(file);
    if (est == ".ascl" || est == ".scl" || est == ".kbm") return caricaAccordatura(file);
    if (est == ".json") return caricaSessione(file);
    const std::string m = trf("tipo di file non riconosciuto: {} (servono .sdif, .wav, .ascl, .scl, .kbm o .json)",
                              {file.getFileName().toStdString()});
    imposta(m);
    return m;
}

std::string ProcessoreSpectrolith::caricaAnalisi(const juce::File& file) {
    const std::string percorso = utf8(file);
    std::string m;
    TipoMessaggio tipo = TipoMessaggio::ErroreAnalisi;
    try {
        std::vector<std::uint8_t> dati = leggiFileBinario(percorso);
        const Analisi a = leggiSdif(dati);
        superaAnalisi();
        const juce::ScopedLock g(blocco_);
        if (cartellaProgetto_.isDirectory()) sessione_.cartellaProgetto = utf8(cartellaProgetto_);
        std::vector<std::string> rad = radici();
        if (!sessione_.cartellaProgetto.empty()) rad.push_back(sessione_.cartellaProgetto);
        const FileSystem fs = FileSystem::reale();
        sessione_.analisiDati = std::move(dati);
        sessione_.analisi = descriviDipendenza(percorso, rad, fs);
        // La sorgente indicata dall'analisi, se c'è: la si cerca come le altre dipendenze.
        const std::string sp = a.metaTesto("sorgente_percorso");
        if (!sp.empty()) {
            Dipendenza d;
            d.percorso = sp;
            d.nome = a.metaTesto("sorgente_nome").empty() ? nomeFile(sp) : a.metaTesto("sorgente_nome");
            d.sha256 = a.metaTesto("sorgente_sha256");
            for (const auto& r : rad)
                if (d.relativo.empty()) d.relativo = relativo(sp, r);
            sessione_.sorgente = d;
        }
        ricaricaModello();
        m = trf("analisi caricata: {}, {} parziali, {} s",
                {nomeFile(percorso), std::to_string(a.parziali.size()), juce::String(a.durata(), 2).toStdString()});
        tipo = TipoMessaggio::Analisi;
    } catch (const std::exception& e) {
        m = trf("analisi non caricata: {}", {e.what()});
    }
    imposta(m, tipo);
    return m;
}

std::string ProcessoreSpectrolith::caricaSorgente(const juce::File& file) {
    const std::string percorso = utf8(file);
    std::string m;
    try {
        const juce::ScopedLock g(blocco_);
        std::vector<std::string> rad = radici();
        if (!sessione_.cartellaProgetto.empty()) rad.push_back(sessione_.cartellaProgetto);
        sessione_.sorgente = descriviDipendenza(percorso, rad, FileSystem::reale());
        ricaricaModello();
        m = trf("sorgente: {}", {nomeFile(percorso)});
        if (auto mod = motore_.modello()) {
            const std::string atteso = mod->analisi.metaTesto("sorgente_sha256");
            if (!atteso.empty() && atteso != sessione_.sorgente.sha256)
                m += tr(" (attenzione: non è il file da cui è stata fatta l'analisi)");
        }
        if (!rapporto_.sorgenteDisponibile) m += tr(" (non leggibile come WAV)");
    } catch (const std::exception& e) {
        m = trf("sorgente non caricata: {}", {e.what()});
    }
    imposta(m);
    return m;
}

std::string ProcessoreSpectrolith::caricaAccordatura(const juce::File& file) {
    const std::string percorso = utf8(file);
    std::string m;
    try {
        Accordatura a = leggiAccordatura(percorso);
        const juce::ScopedLock g(blocco_);
        sessione_.accordatura = a;
        sessione_.accordaturaPercorso = percorso;
        motore_.impostaAccordatura(a);
        m = trf("accordatura: {} ({})", {a.nome(), trDato(a.descrizione())});
    } catch (const std::exception& e) {
        m = trf("accordatura non caricata: {}", {e.what()});
    }
    imposta(m);
    return m;
}

void ProcessoreSpectrolith::togliAccordatura() {
    {
        const juce::ScopedLock g(blocco_);
        sessione_.accordatura = Accordatura();
        sessione_.accordaturaPercorso.clear();
        motore_.impostaAccordatura(sessione_.accordatura);
    }
    imposta(trf("accordatura: {}", {"12-TET"}));
}

std::string ProcessoreSpectrolith::caricaSessione(const juce::File& file) {
    juce::MemoryBlock dati;
    if (!file.loadFileAsData(dati)) {
        imposta(trf("sessione non leggibile: {}", {utf8(file)}));
        return ultimoMessaggio();
    }
    setStateInformation(dati.getData(), static_cast<int>(dati.getSize()));
    const std::string m = ultimoMessaggio() == tr("stato richiamato") ? trf("sessione caricata: {}", {nomeFile(utf8(file))}) : ultimoMessaggio();
    imposta(m);
    return m;
}

std::string ProcessoreSpectrolith::esportaSessione(const juce::File& file) {
    const std::string json = sessioneInJson(sessioneCorrente(), true);
    const std::string m = file.replaceWithData(json.data(), json.size()) ? trf("sessione esportata: {}", {nomeFile(utf8(file))})
                                                                       : trf("impossibile scrivere {}", {utf8(file)});
    imposta(m);
    return m;
}

void ProcessoreSpectrolith::impostaCartellaProgetto(const juce::File& cartella, bool ricorda) {
    {
        const juce::ScopedLock g(blocco_);
        cartellaProgetto_ = cartella;
        ricaricaModello();
    }
    if (ricorda) {
        auto p = impostazioni();
        p->setValue("cartella_progetto", cartella.getFullPathName());
        p->saveIfNeeded();
    }
    imposta(trf("cartella progetto: {}", {utf8(cartella)}));
}

bool ProcessoreSpectrolith::tutorialVisto() const {
    if (senzaImpostazioni()) return tutorialVistoInMemoria.load();
    return impostazioni()->getBoolValue("tutorial_visto", false);
}

void ProcessoreSpectrolith::segnaTutorialVisto(bool visto) {
    if (senzaImpostazioni()) {
        tutorialVistoInMemoria.store(visto);
        return;
    }
    auto p = impostazioni();
    p->setValue("tutorial_visto", visto);
    p->saveIfNeeded();
}

juce::File ProcessoreSpectrolith::cartellaProgetto() const {
    const juce::ScopedLock g(blocco_);
    return cartellaProgetto_;
}

// --- Analisi dal plugin ---

std::vector<std::string> ProcessoreSpectrolith::radiciConSessione() const {
    std::vector<std::string> rad = radici();
    if (!sessione_.cartellaProgetto.empty()) rad.push_back(sessione_.cartellaProgetto);
    return rad;
}

std::string ProcessoreSpectrolith::analizza(const juce::File& wav) {
    annullaAnalisi();
    if (!wav.existsAsFile()) {
        const std::string m = trf("file non trovato: {}", {utf8(wav)});
        imposta(m);
        return m;
    }
    const int g = ++generazione_;
    avanzamento_.store(0.0);
    lavoro_ = std::make_unique<LavoroAnalisi>(*this, wav, opzioniAnalisi(), g);
    lavoro_->startThread(juce::Thread::Priority::low);
    const std::string m = motore_.modello()
                              ? trf("analisi di {} in corso: finché non è pronta si sente quella di prima", {wav.getFileName().toStdString()})
                              : trf("analisi di {} in corso", {wav.getFileName().toStdString()});
    imposta(m, TipoMessaggio::Analisi);
    return m;
}

std::string ProcessoreSpectrolith::rianalizza() {
    juce::File wav;
    {
        const juce::ScopedLock g(blocco_);
        if (!sessione_.sorgente.vuota()) {
            const Risoluzione r = risolvi(sessione_.sorgente, radiciConSessione(), FileSystem::reale());
            if (r.trovata) wav = juce::File(juce::String::fromUTF8(r.percorso.c_str()));
        }
    }
    if (wav == juce::File()) {
        const std::string m = tr("per rianalizzare serve la sorgente: trascina il WAV o usa Analizza…");
        imposta(m);
        return m;
    }
    return analizza(wav);
}

// Un'analisi in corso non deve sostituire quello che si è appena caricato:
// il lavoro vede la generazione cambiata e si ferma da solo.
void ProcessoreSpectrolith::superaAnalisi() {
    if (avanzamento_.load() < 0.0) return;
    ++generazione_;
    avanzamento_.store(-1.0);
}

void ProcessoreSpectrolith::annullaAnalisi() {
    if (!lavoro_) return;
    lavoro_->signalThreadShouldExit();
    lavoro_->stopThread(10000);
    lavoro_.reset();
    avanzamento_.store(-1.0);
}

bool ProcessoreSpectrolith::attendiAnalisi(int millisecondi) {
    const auto limite = juce::Time::getMillisecondCounter() + juce::uint32(millisecondi);
    while (analisiInCorso()) {
        if (juce::Time::getMillisecondCounter() > limite) return false;
        juce::Thread::sleep(5);
    }
    if (lavoro_) lavoro_->waitForThreadToExit(millisecondi);
    return true;
}

OpzioniAnalisi ProcessoreSpectrolith::opzioniAnalisi() const {
    const juce::ScopedLock g(blocco_);
    return opzioniDaMappa(sessione_.opzioniAnalisi);
}

std::string ProcessoreSpectrolith::impostaOpzioneAnalisi(const std::string& nome, const std::string& valore) {
    OpzioniAnalisi op = opzioniAnalisi();
    try {
        impostaOpzione(op, nome, valore);
    } catch (const std::exception& e) {
        return e.what();
    }
    impostaOpzioniAnalisi(op);
    return {};
}

void ProcessoreSpectrolith::impostaOpzioniAnalisi(const OpzioniAnalisi& op) {
    {
        const juce::ScopedLock g(blocco_);
        sessione_.opzioniAnalisi = opzioniInMappa(op);
    }
    ++versione_;
}

// Dal thread dell'analisi. Il modello si costruisce fuori dal blocco, così
// l'interfaccia resta libera; il cambio nel motore è senza scatti.
void ProcessoreSpectrolith::installaAnalisi(std::vector<std::uint8_t> dati, const juce::File& wav, const OpzioniAnalisi& op,
                                          int generazione, const std::string& riassunto) {
    Sessione s;
    std::vector<std::string> rad, radiciModello;
    {
        const juce::ScopedLock g(blocco_);
        if (generazione != generazione_.load()) return;
        radiciModello = radici();
        if (cartellaProgetto_.isDirectory()) sessione_.cartellaProgetto = utf8(cartellaProgetto_);
        rad = radiciConSessione();
        sessione_.analisiDati = std::move(dati);
        sessione_.analisi = Dipendenza{}; // solo incorporata, finché non la si salva accanto alla sorgente
        sessione_.sorgente = descriviDipendenza(utf8(wav), rad, FileSystem::reale());
        sessione_.opzioniAnalisi = opzioniInMappa(op);
        s = sessione_;
    }
    RapportoDipendenze r;
    std::shared_ptr<Modello> m;
    try {
        m = caricaModello(s, radiciModello, FileSystem::reale(), r);
    } catch (const std::exception& e) {
        r.messaggi.push_back(e.what());
    }
    r.messaggi.push_back(trf("analisi fatta nel plugin da {} e incorporata nello stato", {wav.getFileName().toStdString()}));
    {
        // Sotto lo stesso blocco dei caricamenti da file: o vince il caricamento
        // (generazione cambiata) o vince questa analisi, mai un ordine a caso.
        const juce::ScopedLock g(blocco_);
        if (generazione != generazione_.load()) return;
        avanzamento_.store(0.97);
        motore_.sostituisciModello(m);
        rapporto_ = std::move(r);
    }
    imposta(riassunto, TipoMessaggio::Analisi);
}

std::string ProcessoreSpectrolith::salvaAnalisiAccanto() {
    std::string m;
    {
        const juce::ScopedLock g(blocco_);
        if (sessione_.analisiDati.empty()) {
            m = tr("nessuna analisi da salvare");
        } else {
            const std::vector<std::string> rad = radiciConSessione();
            const Risoluzione r = risolvi(sessione_.sorgente, rad, FileSystem::reale());
            if (sessione_.sorgente.vuota() || !r.trovata) {
                m = tr("sorgente non trovata: non so dove salvare l'analisi");
            } else {
                const juce::File sdif = juce::File(juce::String::fromUTF8(r.percorso.c_str())).withFileExtension("sdif");
                if (sdif.replaceWithData(sessione_.analisiDati.data(), sessione_.analisiDati.size())) {
                    sessione_.analisi = descriviDipendenza(utf8(sdif), rad, FileSystem::reale());
                    m = trf("analisi salvata: {}", {utf8(sdif)});
                } else {
                    m = trf("impossibile scrivere {}", {utf8(sdif)});
                }
            }
        }
    }
    imposta(m);
    return m;
}

void ProcessoreSpectrolith::salvaVariante(int indice) {
    if (indice < 0 || indice >= N_VARIANTI) return;
    {
        const juce::ScopedLock g(blocco_);
        sessione_.varianti[static_cast<std::size_t>(indice)] = valoriAttuali();
        sessione_.varianteAttiva = indice;
    }
    imposta(trf("variante {} salvata", {std::string(1, char('A' + indice))}));
}

bool ProcessoreSpectrolith::richiamaVariante(int indice) {
    if (indice < 0 || indice >= N_VARIANTI) return false;
    ValoriParametri v{};
    {
        const juce::ScopedLock g(blocco_);
        const auto& opz = sessione_.varianti[static_cast<std::size_t>(indice)];
        if (!opz) return false;
        v = *opz;
        sessione_.varianteAttiva = indice;
    }
    applicaValori(v);
    imposta(trf("variante {} richiamata", {std::string(1, char('A' + indice))}));
    return true;
}

bool ProcessoreSpectrolith::haVariante(int indice) const {
    if (indice < 0 || indice >= N_VARIANTI) return false;
    const juce::ScopedLock g(blocco_);
    return sessione_.varianti[static_cast<std::size_t>(indice)].has_value();
}

#ifndef JucePlugin_Name // fuori dal plugin (host di prova) nessuno la dichiara
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ProcessoreSpectrolith(); }
