#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EQ2Engine.h"

class EQ2Processor : public juce::AudioProcessor
{
public:
    EQ2Processor ();
    ~EQ2Processor () override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources () override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor () override;
    bool hasEditor () const override { return true; }

    const juce::String getName () const override { return "EQ2Clone"; }
    bool acceptsMidi () const override { return false; }
    bool producesMidi () const override { return false; }
    bool isMidiEffect () const override { return false; }
    double getTailLengthSeconds () const override { return 0.0; }

    int getNumPrograms () override { return 1; }
    int getCurrentProgram () override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout ();

    // Acceso a parametros para la UI y el motor.
    eq2::BandParams getBandParams (int band) const;
    double getGlobalGainDb () const;
    bool getOversample () const;
    bool getSmoothing () const;
    void refreshEngineFromParams ();

    juce::AudioProcessorValueTreeState apvts;
    int getLatencySamples () const { return engine.getLatencySamples (); }

private:
    eq2::EQ2Engine engine;
    double currentSampleRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EQ2Processor)
};
