#include "PluginEditor.h"
#include "Settings.h"

using namespace clpn;
using namespace clpn::ui;

static float dbOf (float a) { return a > 1e-6f ? 20.0f * std::log10 (a) : -120.0f; }

// ============================================================ LookAndFeel

LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Col::bg);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff2e3236));
    setColour (juce::TooltipWindow::textColourId, Col::text);
    setColour (juce::TooltipWindow::outlineColourId, Col::teal);
    setColour (juce::PopupMenu::backgroundColourId, Col::panel);
    setColour (juce::PopupMenu::textColourId, Col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Col::tealDark);
    setColour (juce::TextButton::buttonColourId, Col::panelHi);
    setColour (juce::TextButton::textColourOffId, Col::text);
    setColour (juce::TextButton::textColourOnId, Col::orange);
    setColour (juce::Slider::textBoxTextColourId, Col::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, Col::text);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101214));
    setColour (juce::TextEditor::textColourId, Col::text);
    setColour (juce::TextEditor::highlightColourId, Col::tealDark);
    setColour (juce::AlertWindow::backgroundColourId, Col::panel);
    setColour (juce::AlertWindow::textColourId, Col::text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float size = std::min (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();
    const float rad = size * 0.5f, ang = a0 + pos * (a1 - a0);

    juce::Path track; track.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, a0, a1, true);
    g.setColour (juce::Colour (0xff3a3f44)); g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // value arc from the "zero" point for bipolar ranges
    const auto& rng = s.getNormalisableRange();
    float startPos = 0.0f;
    if (rng.start < 0 && rng.end > 0) startPos = (float) rng.convertTo0to1 (0.0);
    juce::Path val; val.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, a0 + startPos * (a1 - a0), ang, true);
    g.setColour (Col::teal); g.strokePath (val, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    auto body = r.reduced (size * 0.16f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c4146), body.getX(), body.getY(), juce::Colour (0xff1c1f22), body.getRight(), body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (juce::Colour (0xff0e1012)); g.drawEllipse (body, 1.5f);
    const float br = body.getWidth() * 0.5f;
    juce::Line<float> needle (c.getPointOnCircumference (br * 0.25f, ang), c.getPointOnCircumference (br * 0.9f, ang));
    g.setColour (Col::text); g.drawLine (needle, 3.0f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto base = b.getToggleState() ? juce::Colour (0xff4a3020) : Col::panelHi;
    if (b.getProperties().contains ("slot") && b.getToggleState()) base = Col::tealDark;
    if (over) base = base.brighter (0.12f);
    if (down) base = base.darker (0.2f);
    g.setColour (base); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (b.getToggleState() ? Col::orange.withAlpha (0.8f) : juce::Colour (0xff3d4247));
    if (b.getProperties().contains ("slot") && b.getToggleState()) g.setColour (Col::teal);
    g.drawRoundedRectangle (r, 4.0f, 1.2f);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return juce::Font (juce::FontOptions ((float) std::min (17, (int) (h * 0.55f)), juce::Font::bold)); }

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    juce::Colour c = b.getToggleState() ? Col::orange : Col::text;
    if (b.getProperties().contains ("slot")) c = b.getToggleState() ? juce::Colours::white : Col::dim;
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
    g.setColour (c);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3), juce::Justification::centred, 1);
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (juce::Font (juce::FontOptions (16.0f)));
    l->setColour (juce::Label::textColourId, Col::text);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}

// ============================================================ Knob / Toggle

void Knob::TypeSlider::mouseDown (const juce::MouseEvent& e)
{
    if ((e.mods.isAltDown() || e.mods.isCommandDown()) && prm != nullptr)
    {
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture();
        return;
    }
    juce::Slider::mouseDown (e);
}

Knob::Knob (ClpnProcessor& p, const juce::String& id, const juce::String& t) : paramID (id), title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 96, 22);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.prm = p.apvts.getParameter (id);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff15171a));
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
    setHelpText (helpFor (id));
}

void Knob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (20));
}

void Knob::paint (juce::Graphics& g)
{
    g.setColour (Col::dim);
    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    g.drawFittedText (title.toUpperCase(), getLocalBounds().removeFromTop (20), juce::Justification::centred, 1);
}

Toggle::Toggle (ClpnProcessor& p, const juce::String& id, const juce::String& label) : juce::TextButton (label), paramID (id)
{
    setClickingTogglesState (true);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id, *this);
}

// ============================================================ Meters

static float meterY (float db, juce::Rectangle<float> r)
{
    const float t = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 54.0f); // -48 .. +6
    return r.getBottom() - t * r.getHeight();
}

MeterStrip::MeterStrip (LevelMeter& m, const juce::String& p) : prefix (p), meter (&m) {}

void MeterStrip::tick()
{
    for (int c = 0; c < 2; ++c)
    {
        const float v = opts.peakType == 2 ? meter->takeTruePeak (c) : meter->takePeak (c);
        const float db = dbOf (v);
        pk[(size_t) c] = std::max (db, pk[(size_t) c] - 1.5f);
        if (db >= hold[(size_t) c]) { hold[(size_t) c] = db; holdAge[(size_t) c] = 0; }
        else if (++holdAge[(size_t) c] > 45) hold[(size_t) c] = std::max (-100.0f, hold[(size_t) c] - 0.8f);
        maxPeakDb = std::max (maxPeakDb, db);
        lvl[(size_t) c] = opts.levelType == 2 ? meter->momentary.load() : dbOf (meter->getRms (c));
    }
    repaint();
}

void MeterStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Col::panel); g.fillRoundedRectangle (r, 6.0f);
    auto top = r.removeFromTop (30).reduced (6, 4);
    g.setColour (juce::Colour (0xff0f1113)); g.fillRoundedRectangle (top, 3.0f);
    g.setColour (maxPeakDb > 0.0f ? Col::red : Col::text);
    g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    g.drawText (maxPeakDb < -99 ? juce::String ("-inf") : juce::String (maxPeakDb, 1) + " dB", top, juce::Justification::centred);

    auto bottom = r.removeFromBottom (opts.levelType == 2 ? 70.0f : 26.0f).reduced (6, 2);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.setColour (Col::dim);
    if (opts.levelType == 2)
    {
        auto line = [&] (const char* name, float v) { auto row = bottom.removeFromTop (20);
            g.setColour (Col::dim); g.drawText (name, row, juce::Justification::left);
            g.setColour (Col::text); g.drawText (v < -99 ? juce::String ("-inf") : juce::String (v, 1), row, juce::Justification::right); };
        if (opts.luM) line ("M", meter->momentary.load());
        if (opts.luS) line ("S", meter->shortTerm.load());
        if (opts.luI) line ("I", meter->integrated.load());
    }
    else
        g.drawText (opts.peakType == 2 ? "TRUE PEAK" : opts.levelType == 1 ? "RMS" : "PEAK", bottom, juce::Justification::centred);

    auto area = r.reduced (8, 6);
    auto scale = area.removeFromRight (24);
    const int nBars = (opts.peakType > 0 ? 2 : 0) + (opts.levelType > 0 ? 2 : 0);
    if (nBars == 0) return;
    const float bw = (area.getWidth() - (nBars - 1) * 3.0f) / nBars;
    auto bar = [&] (float x, float db, juce::Colour c, float holdDb) {
        juce::Rectangle<float> b (x, area.getY(), bw, area.getHeight());
        g.setColour (juce::Colour (0xff0d0f11)); g.fillRect (b);
        const float y = meterY (db, b);
        g.setColour (c); g.fillRect (b.withTop (y));
        if (db > 0) { g.setColour (Col::red); g.fillRect (b.withTop (meterY (6, b)).withBottom (meterY (0, b)).withTop (y)); }
        if (holdDb > -90) { g.setColour (Col::text); g.fillRect (b.getX(), meterY (holdDb, b) - 1, bw, 2.0f); }
    };
    float x = area.getX();
    for (int c = 0; c < 2; ++c)
    {
        if (opts.peakType > 0) { bar (x, pk[(size_t) c], Col::teal, hold[(size_t) c]); x += bw + 3; }
        if (opts.levelType > 0) { bar (x, lvl[(size_t) c], Col::blue.withAlpha (0.85f), -100); x += bw + 3; }
    }
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    for (float db : { 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f })
    {
        const float y = meterY (db, area);
        g.setColour (Col::dim); g.drawText (juce::String ((int) db), scale.withY (y - 7).withHeight (14), juce::Justification::right);
    }
}

void GrMeter::tick()
{
    for (int c = 0; c < 2; ++c)
    {
        const float x = src[(size_t) c].exchange (0.0f);
        v[(size_t) c] = std::max (x, v[(size_t) c] * 0.85f);
    }
    repaint();
}

void GrMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0d0f11)); g.fillRoundedRectangle (r, 3.0f);
    for (int c = 0; c < 2; ++c)
    {
        auto half = c == 0 ? r.withHeight (r.getHeight() * 0.5f - 1) : r.withTrimmedTop (r.getHeight() * 0.5f + 1);
        const float t = std::sqrt (juce::jlimit (0.0f, 1.0f, v[(size_t) c] / 24.0f));
        g.setColour (Col::orange);
        if (c == 0) g.fillRect (half.withHeight (half.getHeight() * t).reduced (3, 0));
        else g.fillRect (half.withTop (half.getBottom() - half.getHeight() * t).reduced (3, 0));
    }
}

void WaveformView::tick()
{
    int s1, n1, s2, n2;
    const int ready = proc.waveFifo.getNumReady();
    proc.waveFifo.prepareToRead (ready, s1, n1, s2, n2);
    auto push = [this] (const ClpnProcessor::WaveColumn& c) { cols[(size_t) writePos] = c; writePos = (writePos + 1) % (int) cols.size(); };
    for (int i = 0; i < n1; ++i) push (proc.waveData[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) push (proc.waveData[(size_t) (s2 + i)]);
    proc.waveFifo.finishedRead (n1 + n2);
    repaint();
}

void WaveformView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d3a3c), 0, 0, juce::Colour (0xff122223), 0, r.getHeight(), false));
    g.fillRoundedRectangle (r, 6.0f);
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 8;
    auto hOf = [half] (float a) { return half * juce::jlimit (0.0f, 1.0f, (dbOf (a) + 30.0f) / 36.0f); };

    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    for (float db : { 6.0f, 0.0f, -3.0f, -6.0f, -12.0f, -24.0f })
    {
        const float h = half * juce::jlimit (0.0f, 1.0f, (db + 30.0f) / 36.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) (mid - h), r.getX() + 24, r.getRight() - 4);
        g.drawHorizontalLine ((int) (mid + h), r.getX() + 24, r.getRight() - 4);
        g.setColour (Col::dim.withAlpha (0.7f));
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (r.getX() + 2, mid - h - 7, 22, 14), juce::Justification::left);
    }

    const int n = (int) cols.size();
    const float colW = (r.getWidth() - 28) / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const auto& c = cols[(size_t) ((writePos + i) % n)];
        const float x = r.getX() + 26 + i * colW;
        const float hPost = hOf (c.post), hPeak = hOf (c.prePeak), hRms = hOf (c.preRms);
        g.setColour (Col::blue.withAlpha (0.25f));  g.fillRect (x, mid - hRms, colW + 0.5f, hRms - hPeak);
        g.fillRect (x, mid + hPeak, colW + 0.5f, hRms - hPeak);
        g.setColour (Col::orange.withAlpha (0.9f));  g.fillRect (x, mid - hPeak, colW + 0.5f, hPeak - hPost);
        g.fillRect (x, mid + hPost, colW + 0.5f, hPeak - hPost);
        g.setColour (Col::blue.withAlpha (0.85f));    g.fillRect (x, mid - hPost, colW + 0.5f, 2 * hPost);
    }
    const float hc = hOf (proc.ceilingGain.load());
    g.setColour (Col::orange.withAlpha (0.6f));
    g.drawHorizontalLine ((int) (mid - hc), r.getX() + 24, r.getRight() - 4);
    g.drawHorizontalLine ((int) (mid + hc), r.getX() + 24, r.getRight() - 4);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.setFont (juce::Font (juce::FontOptions (30.0f)));
    g.drawText ("C L P N", r.removeFromBottom (44), juce::Justification::centred);
}

void GainDiffMeter::tick()
{
    const float d = proc.getGainDiffDb();
    valid = std::isfinite (d);
    if (valid) shown += 0.25f * (d - shown);
    repaint();
}

void GainDiffMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Col::dim); g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawFittedText ("GAIN\nDIFF.", r.removeFromTop (34).toNearestInt(), juce::Justification::centred, 2);
    auto txt = r.removeFromBottom (22);
    auto bar = r.withSizeKeepingCentre (14, r.getHeight() - 8);
    g.setColour (juce::Colour (0xff0d0f11)); g.fillRect (bar);
    auto yOf = [&] (float db) { return bar.getCentreY() - juce::jlimit (-6.0f, 6.0f, db) / 6.0f * bar.getHeight() * 0.5f; };
    g.setColour (Col::dim);
    for (float db : { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f }) g.drawHorizontalLine ((int) yOf (db), bar.getX() - 6, bar.getX());
    if (valid)
    {
        const float y = yOf (shown), y0 = yOf (0);
        g.setColour (shown > 0 ? Col::orange : Col::teal);
        g.fillRect (bar.getX(), std::min (y, y0), bar.getWidth(), std::max (2.0f, std::abs (y - y0)));
    }
    g.setColour (Col::text); g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.drawText (valid ? (shown >= 0 ? "+" : "") + juce::String (shown, 1) : juce::String ("--"), txt, juce::Justification::centred);
}

// ============================================================ Content

Content::Content (ClpnProcessor& p)
    : proc (p),
      bypass (p, "bypass", "BYPASS"),
      inGain (p, "inputGain", "Gain"), headroom (p, "headroom", "Headroom"), color (p, "color", "Analog Color"),
      rmsLow (p, "rmsLow", "Low Freq"), rmsHigh (p, "rmsHigh", "High Freq"),
      ceiling (p, "ceiling", "Ceiling"), knee (p, "knee", "Soft Knee"), peakLow (p, "peakLow", "Low Freq"), peakHigh (p, "peakHigh", "High Freq"),
      mix (p, "mix", "Dry/Wet"), outGain (p, "outputGain", "Output"),
      rmsOn (p, "rmsOn", "ON"), rmsFilters (p, "rmsFilters", "FILTERS"), peakOn (p, "peakOn", "ON"), peakFilters (p, "peakFilters", "FILTERS"),
      audition (p, "audition", "AUDITION"),
      inStrip (p.inMeter, "in"), outStrip (p.outMeter, "out"),
      grRms (p.grRms), grPeak (p.grPeak), wave (p), gainDiff (p)
{
    setLookAndFeel (&lnf);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &logo, &presetPrev, &presetNext, &presetName, &helpBtn, &bypass,
                              &inGain, &headroom, &color, &rmsLow, &rmsHigh, &ceiling, &knee, &peakLow, &peakHigh, &mix, &outGain,
                              &rmsOn, &rmsFilters, &peakOn, &peakFilters, &audition, &inStrip, &outStrip, &grRms, &grPeak, &wave,
                              &gainDiff, &matchIn, &matchTarget, &matchReset, &preFader })
        addAndMakeVisible (c);
    const char* letters[] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = slotBtn[(size_t) i];
        b.setButtonText (letters[i]); b.getProperties().set ("slot", true);
        b.onClick = [this, i] { proc.switchSlot (i); };
        b.setHelpText (helpFor ("abcd"));
        addAndMakeVisible (b);
    }

    logo.onClick = [this] { showSettingsMenu(); };
    presetName.onClick = [this] { showPresetMenu(); };
    presetPrev.onClick = [this] { stepPreset (-1); };
    presetNext.onClick = [this] { stepPreset (1); };
    helpBtn.setClickingTogglesState (true);
    helpBtn.onClick = [this] { setHelp (helpBtn.getToggleState()); };
    matchIn.onClick = [this] { proc.matchToInput(); };
    matchTarget.onClick = [this] { proc.matchToTarget ((float) GlobalSettings::get().getDouble ("targetLufs", -10.0)); };
    matchReset.onClick = [this] { proc.resetOutputGain(); };
    preFader.setClickingTogglesState (true);
    preFader.setToggleState (GlobalSettings::get().getBool ("preFader", false), juce::dontSendNotification);
    preFader.onClick = [this] { GlobalSettings::get().set ("preFader", preFader.getToggleState()); applyOptions(); };

    // help text on every control
    logo.setHelpText (helpFor ("logo")); presetName.setHelpText (helpFor ("preset")); presetPrev.setHelpText (helpFor ("preset"));
    presetNext.setHelpText (helpFor ("preset")); helpBtn.setHelpText (helpFor ("help")); bypass.setHelpText (helpFor ("bypass"));
    for (auto* t : { &rmsOn, &rmsFilters, &peakOn, &peakFilters, &audition }) t->setHelpText (helpFor (t->paramID));
    matchIn.setHelpText (helpFor ("matchInput")); matchTarget.setHelpText (helpFor ("matchTarget")); matchReset.setHelpText (helpFor ("matchReset"));
    preFader.setHelpText (helpFor ("prefader")); gainDiff.setHelpText (helpFor ("gainDiff")); wave.setHelpText (helpFor ("waveform"));
    grRms.setHelpText (helpFor ("grRms")); grPeak.setHelpText (helpFor ("grPeak"));
    inStrip.setHelpText (helpFor ("inMeter")); outStrip.setHelpText (helpFor ("outMeter"));

    refreshUserPresets();
    applyOptions();
    setHelp (GlobalSettings::get().getBool ("helpOn", true));
    setSize (W, H);
    startTimerHz (30);
}

Content::~Content() { stopTimer(); tips.reset(); setLookAndFeel (nullptr); }

void Content::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    GlobalSettings::get().set ("helpOn", on);
    // Tooltips only appear when a TooltipWindow exists.
    if (on && tips == nullptr) { tips = std::make_unique<juce::TooltipWindow> (this, 450); tips->setLookAndFeel (&lnf); }
    if (! on) tips.reset();
    // juce::Component::setHelpText is not what TooltipWindow reads; mirror into tooltips.
    std::function<void (juce::Component*)> apply = [&] (juce::Component* c) {
        if (auto* tc = dynamic_cast<juce::SettableTooltipClient*> (c)) tc->setTooltip (on ? c->getHelpText() : juce::String());
        for (auto* ch : c->getChildren()) apply (ch);
    };
    for (auto* c : getChildren()) apply (c);
    for (auto* k : getKnobs()) k->getSlider().setTooltip (on ? k->getHelpText() : juce::String());
}

void Content::applyOptions()
{
    auto& s = GlobalSettings::get();
    for (auto* m : { &inStrip, &outStrip })
    {
        const juce::String px = m->prefix + ".";
        m->opts.peakType = s.getInt (px + "peak", 1);
        m->opts.levelType = s.getInt (px + "level", 1);
        m->opts.luM = s.getBool (px + "luM", true); m->opts.luS = s.getBool (px + "luS", true); m->opts.luI = s.getBool (px + "luI", true);
    }
    outStrip.setMeter (preFader.getToggleState() ? proc.outPreFaderMeter : proc.outMeter);
    const bool abcd = s.getBool ("showABCD", true), gd = s.getBool ("showGainDiff", true);
    for (auto& b : slotBtn) b.setVisible (abcd);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &gainDiff, &matchIn, &matchTarget, &matchReset, &bypass }) c->setVisible (gd);
    const bool valueTips = s.getBool ("valueTips", true);
    for (auto* k : getKnobs()) k->getSlider().setPopupDisplayEnabled (valueTips, false, this);
}

std::vector<Knob*> Content::getKnobs() { return { &inGain, &headroom, &color, &rmsLow, &rmsHigh, &ceiling, &knee, &peakLow, &peakHigh, &mix, &outGain }; }
std::vector<juce::Button*> Content::getButtons()
{
    return { &rmsOn, &rmsFilters, &peakOn, &peakFilters, &audition, &bypass, &helpBtn, &matchIn, &matchTarget, &matchReset, &preFader,
             &slotBtn[0], &slotBtn[1], &slotBtn[2], &slotBtn[3], &presetPrev, &presetNext };
}

juce::Component* Content::findByParam (const juce::String& id)
{
    for (auto* k : getKnobs()) if (k->paramID == id) return &k->getSlider();
    for (auto* t : { &rmsOn, &rmsFilters, &peakOn, &peakFilters, &audition, &bypass }) if (t->paramID == id) return t;
    return nullptr;
}

void Content::paint (juce::Graphics& g)
{
    g.fillAll (Col::bg);
    g.setColour (Col::panel);
    g.fillRect (0, 0, W, 50);
    auto section = [&] (juce::Rectangle<int> r, const char* name) {
        g.setColour (Col::panel); g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (Col::teal); g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::italic)));
        g.drawText (name, r.reduced (12, 6).removeFromTop (26), juce::Justification::left);
    };
    section (secInput, "INPUT"); section (secOutput, "OUTPUT"); section (secRms, "RMS"); section (secPeak, "PEAK");
    g.setColour (Col::dim); g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawText ("RMS", grRms.getBounds().translated (0, grRms.getHeight() + 4).withHeight (16).expanded (8, 0), juce::Justification::centred);
    g.drawText ("PEAK", grPeak.getBounds().translated (0, grPeak.getHeight() + 4).withHeight (16).expanded (10, 0), juce::Justification::centred);
    g.drawText ("GAIN MATCH", matchIn.getBounds().translated (0, -22).withHeight (18).expanded (10, 0), juce::Justification::centred);
}

void Content::resized()
{
    // top bar
    logo.setBounds (12, 8, 96, 34);
    presetPrev.setBounds (124, 8, 34, 34);
    presetName.setBounds (162, 8, 330, 34);
    presetNext.setBounds (496, 8, 34, 34);
    for (int i = 0; i < 4; ++i) slotBtn[(size_t) i].setBounds (560 + i * 42, 8, 38, 34);
    helpBtn.setBounds (W - 56, 8, 44, 34);
    bypass.setBounds (1124, 62, 64, 30);

    const int top = 60, bottom = H - 10;
    inStrip.setBounds (10, top, 102, bottom - top);
    grRms.setBounds (122, top + 4, 20, bottom - top - 28);
    wave.setBounds (148, top, 432, bottom - top);
    grPeak.setBounds (586, top + 4, 20, bottom - top - 28);

    // controls
    const int cx = 624, cw = 486;
    secInput  = { cx, top, 150, 156 };
    secOutput = { cx + 158, top, cw - 158, 156 };
    secRms    = { cx, top + 164, cw, 154 };
    secPeak   = { cx, top + 326, cw, bottom - (top + 326) };
    const int kw = 96, kh = 112;
    inGain.setBounds (secInput.getX() + 27, secInput.getY() + 34, kw, kh);
    mix.setBounds (secOutput.getX() + 40, secOutput.getY() + 34, kw, kh);
    outGain.setBounds (secOutput.getX() + 180, secOutput.getY() + 34, kw, kh);

    auto toggles = [] (juce::Rectangle<int> sec, std::initializer_list<juce::Button*> bs) {
        int y = sec.getY() + 40;
        for (auto* b : bs) { b->setBounds (sec.getX() + 12, y, 84, 28); y += 34; }
    };
    toggles (secRms, { &rmsOn, &rmsFilters });
    toggles (secPeak, { &peakOn, &peakFilters, &audition });
    auto row = [kw, kh] (juce::Rectangle<int> sec, std::initializer_list<Knob*> ks) {
        int x = sec.getX() + 104;
        for (auto* k : ks) { k->setBounds (x, sec.getY() + 26, kw, kh); x += kw; }
    };
    row (secRms, { &headroom, &color, &rmsLow, &rmsHigh });
    row (secPeak, { &ceiling, &knee, &peakLow, &peakHigh });

    // gain match + output meter
    gainDiff.setBounds (1124, top + 40, 64, 250);
    matchIn.setBounds (1120, top + 318, 72, 30);
    matchTarget.setBounds (1120, top + 352, 72, 30);
    matchReset.setBounds (1120, top + 386, 72, 30);
    preFader.setBounds (1120, bottom - 44, 72, 40);
    outStrip.setBounds (1198, top, 94, bottom - top);
}

void Content::timerCallback()
{
    inStrip.tick(); outStrip.tick(); grRms.tick(); grPeak.tick(); wave.tick(); gainDiff.tick();
    const int active = proc.getActiveSlot();
    for (int i = 0; i < 4; ++i) slotBtn[(size_t) i].setToggleState (i == active, juce::dontSendNotification);
    const bool flashing = flashText.isNotEmpty() && juce::Time::getMillisecondCounter() < flashUntil;
    const auto pn = flashing ? flashText : proc.getPresetName();
    if (presetName.getButtonText() != pn) presetName.setButtonText (pn);
    auto on = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load() > 0.5f; };
    const bool rf = on ("rmsFilters"), pf = on ("peakFilters"), ro = on ("rmsOn"), po = on ("peakOn");
    rmsLow.setDimmed (! rf || ! ro); rmsHigh.setDimmed (! rf || ! ro);
    headroom.setDimmed (! ro); color.setDimmed (! ro);
    peakLow.setDimmed (! pf || ! po); peakHigh.setDimmed (! pf || ! po);
    ceiling.setDimmed (! po); knee.setDimmed (! po);
}

// ------------------------------------------------------------ menus

void Content::showSettingsMenu()
{
    auto& s = GlobalSettings::get();
    juce::PopupMenu m;
    for (int which = 0; which < 2; ++which)
    {
        const juce::String px = which == 0 ? "in." : "out.";
        const int base = which == 0 ? 100 : 200;
        juce::PopupMenu sub, pk, lv, lu;
        const int pt = s.getInt (px + "peak", 1), lt = s.getInt (px + "level", 1);
        pk.addItem (base + 1, "Off", true, pt == 0); pk.addItem (base + 2, "Peak", true, pt == 1); pk.addItem (base + 3, "True Peak", true, pt == 2);
        lv.addItem (base + 11, "Off", true, lt == 0); lv.addItem (base + 12, "RMS", true, lt == 1); lv.addItem (base + 13, "LUFS", true, lt == 2);
        lu.addItem (base + 21, "Momentary", lt == 2, s.getBool (px + "luM", true));
        lu.addItem (base + 22, "Short", lt == 2, s.getBool (px + "luS", true));
        lu.addItem (base + 23, "Integrated", lt == 2, s.getBool (px + "luI", true));
        sub.addSubMenu ("Peak meter", pk); sub.addSubMenu ("Level meter", lv); sub.addSubMenu ("LU types", lu);
        m.addSubMenu (which == 0 ? "Input meter" : "Output meter", sub);
    }
    m.addSeparator();
    m.addItem (301, "Show A/B/C/D buttons", true, s.getBool ("showABCD", true));
    m.addItem (302, "Show Gain Difference, Gain Match and Bypass", true, s.getBool ("showGainDiff", true));
    juce::PopupMenu tgt;
    const double cur = s.getDouble ("targetLufs", -10.0);
    const double targets[] = { -6, -7, -8, -9, -10, -11, -12, -14, -16, -18, -23 };
    for (int i = 0; i < 11; ++i) tgt.addItem (401 + i, juce::String ((int) targets[i]) + " LUFS", true, std::abs (cur - targets[i]) < 0.01);
    m.addSubMenu ("Gain Match target", tgt);
    m.addSeparator();
    m.addItem (501, "Show value while turning a knob", true, s.getBool ("valueTips", true));
    m.addItem (502, "Help tips on hover", true, tips != nullptr);
    m.addSeparator();
    m.addItem (601, "Save current size as default");
    m.addItem (602, "Reset size to default");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&logo),
                     [sp = juce::Component::SafePointer<Content> (this)] (int r) { if (sp != nullptr) sp->handleSettings (r); });
}

void Content::handleSettings (int r)
{
    if (r == 0) return;
    auto& s = GlobalSettings::get();
    const double targets[] = { -6, -7, -8, -9, -10, -11, -12, -14, -16, -18, -23 };
    if (r >= 100 && r < 300)
    {
        const juce::String px = r < 200 ? "in." : "out.";
        const int k = r % 100;
        if (k >= 1 && k <= 3) s.set (px + "peak", k - 1);
        else if (k >= 11 && k <= 13) s.set (px + "level", k - 11);
        else if (k == 21) s.set (px + "luM", ! s.getBool (px + "luM", true));
        else if (k == 22) s.set (px + "luS", ! s.getBool (px + "luS", true));
        else if (k == 23) s.set (px + "luI", ! s.getBool (px + "luI", true));
    }
    else if (r == 301) s.set ("showABCD", ! s.getBool ("showABCD", true));
    else if (r == 302) s.set ("showGainDiff", ! s.getBool ("showGainDiff", true));
    else if (r >= 401 && r <= 411) s.set ("targetLufs", targets[r - 401]);
    else if (r == 501) s.set ("valueTips", ! s.getBool ("valueTips", true));
    else if (r == 502) setHelp (tips == nullptr);
    else if (r == 601) { if (auto* ed = findParentComponentOfClass<ClpnEditor>()) s.set ("defaultScale", ed->getScale()); }
    else if (r == 602) { s.set ("defaultScale", 0.85); if (onSizeRequest) onSizeRequest(); }
    applyOptions();
    repaint();
}

void Content::refreshUserPresets()
{
    userPresets.clear();
    auto dir = GlobalSettings::presetFolder();
    if (dir.isDirectory())
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.clpnpreset")) userPresets.add (f);
    struct Cmp { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } } cmp;
    userPresets.sort (cmp);
}

void Content::showPresetMenu()
{
    refreshUserPresets();
    juce::PopupMenu m;
    const auto& fp = factoryPresets();
    juce::StringArray styles;
    for (auto& p : fp) styles.addIfNotAlreadyThere (p.style);
    const auto cur = proc.getPresetName();
    for (auto& st : styles)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < (int) fp.size(); ++i)
            if (st == fp[(size_t) i].style) sub.addItem (1000 + i, fp[(size_t) i].name, true, cur == fp[(size_t) i].name);
        m.addSubMenu (st, sub);
    }
    juce::PopupMenu user;
    for (int i = 0; i < userPresets.size(); ++i) user.addItem (2000 + i, userPresets[i].getFileNameWithoutExtension(), true, cur == userPresets[i].getFileNameWithoutExtension());
    if (userPresets.isEmpty()) user.addItem (-1, "(none saved yet)", false);
    m.addSubMenu ("User", user);
    m.addSeparator();
    m.addItem (3001, "Save preset...");
    m.addItem (3002, "Import presets...");
    m.addItem (3003, "Export current preset...");
    m.addItem (3004, "Show presets folder");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetName),
                     [sp = juce::Component::SafePointer<Content> (this)] (int r) { if (sp != nullptr) sp->handlePreset (r); });
}

void Content::handlePreset (int r)
{
    if (r >= 1000 && r < 2000) { proc.loadFactoryPreset (r - 1000); presetIndexForStep = r - 1000; }
    else if (r >= 2000 && r < 3000 && r - 2000 < userPresets.size()) { proc.loadUserPreset (userPresets[r - 2000]); presetIndexForStep = (int) factoryPresets().size() + r - 2000; }
    else if (r == 3001) askSavePreset();
    else if (r == 3002) chooseImport();
    else if (r == 3003) chooseExport();
    else if (r == 3004 && fileDialogsEnabled) { auto d = GlobalSettings::presetFolder(); d.createDirectory(); d.revealToUser(); }
}

void Content::chooseImport()
{
    if (! fileDialogsEnabled) return;
    chooser = std::make_unique<juce::FileChooser> ("Import CLPN presets", juce::File::getSpecialLocation (juce::File::userDesktopDirectory), "*.clpnpreset");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [sp = juce::Component::SafePointer<Content> (this)] (const juce::FileChooser& fc) { if (sp != nullptr) sp->importChosen (fc); });
}

void Content::importChosen (const juce::FileChooser& fc) { importFiles (fc.getResults()); }

void Content::chooseExport()
{
    if (! fileDialogsEnabled) return;
    auto start = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (proc.getPresetName() + ".clpnpreset");
    chooser = std::make_unique<juce::FileChooser> ("Export CLPN preset", start, "*.clpnpreset");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [sp = juce::Component::SafePointer<Content> (this)] (const juce::FileChooser& fc) { if (sp != nullptr) sp->exportChosen (fc); });
}

void Content::exportChosen (const juce::FileChooser& fc)
{
    const auto f = fc.getResult();
    if (f == juce::File()) return;
    flash (proc.exportPreset (f) ? "Exported " + f.withFileExtension (".clpnpreset").getFileName() : juce::String ("Could not write ") + f.getFileName());
}

void Content::importFiles (const juce::Array<juce::File>& files)
{
    if (files.isEmpty()) return;
    juce::StringArray rejected;
    const int n = proc.importPresets (files, &rejected);
    refreshUserPresets();
    juce::String msg;
    if (n > 0) msg = n == 1 ? "Imported " + proc.getPresetName() : "Imported " + juce::String (n) + " presets";
    if (rejected.size() > 0) msg += (msg.isEmpty() ? "" : " - ") + juce::String ("not a CLPN preset: ") + rejected.joinIntoString (", ");
    flash (msg);
}

bool Content::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("clpnpreset")) return true;
    return false;
}

void Content::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false; repaint();
    juce::Array<juce::File> fs;
    for (auto& f : files) fs.add (juce::File (f));
    importFiles (fs);
}

void Content::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover) return;
    g.setColour (Col::teal.withAlpha (0.18f)); g.fillRect (getLocalBounds());
    g.setColour (Col::teal); g.drawRect (getLocalBounds(), 4);
    g.setFont (juce::Font (juce::FontOptions (28.0f, juce::Font::bold)));
    g.drawText ("Drop to import presets", getLocalBounds(), juce::Justification::centred);
}

void Content::flash (const juce::String& msg)
{
    flashText = msg;
    flashUntil = juce::Time::getMillisecondCounter() + 3000;
}

void Content::stepPreset (int delta)
{
    refreshUserPresets();
    const int nf = (int) factoryPresets().size(), total = nf + userPresets.size();
    presetIndexForStep = ((presetIndexForStep + delta) % total + total) % total;
    if (presetIndexForStep < nf) proc.loadFactoryPreset (presetIndexForStep);
    else proc.loadUserPreset (userPresets[presetIndexForStep - nf]);
}

void Content::askSavePreset()
{
    saveDialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name for this preset:", juce::MessageBoxIconType::NoIcon, this);
    saveDialog->setLookAndFeel (&lnf);
    saveDialog->addTextEditor ("name", proc.getPresetName());
    saveDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([sp = juce::Component::SafePointer<Content> (this)] (int r) {
        if (sp == nullptr || sp->saveDialog == nullptr) return;
        if (r == 1) sp->proc.saveUserPreset (sp->saveDialog->getTextEditorContents ("name"));
        sp->saveDialog.reset();
    }), false);
}

// ============================================================ Editor

ClpnEditor::ClpnEditor (ClpnProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    using C = clpn::ui::Content;
    // Read the saved scale before anything can resize us.
    float s = proc.uiScale.load();
    if (! (s > 0.3f && s < 3.0f)) s = (float) GlobalSettings::get().getDouble ("defaultScale", 0.85);
    scale = juce::jlimit (0.55f, 2.0f, s);

    content = std::make_unique<C> (p);
    addAndMakeVisible (*content);
    content->onSizeRequest = [this] {
        const float ns = (float) GlobalSettings::get().getDouble ("defaultScale", 0.85);
        setSize (juce::roundToInt (C::W * ns), juce::roundToInt (C::H * ns));
    };

    constrainer.setFixedAspectRatio ((double) C::W / C::H);
    constrainer.setSizeLimits (juce::roundToInt (C::W * 0.55f), juce::roundToInt (C::H * 0.55f), C::W * 2, C::H * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize (juce::roundToInt (C::W * scale), juce::roundToInt (C::H * scale));
    initialising = false;
    resized();
}

ClpnEditor::~ClpnEditor() { content.reset(); }

void ClpnEditor::resized()
{
    using C = clpn::ui::Content;
    if (content == nullptr) return;
    const float s = (float) getWidth() / (float) C::W;
    content->setBounds (0, 0, C::W, C::H);
    content->setTransform (juce::AffineTransform::scale (s));
    if (! initialising) { scale = s; proc.uiScale.store (s); }
}
