#pragma once

#include "SynthArp.h"
#include "SynthEngine.h"
#include "shared/core/EffectModule.h"
#include "shared/modules/chorus/ChorusModule.h"
#include "shared/modules/delay/DelayModule.h"
#include "shared/modules/reverb/ReverbModule.h"

#include <vector>

namespace diesl
{

// Diesl Synth: a small synth of our own for pads, leads and bass (Serum stays the big one). Two oscillators (saw,
// square, triangle, sine or one of four wavetables) with sub and noise, one filter with drive, two envelopes, two
// LFOs, unison per oscillator, 8 voices or mono with glide, then the shared Chorus, Delay and Reverb. An instrument: MIDI in,
// stereo out; the presets carry the effects with them.
class SynthModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "syn_on";
        // Oscillators: syn_o1_* and syn_o2_*.
        static constexpr const char* wave[2] { "syn_o1_wave", "syn_o2_wave" };
        static constexpr const char* table[2] { "syn_o1_table", "syn_o2_table" };
        static constexpr const char* shape[2] { "syn_o1_shape", "syn_o2_shape" };
        static constexpr const char* octave[2] { "syn_o1_oct", "syn_o2_oct" };
        static constexpr const char* semi[2] { "syn_o1_semi", "syn_o2_semi" };
        static constexpr const char* fine[2] { "syn_o1_fine", "syn_o2_fine" };
        static constexpr const char* level[2] { "syn_o1_level", "syn_o2_level" };
        static constexpr auto sub = "syn_sub";
        static constexpr auto noise = "syn_noise";
        // Filter and its envelope.
        static constexpr auto filterType = "syn_flt_type";
        static constexpr auto cutoff = "syn_cutoff";
        static constexpr auto resonance = "syn_reso";
        static constexpr auto drive = "syn_drive";
        static constexpr auto keyTrack = "syn_keytrack";
        static constexpr auto envAmount = "syn_fenv";
        static constexpr auto fAttack = "syn_fa";
        static constexpr auto fDecay = "syn_fd";
        static constexpr auto fSustain = "syn_fs";
        static constexpr auto fRelease = "syn_fr";
        // Loudness envelope and output.
        static constexpr auto attack = "syn_a";
        static constexpr auto decay = "syn_d";
        static constexpr auto sustain = "syn_s";
        static constexpr auto release = "syn_r";
        static constexpr auto velocity = "syn_velocity";
        static constexpr auto volume = "syn_volume";
        // LFOs: syn_l1_* and syn_l2_*.
        static constexpr const char* lfoShape[2] { "syn_l1_shape", "syn_l2_shape" };
        static constexpr const char* lfoTarget[2] { "syn_l1_dest", "syn_l2_dest" };
        static constexpr const char* lfoRate[2] { "syn_l1_rate", "syn_l2_rate" };
        static constexpr const char* lfoSync[2] { "syn_l1_sync", "syn_l2_sync" };
        static constexpr const char* lfoDivision[2] { "syn_l1_div", "syn_l2_div" };
        static constexpr const char* lfoAmount[2] { "syn_l1_amount", "syn_l2_amount" };
        // Voicing.
        static constexpr auto mode = "syn_mode";
        // Each oscillator's switch and unison (Osc 1's unison and detune keep the ids from when they were global).
        static constexpr const char* oscOn[2] { "syn_o1_on", "syn_o2_on" };
        static constexpr const char* oscUnison[2] { "syn_unison", "syn_o2_unison" };
        static constexpr const char* oscDetune[2] { "syn_detune", "syn_o2_detune" };
        static constexpr auto unison = "syn_unison";
        static constexpr auto detune = "syn_detune";
        static constexpr auto width = "syn_width";
        static constexpr auto glide = "syn_glide";
        // Arpeggiator.
        static constexpr auto arpOn = "syn_arp_on";
        static constexpr auto arpMode = "syn_arp_mode";
        static constexpr auto arpDivision = "syn_arp_div";
        static constexpr auto arpOctaves = "syn_arp_oct";
        static constexpr auto arpGate = "syn_arp_gate";
        static constexpr auto arpHold = "syn_arp_hold";
        // The step pattern: how many steps, and each step Rest / Note / Accent.
        static constexpr auto arpSteps = "syn_arp_steps";
        static constexpr const char* arpStep[synth::Arp::maxSteps] {
            "syn_arp_s1", "syn_arp_s2", "syn_arp_s3", "syn_arp_s4", "syn_arp_s5", "syn_arp_s6", "syn_arp_s7", "syn_arp_s8",
            "syn_arp_s9", "syn_arp_s10", "syn_arp_s11", "syn_arp_s12", "syn_arp_s13", "syn_arp_s14", "syn_arp_s15", "syn_arp_s16" };
    };
    static const ModuleInfo info;

    static const juce::StringArray& waveNames();
    static const juce::StringArray& lfoDivisionNames();
    static const juce::StringArray& arpModeNames();
    static const juce::StringArray& arpDivisionNames();
    static const juce::StringArray& arpStepNames(); // Rest, Note, Accent
    static constexpr float lfoDivisionBeats[] = { 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 1.5f, 0.75f, 2.0f / 3.0f, 1.0f / 3.0f };

    SynthModule();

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
    // The synth's own parameters and the effects', so a preset carries its chorus, echo and room.
    juce::StringArray getPresetParameterIds() const override;

    bool isInstrument() const override { return true; }
    // Notes go to the arpeggiator when it is on (it keeps track of the held keys either way); everything else
    // (pitch bend, sustain pedal) goes straight to the voices.
    void handleMidi (const juce::MidiMessage& m) override;

    void setTempo (double bpm) override;
    double getTailSeconds() const override { return 15.0 + delay.getTailSeconds(); }
    juce::Point<int> getEditorSize() const override { return { 1500, 910 }; }
    size_t getMemoryEstimate (double rate) const override;
    void saveExtraState (juce::XmlElement& xml) const override { reverb.saveExtraState (xml); }
    void loadExtraState (const juce::XmlElement& xml) override { reverb.loadExtraState (xml); }
    // Before 2026-12-08 unison and detune were one setting for both oscillators: Osc 2 takes Osc 1's.
    StateUpgrade getStateUpgrade() const override { return &upgradeOldUnison; }
    static void upgradeOldUnison (juce::ValueTree&);

    // The knobs as the engine takes them (message or audio thread; reads the parameters).
    synth::Settings readSettings() const;
    const synth::Engine& getEngine() const { return engine; }
    // The arp step that plays now, -1 when the arp is quiet (any thread; for the step lights).
    int getArpStep() const { return arpStepNow.load (std::memory_order_relaxed); }
    // What the page animates: the LFOs, the newest note's envelopes, how many voices sound. Written after each block.
    struct Live
    {
        std::atomic<float> lfoPhase[2] {}, lfoValue[2] {}, ampLevel { 0.0f }, filterLevel { 0.0f };
        std::atomic<int> ampStage { 0 }, filterStage { 0 }, voices { 0 };
    };
    const Live& getLive() const { return live; }

private:
    synth::Engine engine;
    synth::Arp arp;
    bool arpWasOn = false;
    std::atomic<int> arpStepNow { -1 };
    Live live;
    void publishLive();
    void updateArp();
    void playArpEvent (const synth::Arp::Event&);
    ChorusModule chorus;
    DelayModule delay;
    ReverbModule reverb;
    std::vector<float> scratch;
    double tempo = 120.0;

    struct Osc
    {
        std::atomic<float>* wave = nullptr, *table = nullptr, *shape = nullptr, *octave = nullptr, *semi = nullptr, *fine = nullptr,
                          *level = nullptr, *on = nullptr, *unison = nullptr, *detune = nullptr;
    } osc[2];
    struct Lfo
    {
        std::atomic<float>* shape = nullptr, *target = nullptr, *rate = nullptr, *sync = nullptr, *division = nullptr, *amount = nullptr;
    } lfo[2];
    std::atomic<float>* sub = nullptr, *noise = nullptr, *filterType = nullptr, *cutoff = nullptr, *resonance = nullptr, *drive = nullptr,
                      *keyTrack = nullptr, *envAmount = nullptr, *fAttack = nullptr, *fDecay = nullptr, *fSustain = nullptr,
                      *fRelease = nullptr, *attack = nullptr, *decay = nullptr, *sustain = nullptr, *release = nullptr,
                      *velocity = nullptr, *volume = nullptr, *mode = nullptr, *width = nullptr,
                      *glide = nullptr, *arpOn = nullptr, *arpMode = nullptr, *arpDivision = nullptr, *arpOctaves = nullptr,
                      *arpGate = nullptr, *arpHold = nullptr, *arpSteps = nullptr;
    std::array<std::atomic<float>*, synth::Arp::maxSteps> arpStep {};
};

} // namespace diesl
