#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

#include "dsp/Shared.h"
#include "shared/presets/BlockPresets.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/gate/GateModule.h"

namespace ampstack
{

namespace ids
{
    inline constexpr auto inGain = "in_gain";
    inline constexpr auto limOn = "lim_on";
    inline constexpr auto limCeiling = "lim_ceiling";
    inline constexpr auto outGain = "out_gain";

    // Gate, compressor and EQ are shared modules (shared/modules); their ids live there.
    inline constexpr auto gateOn = GateModule::ids::on;
    inline constexpr auto gateThreshold = GateModule::ids::threshold;
    inline constexpr auto gateRelease = GateModule::ids::release;
    inline constexpr auto gateAttack = GateModule::ids::attack;

    inline constexpr auto compOn = CompModule::ids::on;
    inline constexpr auto compThreshold = CompModule::ids::threshold;
    inline constexpr auto compRatio = CompModule::ids::ratio;
    inline constexpr auto compAttack = CompModule::ids::attack;
    inline constexpr auto compRelease = CompModule::ids::release;
    inline constexpr auto compMakeup = CompModule::ids::makeup;

    inline constexpr auto pitchOn = "pitch_on";
    inline constexpr auto pitchMode = "pitch_mode";
    inline constexpr auto octDown = "oct_down";
    inline constexpr auto octUp = "oct_up";
    inline constexpr auto octDry = "oct_dry";
    inline constexpr auto shiftSemitones = "shift_semitones";
    inline constexpr auto shiftMix = "shift_mix";
    inline constexpr auto shiftSteps = "shift_steps";
    inline constexpr auto shiftGlide = "shift_glide";

    inline constexpr auto pedalOn = "pedal_on";
    inline constexpr auto pedalInput = "pedal_input";
    inline constexpr auto pedalOutput = "pedal_output";

    inline constexpr auto ampOn = "amp_on";
    inline constexpr auto ampInput = "amp_input";
    inline constexpr auto ampOutput = "amp_output";
    inline constexpr auto ampNormalise = "amp_normalise";
    // Gain step through a capture pack (Library::Pack), 1-based; ignored when the capture is not in a pack.
    inline constexpr auto ampStep = "amp_step";

    inline constexpr auto cabOn = "cab_on";
    inline constexpr auto cabLevel = "cab_level";
    // Mic on the cabinet (issue #29): 0 centre .. 0.5 as measured .. 1 edge; 0 close .. 1 backed off; low bump in dB.
    inline constexpr auto cabMic = "cab_mic";
    inline constexpr auto cabDistance = "cab_distance";
    inline constexpr auto cabResonance = "cab_resonance";

    inline constexpr auto eqOn = EqModule::ids::on;
    inline constexpr auto eqLowCut = EqModule::ids::lowCut;
    inline constexpr auto eqLow = EqModule::ids::low;
    inline constexpr auto eqMid1 = EqModule::ids::mid1;
    inline constexpr auto eqMid1Freq = EqModule::ids::mid1Freq;
    inline constexpr auto eqMid2 = EqModule::ids::mid2;
    inline constexpr auto eqMid2Freq = EqModule::ids::mid2Freq;
    inline constexpr auto eqHigh = EqModule::ids::high;
    inline constexpr auto eqHighCut = EqModule::ids::highCut;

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
    // 0 = algorithmic, 1 = real space (convolution with an OpenAIR IR from the Spaces folder).
    inline constexpr auto revMode = "rev_mode";
    inline constexpr auto pitchTone = "pitch_tone";

    inline constexpr auto bassOn = "bass_on";
    inline constexpr auto bassMode = "bass_mode";
    inline constexpr auto bassLevel = "bass_level";
    inline constexpr auto bassTone = "bass_tone";
    inline constexpr auto bassDrive = "bass_drive";
    inline constexpr auto guitarLevel = "guitar_level";
} // namespace ids

// The blocks of the signal chain, in processing order.
// Pitch has one mode since issue #17 (shift_semitones, shift_mix, shift_glide, pitch_tone). pitch_mode, oct_*,
// shift_steps, bass_* and guitar_level stay as unused parameters: old presets and projects carry them and
// are mapped onto the new controls when they load.
enum class Module { gate, comp, pitch, pedal, amp, cab, eq, doubler, delay, reverb };
inline constexpr int numModules = 10;

// Most captures a pack can step through with the amp's Gain.
inline constexpr int maxPackSteps = 32;

// Tempo-synced delay divisions, in quarter notes.
// New entries go at the end: presets store the index.
inline constexpr float delayDivisions[] = { 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f, 1.5f };
inline const juce::StringArray delayDivisionNames { "1/4", "1/8 dotted", "1/8", "1/8 triplet", "1/16", "1/4 dotted" };

struct BlockInfo
{
    Module module;
    const char* name;
    const char* shortName;
    const char* enableId;
    juce::uint32 colour;
};

const std::array<BlockInfo, numModules>& moduleInfos();
const BlockInfo& infoFor (Module m);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Which blocks have their own presets (BlockPresets), with their shipped ones; empty for the others.
std::optional<diesl::BlockPresetSpec> blockPresetSpec (Module m);

// One or two plain sentences per parameter for the hover help: what it does and when to touch it.
// Covers the shared modules too.
juce::String parameterHelp (const juce::String& paramId);

} // namespace ampstack
