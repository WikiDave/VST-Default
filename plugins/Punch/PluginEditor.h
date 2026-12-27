#pragma once
#include "PluginProcessor.h"
#include "Style.h"

class PunchEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PunchEditor (PunchProcessor&);
    ~PunchEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint (display); }

    PunchProcessor& processor;
    style::LookAndFeel lookAndFeel;
    std::array<style::Knob, 5> knobs;
    juce::Rectangle<int> display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PunchEditor)
};
