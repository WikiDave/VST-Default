#pragma once
#include "PluginProcessor.h"

class PunchLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PunchLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

class PunchEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PunchEditor (PunchProcessor&);
    ~PunchEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override { repaint (display); }

    PunchProcessor& processor;
    PunchLookAndFeel lookAndFeel;
    std::array<Knob, 5> knobs;
    juce::Rectangle<int> display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PunchEditor)
};
