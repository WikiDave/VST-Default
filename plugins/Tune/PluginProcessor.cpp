#include "PluginProcessor.h"
#include "PluginEditor.h"

static const juce::StringArray noteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (param::choice ("key", "Key", noteNames, 0),
                param::choice ("scale", "Scale", juce::StringArray (scales::names, juce::numElementsInArray (scales::names)), 0),
                param::number ("speed", "Speed", 0, 400, 1, 20, "ms", 0),
                param::number ("amount", "Amount", 0, 100, 0.1f, 100, "%", 0),
                param::number ("fine", "Fine", -100, 100, 1, 0, "ct", 0),
                param::number ("formant", "Formant", -12, 12, 0.1f, 0, "st", 1),
                param::number ("mix", "Mix", 0, 100, 0.1f, 100, "%", 0),
                param::number ("output", "Output", -24, 12, 0.1f, 0, "dB", 1));
    for (int i = 0; i < 12; ++i)
        layout.add (param::toggle ("note" + juce::String (i), "Note " + noteNames[i], true));
    return layout;
}

TuneProcessor::TuneProcessor()
    : PluginBase (createLayout()),
      key (raw ("key")), scale (raw ("scale")), speed (raw ("speed")), amount (raw ("amount")),
      fine (raw ("fine")), formant (raw ("formant")), mix (raw ("mix")), output (raw ("output"))
{
    for (size_t i = 0; i < notes.size(); ++i)
        notes[i] = raw ("note" + juce::String (i));
}

int TuneProcessor::activeNotes() const
{
    const int s = juce::roundToInt (scale->load());
    if (s != scales::custom)
        return scales::mask (s, juce::roundToInt (key->load()));

    int mask = 0;
    for (size_t i = 0; i < notes.size(); ++i)
        if (*notes[i] > 0.5f)
            mask |= 1 << i;
    return mask;
}

void TuneProcessor::prepareToPlay (double sampleRate, int)
{
    int size = 2048;
    for (double rate = 50000.0; sampleRate > rate && size < 16384; rate *= 2.0)
        size *= 2;
    dsp = std::make_unique<TuneDsp> (size, sampleRate);
    setLatencySamples (dsp->latency());

    mixGain.reset (sampleRate, 0.02);
    mixGain.setCurrentAndTargetValue (*mix * 0.01f);
    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (output->load()));
}

void TuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0 || dsp == nullptr)
        return;

    TuneDsp::Params params;
    params.notes = activeNotes();
    params.speedMs = *speed;
    params.amount = *amount * 0.01f;
    params.fine = *fine * 0.01f;
    params.formantRatio = std::exp2 (*formant / 12.0f);
    mixGain.setTargetValue (*mix * 0.01f);
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (output->load()));

    const int channels = juce::jmin (2, buffer.getNumChannels());
    auto* const* data = buffer.getArrayOfWritePointers();

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float wet[2] = { data[0][i], channels > 1 ? data[1][i] : 0.0f }, dry[2] = {};
        if (dsp->processSample (wet, dry, channels, params))
        {
            const int pos = historyPos.load (std::memory_order_relaxed);
            sung[(size_t) pos].store (dsp->detectedNote(), std::memory_order_relaxed);
            tuned[(size_t) pos].store (dsp->correctedNote(), std::memory_order_relaxed);
            historyPos.store ((pos + 1) % kHistory, std::memory_order_release);
        }

        const float m = mixGain.getNextValue(), gain = outputGain.getNextValue();
        for (int c = 0; c < channels; ++c)
            data[c][i] = gain * (dry[c] + m * (wet[c] - dry[c]));
    }
}

juce::AudioProcessorEditor* TuneProcessor::createEditor() { return new TuneEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TuneProcessor(); }
