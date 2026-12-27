#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using P = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    const auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    const auto range = [] (float limit, float step) { return juce::NormalisableRange<float> (-limit, limit, step); };
    const auto unit = [] (const char* label, int decimals)
    {
        return A().withLabel (label).withStringFromValueFunction (
            [decimals] (float v, int) { return juce::String (v, decimals); });
    };

    return { std::make_unique<P> (id ("pitch"),   "Pitch",   range (24.0f, 1.0f), 0.0f, unit ("st", 0)),
             std::make_unique<P> (id ("fine"),    "Fine",    range (100.0f, 1.0f), 0.0f, unit ("ct", 0)),
             std::make_unique<P> (id ("formant"), "Formant", range (12.0f, 0.1f), 0.0f, unit ("st", 1)),
             std::make_unique<P> (id ("mix"),     "Mix",     juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, unit ("%", 0)),
             std::make_unique<P> (id ("output"),  "Output",  juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, unit ("dB", 1)),
             std::make_unique<juce::AudioParameterBool> (id ("keep"), "Keep formants", false),
             std::make_unique<juce::AudioParameterChoice> (id ("mode"), "Mode", juce::StringArray { "Music", "Fast" }, 0) };
}

ShiftProcessor::ShiftProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo())
                          .withOutput ("Output", juce::AudioChannelSet::stereo())),
      apvts (*this, nullptr, "Shift", createLayout()),
      pitch (apvts.getRawParameterValue ("pitch")),
      fine (apvts.getRawParameterValue ("fine")),
      formant (apvts.getRawParameterValue ("formant")),
      keepFormants (apvts.getRawParameterValue ("keep")),
      mode (apvts.getRawParameterValue ("mode")),
      mix (apvts.getRawParameterValue ("mix")),
      output (apvts.getRawParameterValue ("output"))
{
}

void ShiftProcessor::prepareToPlay (double sampleRate, int)
{
    // Even lange frames in tijd bij elke samplerate.
    int size = 4096;
    for (double rate = 50000.0; sampleRate > rate && size < 32768; rate *= 2.0)
        size *= 2;
    engines[0] = std::make_unique<ShiftEngine> (size, sampleRate);
    engines[1] = std::make_unique<ShiftEngine> (size / 2, sampleRate);

    activeEngine = *mode > 0.5f ? 1 : 0;
    latency = engines[activeEngine]->latency();
    setLatencySamples (latency.load());

    mixGain.reset (sampleRate, 0.02);
    mixGain.setCurrentAndTargetValue (*mix * 0.01f);
    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (output->load()));
}

ShiftEngine& ShiftProcessor::selectEngine()
{
    const size_t wanted = *mode > 0.5f ? 1 : 0;
    if (wanted != activeEngine)
    {
        activeEngine = wanted;
        engines[wanted]->reset();
        latency = engines[wanted]->latency();
        triggerAsyncUpdate(); // de host hoort de nieuwe vertraging op de message thread
    }
    return *engines[activeEngine];
}

bool ShiftProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void ShiftProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0)
        return;

    if (engines[0] == nullptr)
        return;

    auto& engine = selectEngine();
    ShiftEngine::Params params;
    params.ratio = std::exp2 ((*pitch + *fine * 0.01f) / 12.0f);
    params.formantRatio = std::exp2 (*formant / 12.0f);
    params.keepFormants = *keepFormants > 0.5f;
    mixGain.setTargetValue (*mix * 0.01f);
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (output->load()));

    const int channels = juce::jmin (2, buffer.getNumChannels());
    auto* const* data = buffer.getArrayOfWritePointers();
    int scope = scopePos.load (std::memory_order_relaxed);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float wet[2] = { data[0][i], channels > 1 ? data[1][i] : 0.0f }, dry[2] = {};
        engine.processSample (wet, dry, channels, params);

        const float m = mixGain.getNextValue(), gain = outputGain.getNextValue();
        float inSum = 0.0f, outSum = 0.0f;
        for (int c = 0; c < channels; ++c)
        {
            data[c][i] = gain * (dry[c] + m * (wet[c] - dry[c]));
            inSum += dry[c];
            outSum += data[c][i];
        }
        inputScope[(size_t) scope].store (inSum / (float) channels, std::memory_order_relaxed);
        outputScope[(size_t) scope].store (outSum / (float) channels, std::memory_order_relaxed);
        scope = (scope + 1) % kScope;
    }
    scopePos.store (scope, std::memory_order_release);
}

void ShiftProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void ShiftProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* ShiftProcessor::createEditor() { return new ShiftEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShiftProcessor(); }
