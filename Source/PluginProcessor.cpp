#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace syr
{
struct Processor::Raw
{
    explicit Raw (juce::AudioProcessorValueTreeState& s)
    {
        auto g = [&] (const char* id) { auto* p = s.getRawParameterValue (id); jassert (p != nullptr); return p; };
        bypass = g ("bypass"); wetOnly = g ("wet_only"); latency = g ("latency"); in = g ("in_gain"); out = g ("out_gain");
        tuneOn = g ("tune_on"); tuneAmt = g ("tune_amount"); key = g ("tune_key"); scale = g ("tune_scale"); speed = g ("tune_speed");
        human = g ("tune_human"); formant = g ("tune_formant"); pitch = g ("tune_pitch"); flex = g ("tune_flex"); vibrato = g ("tune_vibrato");
        voiceOn = g ("voice_on"); voiceMix = g ("voice_mix"); voiceMode = g ("voice_mode"); voicePitch = g ("voice_pitch"); voiceFormant = g ("voice_formant");
        voiceLink = g ("voice_link"); voiceNote = g ("voice_note"); voiceDrive = g ("voice_drive"); voiceTone = g ("voice_tone");
        speed2 = g ("dyn_speed"); rider = g ("dyn_rider"); revSize = g ("rev_size"); revMod = g ("rev_mod"); revEra = g ("rev_era");
        layOn = g ("lay_on"); layLevel = g ("lay_level"); layMode = g ("lay_mode"); layDouble = g ("lay_double"); layDetune = g ("lay_detune");
        laySpread = g ("lay_spread"); layFormant = g ("lay_formant");
        dynOn = g ("dyn_on"); comp = g ("dyn_comp"); compMode = g ("dyn_mode"); gate = g ("dyn_gate"); deess = g ("dyn_deess"); lowcut = g ("dyn_lowcut"); blend = g ("dyn_blend");
        warmOn = g ("warm_on"); drive = g ("warm_drive"); warmMode = g ("warm_mode"); body = g ("warm_body"); clarity = g ("warm_clarity"); presence = g ("warm_presence"); air = g ("warm_air");
        echoOn = g ("echo_on"); echoMix = g ("echo_mix"); echoMode = g ("echo_mode"); echoSync = g ("echo_sync"); echoTime = g ("echo_time"); echoDiv = g ("echo_div");
        echoFb = g ("echo_fb"); echoTone = g ("echo_tone"); echoDuck = g ("echo_duck");
        revOn = g ("rev_on"); revMix = g ("rev_mix"); revMode = g ("rev_mode"); revDecay = g ("rev_decay"); revPre = g ("rev_pre"); revTone = g ("rev_tone"); revDuck = g ("rev_duck");
    }
    using P = std::atomic<float>*;
    P bypass, wetOnly, latency, in, out, tuneOn, tuneAmt, key, scale, speed, human, formant, pitch,
      layOn, layLevel, layMode, layDouble, layDetune, laySpread, layFormant,
      dynOn, comp, compMode, gate, deess, lowcut, blend,
      warmOn, drive, warmMode, body, clarity, presence, air,
      echoOn, echoMix, echoMode, echoSync, echoTime, echoDiv, echoFb, echoTone, echoDuck,
      revOn, revMix, revMode, revDecay, revPre, revTone, revDuck,
      flex, vibrato, voiceOn, voiceMix, voiceMode, voicePitch, voiceFormant, voiceLink, voiceNote, voiceDrive, voiceTone,
      speed2, rider, revSize, revMod, revEra;
};

Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SYRENE", createLayout()),
      raw (std::make_unique<Raw> (apvts))
{
    apvts.addParameterListener ("latency", this);
}

Processor::~Processor()
{
    apvts.removeParameterListener ("latency", this);
    cancelPendingUpdate();
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono || in == stereo) && (out == mono || out == stereo) && ! (in == stereo && out == mono);
}

void Processor::updateLatency()
{
    setLatencySamples (TuneEngine::latencyFor (sr, raw->latency->load() < 0.5f) + warmth.latency());
}

void Processor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    tune.prepare (sr);
    liveMode = raw->latency->load() < 0.5f;
    tune.setLatency (TuneEngine::latencyFor (sr, liveMode));
    gate.prepare (sr); comp.prepare (sr); deess.prepare (sr); limiter.prepare (sr); rider.prepare (sr);
    for (auto& t : voiceTilt) { t.setHz (sr, 900.0); t.reset(); }
    warmth.prepare (sr, kChunk); tone.prepare (sr); doubler.prepare (sr);
    echo.prepare (sr); reverb.prepare (sr);
    for (auto& d : dry) d.prepare ((int) (sr * 0.02) + 64);
    bandLo.setHz (sr, 320.0); bandHi.setHz (sr, 3200.0);
    for (auto& s : sm) s.prepare (sr, 22.0f);
    sm[sLowCut].prepare (sr, 40.0f); sm[sRevDecay].prepare (sr, 80.0f);
    snapNext = true;
    echoIdle = reverbIdle = true;
    updateLatency();
}

void Processor::reset()
{
    tune.reset(); gate.reset(); comp.reset(); deess.reset(); limiter.reset(); rider.reset();
    for (auto& t : voiceTilt) t.reset();
    warmth.reset(); tone.reset(); doubler.reset(); echo.reset(); reverb.reset();
    for (auto& d : dry) d.clear();
    snapNext = true;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
    if (total == 0 || ins == 0 || outs == 0) return;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto t = pos->getBpm(); t && *t > 1.0) bpm = *t;

    const bool live = raw->latency->load() < 0.5f;
    if (live != liveMode) { liveMode = live; tune.setLatency (TuneEngine::latencyFor (sr, live)); }

    float pkIn[2] {}, pkOut[2] {};
    const float* inL = buffer.getReadPointer (0);
    const float* inR = buffer.getReadPointer (ins > 1 ? 1 : 0);
    float* outL = buffer.getWritePointer (0);
    float* outR = outs > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int pos = 0; pos < total;)
    {
        const int n = std::min (kChunk, total - pos);
        alignas (16) float l[kChunk], r[kChunk];
        for (int i = 0; i < n; ++i)
        {
            // One bad sample from upstream must not poison the feedback paths.
            const float a = inL[pos + i], b = inR[pos + i];
            l[i] = std::isfinite (a) ? std::clamp (a, -8.0f, 8.0f) : 0.0f;
            r[i] = std::isfinite (b) ? std::clamp (b, -8.0f, 8.0f) : 0.0f;
        }
        const float g = dbToGain (raw->in->load());
        for (int i = 0; i < n; ++i) { pkIn[0] = std::max (pkIn[0], std::abs (l[i]) * g); pkIn[1] = std::max (pkIn[1], std::abs (r[i]) * g); }

        processChunk (l, r, n);

        for (int i = 0; i < n; ++i) { pkOut[0] = std::max (pkOut[0], std::abs (l[i])); pkOut[1] = std::max (pkOut[1], std::abs (r[i])); }
        if (outR != nullptr) { std::copy_n (l, n, outL + pos); std::copy_n (r, n, outR + pos); }
        else for (int i = 0; i < n; ++i) outL[pos + i] = 0.5f * (l[i] + r[i]);
        pos += n;
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);

    auto hold = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    for (int c = 0; c < 2; ++c) { hold (telemetry.inPeak[c], pkIn[c]); hold (telemetry.outPeak[c], pkOut[c]); }
    telemetry.level.store (eLevel); telemetry.low.store (eLow); telemetry.mid.store (eMid); telemetry.high.store (eHigh);
    telemetry.pitch.store (tune.isVoiced() ? tune.getPitch() : 0.0f);
    telemetry.note.store (tune.isVoiced() ? tune.getNote() : -1);
    telemetry.shift.store (tune.getShift());
    telemetry.gainReduction.store (comp.grDb);
    if (telemetry.clearHistogram.exchange (false)) tune.histogram.fill (0);
    for (size_t i = 0; i < 12; ++i) telemetry.histogram[i].store (tune.histogram[i], std::memory_order_relaxed);
}

void Processor::processChunk (float* l, float* r, int n)
{
    const auto& q = *raw;
    auto set = [this] (SmoothId id, float v) { sm[id].target = v; };
    const float tn = q.tuneOn->load(), ly = q.layOn->load(), dy = q.dynOn->load(), wm = q.warmOn->load(), ec = q.echoOn->load(), rv = q.revOn->load();

    set (sIn, dbToGain (*q.in)); set (sOut, dbToGain (*q.out)); set (sBypass, *q.bypass); set (sWetOnly, *q.wetOnly);
    set (sTuneAmt, *q.tuneAmt * tn); set (sFormant, *q.formant * tn); set (sPitch, *q.pitch * tn);
    set (sHarm, *q.layLevel * ly); set (sDouble, *q.layDouble * ly); set (sDetune, *q.layDetune); set (sSpread, *q.laySpread); set (sHarmFormant, *q.layFormant);
    set (sComp, *q.comp * dy); set (sGate, *q.gate * dy); set (sDeess, *q.deess * dy); set (sLowCut, dy > 0.5f ? q.lowcut->load() : 20.0f); set (sBlend, *q.blend);
    set (sDrive, *q.drive * wm); set (sBody, *q.body * wm); set (sClarity, *q.clarity * wm); set (sPresence, *q.presence * wm); set (sAir, *q.air * wm);
    set (sEchoMix, *q.echoMix * ec); set (sEchoFb, *q.echoFb * 0.98f); set (sEchoTone, *q.echoTone); set (sEchoDuck, *q.echoDuck);
    set (sRevMix, *q.revMix * rv); set (sRevDecay, *q.revDecay); set (sRevTone, *q.revTone); set (sRevDuck, *q.revDuck);
    const float vo = q.voiceOn->load();
    set (sVoiceMix, *q.voiceMix * vo); set (sVoiceDrive, *q.voiceDrive); set (sVoiceTone, *q.voiceTone);
    set (sRider, *q.rider * dy); set (sRevMod, *q.revMod);

    const float inG0 = snapNext ? sm[sIn].target : sm[sIn].z, outG0 = snapNext ? sm[sOut].target : sm[sOut].z;
    const float byp0 = snapNext ? sm[sBypass].target : sm[sBypass].z, wo0 = snapNext ? sm[sWetOnly].target : sm[sWetOnly].z;
    const float em0 = snapNext ? sm[sEchoMix].target : sm[sEchoMix].z, rm0 = snapNext ? sm[sRevMix].target : sm[sRevMix].z;
    const float vm0 = snapNext ? sm[sVoiceMix].target : sm[sVoiceMix].z;
    if (snapNext) { for (auto& s : sm) s.snap (s.target); snapNext = false; }
    else for (auto& s : sm) s.skip (n);
    const auto v = [this] (SmoothId id) { return sm[id].z; };
    const float inv = 1.0f / (float) n;
    auto ramp = [inv] (float a, float b, int i) { return a + (b - a) * (float) (i + 1) * inv; };

    // Latency-matched dry path for bypass.
    float dl[kChunk], dr[kChunk];
    const int lat = tune.getLatency() + warmth.latency();
    for (int i = 0; i < n; ++i)
    {
        dry[0].push (l[i]); dry[1].push (r[i]);
        dl[i] = dry[0].at (lat); dr[i] = dry[1].at (lat);
        const float g = ramp (inG0, v (sIn), i);
        l[i] *= g; r[i] *= g;
    }

    // 1. Clean up, then tune. Harmonies join before the dynamics so the stack is glued as one voice.
    gate.process (l, r, n, v (sGate));
    TuneEngine::Params tp;
    tp.amount = v (sTuneAmt); tp.speedMs = *q.speed; tp.human = *q.human; tp.formant = v (sFormant); tp.pitch = v (sPitch);
    tp.flex = *q.flex * tn; tp.vibrato = *q.vibrato * tn;
    tp.key = (int) q.key->load(); tp.scale = (int) q.scale->load();
    const float vm1 = v (sVoiceMix);
    tp.voiceOn = vo > 0.5f || vm0 > 1.0e-4f || vm1 > 1.0e-4f;
    tp.voiceMode = (int) q.voiceMode->load(); tp.voiceNote = (int) q.voiceNote->load();
    tp.voicePitch = *q.voicePitch; tp.voiceFormant = *q.voiceFormant + (*q.voiceLink > 0.5f ? q.voicePitch->load() : 0.0f);
    tp.harmLevel = v (sHarm); tp.harmMode = (int) q.layMode->load(); tp.harmDetune = v (sDetune); tp.harmSpread = v (sSpread); tp.harmFormant = v (sHarmFormant);
    tune.setParams (tp);
    float hl[kChunk], hr[kChunk], al[kChunk], ar[kChunk];
    tune.process (l, r, hl, hr, al, ar, n);
    if (tp.voiceOn)
    {
        // Voice: its own drive and tone, then blended over the tuned voice.
        const float drv = v (sVoiceDrive), k = 1.0f + drv * 7.0f, norm = 0.35f / std::tanh (0.35f * k), wetSat = std::min (1.0f, drv * 3.0f);
        const float tilt = v (sVoiceTone), gl = dbToGain (-7.0f * tilt), gh = dbToGain (7.0f * tilt);
        for (int i = 0; i < n; ++i)
        {
            float x[2] { al[i], ar[i] };
            for (int c = 0; c < 2; ++c)
            {
                const float lo = voiceTilt[c].lp (x[c]);
                x[c] = lo * gl + (x[c] - lo) * gh;
                if (wetSat > 0.0f) x[c] = lerp (x[c], std::tanh (k * x[c]) * norm, wetSat);
            }
            const float m = ramp (vm0, vm1, i);
            l[i] = lerp (l[i], x[0], m); r[i] = lerp (r[i], x[1], m);
        }
    }
    else for (auto& t : voiceTilt) t.reset();
    for (int i = 0; i < n; ++i) { l[i] += hl[i]; r[i] += hr[i]; }

    // 2. Dynamics, colour, tone.
    tone.lowCut (l, r, n, v (sLowCut));
    rider.process (l, r, n, v (sRider));
    comp.process (l, r, n, v (sComp), (int) q.compMode->load(), v (sBlend), *q.speed2);
    warmth.process (l, r, n, v (sDrive), (int) q.warmMode->load());
    tone.eq (l, r, n, v (sBody), v (sClarity), v (sPresence), v (sAir));
    deess.process (l, r, n, v (sDeess));
    doubler.process (l, r, n, v (sDouble), v (sDetune), v (sSpread));

    // 3. Space. The dry voice and the effects stay on separate buses until the end, which is what makes Wet Only possible.
    float ewl[kChunk] {}, ewr[kChunk] {}, rwl[kChunk] {}, rwr[kChunk] {};
    const float em1 = v (sEchoMix), rm1 = v (sRevMix);
    if (em0 > 1.0e-5f || em1 > 1.0e-5f)
    {
        if (echoIdle) { echo.reset(); echoIdle = false; }
        const float ms = *q.echoSync > 0.5f ? (float) (60000.0 / bpm) * kDivBeats[(int) q.echoDiv->load()] : q.echoTime->load();
        echo.process (l, r, ewl, ewr, n, (int) q.echoMode->load(), ms, v (sEchoFb), v (sEchoTone), v (sEchoDuck));
    }
    else echoIdle = true;

    const auto dryGain = [] (float m) { return std::min (1.0f, 2.0f * (1.0f - m)); };
    const auto wetGain = [] (float m) { return std::min (1.0f, 2.0f * m); };
    for (int i = 0; i < n; ++i)
    {
        const float m = ramp (em0, em1, i), d = dryGain (m), w = wetGain (m);
        ewl[i] *= w; ewr[i] *= w;
        l[i] *= d; r[i] *= d;
    }
    if (rm0 > 1.0e-5f || rm1 > 1.0e-5f)
    {
        if (reverbIdle) { reverb.reset(); reverbIdle = false; }
        float sl[kChunk], srr[kChunk];
        for (int i = 0; i < n; ++i) { sl[i] = l[i] + 0.7f * ewl[i]; srr[i] = r[i] + 0.7f * ewr[i]; }
        reverb.process (sl, srr, rwl, rwr, n, (int) q.revMode->load(), v (sRevDecay), *q.revPre, v (sRevTone), v (sRevDuck),
                        *q.revSize, v (sRevMod), (int) q.revEra->load());
    }
    else reverbIdle = true;

    for (int i = 0; i < n; ++i)
    {
        const float m = ramp (rm0, rm1, i), d = dryGain (m), w = wetGain (m), direct = d * (1.0f - ramp (wo0, v (sWetOnly), i)), g = ramp (outG0, v (sOut), i);
        l[i] = (l[i] * direct + ewl[i] * d + rwl[i] * w) * g;
        r[i] = (r[i] * direct + ewr[i] * d + rwr[i] * w) * g;
        if (! std::isfinite (l[i] + r[i])) { l[i] = r[i] = 0; snapNext = true; }
    }
    limiter.process (l, r, n);

    if (byp0 > 0 || v (sBypass) > 0)
        for (int i = 0; i < n; ++i) { const float b = ramp (byp0, v (sBypass), i); l[i] = lerp (l[i], dl[i], b); r[i] = lerp (r[i], dr[i], b); }

    // Band energies for the display.
    const float a = onePoleCoef (12.0f, sr), rel = onePoleCoef (140.0f, sr);
    auto follow = [&] (float& e, float x) { x = std::abs (x); e += (x > e ? a : rel) * (x - e); };
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (l[i] + r[i]), lo = bandLo.lp (m), hi = bandHi.hp (m);
        follow (eLevel, m); follow (eLow, lo); follow (eHigh, hi); follow (eMid, m - lo - hi);
    }
}

//==============================================================================
bool Processor::keptAcrossPresets (const juce::String& id)
{
    return id == "bypass" || id == "wet_only" || id == "latency" || id == "in_gain" || id == "out_gain" || id == "tune_key" || id == "tune_scale";
}

void Processor::loadFactoryPreset (int index)
{
    index = juce::jlimit (0, (int) std::size (kPresets) - 1, index);
    juce::StringPairArray vals;
    for (auto& t : juce::StringArray::fromTokens (kPresets[index].values, " ", "")) vals.set (t.upToFirstOccurrenceOf ("=", false, false), t.fromFirstOccurrenceOf ("=", false, false));

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = rp->getParameterID();
            if (keptAcrossPresets (id)) continue;
            const float v = vals.containsKey (id) ? rp->convertTo0to1 (vals[id].getFloatValue()) : rp->getDefaultValue();
            if (! juce::approximatelyEqual (v, rp->getValue())) { rp->beginChangeGesture(); rp->setValueNotifyingHost (v); rp->endChangeGesture(); }
        }
    apvts.state.setProperty ("presetName", kPresets[index].name, nullptr);
    apvts.state.setProperty ("presetIndex", index, nullptr);
    for (int m = 0; m < kNumModules; ++m) apvts.state.removeProperty ("modulePreset" + juce::String (m), nullptr);
}

void Processor::loadModulePreset (int index)
{
    index = juce::jlimit (0, (int) std::size (kModulePresets) - 1, index);
    const auto& mp = kModulePresets[index];
    const juce::String prefix (kModulePrefix[mp.module]);
    juce::StringPairArray vals;
    for (auto& t : juce::StringArray::fromTokens (mp.values, " ", "")) vals.set (t.upToFirstOccurrenceOf ("=", false, false), t.fromFirstOccurrenceOf ("=", false, false));
    vals.set (prefix + "on", "1");

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = rp->getParameterID();
            if (! id.startsWith (prefix) || keptAcrossPresets (id)) continue;
            const float v = vals.containsKey (id) ? rp->convertTo0to1 (vals[id].getFloatValue()) : rp->getDefaultValue();
            if (! juce::approximatelyEqual (v, rp->getValue())) { rp->beginChangeGesture(); rp->setValueNotifyingHost (v); rp->endChangeGesture(); }
        }
    apvts.state.setProperty ("modulePreset" + juce::String (mp.module), mp.name, nullptr);
}

void Processor::stepPreset (int delta)
{
    const int n = (int) std::size (kPresets);
    loadFactoryPreset ((presetIndex() + delta + n) % n);
}

juce::String Processor::presetName() const { return apvts.state.getProperty ("presetName", kPresets[0].name).toString(); }

juce::File Processor::presetFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("Syrene").getChildFile ("Presets");
}

bool Processor::savePresetFile (const juce::File& f)
{
    juce::XmlElement xml ("SYRENE_PRESET");
    xml.setAttribute ("version", 1);
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p); rp != nullptr && ! keptAcrossPresets (rp->getParameterID()))
            xml.setAttribute (rp->getParameterID(), (double) rp->convertFrom0to1 (rp->getValue()));
    if (f.getParentDirectory().createDirectory().failed() || ! xml.writeTo (f)) return false;
    apvts.state.setProperty ("presetName", f.getFileNameWithoutExtension(), nullptr);
    return true;
}

bool Processor::loadPresetFile (const juce::File& f)
{
    const auto xml = juce::parseXML (f);
    if (xml == nullptr || ! xml->hasTagName ("SYRENE_PRESET")) return false;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p); rp != nullptr && ! keptAcrossPresets (rp->getParameterID()))
        {
            const auto id = rp->getParameterID();
            const double value = xml->getDoubleAttribute (id, (double) rp->convertFrom0to1 (rp->getDefaultValue()));
            if (std::isfinite (value)) rp->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, rp->convertTo0to1 ((float) value)));
        }
    apvts.state.setProperty ("presetName", f.getFileNameWithoutExtension(), nullptr);
    return true;
}

bool Processor::detectKey (int& key, int& scale) const
{
    // Krumhansl-Kessler profiles correlated against time spent on each pitch class.
    static constexpr float maj[12] { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static constexpr float mnr[12] { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    float h[12], sum = 0;
    for (int i = 0; i < 12; ++i) sum += h[i] = telemetry.histogram[i].load();
    if (sum < 3000.0f) return false; // three seconds of singing
    float best = -2;
    for (int s = 0; s < 2; ++s)
        for (int k = 0; k < 12; ++k)
        {
            const float* pr = s == 0 ? maj : mnr;
            float mp = 0; for (int i = 0; i < 12; ++i) mp += pr[i] / 12.0f;
            float xy = 0, xx = 0, yy = 0;
            for (int i = 0; i < 12; ++i) { const float x = h[(i + k) % 12] - sum / 12.0f, y = pr[i] - mp; xy += x * y; xx += x * x; yy += y * y; }
            const float c = xy / std::sqrt (std::max (1.0e-9f, xx * yy));
            if (c > best) { best = c; key = k; scale = s == 0 ? 1 : 2; }
        }
    return true;
}

void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
} // namespace syr

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new syr::Processor(); }
