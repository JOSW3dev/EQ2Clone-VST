#include "PluginEditor.h"

namespace {
const juce::Colour kBandColours[eq2::kNumBands] = {
    juce::Colour (0xffa64dff), // 1 morado
    juce::Colour (0xffff4d6d), // 2 rosa
    juce::Colour (0xffff9f1c), // 3 naranja
    juce::Colour (0xffe6d400), // 4 amarillo
    juce::Colour (0xff3ddc84), // 5 verde
    juce::Colour (0xff2ee6c8), // 6 cian
    juce::Colour (0xff4da6ff)  // 7 azul
};
constexpr double kGraphMinFreq = 20.0;
constexpr double kGraphMaxFreq = 20000.0;
constexpr double kGraphMaxDb = 18.0;
}

double EQGraph::freqToX (double freq, int width)
{
    const double t = std::log (freq / kGraphMinFreq) / std::log (kGraphMaxFreq / kGraphMinFreq);
    return t * static_cast<double> (width);
}

double EQGraph::xToFreq (double x, int width)
{
    const double t = x / static_cast<double> (width);
    return kGraphMinFreq * std::pow (kGraphMaxFreq / kGraphMinFreq, t);
}

double EQGraph::dbToY (double db, int height)
{
    return (1.0 - (db + kGraphMaxDb) / (2.0 * kGraphMaxDb)) * static_cast<double> (height);
}

double EQGraph::yToDb (double y, int height)
{
    return (1.0 - y / static_cast<double> (height)) * 2.0 * kGraphMaxDb - kGraphMaxDb;
}

juce::Point<double> EQGraph::tokenPosition (int band) const
{
    const auto p = processor.getBandParams (band);
    return { freqToX (p.freqHz, getWidth ()), dbToY (p.gainDb, getHeight ()) };
}

void EQGraph::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds ();
    g.fillAll (juce::Colour (0xff16222b));

    // Rejilla de frecuencias.
    g.setColour (juce::Colour (0xff2c3e4a));
    const double marks[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    for (double f : marks)
    {
        const double x = freqToX (f, bounds.getWidth ());
        g.drawVerticalLine (static_cast<int> (x), 0.0f, static_cast<float> (bounds.getHeight ()));
        g.setFont (juce::Font (11.0f));
        g.drawText (f >= 1000 ? juce::String (static_cast<int> (f / 1000)) + "k"
                               : juce::String (static_cast<int> (f)),
                    static_cast<int> (x) - 12, bounds.getHeight () - 14, 24, 12,
                    juce::Justification::centred);
    }
    // Rejilla de dB.
    g.setColour (juce::Colour (0xff2c3e4a));
    for (double db : { -18.0, -12.0, -6.0, 0.0, 6.0, 12.0, 18.0 })
    {
        const double y = dbToY (db, bounds.getHeight ());
        g.drawHorizontalLine (static_cast<int> (y), 0.0f, static_cast<float> (bounds.getWidth ()));
    }
    g.setColour (juce::Colour (0xff8fa8b8));
    g.setFont (juce::Font (11.0f));
    for (double db : { -18.0, -12.0, -6.0, 0.0, 6.0, 12.0, 18.0 })
        g.drawText (juce::String ((int) db), 4, static_cast<int> (dbToY (db, bounds.getHeight ())) - 6, 26, 12,
                    juce::Justification::left);

    // Curva combinada (respuesta total de las 7 bandas).
    std::array<eq2::BandParams, eq2::kNumBands> bands;
    for (int b = 0; b < eq2::kNumBands; ++b) bands[b] = processor.getBandParams (b);
    juce::Path curve;
    const int points = 240;
    for (int i = 0; i <= points; ++i)
    {
        const double f = kGraphMinFreq * std::pow (kGraphMaxFreq / kGraphMinFreq,
                                                    static_cast<double> (i) / points);
        const double db = eq2::totalResponseDb (bands, f, 48000.0);
        const double x = freqToX (f, bounds.getWidth ());
        const double y = dbToY (juce::jlimit (-36.0, 36.0, db), bounds.getHeight ());
        if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    g.setColour (juce::Colours::white);
    g.strokePath (curve, juce::PathStrokeType (2.0f));

    // Tokens de banda.
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const auto pos = tokenPosition (b);
        const auto p = processor.getBandParams (b);
        const bool disabled = p.typeUI == 0;
        const auto col = kBandColours[b].withAlpha (disabled ? 0.35f : 1.0f);
        g.setColour (col);
        g.drawEllipse (pos.x - 12.0, pos.y - 12.0, 24.0, 24.0, 2.5f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (pos.x - 11.0, pos.y - 11.0, 22.0, 22.0);
        g.setColour (col);
        g.setFont (juce::Font (juce::Font::bold, 13.0f));
        g.drawText (juce::String (b + 1), pos.x - 10, pos.y - 8, 20, 16,
                    juce::Justification::centred);
    }
}

void EQGraph::mouseDown (const juce::MouseEvent& e)
{
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const auto pos = tokenPosition (b);
        if (std::hypot (e.position.x - pos.x, e.position.y - pos.y) < 16.0)
        {
            draggedBand = b;
            return;
        }
    }
    draggedBand = -1;
}

void EQGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (draggedBand < 0) return;
    const auto p = processor.getBandParams (draggedBand);
    const double freq = juce::jlimit (20.0, 20000.0, xToFreq (e.position.x, getWidth ()));
    if (auto* param = processor.apvts.getParameter ("freq" + juce::String (draggedBand)))
        param->setValueNotifyingHost (param->convertTo0to1 (freq));
    // Arrastrar verticalmente solo afecta a tipos con ganancia.
    if (p.typeUI == 5 || p.typeUI == 6 || p.typeUI == 7)
    {
        const double db = juce::jlimit (-18.0, 18.0, yToDb (e.position.y, getHeight ()));
        if (auto* param = processor.apvts.getParameter ("gain" + juce::String (draggedBand)))
            param->setValueNotifyingHost (param->convertTo0to1 (db));
    }
    repaint ();
}

void EQGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const auto pos = tokenPosition (b);
        if (std::hypot (e.position.x - pos.x, e.position.y - pos.y) < 16.0)
        {
            // Restablece la banda a su valor por defecto del preset Default.
            const double defFreqs[7] = { 63.2, 136.3, 293.6, 632.5, 1362.6, 2935.7, 6324.3 };
            const double defQ[7] = { 61.24, 38.78, 38.78, 38.78, 38.78, 38.78, 61.24 };
            const int defTypes[7] = { 5, 6, 6, 6, 6, 6, 7 };
            auto setParam = [&](const juce::String& id, double value) {
                if (auto* param = processor.apvts.getParameter (id))
                    param->setValueNotifyingHost (param->convertTo0to1 (value));
            };
            setParam ("gain" + juce::String (b), 0.0);
            setParam ("freq" + juce::String (b), defFreqs[b]);
            setParam ("bw" + juce::String (b), defQ[b]);
            setParam ("type" + juce::String (b), static_cast<double> (defTypes[b]));
            setParam ("order" + juce::String (b), 3.0);
            repaint ();
            return;
        }
    }
}

void EQGraph::mouseWheelMove (const juce::MouseEvent& e,
                              const juce::MouseWheelDetails& wheel)
{
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const auto pos = tokenPosition (b);
        if (std::hypot (e.position.x - pos.x, e.position.y - pos.y) < 16.0)
        {
            const auto p = processor.getBandParams (b);
            const double bw = juce::jlimit (0.0, 100.0, p.bwPercent + wheel.deltaY * 4.0);
            if (auto* param = processor.apvts.getParameter ("bw" + juce::String (b)))
                param->setValueNotifyingHost (param->convertTo0to1 (bw));
            repaint ();
            return;
        }
    }
}

EQ2Editor::EQ2Editor (EQ2Processor& p) : AudioProcessorEditor (p), processor (p)
{
    // IMPORTANTE: crear todos los hijos ANTES de setSize(), porque
    // setSize() dispara resized() de forma sincrona.
    graph = std::make_unique<EQGraph> (processor);
    addAndMakeVisible (*graph);

    auto& apvts = processor.apvts;
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const juce::String id (b);

        gainSliders[b] = std::make_unique<juce::Slider> ();
        gainSliders[b]->setSliderStyle (juce::Slider::LinearVertical);
        gainSliders[b]->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        gainSliders[b]->setColour (juce::Slider::thumbColourId, kBandColours[b]);
        gainSliders[b]->setColour (juce::Slider::trackColourId, kBandColours[b]);
        addAndMakeVisible (*gainSliders[b]);
        sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, "gain" + id, *gainSliders[b]));

        freqKnobs[b] = std::make_unique<juce::Slider> ();
        freqKnobs[b]->setSliderStyle (juce::Slider::Rotary);
        freqKnobs[b]->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        freqKnobs[b]->setColour (juce::Slider::thumbColourId, kBandColours[b]);
        addAndMakeVisible (*freqKnobs[b]);
        sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, "freq" + id, *freqKnobs[b]));

        bwKnobs[b] = std::make_unique<juce::Slider> ();
        bwKnobs[b]->setSliderStyle (juce::Slider::Rotary);
        bwKnobs[b]->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        bwKnobs[b]->setColour (juce::Slider::thumbColourId, kBandColours[b]);
        addAndMakeVisible (*bwKnobs[b]);
        sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, "bw" + id, *bwKnobs[b]));

        typeBoxes[b] = std::make_unique<juce::ComboBox> ();
        for (int t = 0; t < 8; ++t) typeBoxes[b]->addItem (eq2::kTypeNames[t], t + 1);
        addAndMakeVisible (*typeBoxes[b]);
        comboAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            apvts, "type" + id, *typeBoxes[b]));

        orderBoxes[b] = std::make_unique<juce::ComboBox> ();
        for (int o = 0; o < 7; ++o) orderBoxes[b]->addItem (eq2::kOrderNames[o], o + 1);
        addAndMakeVisible (*orderBoxes[b]);
        comboAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            apvts, "order" + id, *orderBoxes[b]));
    }

    mainLevelSlider = std::make_unique<juce::Slider> ();
    mainLevelSlider->setSliderStyle (juce::Slider::LinearVertical);
    mainLevelSlider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    mainLevelSlider->setColour (juce::Slider::thumbColourId, juce::Colours::white);
    addAndMakeVisible (*mainLevelSlider);
    sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "globalGain", *mainLevelSlider));

    hqToggle = std::make_unique<juce::ToggleButton> ("HQ (2x)");
    addAndMakeVisible (*hqToggle);
    buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "oversample", *hqToggle));

    smoothingToggle = std::make_unique<juce::ToggleButton> ("Smoothing");
    addAndMakeVisible (*smoothingToggle);
    buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "smoothing", *smoothingToggle));

    defaultButton = std::make_unique<juce::TextButton> ("Default");
    defaultButton->onClick = [this] { setAllDefaults (); };
    addAndMakeVisible (*defaultButton);

    setSize (1100, 640);
    setResizable (true, true);
    setResizeLimits (700, 420, 1600, 1000);
    startTimerHz (30);
}

void EQ2Editor::timerCallback ()
{
    if (graph) graph->repaint ();
}

void EQ2Editor::resized ()
{
    if (graph == nullptr || gainSliders[0] == nullptr) return; // aun en construccion
    auto area = getLocalBounds ();
    (void) area;
    graph->setBounds (0, 0, 760, 470);

    const int rightX = 770;
    const int colW = 40, colGap = 6;
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const int x = rightX + b * (colW + colGap);
        typeBoxes[b]->setBounds (x, 8, colW, 26);
        gainSliders[b]->setBounds (x, 42, colW, 300);
        orderBoxes[b]->setBounds (x, 350, colW, 26);
    }

    const int knobW = 64, knobH = 56;
    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const int x = 10 + b * (knobW + 42);
        freqKnobs[b]->setBounds (x, 490, knobW, knobH);
        bwKnobs[b]->setBounds (x, 560, knobW, knobH);
    }

    mainLevelSlider->setBounds (790, 490, 60, 120);
    hqToggle->setBounds (870, 500, 100, 26);
    smoothingToggle->setBounds (870, 536, 110, 26);
    defaultButton->setBounds (870, 580, 110, 26);
}

void EQ2Editor::setBandDefaults (int band)
{
    const double defFreqs[7] = { 63.2, 136.3, 293.6, 632.5, 1362.6, 2935.7, 6324.3 };
    const double defQ[7] = { 61.24, 38.78, 38.78, 38.78, 38.78, 38.78, 61.24 };
    const int defTypes[7] = { 5, 6, 6, 6, 6, 6, 7 };
    const juce::String id (band);
    auto setParam = [&](const juce::String& paramId, double value) {
        if (auto* param = processor.apvts.getParameter (paramId))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    setParam ("gain" + id, 0.0);
    setParam ("freq" + id, defFreqs[band]);
    setParam ("bw" + id, defQ[band]);
    setParam ("type" + id, static_cast<double> (defTypes[band]));
    setParam ("order" + id, 3.0);
}

void EQ2Editor::setAllDefaults ()
{
    for (int b = 0; b < eq2::kNumBands; ++b) setBandDefaults (b);
    if (auto* param = processor.apvts.getParameter ("globalGain"))
        param->setValueNotifyingHost (param->convertTo0to1 (0.0));
}
