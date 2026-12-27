#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include "PunchDsp.h"

class PunchProcessor : public juce::AudioProcessor
{
public:
    PunchProcessor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Punch"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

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
