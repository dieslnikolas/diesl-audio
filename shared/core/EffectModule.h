#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "shared/kit/SoundKit.h"
#include "shared/presets/BlockPresets.h"

namespace diesl
{

class InstanceRegistry;

struct ModuleInfo
{
    const char* name;        // "Noise Gate"
    const char* shortName;   // "GATE", for the chain strip
    const char* pluginName;  // "Diesl Gate", the standalone plugin
    const char* description; // one plain line: what it does, when to use it
    const char* enableId;    // the on/off parameter
    juce::uint32 colour;
};

// One effect as a self-contained module: its parameters, its DSP and its page. The same module is a block
// in AmpStack's chain and, wrapped by ModuleProcessor, a standalone plugin.
//
// Parameter ids carry the module's prefix (gate_, comp_, eq_) and are the same in both places, so AmpStack
// presets, projects and automation keep working.
class EffectModule
{
public:
    virtual ~EffectModule() = default;

    virtual const ModuleInfo& getInfo() const = 0;

    // Adds the module's parameters, its on/off switch included.
    virtual void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const = 0;
    // One or two plain sentences for a parameter's hover help; empty for ids of other modules.
    virtual juce::String getHelp (const juce::String& paramId) const = 0;

    // Takes the parameters from the state. Call once, before prepare.
    virtual void attach (juce::AudioProcessorValueTreeState& state) = 0;

    // numChannels: how many channels process() gets at most (AmpStack runs these blocks in mono).
    virtual void prepare (double sampleRate, int maxBlock, int numChannels) = 0;
    virtual void reset() = 0;

    // Processes up to the prepared channels and block size in place, reading its parameters itself.
    // Real-time safe: no allocation, no locks.
    virtual void process (float* const* channels, int numChannels, int numSamples) = 0;
    // Called instead of process() while the module is off, so meters fall back to rest.
    virtual void processBypassed() {}

    // The module's page: graphs and knobs, without the title and on/off switch (the host draws those).
    virtual std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState& state) = 0;

    // Shipped presets of this block (see BlockPresets); the same in AmpStack and the standalone plugin.
    virtual std::vector<FactoryBlockPreset> getFactoryPresets() const { return {}; }

    // Parameter ids for the block presets, when they are not simply every id with the on/off switch's prefix
    // (Pitch: pitch_ and shift_). Empty: by prefix.
    virtual juce::StringArray getPresetParameterIds() const { return {}; }

    // Blocks that play a file (the Reverb's space): the file as presets store it (a library reference or a
    // path, empty for none), and loading one. Block presets and the plugin's state carry it.
    virtual bool usesFile() const { return false; }
    virtual juce::String getFileReference() const { return {}; }
    virtual void loadFileReference (const juce::String&) {}

    // The free downloads this block plays (its rows in the host's Sound kit: the Reverb's spaces, a bass amp's captures,
    // the drum kit). Every host with such a block shows a Sound kit with them.
    virtual KitItems getKitItems() const { return {}; }
    // The host's Sound kit finished a download or files were dropped there (message thread): pick them up.
    virtual void kitChanged() {}
    // Opens the host's Sound kit (from a button on the block's page); set by every host whose blocks have kit items.
    std::function<void()> onOpenKit;

    // A sidechain input (the Compressor's ducking): the plugin gets a second input bus, and the key signal is
    // handed over before each process() (nullptr / 0 when there is none).
    virtual bool wantsSidechain() const { return false; }
    virtual void setSidechain (const float* const*, int) {}
    // How many channels that input has at most (Diesl Mix takes four stereo group buses on 3-10).
    static constexpr int maxSidechainChannels = 8;
    virtual int getSidechainChannels() const { return 2; }
    // The registry the Diesl plugin publishes this instance in, and its own slot there (-1: none), for a module that
    // listens to other instances (Diesl Space). Message thread; called again when the slot changes.
    virtual void setInstanceRegistry (InstanceRegistry&, int /*ownSlot*/) {}

    // An instrument (Diesl Synth): MIDI in, no audio in; process() gets cleared channels to play into. MIDI events
    // arrive through handleMidi() between process() calls, at their sample position.
    virtual bool isInstrument() const { return false; }
    virtual void handleMidi (const juce::MidiMessage&) {}

    // Low latency mode of a host (AmpStack's and VoxStack's bolt): trade a little quality for less delay. Called from
    // the message thread; a module applies it at its next block.
    virtual void setLowLatency (bool) {}
    // Whether Low latency changes anything here (the Diesl plugin shows its bolt only then).
    virtual bool supportsLowLatency() const { return false; }
    // What Low latency does, one line for the bolt's hover help.
    virtual juce::String lowLatencyHelp() const { return {}; }
    // The window size of the module's Diesl plugin (the EQ wants a big curve).
    virtual juce::Point<int> getEditorSize() const { return { 920, 600 }; }
    // A short live line for the block's tile in the chain strip ("FET 4.0:1  -24.0 dB"); empty for none.
    virtual juce::String getSummary (juce::AudioProcessorValueTreeState&) const { return {}; }
    // A parameter's value as the plugin shows it, for getSummary.
    static juce::String paramText (juce::AudioProcessorValueTreeState& s, const char* id)
    {
        auto* p = s.getParameter (id);
        return p != nullptr ? p->getCurrentValueAsText() : juce::String();
    }
    // Rough memory the module holds at a sample rate (delay lines, IRs), for the header's RAM readout.
    virtual size_t getMemoryEstimate (double) const { return 0; }

    // Host tempo in BPM (the Delay's sync), set before each process().
    virtual void setTempo (double) {}
    // Where the host's timeline is at the start of the block, in quarter notes; negative when the host does not say
    // (an instrument's swing needs it).
    virtual void setPlayPosition (double /*ppq*/) {}
    // Delay the module adds and reports to the host (Pitch), in samples at the prepared rate.
    virtual int getLatencySamples() const { return 0; }
    // How long it keeps sounding after the input stops (delay, reverb), for the host.
    virtual double getTailSeconds() const { return 0.0; }
    // Settings that are not parameters (Pitch's low latency in the Diesl plugin), stored with the plugin's state.
    virtual void saveExtraState (juce::XmlElement&) const {}
    virtual void loadExtraState (const juce::XmlElement&) {}

    // Parameters added after states were already saved whose default would change how an old state sounds:
    // the value a state without them gets instead of the default (id, plain value).
    virtual std::vector<std::pair<const char*, float>> getLegacyValues() const { return {}; }
    // The same when the new value follows from the old ones: a saved state (PARAM children with id and value) before
    // the missing parameters are filled in; add a PARAM child for each one derived.
    virtual void upgradeState (juce::ValueTree& tree) const
    {
        if (auto upgrade = getStateUpgrade())
            upgrade (tree);
    }
    // The same as a plain function (no module needed), for saved block presets: their spec may outlive the module.
    using StateUpgrade = void (*) (juce::ValueTree&);
    virtual StateUpgrade getStateUpgrade() const { return nullptr; }

    bool isOn() const { return enable != nullptr && enable->load() > 0.5f; }

protected:
    std::atomic<float>* enable = nullptr; // set by attach()

    // Helpers for module implementations.
    static std::atomic<float>* param (juce::AudioProcessorValueTreeState& s, const char* id)
    {
        auto* p = s.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    }
    static float val (const std::atomic<float>* v) { return v->load(); }
};

// Every parameter id a module adds, in order. Read from a layout built into a throwaway processor (a layout cannot be
// listed on its own); for modules whose presets carry everything (Diesl Synth, Diesl Drums).
inline juce::StringArray parameterIdsOf (const EffectModule& m)
{
    struct Collector : juce::AudioProcessor
    {
        const juce::String getName() const override { return {}; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override { return 0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}
    };
    Collector processor;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    m.addParameters (layout);
    juce::AudioProcessorValueTreeState state (processor, nullptr, "Ids", std::move (layout));
    juce::StringArray names;
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            names.add (ranged->paramID);
    return names;
}

// Parameter helpers shared by the modules (and AmpStack's own parameters).
namespace params
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using Range = juce::NormalisableRange<float>;

    inline juce::String formatDb (float v, int) { return juce::String (v, 1) + " dB"; }
    inline juce::String formatMs (float v, int) { return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; }
    inline juce::String formatHz (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    }
    inline juce::String formatPercent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    inline juce::String formatRatio (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + ":1"; }

    inline Range skewed (float min, float max, float centre)
    {
        Range r (min, max);
        r.setSkewForCentre (centre);
        return r;
    }

    inline void addFloat (Layout& layout, const char* id, const char* name, Range range, float def, juce::String (*format) (float, int))
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def, juce::AudioParameterFloatAttributes().withStringFromValueFunction (format)));
    }

    inline void addBool (Layout& layout, const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
} // namespace params

} // namespace diesl
