#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <BinaryData.h>

namespace syr
{
namespace col
{
    const juce::Colour ice    { 0xffd6f1ff };
    const juce::Colour glow   { 0xff6cc4f5 };
    const juce::Colour deep   { 0xff1d5f9c };
    const juce::Colour text   { 0xffd5d9df };
    const juce::Colour dim    { 0xff8d939d };
    const juce::Colour faint  { 0xff4b5059 };
    const juce::Colour well   { 0xff0b0c0e };
}

struct Fonts
{
    juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::GeistRegular_ttf, BinaryData::GeistRegular_ttfSize);
    juce::Typeface::Ptr medium  = juce::Typeface::createSystemTypefaceFor (BinaryData::GeistMedium_ttf, BinaryData::GeistMedium_ttfSize);

    static juce::Font get (float height, float tracking = 0.0f, bool med = true)
    {
        static juce::SharedResourcePointer<Fonts> f;
        return juce::Font (juce::FontOptions (med ? f->medium : f->regular).withHeight (height).withKerningFactor (tracking));
    }
    /** The engraved caps used for every panel label. */
    static juce::Font caps (float height = 10.5f) { return get (height, 0.16f); }
};

/** Letter-spaced text centres visually only if the trailing gap is ignored. */
inline void drawCaps (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Colour c, float height = 10.5f, juce::Justification j = juce::Justification::centred)
{
    g.setFont (Fonts::caps (height));
    g.setColour (c);
    g.drawText (s.toUpperCase(), r.translated (j.testFlags (juce::Justification::horizontallyCentred) ? height * 0.08f : 0.0f, 0), j, false);
}

/** A recessed capsule: the plugin's one button shape. */
inline void drawWell (juce::Graphics& g, juce::Rectangle<float> r, bool hover)
{
    const float rad = r.getHeight() * 0.5f;
    g.setGradientFill ({ juce::Colour (0x22ffffff), 0, r.getBottom() + 1.0f, juce::Colours::transparentBlack, 0, r.getCentreY(), false });
    g.fillRoundedRectangle (r.expanded (0.8f).translated (0, 0.6f), rad);
    g.setGradientFill ({ hover ? juce::Colour (0xff111317) : col::well, 0, r.getY(), hover ? juce::Colour (0xff1b1e23) : juce::Colour (0xff141518), 0, r.getBottom(), false });
    g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
}

inline void strokeGlow (juce::Graphics& g, const juce::Path& p, float width, float strength)
{
    auto stroke = [&] (float w, juce::Colour c) { g.setColour (c); g.strokePath (p, { w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }); };
    stroke (width * 6.0f, col::glow.withAlpha (0.05f * strength));
    stroke (width * 3.4f, col::glow.withAlpha (0.11f * strength));
    stroke (width * 1.9f, col::glow.withAlpha (0.24f * strength));
    stroke (width, col::glow.interpolatedWith (col::ice, 0.55f).withAlpha (0.35f + 0.65f * strength));
}

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        using namespace juce;
        setColour (PopupMenu::backgroundColourId, Colour (0xff15171a));
        setColour (PopupMenu::textColourId, col::text);
        setColour (PopupMenu::headerTextColourId, col::dim);
        setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff23415a));
        setColour (PopupMenu::highlightedTextColourId, col::ice);
        setColour (Label::textColourId, col::dim);
        setColour (Label::textWhenEditingColourId, col::ice);
        setColour (TextEditor::backgroundColourId, col::well);
        setColour (TextEditor::textColourId, col::ice);
        setColour (TextEditor::highlightColourId, col::deep);
        setColour (TextEditor::highlightedTextColourId, col::ice);
        setColour (TextEditor::outlineColourId, Colours::transparentBlack);
        setColour (TextEditor::focusedOutlineColourId, col::deep);
        setColour (CaretComponent::caretColourId, col::ice);
        setColour (TooltipWindow::backgroundColourId, Colour (0xff1b1e22));
        setColour (TooltipWindow::textColourId, col::text);
        setColour (TooltipWindow::outlineColourId, Colour (0xff2c3138));
    }
    juce::Font getPopupMenuFont() override { return Fonts::get (14.0f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        g.setColour (juce::Colour (0xff2c3138));
        g.drawRect (0, 0, w, h);
    }
    void drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging) override
    {
        g.setColour (over || dragging ? col::dim : col::faint.withAlpha (0.7f));
        for (float d : { 5.0f, 9.0f }) g.drawLine ((float) w - d - 2, (float) h - 2, (float) w - 2, (float) h - d - 2, 1.0f);
    }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
    juce::BorderSize<int> getLabelBorderSize (juce::Label&) override { return {}; }
};
} // namespace syr
