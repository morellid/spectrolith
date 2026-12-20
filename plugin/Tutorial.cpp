#include "Tutorial.h"

#include "spectrolith/lingua.h"

namespace {

const juce::Colour VELO{0xb0000000};
const juce::Colour FONDO_RIQUADRO{0xff22252d};
const juce::Colour TESTO{0xffd8dce3};
const juce::Colour ACCENTO{0xfff0b030};
const juce::Colour FATTO{0xff60d080};

constexpr int LARGHEZZA_RIQUADRO = 400;
constexpr int MARGINE = 12;
constexpr int ALTEZZA_PULSANTI = 28;

// Visibile dentro la finestra della guida (anche se la finestra non è sullo schermo, come nei test).
bool visibileDentro(const juce::Component* c, const juce::Component* finestra) {
    for (; c != nullptr && c != finestra; c = c->getParentComponent())
        if (!c->isVisible()) return false;
    return c != nullptr;
}

} // namespace

Tutorial::Tutorial(std::vector<PassoTutorial> passi, int primo) : passi_(std::move(passi)) {
    jassert(!passi_.empty());
    for (auto* b : {&indietro_, &avanti_, &chiudi_}) addAndMakeVisible(*b);
    indietro_.onClick = [this] { vaiA(indice_ - 1); };
    avanti_.onClick = [this] {
        if (indice_ + 1 < numeroPassi()) {
            vaiA(indice_ + 1);
        } else if (onChiudi) {
            onChiudi(true);
        }
    };
    chiudi_.onClick = [this] {
        if (onChiudi) onChiudi(false);
    };
    setComponentID("tutorial");
    setWantsKeyboardFocus(false);
    indice_ = juce::jlimit(0, numeroPassi() - 1, primo);
    startTimerHz(5);
}

Tutorial::~Tutorial() { stopTimer(); }

void Tutorial::vaiA(int indice) {
    indice_ = juce::jlimit(0, numeroPassi() - 1, indice);
    if (passoCorrente().apri) passoCorrente().apri();
    if (onCambioPasso) onCambioPasso(indice_);
    aggiorna();
}

juce::AttributedString Tutorial::testoRiquadro() const {
    const auto& p = passoCorrente();
    juce::AttributedString a;
    a.setWordWrap(juce::AttributedString::byWord);
    a.append(juce::String(indice_ + 1) + " / " + juce::String(numeroPassi()) + "   ", juce::FontOptions(13.0f),
             TESTO.withAlpha(0.6f));
    a.append(p.titolo + "\n", juce::FontOptions(16.0f, juce::Font::bold), ACCENTO);
    a.append(p.testo, juce::FontOptions(14.0f), TESTO);
    if (p.fatto) {
        if (p.fatto())
            a.append("\n\n" + trUi("✓ Fatto."), juce::FontOptions(14.0f, juce::Font::bold), FATTO);
        else if (p.daFare.isNotEmpty())
            a.append("\n\n" + p.daFare, juce::FontOptions(14.0f, juce::Font::italic), ACCENTO);
    }
    return a;
}

void Tutorial::aggiorna() {
    const auto& p = passoCorrente();
    eraFatto_ = p.fatto && p.fatto();
    evidenza_ = {};
    if (p.bersaglio) {
        if (auto* c = p.bersaglio(); visibileDentro(c, getParentComponent()))
            evidenza_ = getLocalArea(c, c->getLocalBounds()).expanded(4).getIntersection(getLocalBounds());
    }

    const int larghezza = juce::jmin(LARGHEZZA_RIQUADRO, getWidth() - 2 * MARGINE);
    juce::TextLayout layout;
    layout.createLayout(testoRiquadro(), float(larghezza - 2 * MARGINE));
    const int altezza = int(std::ceil(layout.getHeight())) + 3 * MARGINE + ALTEZZA_PULSANTI;

    // Il riquadro va sotto il controllo se c'è posto, poi sopra, poi a lato; senza bersaglio al centro.
    juce::Rectangle<int> r(larghezza, altezza);
    const auto area = getLocalBounds().reduced(MARGINE);
    if (evidenza_.isEmpty()) {
        r = r.withCentre(area.getCentre());
    } else if (evidenza_.getBottom() + MARGINE + altezza <= area.getBottom()) {
        r = r.withPosition(evidenza_.getX(), evidenza_.getBottom() + MARGINE);
    } else if (evidenza_.getY() - MARGINE - altezza >= area.getY()) {
        r = r.withPosition(evidenza_.getX(), evidenza_.getY() - MARGINE - altezza);
    } else if (evidenza_.getRight() + MARGINE + larghezza <= area.getRight()) {
        r = r.withPosition(evidenza_.getRight() + MARGINE, evidenza_.getY());
    } else if (evidenza_.getX() - MARGINE - larghezza >= area.getX()) {
        r = r.withPosition(evidenza_.getX() - MARGINE - larghezza, evidenza_.getY());
    } else {
        r = r.withCentre(area.getCentre());
    }
    riquadro_ = r.constrainedWithin(area);

    auto pulsanti = riquadro_.reduced(MARGINE).removeFromBottom(ALTEZZA_PULSANTI);
    chiudi_.setBounds(pulsanti.removeFromLeft(110));
    avanti_.setBounds(pulsanti.removeFromRight(90));
    pulsanti.removeFromRight(6);
    indietro_.setBounds(pulsanti.removeFromRight(90));
    indietro_.setEnabled(indice_ > 0);
    avanti_.setButtonText(trUi(indice_ + 1 < numeroPassi() ? "Avanti" : "Fine"));
    repaint();
}

void Tutorial::resized() { aggiorna(); }

bool Tutorial::hitTest(int x, int y) {
    // Il controllo in evidenza resta usabile; il resto dell'editor è coperto.
    return !evidenza_.contains(x, y);
}

void Tutorial::timerCallback() {
    // Il bersaglio può spostarsi (finestra ridimensionata) e il passo può diventare fatto.
    const auto& p = passoCorrente();
    const bool fatto = p.fatto && p.fatto();
    juce::Rectangle<int> e;
    if (p.bersaglio) {
        if (auto* c = p.bersaglio(); visibileDentro(c, getParentComponent()))
            e = getLocalArea(c, c->getLocalBounds()).expanded(4).getIntersection(getLocalBounds());
    }
    if (fatto != eraFatto_ || e != evidenza_) aggiorna();
}

void Tutorial::paint(juce::Graphics& g) {
    juce::Path velo;
    velo.setUsingNonZeroWinding(false);
    velo.addRectangle(getLocalBounds().toFloat());
    if (!evidenza_.isEmpty()) velo.addRoundedRectangle(evidenza_.toFloat(), 6.0f);
    g.setColour(VELO);
    g.fillPath(velo);
    if (!evidenza_.isEmpty()) {
        g.setColour(ACCENTO);
        g.drawRoundedRectangle(evidenza_.toFloat(), 6.0f, 2.0f);
    }

    g.setColour(FONDO_RIQUADRO);
    g.fillRoundedRectangle(riquadro_.toFloat(), 8.0f);
    g.setColour(ACCENTO.withAlpha(0.7f));
    g.drawRoundedRectangle(riquadro_.toFloat(), 8.0f, 1.5f);
    auto zonaTesto = riquadro_.reduced(MARGINE);
    zonaTesto.removeFromBottom(ALTEZZA_PULSANTI + MARGINE);
    juce::TextLayout layout;
    layout.createLayout(testoRiquadro(), float(zonaTesto.getWidth()));
    layout.draw(g, zonaTesto.toFloat());
}
