#include "PluginEditor.h"

static bool isBlack (int note) { return ((0x54a >> note) & 1) != 0; }

juce::Rectangle<float> NoteKeys::keyArea (int note) const
{
    // Aantal witte toetsen links van elke noot.
    static constexpr int whites[] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
    const float w = (float) getWidth() / 7.0f, h = (float) getHeight();
    if (isBlack (note))
        return { (float) whites[note] * w - w * 0.3f, 0.0f, w * 0.6f, h * 0.58f };
    return juce::Rectangle<float> ((float) whites[note] * w, 0.0f, w, h).reduced (1.0f, 0.0f);
}

void NoteKeys::paint (juce::Graphics& g)
{
    for (const bool black : { false, true })
        for (int n = 0; n < 12; ++n)
        {
            if (isBlack (n) != black)
                continue;
            const bool on = ((notes >> n) & 1) != 0;
            const auto area = keyArea (n);
            g.setColour (style::background);
            g.fillRoundedRectangle (area.expanded (black ? 2.0f : 0.0f, 0.0f), 3.0f);
            g.setColour (n == playing ? style::accent : on ? (black ? style::dim : style::text) : style::track);
            g.fillRoundedRectangle (area, 3.0f);
        }
}

void NoteKeys::refresh (int newNotes, int newPlaying)
{
    if (notes == newNotes && playing == newPlaying)
        return;
    notes = newNotes;
    playing = newPlaying;
    repaint();
}

void NoteKeys::mouseDown (const juce::MouseEvent& e)
{
    int hit = -1;
    for (int n = 0; n < 12; ++n)
        if (keyArea (n).contains (e.position) && (hit < 0 || isBlack (n)))
            hit = n;
    if (hit < 0)
        return;

    const auto set = [this] (const juce::String& id, float value)
    {
        auto* p = processor.apvts.getParameter (id);
        const float normalised = p->convertTo0to1 (value);
        if (juce::approximatelyEqual (p->getValue(), normalised))
            return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (normalised);
        p->endChangeGesture();
    };
    // Begin vanaf de gekozen toonladder en pas daarin deze ene noot aan.
    const int wanted = processor.activeNotes() ^ (1 << hit);
    for (int n = 0; n < 12; ++n)
        set ("note" + juce::String (n), ((wanted >> n) & 1) != 0 ? 1.0f : 0.0f);
    set ("scale", (float) scales::custom);
}

TuneEditor::TuneEditor (TuneProcessor& p) : AudioProcessorEditor (p), processor (p), keys (p)
{
    setLookAndFeel (&lookAndFeel);
    const char* ids[] = { "speed", "amount", "fine", "formant", "mix", "output" };
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].attach (*this, processor.apvts, ids[i]);

    const auto addCombo = [this] (juce::ComboBox& box, const char* id)
    {
        auto* param = processor.apvts.getParameter (id);
        box.addItemList (param->getAllValueStrings(), 1);
        box.setTitle (param->getName (32));
        addAndMakeVisible (box);
        return std::make_unique<ComboAttachment> (processor.apvts, id, box);
    };
    keyAttachment = addCombo (key, "key");
    scaleAttachment = addCombo (scale, "scale");
    addAndMakeVisible (keys);

    setSize (600, 420);
    startTimerHz (30);
}

TuneEditor::~TuneEditor() { setLookAndFeel (nullptr); }

void TuneEditor::timerCallback()
{
    constexpr int n = TuneProcessor::kHistory;
    const int last = (processor.historyPos.load (std::memory_order_acquire) + n - 1) % n;
    const float note = processor.tuned[(size_t) last].load (std::memory_order_relaxed);
    if (note > 0.0f && std::abs (note - centreNote) > 5.0f)
        centreNote += (note - centreNote) * 0.15f; // beeld schuift mee met de stem

    keys.refresh (processor.activeNotes(), note > 0.0f ? juce::roundToInt (note) % 12 : -1);
    repaint (display);
}

void TuneEditor::paintPitch (juce::Graphics& g, const std::array<std::atomic<float>, TuneProcessor::kHistory>& notes,
                             juce::Colour colour, float width)
{
    constexpr int n = TuneProcessor::kHistory;
    const auto area = display.toFloat();
    const int start = processor.historyPos.load (std::memory_order_acquire);
    juce::Path path;
    float previous = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float note = notes[(size_t) ((start + i) % n)].load (std::memory_order_relaxed);
        if (note > 0.0f)
        {
            const juce::Point<float> point (area.getX() + area.getWidth() * (float) i / (float) (n - 1),
                                            area.getCentreY() - (note - centreNote) * area.getHeight() / 16.0f);
            if (previous > 0.0f && std::abs (note - previous) < 3.0f) path.lineTo (point);
            else                                                      path.startNewSubPath (point);
        }
        previous = note;
    }
    g.setColour (colour);
    g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void TuneEditor::paint (juce::Graphics& g)
{
    style::paintHeader (g, getWidth(), "Tune");
    const auto area = display.toFloat();
    g.setColour (style::panel);
    g.fillRoundedRectangle (area, 4.0f);

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (display);

    // Een balk per toegestane noot; namen op de C's.
    const float rowHeight = area.getHeight() / 16.0f;
    const int notes = processor.activeNotes();
    g.setFont (juce::FontOptions (11.0f));
    for (int n = (int) centreNote - 9; n <= (int) centreNote + 10; ++n)
    {
        if (n < 0 || ((notes >> (n % 12)) & 1) == 0)
            continue;
        const float y = area.getCentreY() - ((float) n - centreNote) * rowHeight;
        g.setColour (style::track.withAlpha (0.35f));
        g.fillRect (area.getX(), y - rowHeight * 0.35f, area.getWidth(), rowHeight * 0.7f);
        if (n % 12 == 0)
        {
            g.setColour (style::dim);
            g.drawText ("C" + juce::String (n / 12), juce::Rectangle<float> (area.getX() + 4.0f, y - 7.0f, 30.0f, 14.0f),
                        juce::Justification::centredLeft); // telling van FL Studio: C5 = 60
        }
    }
    paintPitch (g, processor.sung, style::text.withAlpha (0.6f), 1.2f);
    paintPitch (g, processor.tuned, style::accent, 2.5f);
}

void TuneEditor::resized()
{
    auto area = getLocalBounds().reduced (16, 10);
    area.removeFromTop (34);
    display = area.removeFromTop (150);
    area.removeFromTop (12);
    auto row = area.removeFromTop (60);
    keys.setBounds (row.removeFromLeft (300));
    row.removeFromLeft (16);
    key.setBounds (row.removeFromTop (26).removeFromLeft (80));
    row.removeFromTop (8);
    scale.setBounds (row.removeFromTop (26));
    area.removeFromTop (14);
    const int w = area.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
        k.setBounds (area.removeFromLeft (w));
}
