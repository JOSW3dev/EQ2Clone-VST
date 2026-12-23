#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class EQGraph : public juce::Component
{
public:
    explicit EQGraph (EQ2Processor& p) : processor (p) {}

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e,
                         const juce::MouseWheelDetails& wheel) override;

    static double freqToX (double freq, int width);
    static double xToFreq (double x, int width);
    static double dbToY (double db, int height);
    static double yToDb (double y, int height);

    juce::Point<double> tokenPosition (int band) const;

private:
    EQ2Processor& processor;
    int draggedBand = -1;
};

class EQ2Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EQ2Editor (EQ2Processor& p);
    ~EQ2Editor () override = default;

    void resized () override;
    void timerCallback () override;

private:
    EQ2Processor& processor;
    std::unique_ptr<EQGraph> graph;

    std::array<std::unique_ptr<juce::Slider>, eq2::kNumBands> gainSliders;
    std::array<std::unique_ptr<juce::Slider>, eq2::kNumBands> freqKnobs;
    std::array<std::unique_ptr<juce::Slider>, eq2::kNumBands> bwKnobs;
    std::array<std::unique_ptr<juce::ComboBox>, eq2::kNumBands> typeBoxes;
    std::array<std::unique_ptr<juce::ComboBox>, eq2::kNumBands> orderBoxes;
    std::unique_ptr<juce::Slider> mainLevelSlider;
    std::unique_ptr<juce::ToggleButton> hqToggle;
    std::unique_ptr<juce::ToggleButton> smoothingToggle;
    std::unique_ptr<juce::TextButton> defaultButton;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;

    void setBandDefaults (int band);
    void setAllDefaults ();
};
