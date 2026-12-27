#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>

/** Alles wat voor elk effect hetzelfde is: mono/stereo, parameters en opslaan. */
class PluginBase : public juce::AudioProcessor
{
public:
    explicit PluginBase (juce::AudioProcessorValueTreeState::ParameterLayout layout)
        : AudioProcessor (BusesProperties()
                              .withInput ("Input", juce::AudioChannelSet::stereo())
                              .withOutput ("Output", juce::AudioChannelSet::stereo())),
          apvts (*this, nullptr, JucePlugin_Name, std::move (layout))
    {
    }

    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override
    {
        const auto out = layouts.getMainOutputChannelSet();
        return out == layouts.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        if (auto xml = apvts.copyState().createXml())
            copyXmlToBinary (*xml, dest);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
            if (xml->hasTagName (apvts.state.getType()))
                apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }

    juce::AudioProcessorValueTreeState apvts;

protected:
    std::atomic<float>* raw (const juce::String& id) const { return apvts.getRawParameterValue (id); }
};

namespace param
{
inline std::unique_ptr<juce::AudioParameterFloat> number (const char* id, const char* name, float min, float max,
                                                          float step, float initial, const char* unit, int decimals)
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (min, max, step), initial,
        juce::AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction (
            [decimals] (float v, int) { return juce::String (v, decimals); }));
}

inline std::unique_ptr<juce::AudioParameterBool> toggle (const juce::String& id, const juce::String& name, bool initial)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, initial);
}

inline std::unique_ptr<juce::AudioParameterChoice> choice (const char* id, const char* name, const juce::StringArray& options, int initial)
{
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, options, initial);
}
}
