#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Library.h"
#include "Parameters.h"
#include "PresetManager.h"
#include "dsp/Doubler.h"
#include "dsp/Dynamics.h"
#include "dsp/Filters.h"
#include "dsp/NamAmp.h"
#include "dsp/BandShifter.h"
#include "dsp/PitchShifter.h"

namespace ampstack
{

class AmpStackProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    AmpStackProcessor();
    ~AmpStackProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AmpStack"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // includeFiles: store model and IR paths (presets and host state do, factory presets do not).
    std::unique_ptr<juce::XmlElement> createStateXml (bool includeFiles) const;
    // fromPreset: a preset without a model or IR keeps the current one.
    void applyStateXml (const juce::XmlElement& xml, bool fromPreset);

    juce::AudioProcessorValueTreeState& getState() { return apvts; }
    Library& getLibrary() { return *library; }
    PresetManager& getPresets() { return presets; }

    // --- Amp model and cabinet IR -------------------------------------------------------------
    enum class LoadState { empty, loading, ready, failed };
    struct FileStatus
    {
        juce::File file;
        LoadState state = LoadState::empty;
        juce::String message;
    };

    void loadModel (const juce::File& file);
    void loadImpulse (const juce::File& file);
    void clearImpulse();
    FileStatus getModelStatus() const;
    FileStatus getImpulseStatus() const;
    // Fires (asynchronously, on the message thread) whenever model or IR status changes.
    juce::ChangeBroadcaster fileStatusChanged;

    // Takes the current settings as the saved state of the loaded preset.
    void markPresetClean();

    // Blocks until a pending model load has finished; used by tests.
    bool waitForModel (int timeoutMs);

    // --- Metering ------------------------------------------------------------------------------
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    float getGateReduction() const { return gate.reduction.load(); }
    float getCompReduction() const { return comp.reduction.load(); }
    double getCpuLoad() { return loadMeasurer.getLoadAsProportion(); }

    // --- Tuner ---------------------------------------------------------------------------------
    // While the tuner is open the input is copied to a ring buffer; with mute on, nothing is processed
    // and the output is silent.
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    static constexpr int tunerRingSize = 8192;
    // Copies the most recent n input samples (n <= tunerRingSize). Message thread only.
    void readTunerInput (float* dest, int n) const;

    // UI state that is saved with the project but is not automatable.
    int selectedModule = (int) Module::amp;

private:
    void timerCallback() override;
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int n);
    void prepareDsp();
    int computeLatency() const;
    void setModelStatus (const FileStatus& s);
    std::vector<float> snapshotValues() const;

    juce::AudioProcessorValueTreeState apvts;
    juce::SharedResourcePointer<Library> library;
    PresetManager presets;

    struct Params;
    std::unique_ptr<Params> p;

    double sampleRate = 0.0;
    int maxBlock = 0;

    NoiseGate gate;
    Compressor comp;
    BandShifter octaver; // voice 0: octave down, voice 1: octave up
    PitchShifter shifter;
    Equalizer eq;
    Doubler doubler;
    BassVoice bass;
    juce::dsp::Convolution cab;

    juce::SpinLock ampLock;
    std::unique_ptr<NamAmp> amp;
    std::atomic<int> loadGeneration { 0 };

    mutable juce::CriticalSection statusLock;
    FileStatus modelStatus, impulseStatus;
    std::atomic<bool> impulseLoaded { false };

    std::vector<float> tunerRing = std::vector<float> (tunerRingSize, 0.0f);
    std::atomic<int> tunerWrite { 0 };

    std::vector<float> octDownBuf, octUpBuf, bassBuf, rightBuf;
    std::array<bool, numModules> wasOn {};
    juce::SmoothedValue<float> inGain, outGain, ampIn, ampOut, cabGain, guitarGain, bassGain;

    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::vector<float> presetSnapshot;

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withThreadName ("AmpStack loader").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpStackProcessor)
};

} // namespace ampstack
