#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

#include "dsp/Shared.h"
#include "shared/presets/BlockPresets.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/delay/DelayModule.h"
#include "shared/modules/doubler/DoublerModule.h"
#include "shared/modules/pitch/PitchModule.h"
#include "shared/modules/reverb/ReverbModule.h"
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

    // Gate, compressor, pitch, EQ, doubler, delay and reverb are shared modules (shared/modules); their ids live there.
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

    inline constexpr auto pitchOn = PitchModule::ids::on;
    inline constexpr auto pitchMode = "pitch_mode";
    inline constexpr auto octDown = "oct_down";
    inline constexpr auto octUp = "oct_up";
    inline constexpr auto octDry = "oct_dry";
    inline constexpr auto shiftSemitones = PitchModule::ids::semitones;
    inline constexpr auto shiftMix = PitchModule::ids::mix;
    inline constexpr auto shiftSteps = "shift_steps";
    inline constexpr auto shiftGlide = PitchModule::ids::glide;

    inline constexpr auto pedalOn = "pedal_on";
    inline constexpr auto pedalInput = "pedal_input";
    inline constexpr auto pedalOutput = "pedal_output";
    // The pedalboard (#4): per slot on, drive and level. Slot 1 keeps the ids of the single pedal it was, so
    // older presets and projects land on it.
    inline constexpr const char* pedalSlotOn[] { "pedal1_on", "pedal2_on", "pedal3_on" };
    inline constexpr const char* pedalSlotInput[] { pedalInput, "pedal2_input", "pedal3_input" };
    inline constexpr const char* pedalSlotOutput[] { pedalOutput, "pedal2_output", "pedal3_output" };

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

    inline constexpr auto dblOn = DoublerModule::ids::on;
    inline constexpr auto dblMix = DoublerModule::ids::mix;
    inline constexpr auto dblWidth = DoublerModule::ids::width;
    inline constexpr auto dblSpread = DoublerModule::ids::spread;
    inline constexpr auto dblHumanize = DoublerModule::ids::humanize;

    inline constexpr auto dlyOn = DelayModule::ids::on;
    inline constexpr auto dlyTime = DelayModule::ids::time;
    inline constexpr auto dlySync = DelayModule::ids::sync;
    inline constexpr auto dlyDivision = DelayModule::ids::division;
    inline constexpr auto dlyFeedback = DelayModule::ids::feedback;
    inline constexpr auto dlyMix = DelayModule::ids::mix;
    inline constexpr auto dlyTone = DelayModule::ids::tone;
    inline constexpr auto dlyPingPong = DelayModule::ids::pingPong;

    inline constexpr auto revOn = ReverbModule::ids::on;
    inline constexpr auto revSize = ReverbModule::ids::size;
    inline constexpr auto revDecay = ReverbModule::ids::decay;
    inline constexpr auto revPredelay = ReverbModule::ids::predelay;
    inline constexpr auto revTone = ReverbModule::ids::tone;
    inline constexpr auto revMix = ReverbModule::ids::mix;
    inline constexpr auto revLowCut = ReverbModule::ids::lowCut;
    inline constexpr auto revHighCut = ReverbModule::ids::highCut;
    // 0 = algorithmic, 1 = real space (convolution with an OpenAIR IR from the Spaces folder).
    inline constexpr auto revMode = ReverbModule::ids::mode;
    inline constexpr auto revDuck = ReverbModule::ids::duck;
    inline constexpr auto revDuckRelease = ReverbModule::ids::duckRelease;
    inline constexpr auto pitchTone = PitchModule::ids::tone;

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

// Pedals on the board of the PEDAL block, in series (#4).
inline constexpr int numPedals = 3;

// Most captures a pack can step through with the amp's Gain.
inline constexpr int maxPackSteps = 32;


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
