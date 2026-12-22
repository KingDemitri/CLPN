#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ClipperEngine.h"
#include "Meters.h"
#include "Params.h"
#include "Presets.h"
#include <array>
#include <atomic>

class ClpnProcessor : public juce::AudioProcessor
{
public:
    ClpnProcessor();
    ~ClpnProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "CLPN"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.02; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentFactory; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // --- Presets
    void loadFactoryPreset (int index);
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& f);
    // Export the current settings to any file; import copies preset files into the user folder
    // (renaming on a clash) and loads the last good one. Returns how many were imported.
    bool exportPreset (const juce::File& dest);
    int importPresets (const juce::Array<juce::File>& files, juce::StringArray* rejected = nullptr);
    static bool isPresetFile (const juce::File& f);
    static constexpr const char* kPresetExt = ".clpnpreset";
    juce::String getPresetName() const { const juce::ScopedLock sl (stateLock); return presetName; }

    // --- A/B/C/D
    void switchSlot (int slot);
    int getActiveSlot() const { return activeSlot.load(); }

    // --- Gain match (uses measured short-term loudness of input and output)
    float getGainDiffDb() const;              // output minus input, dB (NaN if unknown)
    bool matchToInput();
    bool matchToTarget (float targetLufs);
    void resetOutputGain();

    // --- UI scale (saved in state)
    std::atomic<float> uiScale { -1.0f };

    // --- Metering for the editor
    clpn::LevelMeter inMeter, outMeter, outPreFaderMeter;
    std::array<std::atomic<float>, 2> grRms {}, grPeak {}; // dB, max since last read
    struct WaveColumn { float preRms, prePeak, post; };
    static constexpr int kWaveFifo = 4096;
    juce::AbstractFifo waveFifo { kWaveFifo };
    std::array<WaveColumn, kWaveFifo> waveData {};
    std::atomic<float> ceilingGain { 1.0f };

    juce::AudioProcessorValueTreeState apvts;
    juce::CriticalSection& getStateLock() { return stateLock; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    template <typename T> void processT (juce::AudioBuffer<T>&);
    void readParams (clpn::Params&);
    juce::ValueTree snapshotParams() const;
    void applyParams (const juce::ValueTree&);

    clpn::ClipperEngine engine;
    std::vector<const std::atomic<float>*> raw;
    juce::AudioParameterChoice* bypassParam = nullptr;
    static constexpr int kChunk = 128;
    std::array<std::array<double, kChunk>, 2> work {};
    std::array<std::array<double, kChunk>, 2> outPre {};
    int waveAcc = 0;
    WaveColumn waveCur { 0, 0, 0 };

    mutable juce::CriticalSection stateLock;
    juce::String presetName { "Default" };
    int currentFactory = 0;
    std::array<juce::ValueTree, 4> slots;
    std::atomic<int> activeSlot { 0 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClpnProcessor)
};
