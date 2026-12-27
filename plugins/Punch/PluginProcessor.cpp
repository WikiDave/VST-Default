#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using P = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    const auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    const auto unit = [] (const char* label, int decimals)
    {
        return A().withLabel (label).withStringFromValueFunction (
            [decimals] (float v, int) { return juce::String (v, decimals); });
    };
    const auto pct = unit ("%", 0);

    return { std::make_unique<P> (id ("attack"),  "Attack",  juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, pct),
             std::make_unique<P> (id ("sustain"), "Sustain", juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, pct),
             std::make_unique<P> (id ("drive"),   "Drive",   juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct),
             std::make_unique<P> (id ("mix"),     "Mix",     juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pct),
             std::make_unique<P> (id ("output"),  "Output",  juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, unit ("dB", 1)) };
}

PunchProcessor::PunchProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo())
                          .withOutput ("Output", juce::AudioChannelSet::stereo())),
      apvts (*this, nullptr, "Punch", createLayout()),
      attack (apvts.getRawParameterValue ("attack")),
      sustain (apvts.getRawParameterValue ("sustain")),
      drive (apvts.getRawParameterValue ("drive")),
      mix (apvts.getRawParameterValue ("mix")),
      output (apvts.getRawParameterValue ("output"))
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

bool PunchProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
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

void PunchProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void PunchProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* PunchProcessor::createEditor() { return new PunchEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PunchProcessor(); }
