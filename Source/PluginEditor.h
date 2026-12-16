#pragma once
#include "PluginProcessor.h"
#include "ui/Controls.h"

namespace syr
{
class Editor final : public juce::AudioProcessorEditor
{
public:
    static constexpr int W = 440, H = 764;

    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff121316)); }
    void resized() override;

    void selectModule (int);
    /** Advances the animation by hand. Used for screenshots, where there is no display to sync to. */
    void step (float dt) { frame (dt); }

private:
    struct Panel final : juce::Component { Panel() { setBufferedToImage (true); setInterceptsMouseClicks (false, false); } void paint (juce::Graphics&) override; };
    struct Root final : juce::Component {};
    class PresetBar;

    void frame (float dt);
    void refreshModule();
    void refreshHeroLabel();
    void showChoice (const char* paramId, juce::Component& anchor);
    void showPresets();
    void showModulePresets();
    void savePreset();
    void loadPreset();
    juce::RangedAudioParameter& param (const juce::String& id) const { return *proc.apvts.getParameter (id); }
    juce::String choiceText (const char* id) const { return param (id).getCurrentValueAsText(); }

    Processor& proc;
    LookAndFeel laf;
    Root root;
    Panel panel;
    HeroDial hero;
    GainMeter inMeter { "In" }, outMeter { "Out" };
    Pill bypass { "Bypass", true }, wetOnly { "Wet Only", true };
    std::unique_ptr<PresetBar> presetBar;
    Pill modeA { "modeA" }, modeB { "modeB" }, modeC { "modeC" }, modP { "Presets" }, latency { "latency" };
    juce::Label heroLabel;
    std::array<std::unique_ptr<Tab>, kNumModules> tabs;
    std::array<Knob, 6> knobs;
    std::unique_ptr<juce::ButtonParameterAttachment> bypassAtt, wetAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 700 };
    int module = 0, shownSync = -1;
    float readAlpha = 0, acc = 1, msgTime = 0;
    juce::String readBig, readSmall;
    double lastTime = 0;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
} // namespace syr
