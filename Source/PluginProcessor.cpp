#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Settings.h"

using namespace clpn;

static void atomicMax (std::atomic<float>& a, float v) { float c = a.load(); while (v > c && ! a.compare_exchange_weak (c, v)) {} }

juce::AudioProcessorValueTreeState::ParameterLayout ClpnProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    int version = 1;
    for (auto& d : paramTable())
    {
        if (d.kind == PKind::Toggle)
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { d.id, version }, d.name,
                                                                      juce::StringArray { "Off", "On" }, (int) d.def));
        }
        else
        {
            juce::NormalisableRange<float> r (d.min, d.max, 0.0f);
            if (d.skewCentre > 0) r.setSkewForCentre (d.skewCentre);
            auto textFn = d.text; auto parseFn = d.parse;
            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { d.id, version }, d.name, r, d.def,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([textFn] (float v, int) { return textFn (v); })
                    .withValueFromStringFunction ([parseFn, d] (const juce::String& s) { return juce::jlimit (d.min, d.max, parseFn (s)); })));
        }
    }
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "bypass", version }, "Bypass",
                                                              juce::StringArray { "Off", "On" }, 0));
    return layout;
}

ClpnProcessor::ClpnProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& d : paramTable()) raw.push_back (apvts.getRawParameterValue (d.id));
    bypassParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("bypass"));
}

ClpnProcessor::~ClpnProcessor() { alive->store (false); }

bool ClpnProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ClpnProcessor::prepareToPlay (double sr, int block)
{
    const int nch = std::max (1, getTotalNumOutputChannels());
    Params p; readParams (p);
    engine.p = p;
    engine.prepare (sr, block, nch);
    inMeter.prepare (sr); outMeter.prepare (sr); outPreFaderMeter.prepare (sr);
    setLatencySamples (ClipperEngine::kLatency);
    waveAcc = 0; waveCur = { 0, 0, 0 };
}

void ClpnProcessor::readParams (Params& p)
{
    const auto& t = paramTable();
    for (size_t i = 0; i < t.size(); ++i)
    {
        float v = raw[i]->load();
        if (! std::isfinite (v)) v = t[i].def;
        t[i].apply (p, v);
    }
    p.bypass = bypassParam != nullptr && bypassParam->getIndex() == 1;
}

void ClpnProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { processT (b); }
void ClpnProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { processT (b); }

template <typename T>
void ClpnProcessor::processT (juce::AudioBuffer<T>& buffer)
{
    juce::ScopedNoDenormals nd;
    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels();
    for (int c = nIn; c < nOut; ++c) buffer.clear (c, 0, buffer.getNumSamples());
    const int nch = std::min (2, nOut);
    if (nch == 0) return;

    Params p; readParams (p);
    engine.setParams (p);
    ceilingGain.store ((float) dbToGain (p.ceilingDb));
    const double outGain = dbToGain (p.bypass ? 0.0 : p.outputDb);

    const int total = buffer.getNumSamples();
    for (int pos = 0; pos < total; pos += kChunk)
    {
        const int n = std::min (kChunk, total - pos);
        double* ptr[2] = { work[0].data(), work[1].data() };
        for (int c = 0; c < nch; ++c)
        {
            const T* src = buffer.getReadPointer (c, pos);
            for (int i = 0; i < n; ++i) work[(size_t) c][(size_t) i] = (double) src[i];
        }
        inMeter.process (ptr, nch, n);
        engine.process (ptr, n);
        outMeter.process (ptr, nch, n);
        double* pre[2] = { outPre[0].data(), outPre[1].data() };
        for (int c = 0; c < nch; ++c)
            for (int i = 0; i < n; ++i) outPre[(size_t) c][(size_t) i] = work[(size_t) c][(size_t) i] / outGain;
        outPreFaderMeter.process (pre, nch, n);

        for (int c = 0; c < nch; ++c)
        {
            T* dst = buffer.getWritePointer (c, pos);
            for (int i = 0; i < n; ++i) dst[i] = (T) work[(size_t) c][(size_t) i];
            const auto& st = engine.stats[(size_t) c];
            atomicMax (grRms[(size_t) c], (float) st.grRmsDb);
            atomicMax (grPeak[(size_t) c], (float) st.grPeakDb);
            waveCur.preRms = std::max (waveCur.preRms, (float) st.preRms);
            waveCur.prePeak = std::max (waveCur.prePeak, (float) st.prePeak);
            waveCur.post = std::max (waveCur.post, (float) st.post);
        }
        if (nch == 1) { grRms[1].store (grRms[0].load()); grPeak[1].store (grPeak[0].load()); }

        waveAcc += n;
        const int colLen = std::max (64, (int) (getSampleRate() / 180.0));
        if (waveAcc >= colLen)
        {
            int s1, n1, s2, n2;
            waveFifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) { waveData[(size_t) s1] = waveCur; waveFifo.finishedWrite (1); }
            waveCur = { 0, 0, 0 }; waveAcc = 0;
        }
    }
}

// ---------------------------------------------------------------- presets / state

juce::ValueTree ClpnProcessor::snapshotParams() const
{
    juce::ValueTree t ("SLOT");
    for (auto& d : paramTable()) t.setProperty (d.id, apvts.getRawParameterValue (d.id)->load(), nullptr);
    return t;
}

void ClpnProcessor::applyParams (const juce::ValueTree& t)
{
    for (auto& d : paramTable())
        if (auto* prm = apvts.getParameter (d.id))
        {
            const float v = t.hasProperty (d.id) ? (float) t.getProperty (d.id) : d.def;
            prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (d.min, d.max, v)));
        }
}

int ClpnProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const juce::String ClpnProcessor::getProgramName (int i)
{
    if (juce::isPositiveAndBelow (i, (int) factoryPresets().size()))
        return juce::String (factoryPresets()[(size_t) i].style) + " - " + factoryPresets()[(size_t) i].name;
    return {};
}
void ClpnProcessor::setCurrentProgram (int i) { loadFactoryPreset (i); }

void ClpnProcessor::loadFactoryPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) factoryPresets().size())) return;
    const auto& fp = factoryPresets()[(size_t) index];
    juce::ValueTree t ("SLOT");
    for (auto& d : paramTable()) t.setProperty (d.id, d.def, nullptr);
    for (auto& kv : fp.values) t.setProperty (kv.first, kv.second, nullptr);
    applyParams (t);
    const juce::ScopedLock sl (stateLock);
    currentFactory = index;
    presetName = fp.name;
}

bool ClpnProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = name.removeCharacters ("/\\&:*?\"<>|").trim();
    if (clean.isEmpty()) return false;
    auto dir = GlobalSettings::presetFolder();
    dir.createDirectory();
    auto t = snapshotParams();
    t.setProperty ("name", clean, nullptr);
    auto xml = t.createXml();
    const bool ok = xml != nullptr && xml->writeTo (dir.getChildFile (clean + ".clpnpreset"));
    if (ok) { const juce::ScopedLock sl (stateLock); presetName = clean; }
    return ok;
}

bool ClpnProcessor::loadUserPreset (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("SLOT")) return false;
    applyParams (juce::ValueTree::fromXml (*xml));
    const juce::ScopedLock sl (stateLock);
    presetName = f.getFileNameWithoutExtension();
    return true;
}

bool ClpnProcessor::isPresetFile (const juce::File& f)
{
    if (! f.existsAsFile() || ! f.hasFileExtension ("clpnpreset") || f.getSize() > 1024 * 1024) return false;
    auto xml = juce::XmlDocument::parse (f);
    return xml != nullptr && xml->hasTagName ("SLOT");
}

bool ClpnProcessor::exportPreset (const juce::File& destIn)
{
    auto dest = destIn.hasFileExtension ("clpnpreset") ? destIn : destIn.withFileExtension (kPresetExt);
    auto t = snapshotParams();
    t.setProperty ("name", dest.getFileNameWithoutExtension(), nullptr);
    t.setProperty ("plugin", "CLPN", nullptr);
    auto xml = t.createXml();
    return xml != nullptr && xml->writeTo (dest);
}

int ClpnProcessor::importPresets (const juce::Array<juce::File>& files, juce::StringArray* rejected)
{
    auto dir = GlobalSettings::presetFolder();
    dir.createDirectory();
    int count = 0;
    juce::File last;
    for (auto& f : files)
    {
        if (! isPresetFile (f)) { if (rejected != nullptr) rejected->add (f.getFileName()); continue; }
        auto base = f.getFileNameWithoutExtension().removeCharacters ("/\\&:*?\"<>|").trim();
        if (base.isEmpty()) base = "Imported";
        auto dest = dir.getChildFile (base + kPresetExt);
        if (dest != f)
        {
            for (int n = 2; dest.exists(); ++n) dest = dir.getChildFile (base + " " + juce::String (n) + kPresetExt);
            if (! f.copyFileTo (dest)) { if (rejected != nullptr) rejected->add (f.getFileName()); continue; }
        }
        last = dest; ++count;
    }
    if (count > 0) loadUserPreset (last);
    return count;
}

void ClpnProcessor::switchSlot (int slot)
{
    if (! juce::isPositiveAndBelow (slot, 4)) return;
    const int cur = activeSlot.load();
    if (slot == cur) return;
    juce::ValueTree next;
    {
        const juce::ScopedLock sl (stateLock);
        slots[(size_t) cur] = snapshotParams();
        next = slots[(size_t) slot];
    }
    activeSlot.store (slot);
    if (next.isValid()) applyParams (next);
}

void ClpnProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const juce::ScopedLock sl (stateLock);
    auto state = apvts.copyState();
    juce::ValueTree root ("CLPN");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("uiScale", uiScale.load(), nullptr);
    root.setProperty ("preset", presetName, nullptr);
    root.setProperty ("activeSlot", activeSlot.load(), nullptr);
    root.appendChild (state, nullptr);
    juce::ValueTree sl4 ("SLOTS");
    for (int i = 0; i < 4; ++i)
    {
        auto s = slots[(size_t) i].isValid() ? slots[(size_t) i].createCopy() : juce::ValueTree ("SLOT");
        s.setProperty ("index", i, nullptr);
        sl4.appendChild (s, nullptr);
    }
    root.appendChild (sl4, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void ClpnProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("CLPN")) return;
    const juce::ScopedLock sl (stateLock);
    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    uiScale.store ((float) (double) root.getProperty ("uiScale", -1.0));
    presetName = root.getProperty ("preset", "Default").toString();
    activeSlot.store (juce::jlimit (0, 3, (int) root.getProperty ("activeSlot", 0)));
    auto s4 = root.getChildWithName ("SLOTS");
    for (int i = 0; i < 4; ++i) slots[(size_t) i] = {};
    for (auto c : s4)
    {
        const int i = c.getProperty ("index", -1);
        if (juce::isPositiveAndBelow (i, 4) && c.getNumProperties() > 1) slots[(size_t) i] = c.createCopy();
    }
}

// ---------------------------------------------------------------- gain match

float ClpnProcessor::getGainDiffDb() const
{
    const float i = inMeter.shortTerm.load(), o = outMeter.shortTerm.load();
    if (i < -60.0f || o < -90.0f) return std::numeric_limits<float>::quiet_NaN();
    return o - i;
}

static bool setOutput (juce::AudioProcessorValueTreeState& apvts, float db)
{
    auto* prm = apvts.getParameter ("outputGain");
    if (prm == nullptr) return false;
    prm->beginChangeGesture();
    prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (-24.0f, 24.0f, db)));
    prm->endChangeGesture();
    return true;
}

bool ClpnProcessor::matchToInput()
{
    const float d = getGainDiffDb();
    if (! std::isfinite (d)) return false;
    return setOutput (apvts, apvts.getRawParameterValue ("outputGain")->load() - d);
}

bool ClpnProcessor::matchToTarget (float target)
{
    const float o = outMeter.shortTerm.load();
    if (o < -60.0f) return false;
    return setOutput (apvts, apvts.getRawParameterValue ("outputGain")->load() + (target - o));
}

void ClpnProcessor::resetOutputGain() { setOutput (apvts, 0.0f); }

juce::AudioProcessorEditor* ClpnProcessor::createEditor() { return new ClpnEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ClpnProcessor(); }
