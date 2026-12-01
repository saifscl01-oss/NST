#include "PluginEditor.h"

#include "FactoryPresets.h"

namespace nsth
{

namespace
{
constexpr int kWidth = 1120;
constexpr int kHeight = 640;
constexpr int kHeaderH = 54;
constexpr int kHarmonyRowH = 64;
constexpr int kStripsH = 392;
constexpr int kSideW = 236;

void styleCaption (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    l.setColour (juce::Label::textColourId, colours::textDim);
    l.setJustificationType (juce::Justification::centredLeft);
}

void fillChoices (juce::ComboBox& box, juce::AudioProcessorValueTreeState& s, const char* id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
        box.addItemList (p->choices, 1);
}
} // namespace

// ------------------------------------------------------------------- Knob

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name, juce::Colour colour)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
    slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxTextColourId, colours::textDim);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, colours::textDim);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (13));
    slider.setBounds (r);
}

// --------------------------------------------------------- SegmentedChoice

SegmentedChoice::SegmentedChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::StringArray& labels)
{
    auto* param = state.getParameter (paramId);
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setClickingTogglesState (false);
        b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < labels.size() - 1 ? juce::Button::ConnectedOnRight : 0));
        b->onClick = [this, i] { attachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
    {
        const int sel = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == sel, juce::dontSendNotification);
    });
    attachment->sendInitialUpdate();
}

void SegmentedChoice::resized()
{
    auto r = getLocalBounds();
    const int w = r.getWidth() / juce::jmax (1, buttons.size());
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (i == buttons.size() - 1 ? r : r.removeFromLeft (w));
}

// --------------------------------------------------------------- VoiceStrip

VoiceStrip::VoiceStrip (NSTHarmonizerProcessor& p, int v)
    : proc (p), index (v), colour (colours::voice (v)),
      level (p.getState(), params::voiceId (v, params::vLevel), "LEVEL", colour),
      pan (p.getState(), params::voiceId (v, params::vPan), "PAN", colour),
      formant (p.getState(), params::voiceId (v, params::vFormant), "GENDER", colour),
      vibrato (p.getState(), params::voiceId (v, params::vVibrato), "VIBRATO", colour),
      retune (p.getState(), params::voiceId (v, params::vRetune), "RETUNE", colour),
      strength (p.getState(), params::voiceId (v, params::vStrength), "TUNE", colour),
      humanize (p.getState(), params::voiceId (v, params::vHumanize), "HUMAN", colour)
{
    auto& s = p.getState();
    onButton.setButtonText (juce::String (v + 1));
    onButton.setColour (juce::ToggleButton::tickColourId, colour);
    onButton.setTooltip ("Turn voice " + juce::String (v + 1) + " on/off");
    for (auto* b : { &doubleButton, &muteButton, &soloButton })
        b->setColour (juce::ToggleButton::tickColourId, colour);
    doubleButton.setTooltip ("Double: add a second, slightly different singer on this part");
    muteButton.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xfffc8181));
    soloButton.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xfff6e05e));

    for (auto* c : std::initializer_list<juce::Component*> { &onButton, &doubleButton, &muteButton, &soloButton, &intervalBox, &noteLabel,
                                                             &level, &pan, &formant, &vibrato, &retune, &strength, &humanize })
        addAndMakeVisible (c);

    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, params::voiceId (v, params::vOn), onButton);
    dblAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, params::voiceId (v, params::vDouble), doubleButton);
    muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, params::voiceId (v, params::vMute), muteButton);
    soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, params::voiceId (v, params::vSolo), soloButton);

    noteLabel.setJustificationType (juce::Justification::centred);
    noteLabel.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    noteLabel.setColour (juce::Label::textColourId, colour);

    intervalParam = s.getParameter (params::voiceId (v, params::vInterval));
    intervalAtt = std::make_unique<juce::ParameterAttachment> (*intervalParam, [this] (float value)
    {
        intervalValue = juce::roundToInt (value);
        setIntervalSelection (intervalValue);
    });
    intervalBox.onChange = [this]
    {
        const int id = intervalBox.getSelectedId();
        if (id != 0)
            intervalAtt->setValueAsCompleteGesture ((float) (id - 100));
    };
    rebuildIntervalMenu (HarmonyMode::Scale);
    intervalAtt->sendInitialUpdate();
}

void VoiceStrip::rebuildIntervalMenu (HarmonyMode mode)
{
    shownMode = mode;
    intervalBox.clear (juce::dontSendNotification);
    const auto [lo, hi] = params::intervalRange (mode);
    if (mode == HarmonyMode::Midi)
    {
        intervalBox.addItem ("MIDI note", 100 + intervalValue);
        intervalBox.setEnabled (false);
    }
    else
    {
        intervalBox.setEnabled (true);
        for (int i = hi; i >= lo; --i)
            intervalBox.addItem (params::intervalLabel (mode, i), 100 + i);
    }
    setIntervalSelection (intervalValue);
}

void VoiceStrip::setIntervalSelection (int value)
{
    if (shownMode == HarmonyMode::Midi)
    {
        intervalBox.setText ("MIDI note", juce::dontSendNotification);
        return;
    }
    const auto [lo, hi] = params::intervalRange (shownMode);
    if (value < lo || value > hi)
        intervalBox.setText (params::intervalLabel (shownMode, value), juce::dontSendNotification);
    else
        intervalBox.setSelectedId (100 + value, juce::dontSendNotification);
}

void VoiceStrip::refresh (HarmonyMode mode, bool sounding, float midi)
{
    if (mode != shownMode)
        rebuildIntervalMenu (mode);
    const bool on = onButton.getToggleState();
    if (on != enabled)
    {
        enabled = on;
        for (auto* c : std::initializer_list<juce::Component*> { &intervalBox, &level, &pan, &formant, &vibrato, &retune, &strength, &humanize,
                                                                 &doubleButton, &muteButton, &soloButton })
            c->setAlpha (on ? 1.0f : 0.35f);
        repaint();
    }
    const auto text = (on && sounding) ? juce::String (midiNoteName (juce::roundToInt (midi))) : juce::String ("-");
    if (noteLabel.getText() != text)
        noteLabel.setText (text, juce::dontSendNotification);
}

void VoiceStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (enabled ? colour.withAlpha (0.8f) : colours::outline);
    g.fillRoundedRectangle (r.removeFromTop (3.0f), 1.5f);
}

void VoiceStrip::resized()
{
    auto r = getLocalBounds().reduced (8, 8);
    r.removeFromTop (2);
    auto top = r.removeFromTop (24);
    onButton.setBounds (top.removeFromLeft (30));
    top.removeFromLeft (4);
    noteLabel.setBounds (top);
    r.removeFromTop (6);
    intervalBox.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);

    auto toggles = r.removeFromBottom (22);
    const int tw = toggles.getWidth() / 3;
    doubleButton.setBounds (toggles.removeFromLeft (tw).reduced (1, 0));
    muteButton.setBounds (toggles.removeFromLeft (tw).reduced (1, 0));
    soloButton.setBounds (toggles.reduced (1, 0));
    r.removeFromBottom (4);

    const int rowH = r.getHeight() / 4;
    auto row = [&] (Knob& a, Knob* b)
    {
        auto line = r.removeFromTop (rowH);
        if (b == nullptr)
        {
            a.setBounds (line.withSizeKeepingCentre (line.getWidth() / 2, line.getHeight()));
            return;
        }
        a.setBounds (line.removeFromLeft (line.getWidth() / 2));
        b->setBounds (line);
    };
    row (level, &pan);
    row (retune, &strength);
    row (formant, &vibrato);
    row (humanize, nullptr);
}

// --------------------------------------------------------- ProgressionPanel

ProgressionPanel::ProgressionPanel (NSTHarmonizerProcessor& p) : proc (p)
{
    styleCaption (title, "CHORD PROGRESSION  (Chord mode, follows the song position)");
    addAndMakeVisible (title);
    enableButton.setToggleState (proc.progressionEnabled.load(), juce::dontSendNotification);
    enableButton.onClick = [this] { proc.progressionEnabled = enableButton.getToggleState(); };
    addAndMakeVisible (enableButton);

    for (int i = 1; i <= NSTHarmonizerProcessor::kProgressionSlots; ++i)
        lengthBox.addItem (juce::String (i) + (i == 1 ? " chord" : " chords"), i);
    lengthBox.setSelectedId (proc.progressionLength.load(), juce::dontSendNotification);
    lengthBox.onChange = [this] { proc.progressionLength = lengthBox.getSelectedId(); };
    addAndMakeVisible (lengthBox);

    static const int beatChoices[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
    for (int i = 0; i < NSTHarmonizerProcessor::kProgressionSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        auto& ps = proc.progression[(size_t) i];
        for (int n = 0; n < 12; ++n)
            s.root.addItem (noteName (n), n + 1);
        for (int q = 0; q < (int) ChordQuality::NumQualities; ++q)
            s.quality.addItem (chordQualityName ((ChordQuality) q), q + 1);
        for (int b : beatChoices)
            s.beats.addItem (juce::String (b) + (b == 1 ? " beat" : " beats"), b);
        s.root.setSelectedId (ps.root.load() + 1, juce::dontSendNotification);
        s.quality.setSelectedId (ps.quality.load() + 1, juce::dontSendNotification);
        s.beats.setSelectedId (ps.beats.load(), juce::dontSendNotification);
        s.root.onChange = [&ps, &s] { ps.root = s.root.getSelectedId() - 1; };
        s.quality.onChange = [&ps, &s] { ps.quality = s.quality.getSelectedId() - 1; };
        s.beats.onChange = [&ps, &s] { ps.beats = s.beats.getSelectedId(); };
        addAndMakeVisible (s.root);
        addAndMakeVisible (s.quality);
        addAndMakeVisible (s.beats);
    }
}

void ProgressionPanel::refresh (bool chordMode)
{
    // Keep in sync with state loaded by the host or a preset.
    if (enableButton.getToggleState() != proc.progressionEnabled.load())
        enableButton.setToggleState (proc.progressionEnabled.load(), juce::dontSendNotification);
    if (lengthBox.getSelectedId() != proc.progressionLength.load())
        lengthBox.setSelectedId (proc.progressionLength.load(), juce::dontSendNotification);

    const int len = proc.progressionLength.load();
    for (int i = 0; i < NSTHarmonizerProcessor::kProgressionSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        auto& ps = proc.progression[(size_t) i];
        if (s.root.getSelectedId() != ps.root.load() + 1)
            s.root.setSelectedId (ps.root.load() + 1, juce::dontSendNotification);
        if (s.quality.getSelectedId() != ps.quality.load() + 1)
            s.quality.setSelectedId (ps.quality.load() + 1, juce::dontSendNotification);
        if (s.beats.getSelectedId() != ps.beats.load())
            s.beats.setSelectedId (ps.beats.load(), juce::dontSendNotification);
        const float a = i < len ? 1.0f : 0.3f;
        s.root.setAlpha (a);
        s.quality.setAlpha (a);
        s.beats.setAlpha (a);
    }
    setAlpha (chordMode ? 1.0f : 0.55f);

    const int current = proc.progressionCurrentSlot.load();
    if (current != highlighted)
    {
        highlighted = current;
        repaint();
    }
}

void ProgressionPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 6.0f);
    if (highlighted >= 0)
    {
        const auto& s = slots[(size_t) highlighted];
        auto b = s.root.getBounds().getUnion (s.beats.getBounds()).toFloat().expanded (4.0f);
        g.setColour (colours::accent.withAlpha (0.18f));
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (colours::accent);
        g.drawRoundedRectangle (b, 5.0f, 1.2f);
    }
}

void ProgressionPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto top = r.removeFromTop (22);
    title.setBounds (top.removeFromLeft (420));
    lengthBox.setBounds (top.removeFromRight (110));
    top.removeFromRight (8);
    enableButton.setBounds (top.removeFromRight (150));
    r.removeFromTop (8);
    const int w = r.getWidth() / NSTHarmonizerProcessor::kProgressionSlots;
    for (int i = 0; i < NSTHarmonizerProcessor::kProgressionSlots; ++i)
    {
        auto cell = r.removeFromLeft (w).reduced (6, 0);
        auto line = cell.removeFromTop (24);
        slots[(size_t) i].root.setBounds (line.removeFromLeft (line.getWidth() / 2 - 2));
        line.removeFromLeft (4);
        slots[(size_t) i].quality.setBounds (line);
        cell.removeFromTop (4);
        slots[(size_t) i].beats.setBounds (cell.removeFromTop (22));
    }
}

// ------------------------------------------------------------------- Editor

NSTHarmonizerEditor::NSTHarmonizerEditor (NSTHarmonizerProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      qualityChoice (p.getState(), params::quality, { "TRACK", "MIX" }),
      modeChoice (p.getState(), params::mode, { "SCALE", "CHORD", "MIDI", "FIXED" }),
      leadLevel (p.getState(), params::leadLevel, "LEVEL", colours::text),
      leadPan (p.getState(), params::leadPan, "PAN", colours::text),
      leadTune (p.getState(), params::leadCorrection, "TUNE", colours::text),
      leadRetune (p.getState(), params::leadRetune, "RETUNE", colours::text),
      harmonyLevel (p.getState(), params::harmonyLevel, "HARMONY", colours::accent),
      consonants (p.getState(), params::consonants, "CONSONANTS", colours::accent),
      spread (p.getState(), params::spread, "DBL SPREAD", colours::accent),
      progressionPanel (p)
{
    setLookAndFeel (&lnf);
    auto& s = p.getState();

    title.setText ("NST HARMONIZER", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, colours::text);
    addAndMakeVisible (title);

    buildPresetMenu();
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
            proc.loadFactoryPreset (id - 1);
    };
    prevPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this] { savePreset(); };
    loadButton.onClick = [this] { loadPreset(); };
    prevPreset.setTooltip ("Previous preset");
    nextPreset.setTooltip ("Next preset");
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevPreset, &nextPreset, &saveButton, &loadButton, &qualityChoice, &latencyLabel })
        addAndMakeVisible (c);
    latencyLabel.setFont (juce::FontOptions (11.0f));
    latencyLabel.setColour (juce::Label::textColourId, colours::textDim);
    latencyLabel.setJustificationType (juce::Justification::centredRight);

    styleCaption (modeLabel, "HARMONY MODE");
    styleCaption (keyLabel, "KEY");
    styleCaption (scaleLabel, "SCALE");
    styleCaption (chordLabel, "CHORD");
    fillChoices (keyBox, s, params::key);
    fillChoices (scaleBox, s, params::scale);
    fillChoices (chordRootBox, s, params::chordRoot);
    fillChoices (chordTypeBox, s, params::chordQuality);
    keyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, params::key, keyBox);
    scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, params::scale, scaleBox);
    chordRootAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, params::chordRoot, chordRootBox);
    chordTypeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, params::chordQuality, chordTypeBox);
    chordMidiAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, params::chordFromMidi, chordMidiButton);
    chordMidiButton.setTooltip ("Take the chord from notes played on the MIDI input");
    for (auto* c : std::initializer_list<juce::Component*> { &modeChoice, &keyBox, &scaleBox, &chordRootBox, &chordTypeBox, &chordMidiButton,
                                                             &modeLabel, &keyLabel, &scaleLabel, &chordLabel })
        addAndMakeVisible (c);

    inputNote.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    inputNote.setJustificationType (juce::Justification::centred);
    styleCaption (inputCaption, "INPUT");
    inputCaption.setJustificationType (juce::Justification::centred);
    midiNotes.setFont (juce::FontOptions (11.0f));
    midiNotes.setColour (juce::Label::textColourId, colours::textDim);
    midiNotes.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (inputNote);
    addAndMakeVisible (inputCaption);
    addAndMakeVisible (midiNotes);

    for (int v = 0; v < kNumVoices; ++v)
        addAndMakeVisible (strips.add (new VoiceStrip (p, v)));

    styleCaption (leadTitle, "LEAD VOCAL");
    styleCaption (mixTitle, "HARMONY MIX");
    for (auto* c : std::initializer_list<juce::Component*> { &leadTitle, &mixTitle, &leadLevel, &leadPan, &leadTune, &leadRetune,
                                                             &harmonyLevel, &consonants, &spread, &progressionPanel })
        addAndMakeVisible (c);

    setSize (kWidth, kHeight);
    startTimerHz (24);
    timerCallback();
}

NSTHarmonizerEditor::~NSTHarmonizerEditor()
{
    setLookAndFeel (nullptr);
}

void NSTHarmonizerEditor::buildPresetMenu()
{
    presetBox.clear (juce::dontSendNotification);
    juce::String lastCat;
    for (int i = 0; i < numFactoryPresets(); ++i)
    {
        const auto info = factoryPresetInfo (i);
        if (lastCat != info.category)
        {
            if (lastCat.isNotEmpty())
                presetBox.addSeparator();
            presetBox.addSectionHeading (info.category);
            lastCat = info.category;
        }
        presetBox.addItem (info.name, i + 1);
    }
    presetBox.setTextWhenNothingSelected ("Choose a preset");
}

void NSTHarmonizerEditor::stepPreset (int delta)
{
    const int n = numFactoryPresets();
    int cur = proc.getCurrentPresetIndex();
    cur = cur < 0 ? (delta > 0 ? 0 : n - 1) : (cur + delta + n) % n;
    proc.loadFactoryPreset (cur);
}

void NSTHarmonizerEditor::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Save preset", NSTHarmonizerProcessor::userPresetFolder().getChildFile ("My Preset.nsthpreset"), "*.nsthpreset");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f != juce::File())
                                  proc.saveUserPreset (f.withFileExtension ("nsthpreset"));
                          });
}

void NSTHarmonizerEditor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load preset", NSTHarmonizerProcessor::userPresetFolder(), "*.nsthpreset");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile())
                                  proc.loadUserPreset (f);
                          });
}

void NSTHarmonizerEditor::timerCallback()
{
    auto& s = proc.getState();
    const auto mode = (HarmonyMode) juce::roundToInt (s.getRawParameterValue (params::mode)->load());
    const auto& st = proc.getEngineStatus();

    // Preset display.
    const int preset = proc.getCurrentPresetIndex();
    if (preset != shownPreset)
    {
        shownPreset = preset;
        if (preset >= 0)
            presetBox.setSelectedId (preset + 1, juce::dontSendNotification);
        else
            presetBox.setText (proc.getCurrentPresetName(), juce::dontSendNotification);
    }

    const auto quality = s.getRawParameterValue (params::quality)->load() > 0.5f ? Quality::Mix : Quality::Track;
    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    latencyLabel.setText (juce::String (1000.0 * HarmonizerEngine::latencyFor (quality, sr) / sr, 1) + " ms latency", juce::dontSendNotification);

    // Chord controls only matter in Chord mode.
    const bool chordMode = mode == HarmonyMode::Chord;
    const bool progressionDrives = chordMode && proc.progressionEnabled.load();
    chordRootBox.setEnabled (chordMode && ! progressionDrives);
    chordTypeBox.setEnabled (chordMode && ! progressionDrives);
    chordMidiButton.setEnabled (chordMode && ! progressionDrives);

    // Input pitch.
    if (st.voiced.load())
    {
        const float m = st.inputMidi.load();
        const int n = juce::roundToInt (m);
        const int cents = juce::roundToInt ((m - (float) n) * 100.0f);
        inputNote.setText (midiNoteName (n), juce::dontSendNotification);
        inputCaption.setText ("INPUT  " + juce::String (cents >= 0 ? "+" : "") + juce::String (cents) + "c", juce::dontSendNotification);
    }
    else
    {
        inputNote.setText ("-", juce::dontSendNotification);
        inputCaption.setText ("INPUT", juce::dontSendNotification);
    }

    juce::StringArray held;
    for (int w = 0; w < 4; ++w)
    {
        const auto bits = proc.heldNoteBits[(size_t) w].load();
        for (int b = 0; b < 32; ++b)
            if (bits & (1u << b))
                held.add (midiNoteName (w * 32 + b));
    }
    midiNotes.setText (held.isEmpty() ? (mode == HarmonyMode::Midi ? "Play MIDI notes to sing" : "") : "MIDI: " + held.joinIntoString (" "),
                       juce::dontSendNotification);

    for (int v = 0; v < kNumVoices; ++v)
        strips[v]->refresh (mode, st.voiceSounding[(size_t) v].load(), st.voiceMidi[(size_t) v].load());
    progressionPanel.refresh (chordMode);
}

void NSTHarmonizerEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    g.setColour (colours::panel);
    g.fillRect (0, 0, getWidth(), kHeaderH);
    g.setColour (colours::outline);
    g.drawHorizontalLine (kHeaderH, 0.0f, (float) getWidth());

    // Side column panels.
    auto side = getLocalBounds().withTrimmedTop (kHeaderH + kHarmonyRowH).removeFromRight (kSideW).withHeight (kStripsH).reduced (6, 0).toFloat();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (side, 6.0f);
}

void NSTHarmonizerEditor::resized()
{
    auto r = getLocalBounds();

    // Header.
    auto header = r.removeFromTop (kHeaderH).reduced (14, 12);
    title.setBounds (header.removeFromLeft (200));
    auto right = header.removeFromRight (260);
    latencyLabel.setBounds (right.removeFromRight (110));
    right.removeFromRight (8);
    qualityChoice.setBounds (right);
    header.removeFromRight (20);
    loadButton.setBounds (header.removeFromRight (60));
    header.removeFromRight (6);
    saveButton.setBounds (header.removeFromRight (60));
    header.removeFromRight (16);
    auto presetArea = header.withSizeKeepingCentre (juce::jmin (header.getWidth(), 360), header.getHeight());
    prevPreset.setBounds (presetArea.removeFromLeft (30));
    nextPreset.setBounds (presetArea.removeFromRight (30));
    presetBox.setBounds (presetArea.reduced (6, 0));

    // Harmony row.
    auto row = r.removeFromTop (kHarmonyRowH).reduced (14, 8);
    auto col = [&] (int w) { auto c = row.removeFromLeft (w); row.removeFromLeft (14); return c; };
    {
        auto c = col (330);
        modeLabel.setBounds (c.removeFromTop (16));
        modeChoice.setBounds (c.removeFromTop (28));
    }
    {
        auto c = col (80);
        keyLabel.setBounds (c.removeFromTop (16));
        keyBox.setBounds (c.removeFromTop (28));
    }
    {
        auto c = col (160);
        scaleLabel.setBounds (c.removeFromTop (16));
        scaleBox.setBounds (c.removeFromTop (28));
    }
    {
        auto c = col (290);
        chordLabel.setBounds (c.removeFromTop (16));
        auto line = c.removeFromTop (28);
        chordRootBox.setBounds (line.removeFromLeft (70));
        line.removeFromLeft (6);
        chordTypeBox.setBounds (line.removeFromLeft (90));
        line.removeFromLeft (6);
        chordMidiButton.setBounds (line);
    }

    // Strips and side column.
    auto mid = r.removeFromTop (kStripsH);
    auto side = mid.removeFromRight (kSideW).reduced (18, 10);
    mid.reduce (10, 0);
    const int sw = mid.getWidth() / kNumVoices;
    for (int v = 0; v < kNumVoices; ++v)
        strips[v]->setBounds (v == kNumVoices - 1 ? mid : mid.removeFromLeft (sw));

    inputCaption.setBounds (side.removeFromTop (14));
    inputNote.setBounds (side.removeFromTop (36));
    midiNotes.setBounds (side.removeFromTop (16));
    side.removeFromTop (8);
    leadTitle.setBounds (side.removeFromTop (16));
    auto knobRow = [&] (Knob& a, Knob& b)
    {
        auto line = side.removeFromTop (66);
        a.setBounds (line.removeFromLeft (line.getWidth() / 2));
        b.setBounds (line);
    };
    knobRow (leadLevel, leadPan);
    knobRow (leadTune, leadRetune);
    side.removeFromTop (8);
    mixTitle.setBounds (side.removeFromTop (16));
    knobRow (harmonyLevel, consonants);
    {
        auto line = side.removeFromTop (66);
        spread.setBounds (line.withSizeKeepingCentre (line.getWidth() / 2, line.getHeight()));
    }

    // Progression lane.
    r.removeFromTop (8);
    progressionPanel.setBounds (r.reduced (10, 0).withTrimmedBottom (10));
}

} // namespace nsth
