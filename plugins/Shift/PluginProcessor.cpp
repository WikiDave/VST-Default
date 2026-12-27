#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    return { param::number ("pitch", "Pitch", -24, 24, 1, 0, "st", 0),
             param::number ("fine", "Fine", -100, 100, 1, 0, "ct", 0),
             param::number ("formant", "Formant", -12, 12, 0.1f, 0, "st", 1),
             param::number ("mix", "Mix", 0, 100, 0.1f, 100, "%", 0),
             param::number ("output", "Output", -24, 12, 0.1f, 0, "dB", 1),
             param::toggle ("keep", "Keep formants", false),
             param::choice ("mode", "Mode", { "Music", "Fast" }, 0) };
}

ShiftProcessor::ShiftProcessor()
    : PluginBase (createLayout()),
      pitch (raw ("pitch")),
      fine (raw ("fine")),
      formant (raw ("formant")),
      keepFormants (raw ("keep")),
      mode (raw ("mode")),
      mix (raw ("mix")),
      output (raw ("output"))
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

juce::AudioProcessorEditor* ShiftProcessor::createEditor() { return new ShiftEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShiftProcessor(); }
