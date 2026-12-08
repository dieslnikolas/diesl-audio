#pragma once

#include "shared/core/DspMath.h"
#include "shared/core/SignalTap.h"
#include "shared/core/EffectModule.h"
#include "shared/plugin/RegistryLink.h"
#include "shared/presets/BlockPresets.h"

#include <functional>
#include <memory>
#include <vector>

namespace diesl
{

// What a chain plugin is made of (VoxStack): its name and colour, the modules in processing order, and the
// presets of the whole chain (every module's values, plus the file of a module that plays one).
struct ChainSpec
{
    juce::String name;        // "VoxStack"
    juce::String description; // one plain line for the header's hover help
    juce::uint32 colour = 0xff4fd6c8;
    std::function<std::vector<std::unique_ptr<EffectModule>>()> makeModules;
    std::vector<FactoryBlockPreset> presets;
    juce::String version;                       // shown in About
    std::function<juce::String()> changelog;    // What's new
    // The last few modules run after the output gain (a limiter must be the very last thing).
    int afterOutput = 0;
    // Labelled groups of the block strip, in order ({ "CLEAN", 6 }, ...); empty: one group without a label.
    std::vector<std::pair<juce::String, int>> groups;
    // A second stereo input (channels 3/4 in Reaper) for the modules that take a sidechain (VoxStack's Vocoder
    // plays a synth from it). Off until the host routes something there.
    bool sidechain = false;
    // Loads a capture to check it in the Sound kit, returning an error (BassStack plays NAM); unset: whole JSON is enough.
    std::function<juce::String (const juce::File&)> loadCapture;
    // The Diesl Mix group a new instance starts in (InstanceRegistry::vox for VoxStack); the user can change it.
    int group = InstanceRegistry::none;
};

// A chain of shared modules as one plugin: input gain, the modules in order (each with its on/off), output gain,
// then the modules that come after it (the limiter). Stereo throughout; a mono input feeds both sides. Reports the latency of the modules that
// are on (Pitch), the longest tail, and stores the modules' extra state (the Reverb's space) with the parameters.
class ChainProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    struct ids
    {
        static constexpr auto inGain = "in_gain";
        static constexpr auto outGain = "out_gain";
    };

    explicit ChainProcessor (ChainSpec spec);
    ~ChainProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return spec.name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;

    // The chain presets (factory and your own) as host presets, so a host or a script can pick one by name.
    // Program 0 is "no preset".
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override { registry.setTrackName (properties.name.value_or (juce::String())); }

    const ChainSpec& getSpec() const { return spec; }
    juce::AudioProcessorValueTreeState& getState() { return state; }
    int getNumModules() const { return (int) modules.size(); }
    EffectModule& getModule (int i) { return *modules[(size_t) i]; }
    // The chain presets: every module's parameters and the output, the space of the Reverb with them.
    BlockPresetSpec chainPresetSpec();
    // This instance in the shared registry (Diesl Mix sees its level and group, and can set its gain or bypass it);
    // the group is saved with the project.
    RegistryLink& getRegistryLink() { return registry; }

    // Peaks since the editor last took them.
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };

    // --- Presets of the whole chain (also the host's programs) ---
    BlockPresets& getPresets() { return *programs; }
    juce::String getCurrentPreset() const { return currentPreset; }
    void loadPreset (const juce::String& name);
    void setCurrentPreset (const juce::String& name) { currentPreset = name; }
    // The current preset was changed since it was loaded or saved.
    bool isDirty() const;
    // What changed, by block ("Comp: 2 changes, EQ: 1 change"), for the unsaved-changes question.
    juce::String describeUnsavedChanges() const;

    // --- Header readouts and modes ---
    double getCpuLoad() const { return loadMeasurer.getLoadAsProportion(); }
    size_t getMemoryEstimate() const;
    // One line per block that adds latency, then the host buffer.
    juce::StringArray describeLatency() const;
    // Low latency mode for every instance (a setting, not in the project): Tune without its wait for the analysis,
    // Pitch on its fast shifter.
    void setLowLatency (bool on);
    bool isLowLatency() const { return lowLatency; }
    // The safety limiter's gain reduction right now (dB, <= 0), for the LIMIT pill.
    float getLimiterReduction() const;
    // The settings file of this chain plugin (Low latency, tuner mute, ask before leaving a preset).
    juce::PropertiesFile& settings();

    // --- Tuner ---
    // While the tuner is open the input is copied for it; with mute on the output is silent.
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    SignalTap tunerInput { 8192 };
    // The block the editor shows, saved with the project.
    int selectedBlock = 0;

private:
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int n, int channels);
    int computeLatency() const;
    void timerCallback() override;

    static BusesProperties busesFor (const ChainSpec&);

    ChainSpec spec;
    std::vector<std::unique_ptr<EffectModule>> modules;
    juce::AudioProcessorValueTreeState state;
    std::vector<bool> wasOn;
    juce::SmoothedValue<float> inGain, outGain;
    std::vector<float> spare; // the second side for a mono output
    std::atomic<float>* inGainParam = nullptr, *outGainParam = nullptr;
    int maxBlock = 0;
    double sampleRate = 0.0;
    std::unique_ptr<BlockPresets> programs; // the chain presets, for the host's program list
    juce::StringArray programNames;
    int currentProgram = 0;
    juce::String currentPreset;
    bool lowLatency = false;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::vector<float> tunerMono;
    RegistryLink registry { spec.name, spec.group };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainProcessor)
};

} // namespace diesl
