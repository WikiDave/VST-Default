#include "PluginEditor.h"

PunchEditor::PunchEditor (PunchProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    const char* ids[] = { "attack", "sustain", "drive", "mix", "output" };

    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].attach (*this, processor.apvts, ids[i]);

    setSize (560, 330);
    startTimerHz (30);
}

PunchEditor::~PunchEditor() { setLookAndFeel (nullptr); }

void PunchEditor::paint (juce::Graphics& g)
{
    style::paintHeader (g, getWidth(), "Punch");

    const auto area = display.toFloat();
    g.setColour (style::panel);
    g.fillRoundedRectangle (area, 4.0f);

    // Uitgang als vlak, ingang als lijn erbovenop.
    constexpr int n = PunchProcessor::kHistory;
    const int start = processor.historyPos.load (std::memory_order_acquire);
    const auto xAt = [&] (int i) { return area.getX() + area.getWidth() * (float) i / (float) (n - 1); };
    const auto height = [&] (const auto& peaks, int i)
    {
        return juce::jmin (1.0f, peaks[(size_t) ((start + i) % n)].load (std::memory_order_relaxed))
             * area.getHeight() * 0.47f;
    };

    juce::Path out, inTop, inBottom;
    out.startNewSubPath (area.getX(), area.getCentreY());
    for (int i = 0; i < n; ++i)
        out.lineTo (xAt (i), area.getCentreY() - height (processor.outputPeaks, i));
    for (int i = n; --i >= 0;)
        out.lineTo (xAt (i), area.getCentreY() + height (processor.outputPeaks, i));
    out.closeSubPath();

    for (int i = 0; i < n; ++i)
    {
        const float h = height (processor.inputPeaks, i);
        const juce::Point<float> top (xAt (i), area.getCentreY() - h), bottom (xAt (i), area.getCentreY() + h);
        if (i == 0) { inTop.startNewSubPath (top); inBottom.startNewSubPath (bottom); }
        else        { inTop.lineTo (top); inBottom.lineTo (bottom); }
    }

    g.setColour (style::accent.withAlpha (0.75f));
    g.fillPath (out);
    g.setColour (style::text.withAlpha (0.7f));
    g.strokePath (inTop, juce::PathStrokeType (1.0f));
    g.strokePath (inBottom, juce::PathStrokeType (1.0f));
}

void PunchEditor::resized()
{
    auto area = getLocalBounds().reduced (16, 10);
    area.removeFromTop (34);
    display = area.removeFromTop (130);
    area.removeFromTop (12);
    const int w = area.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
        k.setBounds (area.removeFromLeft (w));
}
