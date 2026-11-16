#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ampstack
{

namespace ids
{
    inline constexpr auto inGain = "in_gain";
    inline constexpr auto limOn = "lim_on";
    inline constexpr auto limCeiling = "lim_ceiling";
    inline constexpr auto outGain = "out_gain";

    inline constexpr auto gateOn = "gate_on";
    inline constexpr auto gateThreshold = "gate_threshold";
    inline constexpr auto gateRelease = "gate_release";
    inline constexpr auto gateAttack = "gate_attack";

    inline constexpr auto compOn = "comp_on";
    inline constexpr auto compThreshold = "comp_threshold";
    inline constexpr auto compRatio = "comp_ratio";
    inline constexpr auto compAttack = "comp_attack";
    inline constexpr auto compRelease = "comp_release";
    inline constexpr auto compMakeup = "comp_makeup";

    inline constexpr auto pitchOn = "pitch_on";
    inline constexpr auto pitchMode = "pitch_mode";
    inline constexpr auto octDown = "oct_down";
    inline constexpr auto octUp = "oct_up";
    inline constexpr auto octDry = "oct_dry";
    inline constexpr auto shiftSemitones = "shift_semitones";
    inline constexpr auto shiftMix = "shift_mix";

    inline constexpr auto pedalOn = "pedal_on";
    inline constexpr auto pedalInput = "pedal_input";
    inline constexpr auto pedalOutput = "pedal_output";

    inline constexpr auto ampOn = "amp_on";
    inline constexpr auto ampInput = "amp_input";
    inline constexpr auto ampOutput = "amp_output";
    inline constexpr auto ampNormalise = "amp_normalise";

    inline constexpr auto cabOn = "cab_on";
    inline constexpr auto cabLevel = "cab_level";

    inline constexpr auto eqOn = "eq_on";
    inline constexpr auto eqLowCut = "eq_lowcut";
    inline constexpr auto eqLow = "eq_low";
    inline constexpr auto eqMid1 = "eq_mid1";
    inline constexpr auto eqMid1Freq = "eq_mid1_freq";
    inline constexpr auto eqMid2 = "eq_mid2";
    inline constexpr auto eqMid2Freq = "eq_mid2_freq";
    inline constexpr auto eqHigh = "eq_high";
    inline constexpr auto eqHighCut = "eq_highcut";

    inline constexpr auto dblOn = "dbl_on";
    inline constexpr auto dblMix = "dbl_mix";
    inline constexpr auto dblWidth = "dbl_width";
    inline constexpr auto dblSpread = "dbl_spread";
    inline constexpr auto dblHumanize = "dbl_humanize";

    inline constexpr auto dlyOn = "dly_on";
    inline constexpr auto dlyTime = "dly_time";
    inline constexpr auto dlySync = "dly_sync";
    inline constexpr auto dlyDivision = "dly_division";
    inline constexpr auto dlyFeedback = "dly_feedback";
    inline constexpr auto dlyMix = "dly_mix";
    inline constexpr auto dlyTone = "dly_tone";
    inline constexpr auto dlyPingPong = "dly_pingpong";

    inline constexpr auto revOn = "rev_on";
    inline constexpr auto revSize = "rev_size";
    inline constexpr auto revDecay = "rev_decay";
    inline constexpr auto revPredelay = "rev_predelay";
    inline constexpr auto revTone = "rev_tone";
    inline constexpr auto revMix = "rev_mix";
    inline constexpr auto revLowCut = "rev_lowcut";
    inline constexpr auto revHighCut = "rev_highcut";

    inline constexpr auto bassOn = "bass_on";
    inline constexpr auto bassMode = "bass_mode";
    inline constexpr auto bassLevel = "bass_level";
    inline constexpr auto bassTone = "bass_tone";
    inline constexpr auto bassDrive = "bass_drive";
    inline constexpr auto guitarLevel = "guitar_level";
} // namespace ids

// The blocks of the signal chain, in processing order.
enum class Module { gate, comp, pitch, pedal, amp, cab, eq, doubler, delay, reverb, bass };
inline constexpr int numModules = 11;

// Tempo-synced delay divisions, in quarter notes.
// New entries go at the end: presets store the index.
inline constexpr float delayDivisions[] = { 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f, 1.5f };
inline const juce::StringArray delayDivisionNames { "1/4", "1/8 dotted", "1/8", "1/8 triplet", "1/16", "1/4 dotted" };

struct ModuleInfo
{
    Module module;
    const char* name;
    const char* shortName;
    const char* enableId;
    juce::uint32 colour;
};

const std::array<ModuleInfo, numModules>& moduleInfos();
const ModuleInfo& infoFor (Module m);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// One or two plain sentences per parameter for the hover help: what it does and when to touch it.
juce::String parameterHelp (const juce::String& paramId);

} // namespace ampstack
