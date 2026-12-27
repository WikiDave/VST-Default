#pragma once
#include "PluginProcessor.h"
#include "Style.h"

/** Eén octaaf: gevulde toetsen doen mee. Klikken zet een noot aan of uit (toonladder wordt Custom). */
class NoteKeys : public juce::Component
{
public:
    explicit NoteKeys (TuneProcessor& p) : processor (p) { setTitle ("Notes"); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh (int newNotes, int newPlaying);

private:
    juce::Rectangle<float> keyArea (int note) const;
    TuneProcessor& processor;
    int notes = 0xfff, playing = -1;
};

class TuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TuneEditor (TuneProcessor&);
    ~TuneEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    void timerCallback() override;
    void paintPitch (juce::Graphics&, const std::array<std::atomic<float>, TuneProcessor::kHistory>&, juce::Colour, float width);

    TuneProcessor& processor;
    style::LookAndFeel lookAndFeel;
    std::array<style::Knob, 6> knobs;
    juce::ComboBox key, scale;
    std::unique_ptr<ComboAttachment> keyAttachment, scaleAttachment;
    NoteKeys keys;
    juce::Rectangle<int> display;
    float centreNote = 60.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuneEditor)
};
