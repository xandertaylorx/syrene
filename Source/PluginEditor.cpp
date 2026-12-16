#include "PluginEditor.h"

namespace syr
{
namespace
{
    struct KnobSpec { const char* id; const char* label; };
    struct ModuleSpec { const char* name; const char* on; const char* hero; const char* heroLabel; const char* mode; int count; KnobSpec knobs[6]; };

    constexpr ModuleSpec kModules[kNumModules] {
        { "Tune",     "tune_on",  "tune_amount", "Tune Amount", nullptr,      6, { { "tune_speed", "Retune" }, { "tune_human", "Humanize" }, { "tune_flex", "Flex" }, { "tune_vibrato", "Vibrato" }, { "tune_formant", "Formant" }, { "tune_pitch", "Pitch" } } },
        { "Voice",    "voice_on", "voice_mix",   "Voice Mix",   "voice_mode", 4, { { "voice_pitch", "Pitch" }, { "voice_formant", "Formant" }, { "voice_drive", "Drive" }, { "voice_tone", "Tone" } } },
        { "Layers",   "lay_on",   "lay_level",   "Harmony",     "lay_mode",   4, { { "lay_double", "Double" }, { "lay_detune", "Detune" }, { "lay_spread", "Spread" }, { "lay_formant", "Formant" } } },
        { "Dynamics", "dyn_on",   "dyn_comp",    "Compress",    "dyn_mode",   6, { { "dyn_rider", "Rider" }, { "dyn_speed", "Speed" }, { "dyn_deess", "De-Ess" }, { "dyn_gate", "Gate" }, { "dyn_lowcut", "Low Cut" }, { "dyn_blend", "Blend" } } },
        { "Warmth",   "warm_on",  "warm_drive",  "Warmth",      "warm_mode",  4, { { "warm_body", "Body" }, { "warm_clarity", "Clarity" }, { "warm_presence", "Presence" }, { "warm_air", "Air" } } },
        { "Echo",     "echo_on",  "echo_mix",    "Echo Mix",    "echo_mode",  4, { { "echo_time", "Time" }, { "echo_fb", "Feedback" }, { "echo_tone", "Tone" }, { "echo_duck", "Duck" } } },
        { "Reverb",   "rev_on",   "rev_mix",     "Reverb Mix",  "rev_mode",   6, { { "rev_decay", "Decay" }, { "rev_size", "Size" }, { "rev_pre", "Pre-Delay" }, { "rev_tone", "Tone" }, { "rev_mod", "Mod" }, { "rev_duck", "Duck" } } },
    };
    const juce::Point<float> kOrb { 220.0f, 226.0f };
}

//==============================================================================
class Editor::PresetBar final : public juce::Component
{
public:
    PresetBar (Editor& e) : ed (e)
    {
        for (auto* b : { &prev, &next }) { addAndMakeVisible (b); b->setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        prev.setTitle ("Previous preset"); next.setTitle ("Next preset");
        prev.onClick = [this] { ed.proc.stepPreset (-1); repaint(); };
        next.onClick = [this] { ed.proc.stepPreset (1); repaint(); };
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("Presets");
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        drawWell (g, r, isMouseOver (true));
        shown = ed.proc.presetName();
        drawCaps (g, shown, r.reduced (24, 0), col::glow.interpolatedWith (col::ice, 0.35f), 10.5f);
    }
    void resized() override { auto r = getLocalBounds(); prev.setBounds (r.removeFromLeft (30)); next.setBounds (r.removeFromRight (30)); }
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) ed.showPresets(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void poll() { if (shown != ed.proc.presetName()) repaint(); }
private:
    struct Arrow final : juce::Button
    {
        Arrow (int d) : Button ("arrow"), dir (d) {}
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            juce::Path p; const float s = 3.2f, d = (float) dir;
            p.startNewSubPath (c.x - d * s * 0.5f, c.y - s); p.lineTo (c.x + d * s * 0.5f, c.y); p.lineTo (c.x - d * s * 0.5f, c.y + s);
            g.setColour (over || hasKeyboardFocus (false) ? col::ice : col::dim);
            g.strokePath (p, { 1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        }
        int dir;
    };
    Editor& ed;
    Arrow prev { -1 }, next { 1 };
    juce::String shown;
};

//==============================================================================
void Editor::Panel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setGradientFill ({ juce::Colour (0xff212327), 60, 0, juce::Colour (0xff0f1012), r.getWidth() - 40, r.getHeight(), false });
    g.fillRect (r);

    // Fine grain, so the panel reads as anodised metal rather than a flat gradient.
    juce::Random rnd (7);
    for (int i = 0; i < 9000; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.022f));
        g.fillRect (rnd.nextFloat() * r.getWidth(), rnd.nextFloat() * r.getHeight(), 1.0f, 1.0f);
    }

    // Lower plate, joined along a shallow curve.
    juce::Path lower;
    lower.startNewSubPath (0, 396);
    lower.quadraticTo (220, 434, 440, 396);
    juce::Path seam (lower);
    lower.lineTo (440, r.getBottom()); lower.lineTo (0, r.getBottom()); lower.closeSubPath();
    g.setGradientFill ({ juce::Colour (0x30000000), 0, 396, juce::Colour (0x12000000), 0, r.getBottom(), false });
    g.fillPath (lower);
    g.setColour (juce::Colours::black.withAlpha (0.75f)); g.strokePath (seam, juce::PathStrokeType (1.4f));
    g.setColour (juce::Colours::white.withAlpha (0.075f)); g.strokePath (seam, juce::PathStrokeType (1.0f), juce::AffineTransform::translation (0, 1.5f));

    // Bezel around the orb.
    const auto c = kOrb;
    auto disc = [&] (float rad, juce::Colour a, juce::Colour b, float tilt = 0.5f)
    {
        g.setGradientFill ({ a, c.x - rad * tilt, c.y - rad, b, c.x + rad * tilt, c.y + rad, false });
        g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c));
    };
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.85f), c.x, c.y + 12, juce::Colours::transparentBlack, c.x, c.y + 12 + 158, true });
    g.fillEllipse (juce::Rectangle<float> (316, 316).withCentre (c.translated (0, 12)));
    disc (124, juce::Colour (0xff4a4d54), juce::Colour (0xff090a0b));
    disc (122.6f, juce::Colour (0xff26282c), juce::Colour (0xff0d0e10));
    disc (114, juce::Colour (0xff0a0b0c), juce::Colour (0xff24262a));
    disc (112.8f, juce::Colour (0xff131417), juce::Colour (0xff0c0d0f));
    disc (98, juce::Colour (0xff050607), juce::Colour (0xff2a2d32));
    disc (96.8f, juce::Colour (0xff0b0c0e), juce::Colour (0xff060708));
    g.setColour (juce::Colour (0xff1f2226));
    g.strokePath (arc (c, HeroDial::ringR, kArcStart, kArcEnd), { 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

    for (auto p : { juce::Point<float> (20, 20), { 420, 20 }, { 20, 744 }, { 420, 744 } })
    {
        const auto s = juce::Rectangle<float> (9, 9).withCentre (p);
        g.setColour (juce::Colours::black.withAlpha (0.7f)); g.fillEllipse (s.expanded (1.6f));
        g.setGradientFill ({ juce::Colour (0xff6a6e76), s.getX(), s.getY(), juce::Colour (0xff1b1d20), s.getRight(), s.getBottom(), false });
        g.fillEllipse (s);
        g.setColour (juce::Colours::black.withAlpha (0.65f)); g.fillEllipse (s.reduced (2.6f));
    }

    // Wordmark, drawn as strokes: the Es are three floating bars.
    const float h = 15.0f, w = 12.5f, gap = 10.5f;
    float x = 220 - (6 * w + 5 * gap) * 0.5f;
    const float y = 27;
    juce::Path m;
    auto at = [&] (float a, float b) { return juce::Point<float> (x + a * w, y + b * h); };
    auto line = [&] (std::initializer_list<juce::Point<float>> pts) { bool first = true; for (auto p : pts) { if (first) m.startNewSubPath (p); else m.lineTo (p); first = false; } };
    for (char ch : std::string ("SYRENE"))
    {
        switch (ch)
        {
            case 'S': line ({ at (1, 0), at (0.2f, 0), at (0, 0.14f), at (0, 0.36f), at (0.2f, 0.5f), at (0.8f, 0.5f), at (1, 0.64f), at (1, 0.86f), at (0.8f, 1), at (0, 1) }); break;
            case 'Y': line ({ at (0, 0), at (0.5f, 0.52f), at (1, 0) }); line ({ at (0.5f, 0.52f), at (0.5f, 1) }); break;
            case 'R': line ({ at (0, 1), at (0, 0), at (0.8f, 0), at (1, 0.14f), at (1, 0.42f), at (0.8f, 0.56f), at (0.28f, 0.56f) }); line ({ at (0.58f, 0.56f), at (1, 1) }); break;
            case 'E': line ({ at (0, 0), at (1, 0) }); line ({ at (0, 0.5f), at (0.86f, 0.5f) }); line ({ at (0, 1), at (1, 1) }); break;
            case 'N': line ({ at (0, 1), at (0, 0), at (1, 1), at (1, 0) }); break;
            default: break;
        }
        x += w + gap;
    }
    const juce::PathStrokeType st (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::butt);
    g.setColour (juce::Colours::black.withAlpha (0.8f)); g.strokePath (m, st, juce::AffineTransform::translation (0, 1.2f));
    g.setColour (juce::Colour (0xffd3d7dc)); g.strokePath (m, st);
}

//==============================================================================
Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), proc (p),
      vblank (this, [this] (double now)
      {
          const double dt = lastTime > 0 ? now - lastTime : 0.0;
          // The cloth moves slowly, so 30-40 fps looks continuous; with nothing playing it can drift at half that.
          const double interval = proc.telemetry.level.load() > 0.0005f ? 1.0 / 45.0 : 1.0 / 24.0;
          if (lastTime > 0 && dt < interval) return;
          lastTime = now;
          frame ((float) std::min (dt, 0.1));
      })
{
    setLookAndFeel (&laf);
    root.setSize (W, H);
    addAndMakeVisible (root);
    panel.setBounds (0, 0, W, H);
    root.addAndMakeVisible (panel);

    presetBar = std::make_unique<PresetBar> (*this);
    root.addAndMakeVisible (*presetBar);
    presetBar->setBounds (122, 58, 196, 30);
    for (auto* b : { &bypass, &wetOnly }) { root.addAndMakeVisible (b); b->setClickingTogglesState (true); }
    bypass.setBounds (28, 60, 88, 26);
    wetOnly.setBounds (324, 60, 88, 26);
    wetOnly.setTooltip ("Outputs only the echo and reverb, for use on a send");
    bypassAtt = std::make_unique<juce::ButtonParameterAttachment> (param ("bypass"), bypass);
    wetAtt = std::make_unique<juce::ButtonParameterAttachment> (param ("wet_only"), wetOnly);

    root.addAndMakeVisible (hero);
    hero.setBounds (juce::Rectangle<int> (270, 270).withCentre (kOrb.toInt()));
    hero.onState = [this] { refreshHeroLabel(); };
    root.addAndMakeVisible (inMeter);  inMeter.setBounds (18, 118, 36, 232);  inMeter.attach (param ("in_gain"));
    root.addAndMakeVisible (outMeter); outMeter.setBounds (386, 118, 36, 232); outMeter.attach (param ("out_gain"));

    root.addAndMakeVisible (heroLabel);
    heroLabel.setBounds (120, 362, 200, 20);
    heroLabel.setJustificationType (juce::Justification::centred);
    heroLabel.setFont (Fonts::caps (11.5f));
    heroLabel.setEditable (false, true);
    heroLabel.setTooltip ("Double-click to type a value");
    heroLabel.onEditorShow = [this] { if (auto* e = heroLabel.getCurrentTextEditor()) { e->setJustification (juce::Justification::centred); e->setText (hero.valueText(), false); e->selectAll(); } };
    heroLabel.onTextChange = [this] { const auto s = heroLabel.getText(); hero.setFromText (s); refreshHeroLabel(); };

    for (int i = 0; i < kNumModules; ++i)
    {
        auto& t = tabs[(size_t) i];
        t = std::make_unique<Tab> (kModules[i].name, param (kModules[i].on));
        root.addAndMakeVisible (*t);
        t->setBounds (13 + i * 59, 426, 58, 36);
        t->onSelect = [this, i] { selectModule (i); };
        t->onPower = [this, i] { if (i == module) refreshModule(); };
    }

    for (auto* b : { &modeA, &modeB, &modeC, &modP, &latency }) root.addAndMakeVisible (b);
    modeA.litText = modeB.litText = true;
    modP.setTooltip ("Presets for this module only. The rest of the chain stays as it is.");
    modP.onClick = [this] { showModulePresets(); };
    modeA.onClick = [this] { showChoice (module == mTune ? "tune_key" : kModules[module].mode, modeA); };
    modeB.onClick = [this]
    {
        if (module == mTune) return showChoice ("tune_scale", modeB);
        if (module == mReverb) return showChoice ("rev_era", modeB);
        auto& s = param (module == mVoice ? "voice_link" : "echo_sync");
        s.beginChangeGesture(); s.setValueNotifyingHost (s.getValue() > 0.5f ? 0.0f : 1.0f); s.endChangeGesture();
    };
    modeC.setTooltip ("Sing for a few seconds, then click to set the key and scale from what was heard");
    modeC.onClick = [this]
    {
        if (module == mVoice) return showChoice ("voice_note", modeC);
        int k = 0, s = 0;
        if (proc.detectKey (k, s))
        {
            auto set = [this] (const char* id, int v) { auto& q = param (id); q.beginChangeGesture(); q.setValueNotifyingHost (q.convertTo0to1 ((float) v)); q.endChangeGesture(); };
            set ("tune_key", k); set ("tune_scale", s);
            proc.telemetry.clearHistogram.store (true);
            modeC.setText ("Found");
        }
        else modeC.setText ("Keep singing");
        msgTime = 1.8f;
    };
    latency.setBounds (160, 728, 120, 22);
    latency.setTooltip ("Live: lowest delay, for tracking. Studio: a little more look-ahead, for mixing.");
    latency.onClick = [this] { auto& q = param ("latency"); q.beginChangeGesture(); q.setValueNotifyingHost (q.getValue() > 0.5f ? 0.0f : 1.0f); q.endChangeGesture(); };

    for (auto& k : knobs) root.addChildComponent (k);

    selectModule (juce::jlimit (0, (int) kNumModules - 1, (int) proc.apvts.state.getProperty ("uiModule", 0)));
    tooltips.setLookAndFeel (&laf);

    float scale = (float) (double) proc.apvts.state.getProperty ("uiScale", 0.0);
    if (scale <= 0.1f)
    {
        scale = 1.0f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            scale = juce::jlimit (0.7f, 1.0f, ((float) d->userBounds.getHeight() - 130.0f) / (float) H);
    }
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setResizeLimits (W * 65 / 100, H * 65 / 100, W * 2, H * 2);
    setSize (juce::roundToInt (W * scale), juce::roundToInt (H * scale));
}

Editor::~Editor()
{
    // Detach everything while every member is still alive. Otherwise a focused control hands focus to a
    // half-destroyed sibling as the window closes, which would take the host down with it.
    hero.onState = nullptr;
    for (auto& t : tabs) t->onSelect = t->onPower = nullptr;
    root.removeAllChildren();
    removeAllChildren();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void Editor::resized()
{
    const float s = std::min ((float) getWidth() / W, (float) getHeight() / H);
    root.setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - W * s) * 0.5f, ((float) getHeight() - H * s) * 0.5f));
    proc.apvts.state.setProperty ("uiScale", (double) s, nullptr);
}

void Editor::selectModule (int i)
{
    module = i;
    proc.apvts.state.setProperty ("uiModule", i, nullptr);
    for (int k = 0; k < kNumModules; ++k) tabs[(size_t) k]->setSelected (k == i);
    readAlpha = 0;
    acc = 1.0f; // refresh the labels on the next frame
    refreshModule();
}

void Editor::refreshModule()
{
    const auto& m = kModules[module];
    const bool on = tabs[(size_t) module] != nullptr && tabs[(size_t) module]->isOn();
    hero.attach (param (m.hero));
    hero.setActive (on);
    refreshHeroLabel();
    const bool sync = param ("echo_sync").getValue() > 0.5f;
    shownSync = sync;
    for (int i = 0; i < (int) knobs.size(); ++i)
    {
        auto& k = knobs[(size_t) i];
        k.setVisible (i < m.count);
        if (i >= m.count) continue;
        const bool div = module == mEcho && i == 0 && sync;
        k.attach (param (div ? "echo_div" : m.knobs[i].id), m.knobs[i].label);
        k.setActive (on);
        // Four knobs sit in a square; six in two rows of three.
        const int x = m.count == 4 ? (i % 2 == 0 ? 130 : 310) : 80 + (i % 3) * 140, y = i < m.count / 2 ? 560 : 668;
        k.setBounds (juce::Rectangle<int> (m.count == 4 ? 120 : 116, 104).withCentre ({ x, y }));
    }

    // One row of pills: the module's own choices, then its presets.
    std::vector<std::pair<Pill*, int>> row;
    if (module == mTune)        row = { { &modeA, 64 }, { &modeB, 128 }, { &modeC, 88 } };
    else if (module == mVoice)  row = { { &modeA, 108 }, { &modeB, 92 }, { &modeC, 82 } };
    else if (module == mEcho)   row = { { &modeA, 120 }, { &modeB, 84 } };
    else if (module == mReverb) row = { { &modeA, 132 }, { &modeB, 96 } };
    else                        row = { { &modeA, 150 } };
    row.push_back ({ &modP, module == mTune || module == mVoice ? 100 : 110 });
    int total = 6 * ((int) row.size() - 1);
    for (auto& [p, w] : row) total += w;
    int x = (W - total) / 2;
    for (auto* p : { &modeA, &modeB, &modeC }) p->setVisible (false);
    for (auto& [p, w] : row) { p->setVisible (true); p->setBounds (x, 472, w, 26); x += w + 6; }

    modeA.setTitle (module == mTune ? "Key" : juce::String (m.name) + " type");
    modeB.setTitle (module == mTune ? "Scale" : module == mVoice ? "Formant link" : module == mReverb ? "Era" : "Tempo sync");
    modeC.setTitle (module == mVoice ? "Robot note" : "Find key");
    modeB.setTooltip (module == mVoice ? "Linked: the formant follows the pitch, for chipmunk and giant voices. Free: pitch and formant move separately."
                    : module == mReverb ? "Now is clean and wide. The 1980s and 1970s are darker, grainier and more chorused, like early digital units." : juce::String());
    modeC.setTooltip (module == mVoice ? "The note Robot mode sings on, in whichever octave is nearest the voice"
                                       : "Sing for a few seconds, then click to set the key and scale from what was heard");
}

void Editor::refreshHeroLabel()
{
    if (heroLabel.isBeingEdited()) return;
    const bool show = hero.isMouseOverOrDragging();
    heroLabel.setText (show ? hero.valueText() : juce::String (kModules[module].heroLabel).toUpperCase(), juce::dontSendNotification);
    heroLabel.setColour (juce::Label::textColourId, show ? col::ice : col::dim);
}

void Editor::frame (float dt)
{
    auto& t = proc.telemetry;
    float in = 0, out = 0;
    for (int c = 0; c < 2; ++c) { in = std::max (in, t.inPeak[c].exchange (0)); out = std::max (out, t.outPeak[c].exchange (0)); }
    inMeter.setLevel (in, dt);
    outMeter.setLevel (out, dt);

    auto val = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    auto lift = [] (float e, float ref) { return std::min (1.0f, std::pow (std::max (0.0f, e) / ref, 0.6f)); };
    OrbState s;
    if (val ("bypass") < 0.5f)
    {
        s.level = lift (t.level, 0.35f); s.low = lift (t.low, 0.25f); s.mid = lift (t.mid, 0.25f); s.high = lift (t.high, 0.08f);
        s.bend = juce::jlimit (-1.0f, 1.0f, t.shift * 0.5f) * (t.note >= 0 ? 1.0f : 0.0f);
        s.warmth = val ("warm_drive") * val ("warm_on");
        s.layers = std::max (val ("lay_level"), 0.5f * val ("lay_double")) * val ("lay_on");
        s.echo = std::min (1.0f, 2.0f * val ("echo_mix")) * val ("echo_on");
        s.reverb = val ("rev_mix") * val ("rev_on");
        s.squash = std::min (1.0f, t.gainReduction / 15.0f);
    }

    // Live readout in the orb, only where there is something worth reading.
    bool show = false;
    if (module == mTune)
    {
        const int n = t.note;
        if (n >= 0)
        {
            const float shift = juce::jlimit (-24.0f, 24.0f, t.shift.load());
            const int sounding = juce::roundToInt (t.pitch + shift), cents = juce::roundToInt (shift * 100);
            readBig = kKeyNames[((sounding % 12) + 12) % 12] + juce::String (sounding / 12 - 1);
            readSmall = (cents > 0 ? "+" : "") + juce::String (cents) + " ct";
            show = true;
        }
    }
    else if (module == mDynamics && t.gainReduction > 0.3f) { readBig = "-" + juce::String (t.gainReduction.load(), 1); readSmall = "dB"; show = true; }
    readAlpha += (1.0f - std::exp (-dt / (show ? 0.05f : 0.35f))) * ((show ? 1.0f : 0.0f) - readAlpha);
    hero.setReadout (readBig, readSmall, readAlpha);
    hero.tick (dt, s);

    // Cheap polling keeps every label right no matter who moved the parameter.
    acc += dt;
    msgTime = std::max (0.0f, msgTime - dt);
    if (acc < 0.066f) return;
    acc = 0;
    modeA.setText (module == mTune ? "Key " + choiceText ("tune_key") : choiceText (kModules[module].mode));
    if (module == mTune) modeB.setText (choiceText ("tune_scale"));
    if (module == mReverb) modeB.setText ("Era " + choiceText ("rev_era"));
    if (module == mVoice)
    {
        const bool linked = val ("voice_link") > 0.5f;
        modeB.litText = linked; modeB.setText (linked ? "Link On" : "Link Off");
        const bool robot = (int) val ("voice_mode") == 1;
        modeC.litText = robot; modeC.setText ("Note " + choiceText ("voice_note"));
    }
    if (module == mEcho)
    {
        const bool sync = val ("echo_sync") > 0.5f;
        modeB.litText = sync; modeB.setText (sync ? "Sync" : "Free");
        if ((int) sync != shownSync) refreshModule();
    }
    else if (module != mVoice) modeB.litText = true;
    if (module == mTune) modeC.litText = false;
    if (msgTime <= 0 && module == mTune) modeC.setText ("Find Key");
    const double ms = proc.getSampleRate() > 0 ? 1000.0 * proc.getLatencySamples() / proc.getSampleRate() : 0.0;
    latency.setText (choiceText ("latency") + "  " + juce::String (ms, 1) + " ms");
    presetBar->poll();
}

//==============================================================================
void Editor::showChoice (const char* id, juce::Component& anchor)
{
    auto* c = dynamic_cast<juce::AudioParameterChoice*> (&param (id));
    if (c == nullptr) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&laf);
    for (int i = 0; i < c->choices.size(); ++i) m.addItem (i + 1, c->choices[i], true, i == c->getIndex());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor).withDeletionCheck (*this), [c] (int r)
    {
        if (r > 0) { c->beginChangeGesture(); *c = r - 1; c->endChangeGesture(); }
    });
}

void Editor::showPresets()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&laf);
    const auto current = proc.presetName();
    juce::String group;
    juce::PopupMenu sub;
    bool subTicked = false;
    auto flush = [&] { if (group.isNotEmpty()) m.addSubMenu (group, sub, true, nullptr, subTicked); sub = {}; subTicked = false; };
    for (int i = 0; i < (int) std::size (kPresets); ++i)
    {
        if (group != kPresets[i].group) { flush(); group = kPresets[i].group; }
        const bool tick = current == kPresets[i].name;
        subTicked |= tick;
        sub.addItem (i + 1, kPresets[i].name, true, tick);
    }
    flush();

    auto files = Processor::presetFolder().findChildFiles (juce::File::findFiles, false, "*.syrene");
    files.sort();
    juce::PopupMenu user;
    for (int i = 0; i < files.size(); ++i) user.addItem (1000 + i, files[i].getFileNameWithoutExtension(), true, current == files[i].getFileNameWithoutExtension());
    m.addSeparator();
    m.addSubMenu ("My presets", user, ! files.isEmpty());
    m.addItem (901, "Save preset...");
    m.addItem (902, "Open preset file...");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*presetBar).withDeletionCheck (*this), [this, files] (int r)
    {
        if (r == 901) savePreset();
        else if (r == 902) loadPreset();
        else if (r >= 1000 && r - 1000 < files.size()) proc.loadPresetFile (files[r - 1000]);
        else if (r > 0 && r < 900) proc.loadFactoryPreset (r - 1);
    });
}

void Editor::showModulePresets()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&laf);
    const auto current = proc.apvts.state.getProperty ("modulePreset" + juce::String (module)).toString();
    for (int i = 0; i < (int) std::size (kModulePresets); ++i)
        if (kModulePresets[i].module == module)
            m.addItem (i + 1, kModulePresets[i].name, true, current == kModulePresets[i].name);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (modP).withDeletionCheck (*this), [this] (int r)
    {
        if (r > 0) { proc.loadModulePreset (r - 1); refreshModule(); }
    });
}

void Editor::savePreset()
{
    Processor::presetFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset", Processor::presetFolder().getChildFile ("My Vocal.syrene"), "*.syrene");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (f != juce::File() && ! proc.savePresetFile (f.withFileExtension ("syrene")))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't save preset", "Check that you can write to that folder, then try again.", {}, this);
        });
}

void Editor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Open preset", Processor::presetFolder(), "*.syrene");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (f != juce::File() && ! proc.loadPresetFile (f))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open preset", "That file isn't a Syrene preset.", {}, this);
        });
}
} // namespace syr
