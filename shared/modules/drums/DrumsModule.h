#pragma once

#include "DrumEngine.h"
#include "DrumsLofi.h"
#include "SampleKits.h"
#include "SynthKits.h"
#include "shared/core/EffectModule.h"
#include "shared/modules/drumbus/DrumBusModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/reverb/ReverbModule.h"

namespace diesl
{

// Diesl Drums: a simple drum plugin instead of EZdrummer, with four kits: one free, real kit (DRSKit from DrumGizmo,
// downloaded into the library through the Sound kit) and three electronic ones it makes itself (House, Synthwave,
// Ambient). MIDI in on the General MIDI drum map (kick 36, snare 38, hats 42 / 44 / 46), or an octave or two higher,
// so grooves play without remapping; velocity picks among the hits (round robin, never the same twice in a row)
// and the hi-hat chokes. One pad per piece
// (level, pan, tune, decay, on/off; a click plays it), the overhead and room mics as two knobs, then the kit bus:
// the shared EQ, Drum Bus (whose smash is the Comp's FET) and Reverb. Stereo out.
class DrumsModule : public EffectModule, private juce::AsyncUpdater, private juce::AudioProcessorValueTreeState::Listener
{
public:
    struct ids
    {
        static constexpr auto on = "drm_on";
        static constexpr auto master = "drm_master";
        static constexpr auto overheads = "drm_overheads";
        static constexpr auto room = "drm_room";
        static constexpr auto kit = "drm_kit";     // drums::KitChoice
        static constexpr auto notes = "drm_notes"; // where the map starts: kick on 36 (GM), 48 or 60
        // The lo-fi side: Dust (one knob), Swing and Humanise for the incoming notes.
        static constexpr auto dust = "drm_dust";
        static constexpr auto swing = "drm_swing";
        static constexpr auto humanize = "drm_humanize";
        // One set per pad, in drums::Piece order.
        static constexpr const char* padOn[drums::numPieces] { "drm_kick_on", "drm_snare_on", "drm_rim_on", "drm_hihat_on", "drm_tom1_on",
                                                               "drm_tom2_on", "drm_tom3_on", "drm_crash1_on", "drm_crash2_on", "drm_ride_on",
            "drm_clap_on", "drm_perc_on" };
        static constexpr const char* level[drums::numPieces] { "drm_kick_level", "drm_snare_level", "drm_rim_level", "drm_hihat_level",
                                                               "drm_tom1_level", "drm_tom2_level", "drm_tom3_level", "drm_crash1_level",
                                                               "drm_crash2_level", "drm_ride_level",
            "drm_clap_level", "drm_perc_level" };
        static constexpr const char* pan[drums::numPieces] { "drm_kick_pan", "drm_snare_pan", "drm_rim_pan", "drm_hihat_pan", "drm_tom1_pan",
                                                             "drm_tom2_pan", "drm_tom3_pan", "drm_crash1_pan", "drm_crash2_pan", "drm_ride_pan",
            "drm_clap_pan", "drm_perc_pan" };
        static constexpr const char* tune[drums::numPieces] { "drm_kick_tune", "drm_snare_tune", "drm_rim_tune", "drm_hihat_tune",
                                                              "drm_tom1_tune", "drm_tom2_tune", "drm_tom3_tune", "drm_crash1_tune",
                                                              "drm_crash2_tune", "drm_ride_tune",
            "drm_clap_tune", "drm_perc_tune" };
        static constexpr const char* decay[drums::numPieces] { "drm_kick_decay", "drm_snare_decay", "drm_rim_decay", "drm_hihat_decay",
                                                               "drm_tom1_decay", "drm_tom2_decay", "drm_tom3_decay", "drm_crash1_decay",
                                                               "drm_crash2_decay", "drm_ride_decay",
            "drm_clap_decay", "drm_perc_decay" };
    };
    static const ModuleInfo info;
    // Where each pad sits by default, as the drummer sees the kit (hi-hat left, floor toms and ride right).
    static constexpr float defaultPan[drums::numPieces] { 0.0f, 0.0f, 0.0f, -0.35f, -0.15f, 0.3f, 0.45f, 0.0f, 0.0f, 0.35f, 0.0f, 0.25f };
    // DRSKit's mics summed at unity peak near 0 dBFS with a groove; this brings Master 0 dB to about -26 dB RMS.
    static constexpr float kitTrimDb = -5.0f;

    DrumsModule();
    ~DrumsModule() override;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override;
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override { return factoryPresets(); }
    static std::vector<FactoryBlockPreset> factoryPresets();
    // Every parameter but the plugin's on/off and the note map, the kit bus too: a preset is a whole kit sound.
    juce::StringArray getPresetParameterIds() const override;

    bool isInstrument() const override { return true; }
    void handleMidi (const juce::MidiMessage&) override;
    void setTempo (double bpm) override { tempo = bpm; }
    void setPlayPosition (double ppq) override
    {
        blockPpq = ppq;
        samplesIntoBlock = 0;
    }
    double getTailSeconds() const override { return 6.0 + reverb.getTailSeconds(); }
    juce::Point<int> getEditorSize() const override { return { 1380, 860 }; }
    size_t getMemoryEstimate (double rate) const override;
    void saveExtraState (juce::XmlElement& xml) const override { reverb.saveExtraState (xml); }
    void loadExtraState (const juce::XmlElement& xml) override { reverb.loadExtraState (xml); }

    // The acoustic kit is the one download: its row in the Sound kit installs it; once there it loads.
    KitItems getKitItems() const override { return { acousticKitItem(), sampleKitItem (drums::pop80Kit()), sampleKitItem (drums::hardwareKit()) }; }
    static KitItem acousticKitItem();
    // The 80s Pop Drums download (optional): the 80s kits A-D and 80s gated.
    static KitItem sampleKitItem (const drums::SampleKitSpec&);
    // The sample kit packs from another folder (the tests' small copy): root/80s Pop Drums, root/Drum Hardware.
    void setSampleKitRoot (const juce::File&);
    void kitChanged() override;

    // The knobs as the engine takes them.
    drums::MixSettings readSettings() const;

    // --- The kit -------------------------------------------------------------------------------
    enum class KitState { missing, downloading, unpacking, loading, ready, failed };
    struct KitStatus
    {
        KitState state = KitState::missing;
        float progress = 0.0f;
        juce::String message;
    };
    KitStatus getKitStatus() const;
    // The kit the Kit parameter picks.
    drums::KitChoice getKitChoice() const;
    // Loads the picked kit (on the loader thread): the acoustic one from the library when it is there, an electronic
    // one is made. Every Diesl Drums in the host shares a kit. Called by itself when the Kit parameter changes.
    void loadKit();
    // The acoustic kit from another folder (the tests' small kit).
    void loadKitFrom (const juce::File& folder);
    // Downloads and unpacks the acoustic kit on the calling thread (the Sound kit's worker): a zip already in the
    // Drums folder is used as it is, a broken download goes on where it stopped. One at a time per process.
    static bool installAcousticKit (const std::function<bool()>& shouldStop, const std::function<void (float)>& progress, juce::String& error);
    // The first note of the map (36, 48 or 60): the kick; every other piece keeps its GM distance from it.
    int getNoteOffset() const;
    // A Kit change is applied on the message thread; this applies one that is still pending now (the tests).
    void applyPendingKitChange() { handleUpdateNowIfNeeded(); }
    bool waitForKit (int timeoutMs) const;
    const drums::Kit* getLoadedKit() const;
    // A click on a pad: played at the start of the next block.
    void triggerPad (drums::Piece, float velocity);
    const drums::Engine& getEngine() const { return engine; }

    // Opens the host's Sound kit (the acoustic kit's download lives there).
    std::function<void()> onOpenKit;

private:
    void setStatus (KitState, float progress, const juce::String& message = {});
    void runLoad (const juce::File& folder);
    void runMake (drums::KitChoice);
    void runLoadSamples (drums::KitChoice, const juce::File& folder);
    void swapIn (std::shared_ptr<const drums::Kit>);
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;

    drums::Engine engine;
    EqModule eq;
    DrumBusModule bus;
    ReverbModule reverb;
    std::vector<float> scratch;

    // The kit: swapped on the loader thread, read on the audio thread under a try-lock (a block that misses it is silent).
    juce::SpinLock kitLock;
    std::shared_ptr<const drums::Kit> kit;
    std::atomic<const drums::Kit*> loadedKit { nullptr }; // the same, for the page and the tests (no lock)
    int kitGeneration = 0;
    std::array<std::atomic<float>, drums::numPieces> padTriggers {};

    juce::ThreadPool jobs { 1 };
    std::atomic<bool> cancel { false };
    mutable juce::CriticalSection statusLock;
    KitStatus status;

    juce::AudioProcessorValueTreeState* state = nullptr;
    std::atomic<float>* master = nullptr, *overheads = nullptr, *room = nullptr, *kitParam = nullptr, *notesParam = nullptr,
                      *dustParam = nullptr, *swingParam = nullptr, *humanizeParam = nullptr;
    drums::Dust dust;
    drums::Groove groove;
    double rate = 48000.0, tempo = 120.0, blockPpq = -1.0;
    int samplesIntoBlock = 0; // since setPlayPosition: where a MIDI event between two process() calls sits
    void playNote (int note, float velocity, const drums::MixSettings&);
    std::atomic<int> shownChoice { -1 }; // the kit loaded or loading
    juce::File acousticFolder;           // where the acoustic kit is read from (the library's, or the tests')
    juce::File sampleRoot;               // the same for the sample kit packs
    struct Pad
    {
        std::atomic<float>* on = nullptr, *level = nullptr, *pan = nullptr, *tune = nullptr, *decay = nullptr;
    } pads[drums::numPieces];
};

} // namespace diesl
