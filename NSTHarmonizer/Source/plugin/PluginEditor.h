#pragma once

#include <JuceHeader.h>

#include "LookAndFeel.h"
#include "PluginProcessor.h"

namespace nsth
{

// Rotary knob with a name above and the value below.
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name, juce::Colour colour);
    void resized() override;
    juce::Slider slider;

private:
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A row of mutually exclusive buttons bound to a choice parameter.
class SegmentedChoice : public juce::Component
{
public:
    SegmentedChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::StringArray& labels);
    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

class VoiceStrip : public juce::Component
{
public:
    VoiceStrip (NSTHarmonizerProcessor& p, int voiceIndex);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (HarmonyMode mode, bool sounding, float midi);

private:
    void rebuildIntervalMenu (HarmonyMode mode);
    void setIntervalSelection (int value);

    NSTHarmonizerProcessor& proc;
    int index;
    juce::Colour colour;
    juce::ToggleButton onButton, doubleButton { "DBL" }, muteButton { "M" }, soloButton { "S" };
    juce::ComboBox intervalBox;
    juce::Label noteLabel;
    Knob level, pan, formant, vibrato, retune, strength, humanize;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt, dblAtt, muteAtt, soloAtt;
    std::unique_ptr<juce::ParameterAttachment> intervalAtt;
    juce::RangedAudioParameter* intervalParam = nullptr;
    HarmonyMode shownMode = HarmonyMode::NumModes;
    int intervalValue = 0;
    bool enabled = false;
};

class ProgressionPanel : public juce::Component
{
public:
    explicit ProgressionPanel (NSTHarmonizerProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (bool chordMode);

private:
    NSTHarmonizerProcessor& proc;
    juce::ToggleButton enableButton { "Follow progression" };
    juce::ComboBox lengthBox;
    juce::Label title;
    struct Slot
    {
        juce::ComboBox root, quality, beats;
    };
    std::array<Slot, NSTHarmonizerProcessor::kProgressionSlots> slots;
    int highlighted = -2;
};

class NSTHarmonizerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NSTHarmonizerEditor (NSTHarmonizerProcessor&);
    ~NSTHarmonizerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void buildPresetMenu();
    void stepPreset (int delta);
    void savePreset();
    void loadPreset();

    NSTHarmonizerProcessor& proc;
    NSTLookAndFeel lnf;

    // header
    juce::Label title;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, saveButton { "Save" }, loadButton { "Load" };
    juce::ComboBox presetBox;
    SegmentedChoice qualityChoice;
    juce::Label latencyLabel;

    // harmony row
    SegmentedChoice modeChoice;
    juce::ComboBox keyBox, scaleBox, chordRootBox, chordTypeBox;
    juce::ToggleButton chordMidiButton { "From MIDI" };
    juce::Label keyLabel, scaleLabel, chordLabel, modeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt, chordRootAtt, chordTypeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chordMidiAtt;

    // pitch readout
    juce::Label inputNote, inputCaption, midiNotes;

    juce::OwnedArray<VoiceStrip> strips;

    // lead + mix
    juce::Label leadTitle, mixTitle;
    Knob leadLevel, leadPan, leadTune, leadRetune, harmonyLevel, consonants, spread;

    ProgressionPanel progressionPanel;
    std::unique_ptr<juce::FileChooser> chooser;
    int shownPreset = -2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NSTHarmonizerEditor)
};

} // namespace nsth
