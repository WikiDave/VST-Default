#pragma once
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Style.h"

class ShiftEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ShiftEditor (ShiftProcessor&);
    ~ShiftEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int kPoints = 160;
    using Curve = std::array<float, kPoints>; // 0..1 per punt, laag naar hoog

    void timerCallback() override;
    void updateCurve (const std::array<std::atomic<float>, ShiftProcessor::kScope>&, Curve&);
    juce::Path makePath (const Curve&, bool closed) const;

    ShiftProcessor& processor;
    style::LookAndFeel lookAndFeel;
    std::array<style::Knob, 5> knobs;
    juce::ToggleButton keepFormants { "Keep formants" };
    juce::ComboBox mode;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keepAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    juce::Rectangle<int> display;

    juce::dsp::FFT fft { 12 };
    std::vector<float> fftData;
    Curve inputCurve {}, outputCurve {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShiftEditor)
};
