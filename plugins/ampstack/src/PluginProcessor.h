#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Library.h"
#include "Parameters.h"
#include "PresetManager.h"
#include "dsp/CabVoicing.h"
#include "shared/modules/doubler/DoublerDsp.h"
#include "shared/core/Limiter.h"
#include "dsp/NamAmp.h"
#include "shared/modules/pitch/PitchShifter.h"
#include "shared/modules/reverb/SpaceReverb.h"
#include "shared/modules/delay/DelayDsp.h"
#include "shared/modules/reverb/ReverbDsp.h"

namespace ampstack
{

// What the Cab page shows about an IR: its length, rate and frequency response.
struct ImpulseInfo
{
    double sampleRate = 0.0;
    int length = 0, channels = 0;
    // Magnitude in dB (0 dB = the loudest point, floor -60) at responsePoints log-spaced frequencies from
    // 20 Hz to 20 kHz, smoothed over a sixth of an octave. Empty when the file could not be read.
    std::vector<float> responseDb;
    static constexpr int responsePoints = 160;
    static float frequencyAt (int point) { return 20.0f * std::pow (1000.0f, (float) point / (float) (responsePoints - 1)); }
    double lengthMs() const { return sampleRate > 0.0 ? 1000.0 * length / sampleRate : 0.0; }
    // Reads the file (first channel) and measures it. Not for the audio thread.
    static ImpulseInfo analyse (const juce::File& file);
};

class AmpStackProcessor : public juce::AudioProcessor,
                          private juce::Timer,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::AsyncUpdater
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
    // A preset with chain="1" changes only the chain: amp, pedal, cab and levels stay (isRigParameter).
    void applyStateXml (const juce::XmlElement& xml, bool fromPreset);
    static bool isRigParameter (const juce::String& paramId);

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

    // NAM slots: the amp and the pedalboard in front of it, numPedals captures (boost, drive, fuzz) in series.
    // Pedal i (0-based) plays in slot pedalSlot + i.
    enum Slot { ampSlot = 0, pedalSlot = 1 };
    static constexpr int numNamSlots = 1 + numPedals;
    void loadModel (const juce::File& file) { loadNam (ampSlot, file); }
    // Into the selected pedal, or the given one.
    void loadPedal (const juce::File& file) { loadPedal (getSelectedPedal(), file); }
    void loadPedal (int pedal, const juce::File& file) { loadNam (pedalSlot + pedal, file); }
    void loadNam (int slot, const juce::File& file);
    void clearNam (int slot);
    void loadImpulse (const juce::File& file);
    void clearImpulse();
    FileStatus getModelStatus() const { return getNamStatus (ampSlot); }
    FileStatus getPedalStatus() const { return getPedalStatus (getSelectedPedal()); }
    FileStatus getPedalStatus (int pedal) const { return getNamStatus (pedalSlot + pedal); }
    // The pedal the library and the Browse / arrow buttons load into (saved with the project, not in presets).
    int getSelectedPedal() const { return selectedPedal.load(); }
    void setSelectedPedal (int pedal);
    // Takes the capture out of a pedal (and the preset reference it came from).
    void clearPedal (int pedal);
    // The state attribute of a pedal's capture: "pedal" (slot 1, as before the board), "pedal2", "pedal3".
    static juce::String pedalAttribute (int pedal) { return pedal == 0 ? juce::String ("pedal") : "pedal" + juce::String (pedal + 1); }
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
            (kind == Library::Kind::amp ? modelRef : (kind == Library::Kind::pedal ? pedalRefs[(size_t) getSelectedPedal()] : impulseRef)) = {};
        }
        if (kind == Library::Kind::amp)
            followRig (file);
        kind == Library::Kind::amp ? loadModel (file) : (kind == Library::Kind::pedal ? loadPedal (file) : loadImpulse (file));
    }
    // A full-rig capture (amp + cabinet in one file, Library::isFullRig) picked by hand switches the CAB block off,
    // so the cabinet is not applied twice; an amp-head capture after it switches CAB back on, unless you touched
    // it in between. Presets and projects keep their own CAB setting.
    void followRig (const juce::File& capture);
    // Whether the playing amp capture is a full rig.
    bool isAmpFullRig() const { return Library::isFullRig (getModelStatus().file); }
    // Fires (asynchronously, on the message thread) whenever model or IR status changes.
    juce::ChangeBroadcaster fileStatusChanged;

    // Takes the current settings as the saved state of the loaded preset.
    void markPresetClean();
    // What differs from the loaded preset, for the unsaved-changes question: "3 changes: EQ (2), Amp" or
    // empty when nothing changed. A new capture or IR counts as a change of its block.
    juce::String describeUnsavedChanges() const;

    // Blocks until pending model loads have finished; used by tests.
    bool waitForModel (int timeoutMs);

    // --- Gain steps through a capture pack ---------------------------------------------------------
    // The pack of the loaded amp capture (empty when it is not in one). The amp_step parameter picks the
    // capture; a new one is loaded off the audio thread and crossfaded in (ampFadeSeconds), with the
    // neighbouring steps preloaded. The model reference in presets stays the file that plays.
    Library::Pack getAmpPack() const;
    static constexpr double ampFadeSeconds = 0.04;
    // What the audio thread plays right now (the newer model once a crossfade has finished), and whether
    // two models are running.
    juce::File getPlayingModelFile() const;
    bool isAmpCrossfading() const;
    // Steps preloaded and waiting (for tests).
    int getPreloadedCount() const;

    // What the playing amp capture says about itself, for the Amp page.
    struct CaptureInfo
    {
        bool loaded = false;
        double trainedRate = 0.0, runRate = 0.0;
        double loudnessDb = std::numeric_limits<double>::quiet_NaN();  // NaN: not in the file
        double inputLevelDbu = std::numeric_limits<double>::quiet_NaN(); // dBu at 0 dBFS, NaN: not calibrated
        float normalisationDb = 0.0f; // what Normalise level applies
    };
    CaptureInfo getAmpInfo() const;
    // The loaded IR's length, rate and response (filled on the loader thread shortly after loadImpulse).
    ImpulseInfo getImpulseInfo() const;
    // The Cab page's Mic, Distance and Resonance as they stand.
    CabVoicing::Settings getCabVoicing() const;

    // --- Reverb spaces (Real space mode) --------------------------------------------------------------
    // The Reverb module (shared/modules/reverb) holds the space; these forward to it. Presets store it as a library
    // reference ("@Spaces/<folder>|<file>") whenever it lies in the Spaces folder.
    void loadSpace (const juce::File& file);
    // A space by library reference ("@Spaces/<folder>|<file>") or path, as presets store it; a reference whose
    // download is missing leaves a message and is kept for saving. getSpaceReference: the playing one, likewise.
    void loadSpaceReference (const juce::String& ref);
    juce::String getSpaceReference() const;
    void clearSpace();
    FileStatus getSpaceStatus() const;
    // The space as it plays now: envelope for the picture, length and decay times (empty before one is loaded).
    SpaceReverb::Shaped getSpaceShape() const;
    // Blocks until the space is read and shaped and the convolution runs it; used by tests.
    bool waitForSpace (int timeoutMs);

    // --- Metering ------------------------------------------------------------------------------
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    // Peak going into the amp capture (after Input), for the Amp page's level meter.
    std::atomic<float> ampInputPeak { 0.0f };
    float getLimiterReduction() const { return limiter.reduction.load(); }
    float getDoubleDelayMs (int voice) const { return doubler.getDoubleDelayMs (voice); }
    double getCpuLoad() { return loadMeasurer.getLoadAsProportion(); }
    // Low latency mode (a global setting, not in presets): captures run without their resampler and
    // Pitch uses its fast shifter.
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
    PitchModule& getPitch() { return pitch; }
    ReverbModule& getReverb() { return reverb; }

    // Copies the most recent n input samples (n <= tunerRingSize). Message thread only.
    void readTunerInput (float* dest, int n) const;

    // UI state that is saved with the project but is not automatable.
    int selectedModule = (int) Module::amp;

private:
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float value) override;
    void handleAsyncUpdate() override { applyAmpStep(); }
    // Loads the capture the step parameter points at (message thread).
    void applyAmpStep();
    // Finds the pack of a newly loaded amp capture and sets the step parameter to its place.
    void syncAmpStep (const juce::File& file);
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int n);
    void prepareDsp();
    bool slotPlays (int slot) const;
    int computeLatency() const;
    void setNamStatus (int slot, const FileStatus& s);
    std::vector<float> snapshotValues() const;

    juce::AudioProcessorValueTreeState apvts;
    juce::SharedResourcePointer<Library> library;
    PresetManager presets;

    struct Params;
    std::unique_ptr<Params> p;
    std::atomic<bool> lowLatency { false };
    bool cabSwitchedOffForRig = false; // CAB was turned off by followRig, not by hand

    double sampleRate = 0.0;
    int maxBlock = 0;

    GateModule gate;
    CompModule comp;
    PitchModule pitch;
    CabVoicing cabVoicing;
    bool voicingRunning = false;
    EqModule eq;
    DoublerModule doubler;
    juce::dsp::Convolution cab;
    DelayModule delay;
    ReverbModule reverb;
    Limiter limiter;
    double bpm = 120.0;

    struct NamSlot
    {
        juce::SpinLock lock;
        std::unique_ptr<NamAmp> model;
        // Amp only: the next model while it fades in. Once fadeDone, the audio thread plays only incoming; a
        // non-audio thread then moves it to model and frees the old one (finishCrossfade).
        std::unique_ptr<NamAmp> incoming;
        int fadePos = 0;
        std::atomic<bool> hasIncoming { false }, fadeDone { false };
        std::atomic<int> generation { 0 };
        FileStatus status; // guarded by statusLock
    };
    std::array<NamSlot, numNamSlots> slots;
    // The model the audio thread plays (caller holds the slot lock).
    static NamAmp* playingModel (NamSlot& s) { return s.incoming != nullptr && s.fadeDone.load() ? s.incoming.get() : s.model.get(); }
    // Ends a finished (or, with force, a stalled) crossfade; the old model is freed here, never on the audio thread.
    static void finishCrossfade (NamSlot& s, bool force);
    void processAmp (float* x, int n);
    std::unique_ptr<NamAmp> takePreloaded (const juce::File& file, double rate, int block, bool resample);
    void preloadSteps (const juce::Array<juce::File>& files, double rate, int block, bool resample, int generation);

    // Amp pack (message thread writes, the UI reads) and the steps loaded ahead on the loader thread.
    mutable juce::CriticalSection packLock;
    Library::Pack ampPack;
    std::atomic<bool> applyingState { false }, syncingStep { false };
    // When the audio thread last ran the amp (Time::getMillisecondCounter); a new capture crossfades only then.
    std::atomic<juce::uint32> ampPlayedAt { 0 };
    struct Preloaded
    {
        juce::File file;
        double rate = 0.0;
        int block = 0;
        bool resample = true;
        std::unique_ptr<NamAmp> model;
    };
    mutable juce::CriticalSection preloadLock;
    std::vector<Preloaded> preloaded;
    std::vector<float> fadeBuf;
    int fadeSamples = 1;
    juce::SmoothedValue<float> ampNorm;

    mutable juce::CriticalSection statusLock;
    FileStatus impulseStatus;
    ImpulseInfo impulseInfo; // guarded by statusLock
    // Library references ("@Amps/...|keyword") the current files came from, empty for files picked by hand.
    juce::CriticalSection refLock;
    juce::String modelRef, impulseRef;
    std::array<juce::String, numPedals> pedalRefs;
    std::atomic<int> selectedPedal { 0 };
    std::atomic<bool> impulseLoaded { false };

    std::vector<float> tunerRing = std::vector<float> (tunerRingSize, 0.0f);
    std::atomic<int> tunerWrite { 0 };

    std::vector<float> rightBuf;
    std::array<bool, numModules> wasOn {};
    juce::SmoothedValue<float> inGain, outGain, ampIn, ampOut, cabGain;
    std::array<juce::SmoothedValue<float>, numPedals> pedalIn, pedalOut;

    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::vector<float> presetSnapshot;
    juce::StringArray programNames;
    static constexpr const char* noPresetName = "- no preset -";

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withThreadName ("AmpStack loader").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpStackProcessor)
};

} // namespace ampstack
