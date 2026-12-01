#pragma once

#include <JuceHeader.h>

namespace nsth
{

namespace colours
{
inline const juce::Colour background { 0xff15171c };
inline const juce::Colour panel { 0xff1e2128 };
inline const juce::Colour panelLight { 0xff272b34 };
inline const juce::Colour outline { 0xff343945 };
inline const juce::Colour text { 0xffe6e8ee };
inline const juce::Colour textDim { 0xff8a91a0 };
inline const juce::Colour accent { 0xff4fd1c5 };

juce::Colour voice (int index); // distinct hue per harmony voice
} // namespace colours

class NSTLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NSTLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
};

} // namespace nsth
