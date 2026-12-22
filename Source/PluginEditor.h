#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace clpn::ui {

namespace Col
{
    const juce::Colour bg       { 0xff17191b };
    const juce::Colour panel    { 0xff212427 };
    const juce::Colour panelHi  { 0xff2b2f33 };
    const juce::Colour text     { 0xffdadcdc };
    const juce::Colour dim      { 0xff8a9094 };
    const juce::Colour teal     { 0xff43b8a6 };
    const juce::Colour tealDark { 0xff1f5c55 };
    const juce::Colour orange   { 0xffe8843a };
    const juce::Colour red      { 0xffe0483c };
    const juce::Colour blue     { 0xff6fb3e0 };
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

class Knob : public juce::Component
{
public:
    Knob (ClpnProcessor&, const juce::String& id, const juce::String& title);
    void resized() override;
    void paint (juce::Graphics&) override;
    void setDimmed (bool d) { if (d != dimmed) { dimmed = d; setAlpha (d ? 0.38f : 1.0f); } }
    juce::Slider& getSlider() { return slider; }
    const juce::String paramID;
private:
    struct TypeSlider : juce::Slider { void mouseDoubleClick (const juce::MouseEvent&) override { showTextBox(); } void mouseDown (const juce::MouseEvent&) override; float defaultValue = 0; juce::RangedAudioParameter* prm = nullptr; };
    TypeSlider slider;
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    bool dimmed = false;
};

class Toggle : public juce::TextButton
{
public:
    Toggle (ClpnProcessor&, const juce::String& id, const juce::String& text);
    const juce::String paramID;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

struct MeterOptions { int peakType = 1; int levelType = 1; bool luM = true, luS = true, luI = true; };

class MeterStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    MeterStrip (LevelMeter&, const juce::String& prefix);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { meter->resetIntegrated(); }
    void tick();
    void setMeter (LevelMeter& m) { meter = &m; }
    MeterOptions opts;
    const juce::String prefix;
private:
    LevelMeter* meter;
    std::array<float, 2> pk {}, hold {}, lvl {};
    std::array<int, 2> holdAge {};
    float maxPeakDb = -100;
};

class GrMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit GrMeter (std::array<std::atomic<float>, 2>& source) : src (source) {}
    void paint (juce::Graphics&) override;
    void tick();
private:
    std::array<std::atomic<float>, 2>& src;
    std::array<float, 2> v {};
};

class WaveformView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WaveformView (ClpnProcessor& p) : proc (p) { cols.assign (600, {}); }
    void paint (juce::Graphics&) override;
    void tick();
private:
    ClpnProcessor& proc;
    std::vector<ClpnProcessor::WaveColumn> cols;
    int writePos = 0;
};

class GainDiffMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit GainDiffMeter (ClpnProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void tick();
private:
    ClpnProcessor& proc;
    float shown = 0; bool valid = false;
};

// Everything is laid out at a fixed design size and scaled by the editor.
class Content : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    static constexpr int W = 1300, H = 540;
    explicit Content (ClpnProcessor&);
    ~Content() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void setHelp (bool on);
    // FileDragAndDropTarget: drop .clpnpreset files anywhere on the window to import them
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void paintOverChildren (juce::Graphics&) override;
    void importFiles (const juce::Array<juce::File>& files);
    void flash (const juce::String& msg);
    static inline bool fileDialogsEnabled = true; // tests switch OS dialogs off
    std::function<void()> onSizeRequest; // reset-size from the settings menu
    // for tests
    juce::Component* findByParam (const juce::String& id);
    std::vector<Knob*> getKnobs();
    std::vector<juce::Button*> getButtons();

private:
    void timerCallback() override;
    void showSettingsMenu();
    void handleSettings (int result);
    void showPresetMenu();
    void handlePreset (int result);
    void stepPreset (int delta);
    void askSavePreset();
    void chooseImport();
    void chooseExport();
    void importChosen (const juce::FileChooser&);
    void exportChosen (const juce::FileChooser&);
    void applyOptions();
    void refreshUserPresets();

    ClpnProcessor& proc;
    LookAndFeel lnf;
    juce::TextButton logo { "CLPN" }, presetPrev { "<" }, presetNext { ">" }, presetName, helpBtn { "?" };
    std::array<juce::TextButton, 4> slotBtn;
    Toggle bypass;
    Knob inGain, headroom, color, rmsLow, rmsHigh, ceiling, knee, peakLow, peakHigh, mix, outGain;
    Toggle rmsOn, rmsFilters, peakOn, peakFilters, audition;
    MeterStrip inStrip, outStrip;
    GrMeter grRms, grPeak;
    WaveformView wave;
    GainDiffMeter gainDiff;
    juce::TextButton matchIn { "INPUT" }, matchTarget { "TARGET" }, matchReset { "RESET" }, preFader { "PRE FADER" };
    std::unique_ptr<juce::TooltipWindow> tips;
    juce::Array<juce::File> userPresets;
    std::unique_ptr<juce::AlertWindow> saveDialog;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;
    juce::String flashText;
    juce::uint32 flashUntil = 0;
    int presetIndexForStep = 0;
    juce::Rectangle<int> secInput, secRms, secPeak, secOutput;
};

} // namespace clpn::ui

class ClpnEditor : public juce::AudioProcessorEditor
{
public:
    explicit ClpnEditor (ClpnProcessor&);
    ~ClpnEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (clpn::ui::Col::bg); }
    clpn::ui::Content& getContent() { return *content; }
    float getScale() const { return scale; }
private:
    ClpnProcessor& proc;
    std::unique_ptr<clpn::ui::Content> content;
    juce::ComponentBoundsConstrainer constrainer;
    float scale = 1.0f;
    bool initialising = true;
};
