#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "dsp/TuneEngine.h"
#include "dsp/Dynamics.h"
#include "dsp/Color.h"
#include "dsp/Space.h"

namespace syr
{
/** Everything the interface draws, published lock-free by the audio thread. */
struct Telemetry
{
    std::atomic<float> inPeak[2] {}, outPeak[2] {};
    std::atomic<float> level { 0 }, low { 0 }, mid { 0 }, high { 0 };
    std::atomic<float> pitch { 0 }, shift { 0 }, gainReduction { 0 };
    std::atomic<int>   note { -1 };
    std::atomic<float> histogram[12] {};
    std::atomic<bool>  clearHistogram { false };
};

class Processor final : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Syrene"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Presets. Message thread only.
    void loadFactoryPreset (int index);
    /** Applies a preset to one module only: its other controls go back to default and it is switched on. */
    void loadModulePreset (int index);
    bool loadPresetFile (const juce::File&);
    bool savePresetFile (const juce::File&);
    void stepPreset (int delta);
    static juce::File presetFolder();
    juce::String presetName() const;
    int presetIndex() const { return (int) apvts.state.getProperty ("presetIndex", 0); }

    /** Estimates the song's key from what has been sung so far. Returns false until there is enough to go on. */
    bool detectKey (int& key, int& scale) const;

    juce::AudioProcessorValueTreeState apvts;
    Telemetry telemetry;

private:
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { updateLatency(); }
    void updateLatency();
    void processChunk (float* l, float* r, int n);
    static bool keptAcrossPresets (const juce::String& id);

    struct Raw; // cached parameter pointers
    std::unique_ptr<Raw> raw;

    static constexpr int kChunk = 32;
    double sr = 48000;
    double bpm = 120;
    bool liveMode = true;

    TuneEngine tune;
    Gate gate; Compressor comp; DeEsser deess; Limiter limiter; Rider rider;
    OnePole voiceTilt[2];
    Warmth warmth; Tone tone; Doubler doubler;
    Echo echo; Reverb reverb;
    DelayLine dry[2];
    OnePole bandLo, bandHi;
    float eLevel = 0, eLow = 0, eMid = 0, eHigh = 0;
    bool echoIdle = true, reverbIdle = true;

    enum SmoothId { sIn, sOut, sBypass, sWetOnly, sTuneAmt, sFormant, sPitch, sHarm, sDouble, sDetune, sSpread, sHarmFormant,
                    sComp, sGate, sDeess, sLowCut, sBlend, sDrive, sBody, sClarity, sPresence, sAir,
                    sEchoMix, sEchoFb, sEchoTone, sEchoDuck, sRevMix, sRevDecay, sRevTone, sRevDuck,
                    sVoiceMix, sVoiceDrive, sVoiceTone, sRider, sRevMod, kNumSmooth };
    std::array<Smooth, kNumSmooth> sm;
    bool snapNext = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace syr
