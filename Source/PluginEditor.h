#pragma once
#include "PluginProcessor.h"
#include "LookAndFeel.h"

using APVTS = juce::AudioProcessorValueTreeState;

// Rotary knob with title (or an ON/OFF toggle used as title) and value box
class KnobBox : public juce::Component
{
public:
    KnobBox (APVTS& a, const char* paramId, const juce::String& name, const char* toggleId = nullptr, bool big = false)
        : title (name), isBig (big)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 18);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (180);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        addAndMakeVisible (slider);
        att = std::make_unique<APVTS::SliderAttachment> (a, paramId, slider);
        if (toggleId != nullptr)
        {
            tog.setButtonText (name.toUpperCase());
            addAndMakeVisible (tog);
            togAtt = std::make_unique<APVTS::ButtonAttachment> (a, toggleId, tog);
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (togAtt != nullptr) return;
        g.setColour (theme::text);
        g.setFont (theme::font (isBig ? 13.0f : 11.5f, true));
        g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (titleH()), juce::Justification::centred);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto top = b.removeFromTop (titleH());
        if (togAtt != nullptr) tog.setBounds (top.reduced (juce::jmax (2, (int) (getWidth() * 0.06f)), 2));
        slider.setBounds (b);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, getWidth(), (int) (18 * gUiScale));
    }

    juce::Slider slider;
private:
    int titleH() const { return (int) ((isBig ? 24 : 22) * gUiScale); }
    juce::String title; bool isBig;
    juce::ToggleButton tog;
    std::unique_ptr<APVTS::SliderAttachment> att;
    std::unique_ptr<APVTS::ButtonAttachment> togAtt;
};

class AngelVoiceEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AngelVoiceEditor (AngelVoiceProcessor&);
    ~AngelVoiceEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPresetList();
    void onPresetSelected();
    void stepPreset (int dir);
    void promptSavePreset();

    AngelVoiceProcessor& proc;
    AngelLookAndFeel lnf;

    // header
    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" };
    juce::Label noteLabel, latencyLabel;
    juce::Array<juce::File> userFiles;

    // main knobs
    KnobBox kFem, kPitch, kFormant, kBright, kAir, kSpeed, kClarity, kWidth, kReverb, kDelay;

    // pitch engine
    KnobBox kFine, kStrength;
    juce::ComboBox keyBox, scaleBox;
    juce::Label keyLbl, scaleLbl;
    juce::ToggleButton engineBtn { "PITCH ENGINE" }, preserveBtn { "FORMANT PRESERVE" };
    std::unique_ptr<APVTS::ComboBoxAttachment> keyAtt, scaleAtt;
    std::unique_ptr<APVTS::ButtonAttachment> engineAtt, preserveAtt;

    // voice character + enhance + dynamics
    KnobBox kThin, kSize, kReson, kHpf, kMud, kHarsh, kPresence, kSatLevel;
    KnobBox kComp, kDeess, kDeessFreq;

    // motion / space / output
    KnobBox kMicro, kChorus, kTexture, kRevSize, kRevDamp, kDelTime, kDelFb, kMix, kOut;
    juce::ComboBox syncBox;
    juce::Label syncLbl;
    juce::ToggleButton revBtn { "REVERB ON" }, delBtn { "DELAY ON" };
    std::unique_ptr<APVTS::ButtonAttachment> revAtt, delAtt;
    std::unique_ptr<APVTS::ComboBoxAttachment> syncAtt;

    struct Panel { juce::String name; juce::Rectangle<float> r; };
    std::vector<Panel> panels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AngelVoiceEditor)
};
