#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ravie::ui
{
namespace colours
{
    inline const juce::Colour background { 0xff101113 };
    inline const juce::Colour panel { 0xff1a1c20 };
    inline const juce::Colour outline { 0xff2e3238 };
    inline const juce::Colour text { 0xffe8e8e8 };
    inline const juce::Colour textDim { 0xff8a9099 };
    inline const juce::Colour accent { 0xffb8ff1f };  // vert acide
    inline const juce::Colour accent2 { 0xffff7a1a }; // orange (accent)
    inline const juce::Colour accent3 { 0xff2fd4ff }; // cyan (slide)
} // namespace colours

/** "RΛVIE" encodé proprement (Λ = U+039B). */
inline juce::String brandName() { return juce::String (juce::CharPointer_UTF8 ("R\xce\x9bVIE")); }

class RavieLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RavieLookAndFeel()
    {
        using namespace colours;
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::textBoxTextColourId, textDim);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::rotarySliderFillColourId, accent);
        setColour (juce::Slider::rotarySliderOutlineColourId, outline);
        setColour (juce::TextButton::buttonColourId, panel.brighter (0.06f));
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, background);
        setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.06f));
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, accent);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, background);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, accent);
        setColour (juce::ToggleButton::tickDisabledColourId, textDim);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        using namespace colours;
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        const float lineW = juce::jmax (2.5f, radius * 0.13f);
        const float arcR = radius - lineW * 0.5f;

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (outline);
        g.strokePath (track, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (accent);
        g.strokePath (value, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        const float bodyR = arcR - lineW * 1.3f;
        g.setColour (panel.brighter (0.12f));
        g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));

        g.setColour (text);
        g.drawLine ({ centre.getPointOnCircumference (bodyR * 0.25f, angle),
                      centre.getPointOnCircumference (bodyR * 0.85f, angle) },
                    2.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool) override
    {
        using namespace colours;
        auto r = button.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = button.getToggleState();
        g.setColour (on ? accent : panel.brighter (highlighted ? 0.12f : 0.06f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? background : text);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.drawText (button.getButtonText(), r, juce::Justification::centred);
    }
};
} // namespace ravie::ui
