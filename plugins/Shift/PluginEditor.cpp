#include "PluginEditor.h"

ShiftEditor::ShiftEditor (ShiftProcessor& p)
    : AudioProcessorEditor (p), processor (p), fftData ((size_t) ShiftProcessor::kScope * 2)
{
    setLookAndFeel (&lookAndFeel);
    const char* ids[] = { "pitch", "fine", "formant", "mix", "output" };
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].attach (*this, processor.apvts, ids[i]);

    addAndMakeVisible (keepFormants);
    keepAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.apvts, "keep", keepFormants);

    mode.addItemList (processor.apvts.getParameter ("mode")->getAllValueStrings(), 1);
    mode.setTitle ("Mode");
    addAndMakeVisible (mode);
    modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.apvts, "mode", mode);

    setSize (560, 366);
    startTimerHz (30);
}

ShiftEditor::~ShiftEditor() { setLookAndFeel (nullptr); }

void ShiftEditor::timerCallback()
{
    updateCurve (processor.inputScope, inputCurve);
    updateCurve (processor.outputScope, outputCurve);
    repaint (display);
}

void ShiftEditor::updateCurve (const std::array<std::atomic<float>, ShiftProcessor::kScope>& scope, Curve& curve)
{
    constexpr int n = ShiftProcessor::kScope;
    const int start = processor.scopePos.load (std::memory_order_acquire);
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
        fftData[(size_t) i] = w * scope[(size_t) ((start + i) % n)].load (std::memory_order_relaxed);
    }
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    // Logaritmische frequentie-as van 40 Hz tot 16 kHz.
    const double rate = processor.getSampleRate() > 0 ? processor.getSampleRate() : 44100.0;
    const auto binAt = [&] (int i) { return 40.0 * std::pow (400.0, (double) i / kPoints) * n / rate; };
    for (int i = 0; i < kPoints; ++i)
    {
        const int from = juce::jlimit (1, n / 2 - 1, (int) binAt (i));
        const int to = juce::jlimit (from, n / 2 - 1, (int) binAt (i + 1));
        const float peak = *std::max_element (fftData.begin() + from, fftData.begin() + to + 1);
        const float db = juce::Decibels::gainToDecibels (peak * 4.0f / (float) n, -80.0f);
        const float value = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -80.0f, 0.0f, 0.0f, 1.0f));
        curve[(size_t) i] = juce::jmax (value, curve[(size_t) i] * 0.85f);
    }
}

juce::Path ShiftEditor::makePath (const Curve& curve, bool closed) const
{
    const auto area = display.toFloat().reduced (0.0f, 4.0f);
    juce::Path path;
    for (int i = 0; i < kPoints; ++i)
    {
        const juce::Point<float> point (area.getX() + area.getWidth() * (float) i / (float) (kPoints - 1),
                                        area.getBottom() - area.getHeight() * curve[(size_t) i]);
        if (i == 0) path.startNewSubPath (point);
        else        path.lineTo (point);
    }
    if (closed)
    {
        path.lineTo (area.getBottomRight());
        path.lineTo (area.getBottomLeft());
        path.closeSubPath();
    }
    return path;
}

void ShiftEditor::paint (juce::Graphics& g)
{
    style::paintHeader (g, getWidth(), "Shift");
    g.setColour (style::panel);
    g.fillRoundedRectangle (display.toFloat(), 4.0f);
    g.setColour (style::accent.withAlpha (0.75f));
    g.fillPath (makePath (outputCurve, true));
    g.setColour (style::text.withAlpha (0.7f));
    g.strokePath (makePath (inputCurve, false), juce::PathStrokeType (1.0f));
}

void ShiftEditor::resized()
{
    auto area = getLocalBounds().reduced (16, 10);
    area.removeFromTop (34);
    display = area.removeFromTop (130);
    area.removeFromTop (10);
    auto options = area.removeFromTop (26);
    keepFormants.setBounds (options.removeFromLeft (150));
    mode.setBounds (options.removeFromRight (110));
    area.removeFromTop (12);
    const int w = area.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
        k.setBounds (area.removeFromLeft (w));
}
