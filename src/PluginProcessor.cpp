#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace {
// Preset Default verificado en los .fst de FL Studio 2025
// (freqs raw 10923/18204/25486/32768/40050/47332/54613, Q raw
// 40124/25412x5/40124, tipos UI 5/6x5/7, order 0, gains 0).
const double kDefaultFreqs[7] = { 63.2, 136.3, 293.6, 632.5, 1362.6, 2935.7, 6324.3 };
const double kDefaultQ[7] = { 61.24, 38.78, 38.78, 38.78, 38.78, 38.78, 61.24 };
const int kDefaultTypes[7] = { 5, 6, 6, 6, 6, 6, 7 }; // Low shelf, Peaking x5, High shelf
}

juce::AudioProcessorValueTreeState::ParameterLayout EQ2Processor::createParameterLayout ()
{
    using namespace juce;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int b = 0; b < eq2::kNumBands; ++b)
    {
        const String id = String (b);
        layout.add (std::make_unique<AudioParameterFloat> (
            "gain" + id, "Gain " + id, NormalisableRange<float> (-18.0f, 18.0f, 0.01f), 0.0f));
        // Mapeo logaritmico exacto del original: freq = 20 * 1000^t.
        auto freqRange = NormalisableRange<float> (
            20.0f, 20000.0f,
            [](float, float, float n) { return 20.0f * std::pow (1000.0f, n); },
            [](float, float, float v) { return std::log (v / 20.0f) / std::log (1000.0f); });
        layout.add (std::make_unique<AudioParameterFloat> (
            "freq" + id, "Frequency " + id, freqRange, static_cast<float> (kDefaultFreqs[b])));
        layout.add (std::make_unique<AudioParameterFloat> (
            "bw" + id, "Bandwidth " + id, NormalisableRange<float> (0.0f, 100.0f, 0.01f),
            static_cast<float> (kDefaultQ[b])));

        StringArray typeChoices;
        for (int t = 0; t < 8; ++t) typeChoices.add (eq2::kTypeNames[t]);
        layout.add (std::make_unique<AudioParameterChoice> (
            "type" + id, "Type " + id, typeChoices, kDefaultTypes[b]));

        StringArray orderChoices;
        for (int o = 0; o < 7; ++o) orderChoices.add (eq2::kOrderNames[o]);
        layout.add (std::make_unique<AudioParameterChoice> (
            "order" + id, "Order " + id, orderChoices, 3)); // order 0 = indice 3
    }

    layout.add (std::make_unique<AudioParameterFloat> (
        "globalGain", "Main Level", NormalisableRange<float> (-18.0f, 18.0f, 0.01f), 0.0f));
    layout.add (std::make_unique<AudioParameterBool> ("oversample", "HQ (2x oversampling)", true));
    layout.add (std::make_unique<AudioParameterBool> ("smoothing", "Parameter smoothing", false));

    return layout;
}

EQ2Processor::EQ2Processor ()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "EQ2CloneParams", createParameterLayout ())
{
    refreshEngineFromParams ();
}

void EQ2Processor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate = sampleRate;
    engine.prepare (sampleRate, getOversample (), getSmoothing ());
    refreshEngineFromParams ();
    setLatencySamples (engine.getLatencySamples ());
}

void EQ2Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    refreshEngineFromParams ();
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples ());
}

juce::AudioProcessorEditor* EQ2Processor::createEditor ()
{
    return new EQ2Editor (*this);
}

void EQ2Processor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState ().createXml ())
        juce::AudioProcessor::copyXmlToBinary (*xml, destData);
}

void EQ2Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xmlState = juce::AudioProcessor::getXmlFromBinary (data, sizeInBytes))
    {
        if (xmlState->hasTagName (apvts.state.getType ()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
    }
    refreshEngineFromParams ();
}

eq2::BandParams EQ2Processor::getBandParams (int band) const
{
    eq2::BandParams p;
    p.gainDb = *apvts.getRawParameterValue ("gain" + juce::String (band));
    p.freqHz = *apvts.getRawParameterValue ("freq" + juce::String (band));
    p.bwPercent = *apvts.getRawParameterValue ("bw" + juce::String (band));
    p.typeUI = static_cast<int> (*apvts.getRawParameterValue ("type" + juce::String (band)));
    p.order = static_cast<int> (*apvts.getRawParameterValue ("order" + juce::String (band))) - 3;
    return p;
}

double EQ2Processor::getGlobalGainDb () const
{
    return *apvts.getRawParameterValue ("globalGain");
}

bool EQ2Processor::getOversample () const
{
    return *apvts.getRawParameterValue ("oversample") > 0.5f;
}

bool EQ2Processor::getSmoothing () const
{
    return *apvts.getRawParameterValue ("smoothing") > 0.5f;
}

void EQ2Processor::refreshEngineFromParams ()
{
    for (int b = 0; b < eq2::kNumBands; ++b)
        engine.setBand (b, getBandParams (b));
    engine.setGlobalGainDb (getGlobalGainDb ());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter ()
{
    return new EQ2Processor ();
}
