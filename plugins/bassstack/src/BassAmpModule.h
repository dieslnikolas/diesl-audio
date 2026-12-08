#pragma once

#include "BassDriveModule.h"
#include "dsp/NamAmp.h"
#include "shared/core/Biquad.h"
#include "shared/core/EffectModule.h"

#include <juce_dsp/juce_dsp.h>

namespace bassstack
{

// The bass amp and cab with a clean DI next to them, the way bass is recorded: a NAM capture of a bass amp (from
// the library's Amps/Bass folder), a cab IR (Cabs/Bass), and the DI from before the Drive blended back in parallel.
// The amp side has its own Low cut and High cut, so the low end can come from the tight DI alone. The DI is delayed
// by the capture's latency (a capture at another rate runs through a resampler), so the two stay in phase; that
// latency is reported to the host.
//
// Bass is mono: the module plays the sum of its input and gives it to every channel. Captures load on the module's
// own loader thread and swap in under a SpinLock the audio thread only tries; the cab loads on the convolution's
// own thread. Presets store both files in one reference, "<capture>\n<cab>" (library references or paths).
class BassAmpModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "bamp_on";
        static constexpr auto input = "bamp_input";
        static constexpr auto blend = "bamp_blend";
        static constexpr auto lowCut = "bamp_lowcut";
        static constexpr auto highCut = "bamp_highcut";
        static constexpr auto cab = "bamp_cab";
        static constexpr auto output = "bamp_output";
    };
    static const ModuleInfo info;
    // The library folders the page lists (below libraryFolder()).
    static constexpr auto ampFolder = "Amps/Bass";
    static constexpr auto cabFolder = "Cabs/Bass";

    std::shared_ptr<DiTap> diTap; // the clean DI, when the Drive in front of it wrote one this block

    BassAmpModule() = default;
    ~BassAmpModule() override;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override;
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override;

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    int getLatencySamples() const override { return latency.load(); }
    void setLowLatency (bool on) override;
    bool supportsLowLatency() const override { return true; }
    juce::String lowLatencyHelp() const override { return "Bass amp: a capture trained at another rate runs at the host's (no resampler latency, the tone shifts a little)."; }
    size_t getMemoryEstimate (double rate) const override { return (size_t) (rate * 2.0 * sizeof (float)) + diRing.size() * sizeof (float); }

    KitItems getKitItems() const override { return kitItems(); }
    static KitItems kitItems();
    void kitChanged() override;
    bool usesFile() const override { return true; }
    juce::String getFileReference() const override;
    void loadFileReference (const juce::String& ref) override;
    void saveExtraState (juce::XmlElement& x) const override { x.setAttribute ("files", getFileReference()); }
    void loadExtraState (const juce::XmlElement& x) override { loadFileReference (x.getStringAttribute ("files")); }

    // --- The files (message thread) ---
    // reference: as presets store it (a library reference); empty: the file's own (or its path).
    void loadAmp (const juce::File& file, const juce::String& reference = {});
    void loadCab (const juce::File& file, const juce::String& reference = {});
    juce::File getAmpFile() const;
    juce::File getCabFile() const;
    // One line about the capture and one about the cab: loaded, loading, missing download, failed.
    juce::String getAmpStatus() const;
    juce::String getCabStatus() const;
    bool isAmpLoaded() const { return ampReady.load(); }
    bool isCabLoaded() const { return cabActive.load() && cab.getCurrentIRSize() > 0; }
    // Waits until a requested capture is running (or failed); false on timeout or failure.
    bool waitForAmp (int timeoutMs);

private:
    void requestAmp();
    void setAmpStatus (const juce::String&);

    double sampleRate = 0.0;
    int maxBlock = 0;
    std::atomic<bool> lowLatency { false };

    juce::SpinLock modelLock;
    std::unique_ptr<ampstack::NamAmp> model; // guarded by modelLock
    std::atomic<bool> ampReady { false };
    std::atomic<int> ampJobs { 0 }, ampGeneration { 0 }, latency { 0 };
    juce::dsp::Convolution cab;
    std::atomic<bool> cabActive { false };

    mutable juce::CriticalSection fileLock;
    juce::File ampFile, cabFile;
    juce::String ampRef, cabRef, ampStatus, cabStatus;

    std::vector<float> amp, di, diRing;
    int diWrite = 0;
    Biquad lowCutFilter, highCutFilter;
    float lastLowCut = -1.0f, lastHighCut = -1.0f;
    juce::SmoothedValue<float> inGain, outGain, norm, blendValue;
    std::atomic<float>* input = nullptr, *blend = nullptr, *lowCut = nullptr, *highCut = nullptr, *cabOn = nullptr, *output = nullptr;

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withThreadName ("BassStack loader").withNumberOfThreads (1) };
};

} // namespace bassstack
