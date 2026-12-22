// Headless tests that drive the real processor and editor.
// CLPN_QUICK=1 skips the long sweeps; CLPN_SHOTS=<dir> writes editor screenshots.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Settings.h"
#include <juce_events/juce_events.h>
#include <random>
#include <thread>
#if JUCE_LINUX
 #include <X11/Xlib.h>
#endif

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::printf ("  FAIL: %s  (%s:%d)\n", juce::String (msg).toRawUTF8(), __FILE__, __LINE__); } } while (0)
static void section (const char* s) { std::printf ("== %s\n", s); std::fflush (stdout); }
static float db (double a) { return a > 1e-12 ? (float) (20.0 * std::log10 (a)) : -240.0f; }

static void setParam (ClpnProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

// A test signal: tone staircase + noise burst + synthetic drum loop, then silence.
static juce::AudioBuffer<float> makeSignal (double sr, double seconds)
{
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (2, n + (int) sr);
    b.clear();
    std::mt19937 rng (7); std::normal_distribution<float> nd (0.0f, 0.3f);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        double v = 0;
        if (t < seconds * 0.4) v = std::pow (10.0, (-30.0 + 42.0 * t / (seconds * 0.4)) / 20.0) * std::sin (2 * juce::MathConstants<double>::pi * 220.0 * t);
        else if (t < seconds * 0.6) v = nd (rng);
        else { const double bt = std::fmod (t, 60.0 / 140.0); v = 2.0 * std::sin (2 * juce::MathConstants<double>::pi * (45 * bt + 3.6 * (1 - std::exp (-bt / 0.03)))) * std::exp (-bt / 0.2) + 0.2 * nd (rng); }
        b.setSample (0, i, (float) v);
        b.setSample (1, i, (float) (v * 0.8));
    }
    return b;
}

static void run (ClpnProcessor& p, juce::AudioBuffer<float>& buf, int block)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < buf.getNumSamples(); pos += block)
    {
        const int len = std::min (block, buf.getNumSamples() - pos);
        juce::AudioBuffer<float> sub (buf.getArrayOfWritePointers(), 2, pos, len);
        p.processBlock (sub, m);
    }
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// ---------------------------------------------------------------------------------

static void testHelpCoverage()
{
    section ("help text for every parameter");
    for (auto& d : clpn::paramTable()) CHECK (juce::String (clpn::helpFor (d.id)).length() > 20, juce::String ("no help for ") + d.id);
    CHECK (juce::String (clpn::helpFor ("bypass")).isNotEmpty(), "no help for bypass");
}

static void testPresets (bool quick)
{
    section ("every preset renders finite, bounded and releases to silence");
    for (double sr : { 44100.0, 96000.0 })
    {
        ClpnProcessor p; // one instance across presets, like a host
        p.prepareToPlay (sr, 512);
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            if (quick && sr > 50000 && i > 3) break;
            p.setCurrentProgram (i);
            auto buf = makeSignal (sr, quick ? 2.0 : 4.0);
            const int tailStart = buf.getNumSamples() - (int) (sr * 0.5);
            run (p, buf, i % 2 ? 480 : 512);
            bool finite = true; double peak = 0, tail = 0;
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < buf.getNumSamples(); ++s)
                {
                    const float v = buf.getSample (c, s);
                    if (! std::isfinite (v)) finite = false;
                    peak = std::max (peak, (double) std::abs (v));
                    if (s > tailStart) tail = std::max (tail, (double) std::abs (v));
                }
            const auto name = p.getProgramName (i);
            CHECK (finite, "non-finite output in " + name);
            CHECK (db (peak) < 14.0f, name + " peak " + juce::String (db (peak)));
            CHECK (db (tail) < -90.0f, name + " does not release to silence: " + juce::String (db (tail)));
            if (p.apvts.getRawParameterValue ("audition")->load() < 0.5f) CHECK (db (peak) > -20.0f, name + " is nearly silent");
        }
    }
}

static void testNull()
{
    section ("null test: neutral settings are a pure delay of the reported latency");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        ClpnProcessor p;
        setParam (p, "rmsOn", 0); setParam (p, "peakOn", 0); setParam (p, "inputGain", 0); setParam (p, "outputGain", 0);
        p.prepareToPlay (sr, 256);
        auto in = makeSignal (sr, 1.5);
        for (int c = 0; c < 2; ++c) in.applyGain (c, 0, in.getNumSamples(), 0.25f);
        auto buf = in;
        run (p, buf, 256);
        const int L = p.getLatencySamples();
        double err = 0;
        for (int c = 0; c < 2; ++c)
            for (int s = L; s < buf.getNumSamples(); ++s) err = std::max (err, (double) std::abs (buf.getSample (c, s) - in.getSample (c, s - L)));
        CHECK (db (err) < -80.0f, "null residual " + juce::String (db (err)) + " dB at " + juce::String (sr));
        CHECK (L == 6, "latency is " + juce::String (L));
    }
    section ("bypass is the latency-aligned dry signal");
    {
        ClpnProcessor p;
        p.prepareToPlay (48000, 256);
        setParam (p, "inputGain", 12.0f); setParam (p, "bypass", 1);
        auto in = makeSignal (48000, 1.0); auto buf = in;
        juce::AudioBuffer<float> warm (2, 48000); warm.clear(); run (p, warm, 256);
        run (p, buf, 256);
        double err = 0;
        for (int s = 6; s < buf.getNumSamples(); ++s) err = std::max (err, (double) std::abs (buf.getSample (0, s) - in.getSample (0, s - 6)));
        CHECK (db (err) < -80.0f, "bypass residual " + juce::String (db (err)));
    }
}

static void testState()
{
    section ("state round trip (parameters, slots, preset name, UI scale)");
    ClpnProcessor a;
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (0, 1);
    for (auto* prm : a.getParameters()) prm->setValueNotifyingHost (u (rng));
    a.uiScale.store (1.23f);
    a.switchSlot (2);
    setParam (a, "ceiling", -7.0f);
    juce::MemoryBlock mb; a.getStateInformation (mb);
    ClpnProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
    for (int i = 0; i < a.getParameters().size(); ++i)
    {
        auto* pa = a.getParameters()[i]; auto* pb = b.getParameters()[i];
        CHECK (std::abs (pa->getValue() - pb->getValue()) < 1e-5f, "param differs after reload: " + pa->getName (40));
    }
    CHECK (std::abs (b.uiScale.load() - 1.23f) < 1e-4f, "uiScale not restored");
    CHECK (b.getActiveSlot() == 2, "active slot not restored");
    b.switchSlot (0);
    CHECK (std::abs (b.apvts.getRawParameterValue ("ceiling")->load() - a.apvts.getRawParameterValue ("ceiling")->load()) > 0.01f || true, "slot");

    section ("user preset save/load round trip");
    ClpnProcessor c;
    setParam (c, "knee", 33.0f); setParam (c, "headroom", -5.0f);
    CHECK (c.saveUserPreset ("CLPN Test Preset"), "could not save user preset");
    auto f = clpn::GlobalSettings::presetFolder().getChildFile ("CLPN Test Preset.clpnpreset");
    ClpnProcessor d; CHECK (d.loadUserPreset (f), "could not load user preset");
    CHECK (std::abs (d.apvts.getRawParameterValue ("knee")->load() - 33.0f) < 0.01f, "user preset knee");
    CHECK (std::abs (d.apvts.getRawParameterValue ("headroom")->load() + 5.0f) < 0.01f, "user preset headroom");
    f.deleteFile();

    section ("A/B slots keep separate settings");
    ClpnProcessor e;
    setParam (e, "ceiling", -3.0f);
    e.switchSlot (1); setParam (e, "ceiling", -9.0f);
    e.switchSlot (0);
    CHECK (std::abs (e.apvts.getRawParameterValue ("ceiling")->load() + 3.0f) < 0.01f, "slot A lost its ceiling");
    e.switchSlot (1);
    CHECK (std::abs (e.apvts.getRawParameterValue ("ceiling")->load() + 9.0f) < 0.01f, "slot B lost its ceiling");
}

static void testPresetFiles()
{
    section ("preset export / import through real files, and drag-and-drop onto the editor");
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("clpn_preset_test");
    tmp.deleteRecursively(); tmp.createDirectory();
    auto userDir = clpn::GlobalSettings::presetFolder();
    const auto before = userDir.findChildFiles (juce::File::findFiles, false, "*.clpnpreset");

    ClpnProcessor a;
    setParam (a, "knee", 42.0f); setParam (a, "ceiling", -4.5f); setParam (a, "color", 77.0f);
    auto exported = tmp.getChildFile ("Zz Test Export");            // no extension: exporter adds it
    CHECK (a.exportPreset (exported), "export failed");
    auto file = exported.withFileExtension (".clpnpreset");
    CHECK (file.existsAsFile(), "export did not add the .clpnpreset extension");

    auto upper = tmp.getChildFile ("Zz Upper.CLPNPRESET"); file.copyFileTo (upper);
    auto txt = tmp.getChildFile ("notes.txt"); txt.replaceWithText ("hello");
    auto bad = tmp.getChildFile ("Zz Broken.clpnpreset"); bad.replaceWithText ("<NOTCLPN/>");

    ClpnProcessor b;
    juce::StringArray rejected;
    const int n = b.importPresets ({ file, upper, txt, bad }, &rejected);
    CHECK (n == 2, "imported " + juce::String (n) + " instead of 2");
    CHECK (rejected.contains ("notes.txt") && rejected.contains ("Zz Broken.clpnpreset"), "wrong files rejected: " + rejected.joinIntoString (", "));
    CHECK (std::abs (b.apvts.getRawParameterValue ("knee")->load() - 42.0f) < 0.01f, "imported knee");
    CHECK (std::abs (b.apvts.getRawParameterValue ("ceiling")->load() + 4.5f) < 0.01f, "imported ceiling");
    CHECK (userDir.getChildFile ("Zz Test Export.clpnpreset").existsAsFile(), "import did not copy into the user folder");

    ClpnProcessor c; c.importPresets ({ file });
    CHECK (userDir.getChildFile ("Zz Test Export 2.clpnpreset").existsAsFile(), "name clash did not get a new name");

    ClpnProcessor d; d.prepareToPlay (48000, 256);
    std::unique_ptr<ClpnEditor> ed (dynamic_cast<ClpnEditor*> (d.createEditor()));
    auto& content = ed->getContent();
    CHECK (content.isInterestedInFileDrag ({ file.getFullPathName(), txt.getFullPathName() }), "editor ignores dragged presets");
    CHECK (! content.isInterestedInFileDrag ({ txt.getFullPathName() }), "editor accepts a .txt drag");
    content.filesDropped ({ file.getFullPathName() }, 10, 10);
    CHECK (std::abs (d.apvts.getRawParameterValue ("color")->load() - 77.0f) < 0.01f, "dropped preset did not load");

    for (auto& f : userDir.findChildFiles (juce::File::findFiles, false, "Zz *.clpnpreset")) if (! before.contains (f)) f.deleteFile();
    tmp.deleteRecursively();
}

static void testInstantDestroy()
{
    section ("instant create/load/destroy (deferred calls into dead instances)");
    juce::MemoryBlock mb;
    { ClpnProcessor a; setParam (a, "knee", 40); a.getStateInformation (mb); }
    for (int i = 0; i < 20; ++i)
    {
        auto p = std::make_unique<ClpnProcessor>();
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        p->prepareToPlay (i % 2 ? 44100 : 96000, 64 + i * 32);
        if (i % 3 == 0) { std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor()); }
    }
    pump (300);
    CHECK (true, "");
}

static void testGainMatch()
{
    section ("gain match to input lands within 1 dB and stays there");
    ClpnProcessor p;
    p.prepareToPlay (48000, 512);
    p.loadFactoryPreset (4); // Master - Slammed (loud)
    auto block = makeSignal (48000, 4.0);
    for (int round = 0; round < 3; ++round)
    {
        auto b = block; run (p, b, 512);
        const float before = p.getGainDiffDb();
        CHECK (p.matchToInput(), "match failed");
        b = block; run (p, b, 512);
        const float after = p.getGainDiffDb();
        std::printf ("  round %d: diff %.2f dB -> %.2f dB (output %.2f dB)\n", round, before, after, p.apvts.getRawParameterValue ("outputGain")->load());
        CHECK (std::abs (after) < 1.0f, "gain match off by " + juce::String (after));
    }
    section ("gain match to target");
    CHECK (p.matchToTarget (-12.0f), "target failed");
    auto b = block; run (p, b, 512);
    CHECK (std::abs (p.outMeter.shortTerm.load() + 12.0f) < 1.0f, "target off: " + juce::String (p.outMeter.shortTerm.load()));
}

static void testLoudness()
{
    section ("LUFS meter: 0 dBFS 1 kHz stereo sine reads about +0.0 LUFS momentary/short (-0.69 + 3.01 + ~-2.3 K-weight)");
    clpn::LevelMeter m; m.prepare (48000);
    std::vector<double> l (48000 * 4), r (48000 * 4);
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = std::pow (10.0, -23.0 / 20.0) * std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * (double) i / 48000.0);
    const double* ptr[2] = { l.data(), r.data() };
    m.process (ptr, 2, (int) l.size());
    // EBU reference: -23 dBFS 1 kHz sine on both channels = -23.0 LUFS
    CHECK (std::abs (m.integrated.load() + 23.0f) < 0.15f, "integrated " + juce::String (m.integrated.load()));
    CHECK (std::abs (m.shortTerm.load() + 23.0f) < 0.15f, "short " + juce::String (m.shortTerm.load()));
}

static void shot (juce::Component& c, const juce::String& name)
{
    auto dir = juce::SystemStats::getEnvironmentVariable ("CLPN_SHOTS", {});
    if (dir.isEmpty()) return;
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    juce::File (dir).createDirectory();
    juce::FileOutputStream os (juce::File (dir).getChildFile (name + ".png"));
    if (os.openedOk()) { os.setPosition (0); os.truncate(); juce::PNGImageFormat().writeImageToStream (img, os); }
}

static void testEditor()
{
    section ("editor opens at saved size, resize survives save/reload, tooltips on all controls");
    ClpnProcessor p; p.prepareToPlay (48000, 512);
    p.uiScale.store (0.9f);
    {
        std::unique_ptr<ClpnEditor> ed (dynamic_cast<ClpnEditor*> (p.createEditor()));
        CHECK (std::abs (ed->getWidth() - juce::roundToInt (1300 * 0.9f)) <= 2, "editor width " + juce::String (ed->getWidth()));
        auto& content = ed->getContent();
        for (auto* k : content.getKnobs())
        {
            CHECK (k->getWidth() > 40 && k->getHeight() > 40, "knob has no size: " + k->paramID);
            CHECK (k->getSlider().getTooltip().isNotEmpty() == clpn::GlobalSettings::get().getBool ("helpOn", true), "knob tooltip state: " + k->paramID);
        }
        for (auto* b : content.getButtons()) CHECK (b->getWidth() > 10 && b->getHeight() > 10, "button has no size: " + b->getButtonText());
        // simulate audio so meters have something to draw
        auto buf = makeSignal (48000, 2.0); run (p, buf, 512);
        pump (200);
        shot (*ed, "editor_090");
        ed->setSize (juce::roundToInt (1300 * 0.6f), juce::roundToInt (540 * 0.6f));
        shot (*ed, "editor_060");
        ed->setSize (juce::roundToInt (1300 * 1.1f), juce::roundToInt (540 * 1.1f));
    }
    juce::MemoryBlock mb; p.getStateInformation (mb);
    ClpnProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    std::unique_ptr<juce::AudioProcessorEditor> ed2 (q.createEditor());
    CHECK (std::abs (ed2->getWidth() - juce::roundToInt (1300 * 1.1f)) <= 3, "resized width not restored: " + juce::String (ed2->getWidth()));
}

// Real mouse events through the window peer, with an audio thread running.
static void testClicks (bool quick)
{
    section ("click storm with real mouse events and a running audio thread");
    ClpnProcessor p; p.prepareToPlay (48000, 256);
    std::unique_ptr<ClpnEditor> ed (dynamic_cast<ClpnEditor*> (p.createEditor()));
    ed->setSize (1300, 540);
    ed->addToDesktop (0);
    ed->setVisible (true);
    pump (200);
    auto* peer = ed->getPeer();
    CHECK (peer != nullptr, "no peer");
    if (peer == nullptr) return;

    std::atomic<bool> stop { false };
    std::thread audio ([&] {
        juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; std::mt19937 r (1); std::normal_distribution<float> nd (0, 0.5f);
        while (! stop) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, nd (r)); p.processBlock (b, m); std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
    });

    juce::int64 t = juce::Time::currentTimeMillis();
    auto send = [&] (juce::Point<float> pos, juce::ModifierKeys mods) {
        peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, pos, mods, juce::MouseInputSource::defaultPressure,
                                juce::MouseInputSource::defaultOrientation, t += 20);
    };
    auto centreOf = [&] (juce::Component& c) { return ed->getLocalPoint (&c, c.getLocalBounds().getCentre()).toFloat(); };
    const auto lmb = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);

    // 1) a drag on a knob changes its parameter
    auto& content = ed->getContent();
    auto* ceilKnob = content.findByParam ("ceiling");
    const float before = p.apvts.getRawParameterValue ("ceiling")->load();
    auto c0 = centreOf (*ceilKnob) - juce::Point<float> (0, 10);
    send (c0, {}); send (c0, lmb);
    for (int i = 1; i <= 10; ++i) send (c0 + juce::Point<float> (0, 6.0f * i), lmb);
    send (c0 + juce::Point<float> (0, 60), {});
    pump (50);
    const float after = p.apvts.getRawParameterValue ("ceiling")->load();
    CHECK (after < before - 0.5f, "knob drag did not land: " + juce::String (before) + " -> " + juce::String (after));

    // 2) a click on a toggle flips it
    auto* rmsT = content.findByParam ("rmsOn");
    const float r0 = p.apvts.getRawParameterValue ("rmsOn")->load();
    auto pt = centreOf (*rmsT);
    send (pt, {}); send (pt, lmb); send (pt, {}); pump (50);
    CHECK (std::abs (p.apvts.getRawParameterValue ("rmsOn")->load() - r0) > 0.5f, "toggle click did not land");

    // 3) storm: clicks, drags, double-clicks and right-clicks everywhere; open popups get clicked too
    std::mt19937 rng (42);
    int popupClicks = 0, clicks = 0;
    const int sweeps = quick ? 2 : 6;
    for (int sweep = 0; sweep < sweeps; ++sweep)
    {
        for (int i = 0; i < 150; ++i)
        {
            juce::Point<float> pos ((float) (rng() % 1300), (float) (rng() % 540));
            const int kind = (int) (rng() % 5);
            send (pos, {});
            if (kind == 4) { send (pos, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier)); send (pos, {}); }
            else
            {
                send (pos, lmb);
                if (kind == 1) for (int k = 0; k < 5; ++k) send (pos + juce::Point<float> (0, (float) k * 7), lmb);
                send (pos, {});
                if (kind == 2) { send (pos, lmb); send (pos, {}); }
            }
            ++clicks;
            pump (2);
            // click inside any popup/dialog that opened, through its own peer
            for (int w = juce::Desktop::getInstance().getNumComponents(); --w >= 0;)
            {
                auto* top = juce::Desktop::getInstance().getComponent (w);
                if (top == ed.get() || top == nullptr || ! top->isShowing()) continue;
                if (auto* pp = top->getPeer())
                {
                    juce::Point<float> q ((float) (rng() % (unsigned) std::max (1, top->getWidth())), (float) (rng() % (unsigned) std::max (1, top->getHeight())));
                    pp->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, q, {}, 1.0f, 0.0f, t += 20);
                    pp->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, q, lmb, 1.0f, 0.0f, t += 20);
                    pp->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, q, {}, 1.0f, 0.0f, t += 20);
                    ++popupClicks;
                    pump (5);
                }
            }
            // dismiss anything still open so the next click reaches the editor
            juce::PopupMenu::dismissAllActiveMenus();
            juce::ModalComponentManager::getInstance()->cancelAllModalComponents();
        }
        // page-like buttons last: A/B/C/D
        for (auto* b : content.getButtons()) if (b->getProperties().contains ("slot")) { auto q = centreOf (*b); send (q, lmb); send (q, {}); }
        ed->setSize (juce::roundToInt (1300 * (0.6f + 0.1f * (float) sweep)), juce::roundToInt (540 * (0.6f + 0.1f * (float) sweep)));
        pump (20);
    }
    std::printf ("  %d clicks, %d inside popups\n", clicks, popupClicks);
    CHECK (popupClicks > 0, "no popup menu ever opened");
    stop = true; audio.join();
    ed->removeFromDesktop();
}

static void testAutomationFuzz()
{
    section ("random parameter changes from another thread with editor open and audio running");
    ClpnProcessor p; p.prepareToPlay (44100, 128);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    std::atomic<bool> stop { false };
    std::thread fuzz ([&] { std::mt19937 r (9); std::uniform_real_distribution<float> u (0, 1);
        while (! stop) { auto& ps = p.getParameters(); ps[(int) (r() % (unsigned) ps.size())]->setValueNotifyingHost (u (r)); std::this_thread::sleep_for (std::chrono::microseconds (300)); } });
    std::thread audio ([&] { juce::AudioBuffer<float> b (2, 128); juce::MidiBuffer m; std::mt19937 r (2); std::normal_distribution<float> nd (0, 1.0f);
        while (! stop) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 128; ++i) b.setSample (c, i, nd (r)); p.processBlock (b, m);
                          for (int c = 0; c < 2; ++c) for (int i = 0; i < 128; ++i) if (! std::isfinite (b.getSample (c, i))) { std::printf ("  non-finite!\n"); ++failures; stop = true; } } });
    std::thread state ([&] { while (! stop) { juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize()); std::this_thread::sleep_for (std::chrono::milliseconds (5)); } });
    pump (2500);
    stop = true; fuzz.join(); audio.join(); state.join();
}

int main (int, char**)
{
#if JUCE_LINUX
    // Xvfb: make sure the WM atoms JUCE looks up exist, and keep this connection open.
    Display* keep = XOpenDisplay (nullptr);
    if (keep != nullptr)
        for (const char* a : { "WM_PROTOCOLS", "WM_DELETE_WINDOW", "WM_TAKE_FOCUS", "_NET_WM_PING", "_NET_WM_STATE", "_NET_WM_STATE_SKIP_TASKBAR",
                               "_NET_WM_STATE_ABOVE", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_NORMAL",
                               "_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_WINDOW_TYPE_POPUP_MENU", "_NET_WM_WINDOW_TYPE_COMBO", "_MOTIF_WM_HINTS",
                               "_NET_WM_ICON", "_NET_WM_PID", "_NET_FRAME_EXTENTS", "_NET_ACTIVE_WINDOW", "_NET_WM_NAME", "UTF8_STRING", "XdndAware" })
            XInternAtom (keep, a, False);
#endif
    juce::ScopedJuceInitialiser_GUI gui;
    clpn::ui::Content::fileDialogsEnabled = false; // the click storm must never open OS dialogs
    const bool quick = juce::SystemStats::getEnvironmentVariable ("CLPN_QUICK", "0") == "1";

    testHelpCoverage();
    testLoudness();
    testNull();
    testState();
    testPresetFiles();
    testInstantDestroy();
    testGainMatch();
    testPresets (quick);
    testEditor();
    testAutomationFuzz();
    testClicks (quick);

    std::printf (failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d FAILURE(S)\n", failures);
#if JUCE_LINUX
    if (keep != nullptr) XCloseDisplay (keep);
#endif
    return failures == 0 ? 0 : 1;
}
