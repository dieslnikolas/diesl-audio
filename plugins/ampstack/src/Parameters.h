#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ampstack
{

namespace ids
{
    inline constexpr auto inGain = "in_gain";
    inline constexpr auto outGain = "out_gain";

    inline constexpr auto gateOn = "gate_on";
    inline constexpr auto gateThreshold = "gate_threshold";
    inline constexpr auto gateRelease = "gate_release";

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

    inline constexpr auto bassOn = "bass_on";
    inline constexpr auto bassLevel = "bass_level";
    inline constexpr auto bassTone = "bass_tone";
    inline constexpr auto bassDrive = "bass_drive";
    inline constexpr auto guitarLevel = "guitar_level";
} // namespace ids

// The blocks of the signal chain, in processing order.
enum class Module { gate, comp, pitch, amp, cab, eq, doubler, bass };
inline constexpr int numModules = 8;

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

} // namespace ampstack
