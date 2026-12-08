#pragma once

#include "shared/core/EffectModule.h"
#include "shared/kit/SoundKitPanel.h"
#include "shared/plugin/RegistryLink.h"
#include "shared/presets/BlockPresetBar.h"
#include "shared/ui/LookAndFeel.h"
#include "shared/ui/Chrome.h"
#include "shared/ui/GainControl.h"
#include "shared/ui/Widgets.h"

namespace diesl
{

// Wraps one EffectModule into a plugin of its own (Diesl Gate, Diesl Comp, Diesl EQ): the module's
// parameters and page, plus a small header with the name, on/off and in / out meters. An instrument module
// (Diesl Synth) gets MIDI in and no audio input instead.
//
// Every instance shows itself in the InstanceRegistry (the track's name, its output level and band levels), so other
// Diesl plugins can listen to it (Diesl Space's Source).
class ModuleProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    explicit ModuleProcessor (std::unique_ptr<EffectModule> module, InstanceRegistry& registry = InstanceRegistry::shared());
    ~ModuleProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return module->getInfo().pluginName; }
    bool acceptsMidi() const override { return module->isInstrument(); }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return module->getTailSeconds(); }

    // The block presets (factory and your own) as host presets, so a host or a script can pick one by name (the
    // Nikous Mix template does). Program 0 is "no preset".
    int getNumPrograms() override { return 1 + hostPresets().getAllNames().size(); }
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override { registry.setTrackName (properties.name.value_or (juce::String())); }

    EffectModule& getModule() { return *module; }
    BlockPresets& hostPresets();
    // Low latency (the bolt in the header, for modules that support it); saved with the plugin's state.
    void setLowLatency (bool on);
    bool isLowLatency() const { return lowLatency; }
    juce::AudioProcessorValueTreeState& getState() { return state; }
    // IN and OUT gain in the header (every Diesl plugin has them; not part of a preset). An instrument has OUT only.
    static constexpr auto inGainId = "io_in", outGainId = "io_out";
    double getCpuLoad() const { return loadMeasurer.getLoadAsProportion(); }
    double getSampleRateNow() const { return getSampleRate(); }
    // This instance in the shared registry (Diesl Mix sees its level and group, and can set its gain); the group is
    // saved with the plugin's state.
    RegistryLink& getRegistryLink() { return registry; }

    // Peaks since the editor last took them with exchange().
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };

private:
    std::unique_ptr<BlockPresets> programs; // made on first use (it reads and writes the preset folders)
    static BusesProperties busesFor (const EffectModule&);
    void processChunk (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, int start, int n);
    void timerCallback() override;

    std::unique_ptr<EffectModule> module;
    juce::AudioProcessorValueTreeState state;
    InstanceRegistry& table;
    RegistryLink registry;
    int publishedSlot = -1;
    int maxBlock = 0;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::atomic<float>* inGain = nullptr, *outGain = nullptr;
    juce::SmoothedValue<float> inSmooth { 1.0f }, outSmooth { 1.0f };
    bool wasOn = false, lowLatency = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleProcessor)
};

class ModuleEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ModuleEditor (ModuleProcessor&);
    ~ModuleEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth = 920, baseHeight = 600;
    // The frame every Diesl window shares (docs/UI.md).
    static constexpr int headerHeight = 56, gainWidth = 176, minWidth = 1000;

    // The Sound kit, for a module with downloads (Diesl Reverb's spaces, Diesl Drums' acoustic kit); else nullptr.
    SoundKitPanel* getKitPanel() { return kitPanel.get(); }
    void setKitOpen (bool open);

private:
    void timerCallback() override;

    ModuleProcessor& processor;
    DieslLookAndFeel lookAndFeel;
    DelayedTooltipWindow tooltips { this };
    PowerButton power;
    IconButton menuButton { "Menu: links, the library folder, about", icons::hamburger() };
    void showMainMenu();
    UsageReadout usage;
    std::unique_ptr<GainControl> inGain, outGain;
    IconButton lowLatencyButton { "Low latency mode", icons::bolt() };
    juce::ComboBox groupBox;
    std::unique_ptr<juce::Component> page;
    BlockPresetBar presetBar;
    FooterBar footer;
    std::unique_ptr<SoundKitButton> kitButton;
    std::unique_ptr<SoundKitPanel> kitPanel;
    juce::Rectangle<int> panelArea, brandArea;
    bool kitMissing = false;
};

} // namespace diesl
