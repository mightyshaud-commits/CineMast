#pragma once
#include <juce_gui_extra/juce_gui_extra.h>

// Shaud Mighty palette (highlight / shadow pairs)
namespace CM
{
    const juce::Colour green      { 0xff09e405 };
    const juce::Colour blue       { 0xff251863 };
    const juce::Colour cyan       { 0xff0ee1e8 };
    const juce::Colour purple     { 0xff472468 };
    const juce::Colour orange     { 0xfffd9e21 };
    const juce::Colour deepPurple { 0xff311955 };

    const juce::Colour bg         { 0xff0c0718 };
    const juce::Colour panel      { 0xff160f2c };
    const juce::Colour panel2     { 0xff1f153d };
    const juce::Colour text       { 0xffece7ff };
    const juce::Colour dim        { 0xff9488bd };
    const juce::Colour hot        { 0xffff3b6b };

    inline juce::ColourGradient brandGradient (juce::Rectangle<float> r)
    {
        juce::ColourGradient g (green, r.getX(), r.getCentreY(), orange, r.getRight(), r.getCentreY(), false);
        g.addColour (0.5, cyan);
        return g;
    }
}

class CineMastLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CineMastLookAndFeel()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, CM::bg);
        setColour (DocumentWindow::backgroundColourId, CM::bg);
        setColour (TextButton::buttonColourId, CM::deepPurple);
        setColour (TextButton::buttonOnColourId, CM::green.darker (0.35f));
        setColour (TextButton::textColourOffId, CM::text);
        setColour (TextButton::textColourOnId, Colours::black);
        setColour (ToggleButton::textColourId, CM::text);
        setColour (ToggleButton::tickColourId, CM::green);
        setColour (ToggleButton::tickDisabledColourId, CM::dim);
        setColour (Label::textColourId, CM::text);
        setColour (Slider::thumbColourId, CM::cyan);
        setColour (Slider::trackColourId, CM::cyan);
        setColour (Slider::backgroundColourId, CM::blue);
        setColour (Slider::rotarySliderFillColourId, CM::orange);
        setColour (Slider::rotarySliderOutlineColourId, CM::blue);
        setColour (Slider::textBoxTextColourId, CM::text);
        setColour (Slider::textBoxBackgroundColourId, CM::panel);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (ListBox::backgroundColourId, CM::panel);
        setColour (ListBox::textColourId, CM::text);
        setColour (PopupMenu::backgroundColourId, CM::panel2);
        setColour (PopupMenu::textColourId, CM::text);
        setColour (PopupMenu::highlightedBackgroundColourId, CM::purple);
        setColour (PopupMenu::highlightedTextColourId, CM::cyan);
        setColour (AlertWindow::backgroundColourId, CM::panel2);
        setColour (AlertWindow::textColourId, CM::text);
        setColour (AlertWindow::outlineColourId, CM::purple);
        setColour (ProgressBar::backgroundColourId, CM::blue);
        setColour (ProgressBar::foregroundColourId, CM::green);
        setColour (ScrollBar::thumbColourId, CM::purple);
        setColour (ComboBox::backgroundColourId, CM::panel2);
        setColour (ComboBox::textColourId, CM::text);
        setColour (ComboBox::outlineColourId, CM::purple);
        setColour (TextEditor::backgroundColourId, CM::panel);
        setColour (TextEditor::textColourId, CM::text);
        setColour (TextEditor::outlineColourId, CM::purple);

        auto& scheme = getCurrentColourScheme();
        scheme.setUIColour (ColourScheme::windowBackground, CM::bg);
        scheme.setUIColour (ColourScheme::widgetBackground, CM::panel2);
        scheme.setUIColour (ColourScheme::menuBackground, CM::panel2);
        scheme.setUIColour (ColourScheme::outline, CM::purple);
        scheme.setUIColour (ColourScheme::defaultText, CM::text);
        scheme.setUIColour (ColourScheme::defaultFill, CM::purple);
        scheme.setUIColour (ColourScheme::highlightedText, CM::cyan);
        scheme.setUIColour (ColourScheme::highlightedFill, CM::purple);
        scheme.setUIColour (ColourScheme::menuText, CM::text);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgColour,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        auto base = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgColour;
        if (! b.isEnabled()) base = base.withMultipliedSaturation (0.3f).darker (0.4f);
        if (highlighted) base = base.brighter (0.15f);
        if (down)        base = base.brighter (0.3f);

        g.setGradientFill (juce::ColourGradient (base.brighter (0.12f), r.getX(), r.getY(),
                                                 base.darker (0.25f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (b.getToggleState() ? CM::green : CM::purple.brighter (0.25f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using namespace juce;
        auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
        auto radius = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        auto centre = bounds.getCentre();
        auto lineW = jmax (2.5f, radius * 0.18f);
        auto arcR = radius - lineW * 0.5f;

        g.setColour (CM::panel);
        g.fillEllipse (Rectangle<float> (radius * 2, radius * 2).withCentre (centre));

        Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (CM::blue);
        g.strokePath (track, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

        // bipolar knobs (pan, EQ gain) fill from the centre
        const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
        float fromAngle = startAngle;
        if (bipolar)
            fromAngle = startAngle + (float) s.valueToProportionOfLength (0.0) * (endAngle - startAngle);
        auto toAngle = startAngle + pos * (endAngle - startAngle);

        Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (fromAngle, toAngle), jmax (fromAngle, toAngle), true);
        g.setColour (s.findColour (Slider::rotarySliderFillColourId));
        g.strokePath (value, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

        Point<float> tip (centre.x + (arcR - lineW) * std::sin (toAngle), centre.y - (arcR - lineW) * std::cos (toAngle));
        g.setColour (CM::text);
        g.drawLine ({ centre, tip }, 2.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                           float minPos, float maxPos, const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        using namespace juce;
        if (style != Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
            return;
        }
        auto r = Rectangle<int> (x, y, w, h).toFloat();
        auto track = r.withWidth (6.0f).withCentre (r.getCentre());
        g.setColour (CM::blue.darker (0.3f));
        g.fillRoundedRectangle (track, 3.0f);

        auto fill = track.withTop (sliderPos);
        g.setGradientFill (ColourGradient (CM::cyan, 0, r.getY(), CM::green, 0, r.getBottom(), false));
        g.fillRoundedRectangle (fill, 3.0f);

        auto thumb = Rectangle<float> (jmin (34.0f, r.getWidth() - 4.0f), 14.0f).withCentre ({ r.getCentreX(), sliderPos });
        g.setColour (CM::cyan.withAlpha (0.25f));
        g.fillRoundedRectangle (thumb.expanded (3.0f), 5.0f);
        g.setGradientFill (ColourGradient (CM::panel2.brighter (0.4f), 0, thumb.getY(), CM::panel, 0, thumb.getBottom(), false));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (CM::cyan);
        g.drawLine (thumb.getX() + 3, thumb.getCentreY(), thumb.getRight() - 3, thumb.getCentreY(), 2.0f);
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String& text) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h);
        g.setColour (CM::blue);
        g.fillRoundedRectangle (r, 4.0f);
        if (progress >= 0.0 && progress <= 1.0)
        {
            auto f = r.withWidth ((float) (w * progress));
            g.setGradientFill (CM::brandGradient (r));
            g.fillRoundedRectangle (f, 4.0f);
        }
        g.setColour (CM::text);
        g.drawText (text, r, juce::Justification::centred);
    }
};
