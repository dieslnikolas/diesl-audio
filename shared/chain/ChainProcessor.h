#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/Limiter.h"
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
};

// A chain of shared modules as one plugin: input gain, the modules in order (each with its on/off), output gain
// and a safety limiter. Stereo throughout; a mono input feeds both sides. Reports the latency of the modules that
// are on (Pitch), the longest tail, and stores the modules' extra state (the Reverb's space) with the parameters.
class ChainProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    struct ids
    {
        static constexpr auto inGain = "in_gain";
        static constexpr auto outGain = "out_gain";
        static constexpr auto limOn = "lim_on";
        static constexpr auto limCeiling = "lim_ceiling";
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

    const ChainSpec& getSpec() const { return spec; }
    juce::AudioProcessorValueTreeState& getState() { return state; }
    int getNumModules() const { return (int) modules.size(); }
    EffectModule& getModule (int i) { return *modules[(size_t) i]; }
    // The chain presets: every module's parameters and the output, the space of the Reverb with them.
    BlockPresetSpec chainPresetSpec();

    // Peaks since the editor last took them; the limiter's gain reduction (dB, <= 0).
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    float getLimiterReduction() const { return limiter.reduction.load(); }
    // The block the editor shows, saved with the project.
    int selectedBlock = 0;

private:
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int n, int channels);
    int computeLatency() const;
    void timerCallback() override;

    ChainSpec spec;
    std::vector<std::unique_ptr<EffectModule>> modules;
    juce::AudioProcessorValueTreeState state;
    std::vector<bool> wasOn;
    Limiter limiter;
    juce::SmoothedValue<float> inGain, outGain;
    std::vector<float> spare; // the second side for a mono output
    std::atomic<float>* inGainParam = nullptr, *outGainParam = nullptr, *limOnParam = nullptr, *limCeilingParam = nullptr;
    int maxBlock = 0;
    double sampleRate = 0.0;
    std::unique_ptr<BlockPresets> programs; // the chain presets, for the host's program list
    juce::StringArray programNames;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainProcessor)
};

} // namespace diesl
