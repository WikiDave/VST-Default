#pragma once
#include <array>
#include <memory>
#include "PluginBase.h"
#include "TuneDsp.h"

class TuneProcessor : public PluginBase
{
public:
    TuneProcessor();

    void prepareToPlay (double, int) override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 0.1; }

    /** Toegestane noten volgens Key en Scale, of volgens de losse toetsen bij Custom. */
    int activeNotes() const;

    // Toonhoogtelijn voor het scherm (MIDI-noot, 0 = geen toon): de audiothread schrijft, de editor leest.
    static constexpr int kHistory = 512;
    std::array<std::atomic<float>, kHistory> sung {}, tuned {};
    std::atomic<int> historyPos { 0 };

private:
    std::unique_ptr<TuneDsp> dsp;
    std::atomic<float>*key, *scale, *speed, *amount, *fine, *formant, *mix, *output;
    std::array<std::atomic<float>*, 12> notes;
    juce::SmoothedValue<float> mixGain, outputGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuneProcessor)
};
