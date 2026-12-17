#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

inline float gUiScale = 1.0f;

namespace theme
{
const juce::Colour bgTop     { 0xff0b0612 };
const juce::Colour bgBottom  { 0xff050309 };
const juce::Colour panel     { 0xff120a1f };
const juce::Colour panelEdge { 0xff3b2070 };
const juce::Colour purple    { 0xffb04dff };
const juce::Colour pink      { 0xffff3fb8 };
const juce::Colour text      { 0xffe6d9fa };
const juce::Colour dim       { 0xff8a76ad };
const juce::Colour track     { 0xff271840 };

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size * gUiScale, bold ? juce::Font::bold : juce::Font::plain));
}
}

class AngelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AngelLookAndFeel()
    {
        using namespace theme;
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, purple.withAlpha (0.4f));
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff140c24));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, purple.withAlpha (0.35f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0b0612));
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, panelEdge);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff140c24));
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, panelEdge);
    }

    juce::Font getLabelFont (juce::Label&) override        { return theme::font (12.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override  { return theme::font (13.0f, true); }
    juce::Font getPopupMenuFont() override                  { return theme::font (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return theme::font (12.0f, true); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float startA, float endA,
                           juce::Slider& s) override
    {
        using namespace theme;
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        const auto c = b.getCentre();
        const float r = d * 0.5f;
        const float arcR = r * 0.88f, thick = juce::jmax (3.0f, r * 0.11f);
        const float ang = startA + pos * (endA - startA);

        // soft glow behind
        {
            juce::ColourGradient glow (purple.withAlpha (0.18f * (0.4f + pos)), c.x, c.y, juce::Colours::transparentBlack, c.x, c.y - r * 1.25f, true);
            g.setGradientFill (glow);
            g.fillEllipse (c.x - r * 1.25f, c.y - r * 1.25f, r * 2.5f, r * 2.5f);
        }

        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startA, endA, true);
        g.setColour (theme::track);
        g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        float from = startA;
        if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
        {
            const float zp = (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum()));
            from = startA + zp * (endA - startA);
        }
        const float a0 = juce::jmin (from, ang), a1 = juce::jmax (from, ang);
        if (a1 - a0 > 0.005f)
        {
            juce::Path val;
            val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
            g.setColour (purple.withAlpha (0.28f));
            g.strokePath (val, juce::PathStrokeType (thick * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setGradientFill (juce::ColourGradient (purple, c.x - r, c.y + r, pink, c.x + r, c.y - r, false));
            g.strokePath (val, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // knob body
        const float br = r * 0.68f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35205a), c.x, c.y - br, juce::Colour (0xff0b0614), c.x, c.y + br, false));
        g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
        g.setColour (purple.withAlpha (0.55f));
        g.drawEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f, 1.3f);

        juce::Path ptr;
        ptr.addRoundedRectangle (-1.9f * gUiScale, -br + 3.0f, 3.8f * gUiScale, br * 0.42f, 1.6f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x, c.y - br, pink, c.x, c.y, false));
        g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& bt, bool hl, bool) override
    {
        using namespace theme;
        auto b = bt.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = bt.getToggleState();
        const float rad = b.getHeight() * 0.5f;
        g.setColour (on ? purple.withAlpha (0.20f) : juce::Colour (0xff180f28));
        g.fillRoundedRectangle (b, rad);
        g.setColour (on ? pink.withAlpha (hl ? 1.0f : 0.85f) : panelEdge.withAlpha (hl ? 1.0f : 0.8f));
        g.drawRoundedRectangle (b.reduced (0.5f), rad, 1.2f);

        const float dr = b.getHeight() * 0.20f;
        const float dx = b.getX() + rad * 0.95f, dy = b.getCentreY();
        if (on)
        {
            g.setColour (pink.withAlpha (0.35f));
            g.fillEllipse (dx - dr * 2.0f, dy - dr * 2.0f, dr * 4.0f, dr * 4.0f);
        }
        g.setColour (on ? pink : dim.withAlpha (0.6f));
        g.fillEllipse (dx - dr, dy - dr, dr * 2.0f, dr * 2.0f);

        g.setColour (on ? juce::Colours::white : dim);
        g.setFont (font (11.0f, true));
        g.drawText (bt.getButtonText(), b.withTrimmedLeft (rad * 1.7f).withTrimmedRight (rad * 0.4f), juce::Justification::centredLeft, true);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& bt, const juce::Colour&, bool hl, bool down) override
    {
        using namespace theme;
        auto b = bt.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (down ? purple.withAlpha (0.35f) : (hl ? purple.withAlpha (0.20f) : juce::Colour (0xff180f28)));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (hl ? pink : panelEdge);
        g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.2f);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& bt, bool, bool) override
    {
        g.setColour (theme::text);
        g.setFont (theme::font (12.0f, true));
        g.drawText (bt.getButtonText(), bt.getLocalBounds(), juce::Justification::centred);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace theme;
        auto b = juce::Rectangle<float> ((float) w, (float) h).reduced (1.0f);
        g.setColour (juce::Colour (0xff180f28));
        g.fillRoundedRectangle (b, 6.0f);
        g.setColour (box.hasKeyboardFocus (true) ? pink : panelEdge);
        g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.2f);
        juce::Path arrow;
        const float ax = b.getRight() - 14.0f, ay = b.getCentreY();
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (purple);
        g.fillPath (arrow);
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
    {
        l.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
        l.setFont (getComboBoxFont (box));
        l.setJustificationType (juce::Justification::centred);
    }
};
