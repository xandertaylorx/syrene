#pragma once
#include "Orb.h"

namespace syr
{
using Attachment = juce::SliderParameterAttachment;

/** Shared behaviour: attach to any parameter, fine drag with shift, double-click to reset. */
class ParamSlider : public juce::Slider
{
public:
    ParamSlider()
    {
        setTextBoxStyle (NoTextBox, false, 0, 0);
        setVelocityModeParameters (1.0, 1, 0.0, true, juce::ModifierKeys::shiftModifier);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (true);
    }
    void attach (juce::RangedAudioParameter& p)
    {
        attachment.reset();
        param = &p;
        attachment = std::make_unique<Attachment> (p, *this);
        setDoubleClickReturnValue (true, p.convertFrom0to1 (p.getDefaultValue()));
        setTitle (p.getName (64));
        repaint();
    }
    juce::String valueText() const { return param != nullptr ? param->getCurrentValueAsText() : juce::String(); }
    void setFromText (const juce::String& s)
    {
        if (param != nullptr && s.containsAnyOf ("0123456789"))
            setValue (param->convertFrom0to1 (param->getValueForText (s)), juce::sendNotificationSync);
    }
    float proportion() const { return (float) const_cast<ParamSlider*> (this)->valueToProportionOfLength (getValue()); }
    bool isLit() const { return isMouseOverOrDragging() || hasKeyboardFocus (false); }
    void mouseEnter (const juce::MouseEvent& e) override { Slider::mouseEnter (e); changed(); }
    void mouseExit (const juce::MouseEvent& e) override  { Slider::mouseExit (e); changed(); }
    void mouseUp (const juce::MouseEvent& e) override    { Slider::mouseUp (e); changed(); }
    void focusGained (FocusChangeType) override { changed(); }
    void focusLost (FocusChangeType) override   { changed(); }
    void valueChanged() override { changed(); }
    std::function<void()> onState;
protected:
    void changed() { repaint(); if (onState) onState(); }
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<Attachment> attachment;
};

constexpr float kArcStart = -2.356f, kArcEnd = 2.356f;

inline juce::Path arc (juce::Point<float> c, float r, float from, float to)
{
    juce::Path p;
    p.addCentredArc (c.x, c.y, r, r, 0, from, to, true);
    return p;
}

/** A small knob: dark cap, lit arc, label that becomes the value while you touch it. */
class Knob final : public juce::Component
{
public:
    Knob()
    {
        addAndMakeVisible (dial);
        addAndMakeVisible (label);
        dial.onState = [this] { refresh(); };
        label.setJustificationType (juce::Justification::centred);
        label.setEditable (false, true);
        label.setFont (Fonts::caps());
        label.setMinimumHorizontalScale (1.0f);
        label.setTooltip ("Double-click to type a value");
        label.onEditorShow = [this] { if (auto* e = label.getCurrentTextEditor()) { e->setJustification (juce::Justification::centred); e->setText (dial.valueText(), false); e->selectAll(); } };
        label.onTextChange = [this] { const auto s = label.getText(); dial.setFromText (s); refresh(); };
    }
    ~Knob() override { dial.onState = nullptr; removeAllChildren(); }
    void attach (juce::RangedAudioParameter& p, const juce::String& shortName)
    {
        name = shortName;
        const auto r = p.getNormalisableRange();
        dial.bipolar = r.start < 0 && r.end > 0;
        dial.attach (p);
        refresh();
    }
    void setActive (bool a) { dial.active = a; dial.repaint(); }
    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromBottom (4);
        label.setBounds (r.removeFromBottom (18));
        dial.setBounds (r);
    }
private:
    struct Dial final : ParamSlider
    {
        Dial() { setSliderStyle (RotaryHorizontalVerticalDrag); setMouseDragSensitivity (190); }
        void paint (juce::Graphics& g) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            const float R = (float) std::min (getWidth(), getHeight()) * 0.5f - 7.0f, cap = R * 0.74f;
            const float a = juce::jmap (proportion(), kArcStart, kArcEnd), from = bipolar ? 0.0f : kArcStart;

            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.strokePath (arc (c, R, kArcStart, kArcEnd), { 3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
            g.setColour (juce::Colour (0xff24272c));
            g.strokePath (arc (c, R, kArcStart, kArcEnd), { 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
            if (std::abs (a - from) > 0.01f) strokeGlow (g, arc (c, R, std::min (a, from), std::max (a, from)), 1.8f, active ? (isLit() ? 1.0f : 0.78f) : 0.12f);

            // Soft shadow, skirt, then a cap lit from above.
            g.setGradientFill ({ juce::Colours::black.withAlpha (0.75f), c.x, c.y + 5, juce::Colours::transparentBlack, c.x, c.y + 5 + cap * 1.45f, true });
            g.fillEllipse (juce::Rectangle<float> (cap * 2.9f, cap * 2.9f).withCentre (c.translated (0, 5)));
            auto disc = [&] (float r, juce::Colour top, juce::Colour bot) { g.setGradientFill ({ top, c.x, c.y - r, bot, c.x, c.y + r, false }); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c)); };
            disc (cap, juce::Colour (isLit() ? 0xff5d626b : 0xff4c5058), juce::Colour (0xff0a0b0d));
            disc (cap - 1.2f, juce::Colour (0xff2c2f35), juce::Colour (0xff121316));
            disc (cap * 0.74f, juce::Colour (0xff1b1d21), juce::Colour (0xff2a2d33));
            disc (cap * 0.70f, juce::Colour (0xff3a3e45), juce::Colour (0xff191b1f));

            const auto tip = c.getPointOnCircumference (cap * 0.87f, a);
            g.setColour (active ? col::ice : col::dim);
            g.fillEllipse (juce::Rectangle<float> (3.2f, 3.2f).withCentre (tip));
        }
        bool bipolar = false, active = true;
    };
    void refresh()
    {
        const bool show = dial.isMouseOverOrDragging() || dial.isMouseButtonDown();
        if (! label.isBeingEdited())
        {
            label.setText (show ? dial.valueText() : name.toUpperCase(), juce::dontSendNotification);
            label.setColour (juce::Label::textColourId, show ? col::ice : col::dim);
        }
    }
    Dial dial;
    juce::Label label;
    juce::String name;
};

/** Capsule button with an optional lamp. */
class Pill : public juce::Button
{
public:
    explicit Pill (const juce::String& n, bool lamp = false) : Button (n), hasLamp (lamp) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void setText (const juce::String& s) { if (s != getButtonText()) { setButtonText (s); repaint(); } }
    bool litText = false;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        drawWell (g, r, over || down);
        if (hasKeyboardFocus (false)) { g.setColour (col::glow.withAlpha (0.6f)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f); }
        const bool on = getToggleState() || litText;
        if (hasLamp)
        {
            const auto p = juce::Point<float> (r.getX() + 12, r.getCentreY());
            if (getToggleState()) { g.setGradientFill ({ col::glow.withAlpha (0.5f), p.x, p.y, juce::Colours::transparentBlack, p.x + 8, p.y, true }); g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre (p)); }
            g.setColour (getToggleState() ? col::ice : col::faint);
            g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (p));
            r.removeFromLeft (12);
        }
        drawCaps (g, getButtonText(), r, on ? col::glow.interpolatedWith (col::ice, 0.45f) : over ? col::text : col::dim, 10.0f);
    }
private:
    bool hasLamp;
};

/** Module tab. Click to view, click the lamp (or right-click) to switch the module on and off. */
class Tab final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Tab (const juce::String& n, juce::RangedAudioParameter& onParam)
        : name (n), power (onParam, [this] (float v) { on = v > 0.5f; repaint(); if (onPower) onPower(); })
    {
        power.sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (n + " module");
        setTooltip ("Click to open. Click the lamp to switch " + n + " on or off.");
        setWantsKeyboardFocus (true);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto p = lamp();
        if (on) { g.setGradientFill ({ col::glow.withAlpha (0.45f), p.x, p.y, juce::Colours::transparentBlack, p.x + 8, p.y, true }); g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre (p)); }
        g.setColour (on ? col::ice : juce::Colour (0xff34383f));
        g.fillEllipse (juce::Rectangle<float> (4, 4).withCentre (p));
        drawCaps (g, name, r.withTrimmedTop (14).withTrimmedBottom (5), selected ? col::ice : isMouseOver() ? col::text : on ? col::dim : col::dim.withAlpha (0.65f), 9.6f);
        if (selected)
        {
            juce::Path u; u.startNewSubPath (r.getCentreX() - 10, r.getBottom() - 2.5f); u.lineTo (r.getCentreX() + 10, r.getBottom() - 2.5f);
            strokeGlow (g, u, 1.2f, 0.9f);
        }
        else if (hasKeyboardFocus (false)) { g.setColour (col::glow.withAlpha (0.5f)); g.drawRoundedRectangle (r.reduced (1), 5, 1); }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.position.getDistanceFrom (lamp()) < 10.0f) toggle();
        else if (onSelect) onSelect();
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::returnKey) { if (onSelect) onSelect(); return true; }
        if (k == juce::KeyPress::spaceKey)  { toggle(); return true; }
        return false;
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }
    void setSelected (bool s) { selected = s; repaint(); }
    bool isOn() const { return on; }
    std::function<void()> onSelect, onPower;
private:
    void toggle() { power.setValueAsCompleteGesture (on ? 0.0f : 1.0f); }
    juce::Point<float> lamp() const { return { (float) getWidth() * 0.5f, 8.0f }; }
    juce::String name;
    bool on = false, selected = false;
    juce::ParameterAttachment power;
};

/** Level meter you can grab: the bar is the signal, the bead is the gain. */
class GainMeter final : public ParamSlider
{
public:
    GainMeter (const juce::String& n) : name (n) { setSliderStyle (LinearVertical); }
    void setLevel (float peak, float dt)
    {
        const float db = juce::Decibels::gainToDecibels (peak, -60.0f), x = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        const float before = shown;
        shown = x > shown ? x : std::max (x, shown - dt * 0.55f);
        hot = db > -0.5f ? 1.0f : std::max (0.0f, hot - dt);
        if (std::abs (before - shown) > 0.001f || hot > 0) repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto foot = r.removeFromBottom (16);
        r = r.withSizeKeepingCentre (4.0f, r.getHeight() - 12.0f);
        g.setColour (juce::Colour (0xff08090a)); g.fillRoundedRectangle (r.expanded (1.0f), 3.0f);
        g.setColour (juce::Colour (0x18ffffff)); g.drawRoundedRectangle (r.expanded (1.4f), 3.4f, 0.7f);
        auto bar = r.withTop (r.getBottom() - r.getHeight() * shown);
        if (shown > 0.005f)
        {
            g.setGradientFill ({ hot > 0 ? juce::Colour (0xffffb08a) : juce::Colour (0xffe8eef2), 0, r.getY(), juce::Colour (0xff59626c), 0, r.getBottom(), false });
            g.fillRoundedRectangle (bar, 2.0f);
        }
        const float y = juce::jmap (proportion(), r.getBottom(), r.getY());
        const auto bead = juce::Rectangle<float> (14, 5).withCentre ({ r.getCentreX(), y });
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (bead.expanded (1).translated (0, 1), 3);
        g.setGradientFill ({ isLit() ? col::ice : juce::Colour (0xff9aa1ab), 0, bead.getY(), juce::Colour (0xff50555d), 0, bead.getBottom(), false });
        g.fillRoundedRectangle (bead, 2.5f);
        const bool show = isMouseOverOrDragging();
        const auto wide = foot.expanded (8, 0);
        if (show) { g.setFont (Fonts::get (9.5f)); g.setColour (col::ice); g.drawText (juce::String (getValue(), 1), wide, juce::Justification::centred, false); }
        else drawCaps (g, name, wide, col::dim, 9.0f);
    }
private:
    juce::String name;
    float shown = 0, hot = 0;
};

/** The centrepiece: a large dial wrapped around the orb. */
class HeroDial final : public ParamSlider
{
public:
    HeroDial() { setSliderStyle (RotaryHorizontalVerticalDrag); setMouseDragSensitivity (260); }

    static constexpr float ringR = 108.0f, orbR = 88.0f;
    void setReadout (const juce::String& big, const juce::String& small, float alpha) { readBig = big; readSmall = small; readAlpha = alpha; }
    void setActive (bool a) { active = a; repaint(); }
    void tick (float dt, const OrbState& s) { orb.advance (dt, s); repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float a = juce::jmap (proportion(), kArcStart, kArcEnd);
        if (proportion() > 0.002f) strokeGlow (g, arc (c, ringR, kArcStart, a), 2.4f, active ? (isLit() ? 1.0f : 0.85f) : 0.12f);

        const auto tip = c.getPointOnCircumference (ringR, a);
        g.setGradientFill ({ col::ice.withAlpha (active ? 0.75f : 0.2f), tip.x, tip.y, juce::Colours::transparentBlack, tip.x + 11, tip.y, true });
        g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (tip));
        g.setColour (active ? juce::Colours::white : col::dim);
        g.fillEllipse (juce::Rectangle<float> (5.6f, 5.6f).withCentre (tip));

        const auto box = juce::Rectangle<float> (orbR * 2, orbR * 2).withCentre (c);
        juce::FillType f (orb.render(), juce::AffineTransform::scale (box.getWidth() / (float) Orb::S).translated (box.getX(), box.getY()));
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.setFillType (f);
        g.fillEllipse (box);
        // Glass rim
        g.setGradientFill ({ juce::Colours::white.withAlpha (0.30f), c.x, box.getY(), juce::Colours::black.withAlpha (0.5f), c.x, box.getBottom(), false });
        g.drawEllipse (box.reduced (0.6f), 1.2f);

        if (readAlpha > 0.01f)
        {
            juce::ColourGradient shade (juce::Colour (0xff04101f).withAlpha (0.80f * readAlpha), c.x, c.y, juce::Colour (0x0004101f), c.x + orbR, c.y, true);
            shade.addColour (0.5, juce::Colour (0xff04101f).withAlpha (0.66f * readAlpha));
            g.setGradientFill (shade);
            g.fillEllipse (box);
            g.setColour (juce::Colours::white.withAlpha (readAlpha));
            g.setFont (Fonts::get (42.0f, -0.02f));
            g.drawText (readBig, juce::Rectangle<float> (150, 46).withCentre (c.translated (0, -5)), juce::Justification::centred, false);
            g.setFont (Fonts::get (11.5f, 0.06f));
            g.setColour (col::ice.withAlpha (readAlpha * 0.9f));
            g.drawText (readSmall, juce::Rectangle<float> (150, 16).withCentre (c.translated (0, 25)), juce::Justification::centred, false);
        }
    }
    bool hitTest (int x, int y) override { return juce::Point<int> (x, y).toFloat().getDistanceFrom (getLocalBounds().toFloat().getCentre()) < ringR + 14; }
private:
    Orb orb;
    juce::String readBig, readSmall;
    float readAlpha = 0;
    bool active = true;
};
} // namespace syr
