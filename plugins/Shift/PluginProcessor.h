#pragma once
#include <array>
#include <atomic>
#include <memory>
#include "PluginBase.h"
#include "ShiftEngine.h"

class ShiftProcessor : public PluginBase, private juce::AsyncUpdater
{
public:
    ShiftProcessor();
    ~ShiftProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double, int) override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 0.2; }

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
