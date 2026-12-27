#pragma once
#include <array>
#include <atomic>
#include "PluginBase.h"
#include "PunchDsp.h"

class PunchProcessor : public PluginBase
{
public:
    PunchProcessor();

    void prepareToPlay (double, int) override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;

    // Golfvorm voor het scherm: de audiothread schrijft, de editor leest.
    static constexpr int kHistory = 512;
    std::array<std::atomic<float>, kHistory> inputPeaks {}, outputPeaks {};
    std::atomic<int> historyPos { 0 };

private:
    void processChunk (juce::AudioBuffer<float>&, int start, int num);

    PunchDsp dsp;
    std::atomic<float>*attack, *sustain, *drive, *mix, *output;
    int samplesPerPeak = 256, peakCount = 0;
    float inPeak = 0.0f, outPeak = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PunchProcessor)
};
