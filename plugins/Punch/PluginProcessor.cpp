#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    return { param::number ("attack", "Attack", -100, 100, 0.1f, 0, "%", 0),
             param::number ("sustain", "Sustain", -100, 100, 0.1f, 0, "%", 0),
             param::number ("drive", "Drive", 0, 100, 0.1f, 0, "%", 0),
             param::number ("mix", "Mix", 0, 100, 0.1f, 100, "%", 0),
             param::number ("output", "Output", -24, 12, 0.1f, 0, "dB", 1) };
}

PunchProcessor::PunchProcessor()
    : PluginBase (createLayout()),
      attack (raw ("attack")),
      sustain (raw ("sustain")),
      drive (raw ("drive")),
      mix (raw ("mix")),
      output (raw ("output"))
{
}

static PunchDsp::Params toDsp (float a, float s, float d, float m, float o)
{
    return { a * 0.01f, s * 0.01f, d * 0.01f, m * 0.01f, o };
}

void PunchProcessor::prepareToPlay (double sampleRate, int)
{
    dsp.setParams (toDsp (*attack, *sustain, *drive, *mix, *output));
    dsp.prepare (sampleRate);
    samplesPerPeak = juce::jmax (1, (int) (sampleRate * 3.0 / kHistory)); // 3 seconden in beeld
    peakCount = 0;
    inPeak = outPeak = 0.0f;
}

void PunchProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0)
        return;

    dsp.setParams (toDsp (*attack, *sustain, *drive, *mix, *output));

    // Opknippen op de grenzen van de golfvormweergave.
    for (int pos = 0; pos < buffer.getNumSamples();)
    {
        const int num = juce::jmin (buffer.getNumSamples() - pos, samplesPerPeak - peakCount);
        processChunk (buffer, pos, num);
        pos += num;
    }
}

void PunchProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int num)
{
    inPeak = juce::jmax (inPeak, buffer.getMagnitude (start, num));
    dsp.process (buffer.getWritePointer (0, start),
                 buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : nullptr, num);
    outPeak = juce::jmax (outPeak, buffer.getMagnitude (start, num));

    peakCount += num;
    if (peakCount >= samplesPerPeak)
    {
        const int pos = historyPos.load (std::memory_order_relaxed);
        inputPeaks[(size_t) pos].store (inPeak, std::memory_order_relaxed);
        outputPeaks[(size_t) pos].store (outPeak, std::memory_order_relaxed);
        historyPos.store ((pos + 1) % kHistory, std::memory_order_release);
        peakCount = 0;
        inPeak = outPeak = 0.0f;
    }
}

juce::AudioProcessorEditor* PunchProcessor::createEditor() { return new PunchEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PunchProcessor(); }
