#pragma once

#include "ReverbDsp.h"
#include "SpaceReverb.h"
#include "Spaces.h"
#include "shared/core/Ducker.h"
#include "shared/core/EffectModule.h"
#include "shared/core/WetGate.h"

#include <functional>
#include <vector>

namespace diesl
{

// Room to hall: an algorithmic reverb (FDN) or a measured real space (convolution with an IR from the library's
// Spaces folder, the OpenAIR spaces of the sound kit). The space is read and reshaped (Size, Decay, Tone) on the
// module's own loader thread; the audio thread only runs the convolution. Mono runs through a stereo pair.
class ReverbModule : public EffectModule, private juce::Timer
{
public:
    struct ids
    {
        static constexpr auto on = "rev_on";
        static constexpr auto size = "rev_size";
        static constexpr auto decay = "rev_decay";
        static constexpr auto predelay = "rev_predelay";
        static constexpr auto tone = "rev_tone";
        static constexpr auto mix = "rev_mix";
        static constexpr auto lowCut = "rev_lowcut";
        static constexpr auto highCut = "rev_highcut";
        // 0 = algorithmic, 1 = real space.
        static constexpr auto mode = "rev_mode";
        // Ducking (added later, at the end): the tail dips while the dry sound plays.
        static constexpr auto duck = "rev_duck";
        static constexpr auto duckRelease = "rev_duck_release";
        // Gate (added later): the 80s gated reverb, the tail shuts this many ms after the hit. 0 = off.
        static constexpr auto gate = "rev_gate";
        // Return (wet only): no dry sound, for an FX return track fed by sends. Only in the Diesl Reverb plugin.
        static constexpr auto wetOnly = "rev_return";
    };
    static const ModuleInfo info;
    // Whether the Return switch exists (the Diesl Reverb plugin); VoxStack and AmpStack leave it out.
    bool returnAvailable = true;

    ReverbModule();
    ~ReverbModule() override;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    // One parameter (AmpStack adds them in its own historic order).
    static void addParameter (juce::AudioProcessorValueTreeState::ParameterLayout&, const juce::String& id);
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return "Mix " + paramText (s, ids::mix);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override { return factoryPresets(); }
    static std::vector<FactoryBlockPreset> factoryPresets(); // without building a module (it starts a thread)
    double getTailSeconds() const override { return SpaceReverb::maxSeconds; }
    // The FDN's lines and pre-delay, and a loaded space as the convolution holds it (about 4x, partitioned).
    size_t getMemoryEstimate (double rate) const override
    {
        return (size_t) (rate * 0.4 * 12 * sizeof (float)) + (spaceLoaded.load() ? (size_t) (getSpaceShape().seconds * rate * 2 * 4 * sizeof (float)) : 0);
    }

    KitItems getKitItems() const override { return spaceKitItems(); }
    // A space a preset asked for arrived: load it.
    void kitChanged() override;
    bool usesFile() const override { return true; }
    juce::String getFileReference() const override { return getSpaceReference(); }
    void loadFileReference (const juce::String& ref) override { loadSpaceReference (ref); }
    void saveExtraState (juce::XmlElement&) const override;
    void loadExtraState (const juce::XmlElement&) override;

    // --- The space (Real space mode) ---
    enum class LoadState { empty, loading, ready, failed };
    struct SpaceStatus
    {
        juce::File file;
        LoadState state = LoadState::empty;
        juce::String message;
    };
    void loadSpace (const juce::File& file);
    // By library reference ("@Spaces/<folder>|<file>") or path, as presets store it; a reference whose download is
    // missing leaves a message and is kept for saving.
    void loadSpaceReference (const juce::String& ref);
    // The playing space as presets store it: its reference (kept even before the download), else its path.
    juce::String getSpaceReference() const;
    void clearSpace();
    SpaceStatus getSpaceStatus() const;
    bool isSpaceLoaded() const { return spaceLoaded.load(); }
    // The shaped space without its samples (envelope, length, decay times), for the picture.
    SpaceReverb::Shaped getSpaceShape() const;
    // Waits until the space is read, shaped and swapped into the convolution; false if it failed or timed out.
    bool waitForSpace (int timeoutMs);
    // Counts up whenever the space or its status changes (pages poll it).
    int getSpaceVersion() const { return spaceVersion.load(); }
    // Called (from any thread) when the space or its status changes.
    std::function<void()> onSpaceChanged;
    // How far the tail is ducked right now (dB), for the picture.
    float getDuckDb() const { return ducker.current.load(); }

private:
    struct SpaceSettings
    {
        float size = -1.0f, decay = -1.0f, tone = -1.0f;
        double rate = 0.0;
        bool operator== (const SpaceSettings&) const = default;
    };
    SpaceSettings currentSpaceSettings() const;
    void shapeSpace (int generation);
    void setStatus (SpaceStatus s);
    void timerCallback() override;

    Reverb reverb;
    SpaceReverb space;
    std::vector<float> scratch, duckGains;
    Ducker ducker;
    double sampleRate = 0.0;
    int lastMode = -1;
    std::atomic<float>* wetOnly = nullptr; // null where the Return switch is left out
    std::atomic<float>* gateMs = nullptr;  // null where the host leaves the Gate out (AmpStack)
    WetGate wetGate;
    std::vector<float> dryL, dryR;
    std::atomic<float>* size = nullptr, *decay = nullptr, *predelay = nullptr, *tone = nullptr, *mix = nullptr,
                      *lowCut = nullptr, *highCut = nullptr, *mode = nullptr, *duck = nullptr, *duckRelease = nullptr;

    juce::ThreadPool loader { 1 };
    mutable juce::CriticalSection spaceLock;
    std::shared_ptr<const SpaceIr> spaceIr;
    SpaceReverb::Shaped spaceShape; // without its buffer, which went to the convolution
    SpaceSettings shapedFor;
    SpaceStatus spaceStatus;
    juce::String spaceRef;
    std::atomic<bool> spaceLoaded { false };
    std::atomic<int> spaceJobs { 0 }, spaceGeneration { 0 }, spaceVersion { 0 };
    std::atomic<juce::uint32> spaceSwapAt { 0 };
};

} // namespace diesl
