#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <memory>
#include "ShiftDsp.h"

class ShiftProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    ShiftProcessor();
    ~ShiftProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Shift"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // Laatste samples voor het spectrum op het scherm: de audiothread schrijft, de editor leest.
    static constexpr int kScope = 4096;
    std::array<std::atomic<float>, kScope> inputScope {}, outputScope {};
    std::atomic<int> scopePos { 0 };

private:
    ShiftEngine& selectEngine();
    void handleAsyncUpdate() override { setLatencySamples (latency.load()); }

    std::array<std::unique_ptr<ShiftEngine>, 2> engines; // muziek, snel
    size_t activeEngine = 0;
    std::atomic<int> latency { 0 };
    std::atomic<float>*pitch, *fine, *formant, *keepFormants, *mode, *mix, *output;
    juce::SmoothedValue<float> mixGain, outputGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShiftProcessor)
};
