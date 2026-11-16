#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Library.h"
#include "Parameters.h"
#include "PresetManager.h"
#include "dsp/Doubler.h"
#include "dsp/Dynamics.h"
#include "dsp/NamAmp.h"
#include "dsp/BandShifter.h"
#include "dsp/PitchShifter.h"
#include "dsp/SubOctave.h"
#include "dsp/TimeEffects.h"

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

    // The preset files double as host programs, so a host (Reaper's preset menu, TrackFX_SetPreset)
    // can pick a preset by name, model included. The list is read once, when the plugin loads.
    int getNumPrograms() override { return std::max (1, programNames.size()); }
    int getCurrentProgram() override { return std::max (0, programNames.indexOf (presets.getCurrentName())); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override { return programNames[index]; }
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

    // Two NAM slots: the amp and an optional pedal (drive, fuzz, boost capture) in front of it.
    enum Slot { ampSlot = 0, pedalSlot = 1 };
    void loadModel (const juce::File& file) { loadNam (ampSlot, file); }
    void loadPedal (const juce::File& file) { loadNam (pedalSlot, file); }
    void loadNam (int slot, const juce::File& file);
    void clearNam (int slot);
    void loadImpulse (const juce::File& file);
    void clearImpulse();
    FileStatus getModelStatus() const { return getNamStatus (ampSlot); }
    FileStatus getPedalStatus() const { return getNamStatus (pedalSlot); }
    FileStatus getNamStatus (int slot) const;
    FileStatus getImpulseStatus() const;
    // The library-facing view: status and loading by kind of file.
    FileStatus getStatus (Library::Kind kind) const
    {
        return kind == Library::Kind::amp ? getModelStatus() : (kind == Library::Kind::pedal ? getPedalStatus() : getImpulseStatus());
    }
    // A file picked by hand replaces whatever reference the preset had for that slot.
    void loadFile (Library::Kind kind, const juce::File& file)
    {
        {
            const juce::ScopedLock sl (refLock);
            (kind == Library::Kind::amp ? modelRef : (kind == Library::Kind::pedal ? pedalRef : impulseRef)) = {};
        }
        kind == Library::Kind::amp ? loadModel (file) : (kind == Library::Kind::pedal ? loadPedal (file) : loadImpulse (file));
    }
    // Fires (asynchronously, on the message thread) whenever model or IR status changes.
    juce::ChangeBroadcaster fileStatusChanged;

    // Takes the current settings as the saved state of the loaded preset.
    void markPresetClean();
    // What differs from the loaded preset, for the unsaved-changes question: "3 changes: EQ (2), Amp" or
    // empty when nothing changed. A new capture or IR counts as a change of its block.
    juce::String describeUnsavedChanges() const;

    // Blocks until pending model loads have finished; used by tests.
    bool waitForModel (int timeoutMs);

    // --- Metering ------------------------------------------------------------------------------
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    float getLimiterReduction() const { return limiter.reduction.load(); }
    float getDoubleDelayMs (int voice) const { return doubler.liveDelayMs[voice].load(); }
    double getCpuLoad() { return loadMeasurer.getLoadAsProportion(); }
    // Low latency mode (a global setting, not in presets): captures run without their resampler.
    void setLowLatency (bool on);
    bool isLowLatency() const { return lowLatency.load(); }
    // What the latency is made of, one line each, for the header's hover help.
    juce::StringArray describeLatency() const;
    // Rough memory this instance holds: model weights, IR, delay / reverb buffers.
    size_t getMemoryEstimate() const;

    // --- Tuner ---------------------------------------------------------------------------------
    // While the tuner is open the input is copied to a ring buffer; with mute on, nothing is processed
    // and the output is silent.
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    static constexpr int tunerRingSize = 8192;

    // The blocks that are shared modules (shared/modules), for their pages; nullptr for the others.
    EffectModule* getEffectModule (Module m);
    GateModule& getGate() { return gate; }
    CompModule& getComp() { return comp; }
    EqModule& getEq() { return eq; }

    // Copies the most recent n input samples (n <= tunerRingSize). Message thread only.
    void readTunerInput (float* dest, int n) const;

    // UI state that is saved with the project but is not automatable.
    int selectedModule = (int) Module::amp;

private:
    void timerCallback() override;
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int n);
    void prepareDsp();
    int computeLatency() const;
    void setNamStatus (int slot, const FileStatus& s);
    std::vector<float> snapshotValues() const;

    juce::AudioProcessorValueTreeState apvts;
    juce::SharedResourcePointer<Library> library;
    PresetManager presets;

    struct Params;
    std::unique_ptr<Params> p;
    std::atomic<bool> lowLatency { false };

    double sampleRate = 0.0;
    int maxBlock = 0;

    GateModule gate;
    CompModule comp;
    BandShifter octaver; // voice 0: octave down, voice 1: octave up
    SubOctave sub;       // clean monophonic octave down
    PitchShifter shifter;
    EqModule eq;
    Doubler doubler;
    BassVoice bass;
    juce::dsp::Convolution cab;
    StereoDelay delay;
    Reverb reverb;
    Limiter limiter;
    double bpm = 120.0;

    struct NamSlot
    {
        juce::SpinLock lock;
        std::unique_ptr<NamAmp> model;
        std::atomic<int> generation { 0 };
        FileStatus status; // guarded by statusLock
    };
    std::array<NamSlot, 2> slots;

    mutable juce::CriticalSection statusLock;
    FileStatus impulseStatus;
    // Library references ("@Amps/...|keyword") the current files came from, empty for files picked by hand.
    juce::CriticalSection refLock;
    juce::String modelRef, pedalRef, impulseRef;
    std::atomic<bool> impulseLoaded { false };

    std::vector<float> tunerRing = std::vector<float> (tunerRingSize, 0.0f);
    std::atomic<int> tunerWrite { 0 };

    std::vector<float> octDownBuf, octUpBuf, subBuf, bassBuf, rightBuf;
    std::array<bool, numModules> wasOn {};
    bool bassWasOn = false;
    bool octaverRunning = false, subRunning = false;
    juce::SmoothedValue<float> inGain, outGain, pedalIn, pedalOut, ampIn, ampOut, cabGain, guitarGain, bassGain;

    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::vector<float> presetSnapshot;
    juce::StringArray programNames;
    static constexpr const char* noPresetName = "- no preset -";

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withThreadName ("AmpStack loader").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpStackProcessor)
};

} // namespace ampstack
