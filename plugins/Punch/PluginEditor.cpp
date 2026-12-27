#include "PluginEditor.h"

namespace
{
const juce::Colour background { 0xff1b1d22 }, panel { 0xff121317 }, track { 0xff363a43 },
    text { 0xffe8e6e1 }, dim { 0xff7d828e }, accent { 0xffff8a3d };
}

PunchLookAndFeel::PunchLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, dim);
}

void PunchLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const auto centre = area.getCentre();
    const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);
    // De boog begint bij 0, dus bij -100..100 vanuit het midden.
    const float zero = (float) slider.valueToProportionOfLength (
        juce::jlimit (slider.getMinimum(), slider.getMaximum(), 0.0));
    const float zeroAngle = startAngle + zero * (endAngle - startAngle);
    const juce::PathStrokeType stroke (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (track);
    g.strokePath (arc, stroke);

    if (std::abs (angle - zeroAngle) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                             juce::jmin (zeroAngle, angle), juce::jmax (zeroAngle, angle), true);
        g.setColour (accent);
        g.strokePath (value, stroke);
    }

    g.setColour (track);
    g.fillEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (centre));
    g.setColour (text);
    g.drawLine ({ centre.getPointOnCircumference (radius * 0.35f, angle),
                  centre.getPointOnCircumference (radius * 0.65f, angle) }, 3.0f);
}

PunchEditor::PunchEditor (PunchProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    const char* ids[] = { "attack", "sustain", "drive", "mix", "output" };

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& k = knobs[i];
        auto* param = processor.apvts.getParameter (ids[i]);
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 20);
        k.slider.setTextValueSuffix (" " + param->getLabel());
        k.slider.setTitle (param->getName (32));
        k.label.setText (param->getName (32), juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.apvts, ids[i], k.slider);
    }

    setSize (560, 330);
    startTimerHz (30);
}

PunchEditor::~PunchEditor() { setLookAndFeel (nullptr); }

void PunchEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
    g.setColour (text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("Punch", 16, 10, 200, 24, juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (13.0f));
    g.setColour (dim);
    g.drawText ("In", getWidth() - 90, 10, 30, 24, juce::Justification::centredRight);
    g.setColour (accent);
    g.drawText ("Out", getWidth() - 50, 10, 34, 24, juce::Justification::centredRight);

    const auto area = display.toFloat();
    g.setColour (panel);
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

    g.setColour (accent.withAlpha (0.75f));
    g.fillPath (out);
    g.setColour (text.withAlpha (0.7f));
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
    {
        auto cell = area.removeFromLeft (w);
        k.label.setBounds (cell.removeFromTop (20));
        k.slider.setBounds (cell);
    }
}
