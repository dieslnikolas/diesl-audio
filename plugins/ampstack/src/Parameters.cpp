#include "Parameters.h"

#include <map>

namespace ampstack
{

const std::array<BlockInfo, numModules>& moduleInfos()
{
    auto from = [] (Module m, const diesl::ModuleInfo& i) { return BlockInfo { m, i.name, i.shortName, i.enableId, i.colour }; };
    static const std::array<BlockInfo, numModules> infos { {
        from (Module::gate, GateModule::info),
        from (Module::comp, CompModule::info),
        { Module::pitch, "Pitch", "PITCH", ids::pitchOn, 0xffa57bff },
        { Module::pedal, "Pedal", "PEDAL", ids::pedalOn, 0xffc9d13e },
        { Module::amp, "Amp", "AMP", ids::ampOn, 0xfff5a524 },
        { Module::cab, "Cabinet IR", "CAB", ids::cabOn, 0xffff7a45 },
        from (Module::eq, EqModule::info),
        { Module::doubler, "Doubler", "DOUBLE", ids::dblOn, 0xffff6fae },
        { Module::delay, "Delay", "DELAY", ids::dlyOn, 0xff5ec8ff },
        { Module::reverb, "Reverb", "REVERB", ids::revOn, 0xff8f8cff },
    } };
    return infos;
}

const BlockInfo& infoFor (Module m) { return moduleInfos()[(size_t) m]; }

std::optional<diesl::BlockPresetSpec> blockPresetSpec (Module m)
{
    // Delay, reverb and doubler are not shared modules yet; their presets live here until they are.
    switch (m)
    {
        case Module::gate: return diesl::BlockPresetSpec::forModule (GateModule());
        case Module::comp: return diesl::BlockPresetSpec::forModule (CompModule());
        case Module::eq: return diesl::BlockPresetSpec::forModule (EqModule());

        case Module::delay:
            // Division index: 0 1/4, 1 1/8 dotted, 2 1/8, 3 1/8 triplet, 4 1/16, 5 1/4 dotted.
            return diesl::BlockPresetSpec { "Delay", "dly_", ids::dlyOn, {
                { "Slapback", { { ids::dlySync, 0 }, { ids::dlyTime, 110 }, { ids::dlyFeedback, 0.1f }, { ids::dlyMix, 0.25f }, { ids::dlyTone, 3500 } }, "Guitar", "rockabilly, blues" },
                { "Dotted eighth", { { ids::dlySync, 1 }, { ids::dlyDivision, 1 }, { ids::dlyFeedback, 0.35f }, { ids::dlyMix, 0.25f }, { ids::dlyTone, 4500 } }, "Guitar", "U2-style rhythm echo" },
                { "Quarter ping-pong", { { ids::dlySync, 1 }, { ids::dlyDivision, 0 }, { ids::dlyFeedback, 0.4f }, { ids::dlyMix, 0.25f },
                                         { ids::dlyPingPong, 1 } }, "Guitar", "wide leads" },
                { "Ambient trail", { { ids::dlySync, 1 }, { ids::dlyDivision, 5 }, { ids::dlyFeedback, 0.6f }, { ids::dlyMix, 0.3f },
                                     { ids::dlyTone, 2500 }, { ids::dlyPingPong, 1 } }, "Guitar", "post-rock, pads" },
                { "Vocal slap", { { ids::dlySync, 0 }, { ids::dlyTime, 95 }, { ids::dlyFeedback, 0.05f }, { ids::dlyMix, 0.15f }, { ids::dlyTone, 3000 } },
                  "Vox", "rock and punk vocals" },
                { "Vocal throw quarter", { { ids::dlySync, 1 }, { ids::dlyDivision, 0 }, { ids::dlyFeedback, 0.3f }, { ids::dlyMix, 0.18f },
                                       { ids::dlyTone, 3000 }, { ids::dlyPingPong, 1 } }, "Vox", "ends of lines, ballads" },
            } };

        case Module::reverb:
            return diesl::BlockPresetSpec { "Reverb", "rev_", ids::revOn, {
                { "Small room", { { ids::revSize, 0.2f }, { ids::revDecay, 0.6f }, { ids::revPredelay, 5 }, { ids::revTone, 7000 }, { ids::revMix, 0.18f } }, "Guitar", "rhythm, natural space" },
                { "Plate", { { ids::revSize, 0.45f }, { ids::revDecay, 1.8f }, { ids::revPredelay, 20 }, { ids::revTone, 9000 },
                             { ids::revLowCut, 250 }, { ids::revHighCut, 12000 }, { ids::revMix, 0.22f } }, "Guitar", "cleans, leads" },
                { "Hall", { { ids::revSize, 0.8f }, { ids::revDecay, 3.0f }, { ids::revPredelay, 30 }, { ids::revTone, 5500 }, { ids::revMix, 0.25f } }, "Guitar", "ballads, big leads" },
                { "Ambient wash", { { ids::revSize, 1.0f }, { ids::revDecay, 7.0f }, { ids::revPredelay, 60 }, { ids::revTone, 4000 },
                                    { ids::revLowCut, 300 }, { ids::revHighCut, 7000 }, { ids::revMix, 0.4f } }, "Guitar", "ambient, swells" },
                { "Vocal plate", { { ids::revSize, 0.4f }, { ids::revDecay, 1.6f }, { ids::revPredelay, 40 }, { ids::revTone, 8000 },
                                   { ids::revLowCut, 300 }, { ids::revHighCut, 10000 }, { ids::revMix, 0.15f } }, "Vox", "most lead vocals" },
                { "Vocal room", { { ids::revSize, 0.25f }, { ids::revDecay, 0.7f }, { ids::revPredelay, 10 }, { ids::revTone, 7000 },
                                  { ids::revLowCut, 250 }, { ids::revMix, 0.12f } }, "Vox", "dry, close, punk" },
                // Real space (#7): the OpenAIR spaces of the sound kit, as measured (Size 50 %, Decay at the top).
                { "Real room", { { ids::revMode, 1 }, { ids::revSize, 0.5f }, { ids::revDecay, 10 }, { ids::revPredelay, 0 },
                                 { ids::revTone, 8000 }, { ids::revLowCut, 150 }, { ids::revHighCut, 12000 }, { ids::revMix, 0.15f } },
                  "Guitar", "rhythm, a natural room", "@Spaces/Terrys Typing Room|terrys_typing_ortf" },
                { "Real chamber", { { ids::revMode, 1 }, { ids::revSize, 0.5f }, { ids::revDecay, 10 }, { ids::revPredelay, 10 },
                                    { ids::revTone, 7000 }, { ids::revLowCut, 250 }, { ids::revHighCut, 10000 }, { ids::revMix, 0.18f } },
                  "Guitar", "cleans, vintage leads", "@Spaces/Stairway York|stairwell_ortf" },
                { "Real hall", { { ids::revMode, 1 }, { ids::revSize, 0.5f }, { ids::revDecay, 10 }, { ids::revPredelay, 20 },
                                 { ids::revTone, 6000 }, { ids::revLowCut, 200 }, { ids::revHighCut, 10000 }, { ids::revMix, 0.22f } },
                  "Guitar", "ballads, big chords", "@Spaces/Spokane Womans Club|spokane_womans_club_ir" },
                { "Cathedral", { { ids::revMode, 1 }, { ids::revSize, 0.5f }, { ids::revDecay, 10 }, { ids::revPredelay, 30 },
                                 { ids::revTone, 4500 }, { ids::revLowCut, 300 }, { ids::revHighCut, 8000 }, { ids::revMix, 0.3f } },
                  "Guitar", "ambient, swells", "@Spaces/York Minster|minster1_000_ortf_48k" },
                { "Vocal real hall", { { ids::revMode, 1 }, { ids::revSize, 0.5f }, { ids::revDecay, 2.5f }, { ids::revPredelay, 50 },
                                       { ids::revTone, 7000 }, { ids::revLowCut, 300 }, { ids::revHighCut, 10000 }, { ids::revMix, 0.12f } },
                  "Vox", "ballads, long notes", "@Spaces/Spokane Womans Club|spokane_womans_club_ir" },
            } };

        case Module::doubler:
            return diesl::BlockPresetSpec { "Doubler", "dbl_", ids::dblOn, {
                { "Tight double", { { ids::dblMix, 0.8f }, { ids::dblWidth, 1.0f }, { ids::dblSpread, 10 }, { ids::dblHumanize, 0.25f } }, "Guitar", "rhythm, punk walls" },
                { "Loose double", { { ids::dblMix, 0.7f }, { ids::dblWidth, 1.0f }, { ids::dblSpread, 25 }, { ids::dblHumanize, 0.8f } }, "Guitar", "big indie chords" },
                { "Subtle widen", { { ids::dblMix, 0.4f }, { ids::dblWidth, 0.6f }, { ids::dblSpread, 14 }, { ids::dblHumanize, 0.4f } }, "Guitar", "cleans, a touch of width" },
                { "Vocal double", { { ids::dblMix, 0.5f }, { ids::dblWidth, 0.8f }, { ids::dblSpread, 18 }, { ids::dblHumanize, 0.6f } },
                  "Vox", "choruses, backing vocals" },
            } };

        default: return std::nullopt;
    }
}

namespace
{
    using namespace diesl::params;

    juce::String formatSemitones (float v, int)
    {
        // Whole semitones as "-2 st"; a free (Steps off) position with one decimal.
        const bool whole = std::abs (v - std::round (v)) < 0.05f;
        const auto text = whole ? juce::String (juce::roundToInt (v)) : juce::String (v, 1);
        return (v > 0.05f ? "+" : "") + text + " st";
    }

} // namespace

juce::String parameterHelp (const juce::String& id)
{
    static const std::map<juce::String, juce::String> help {
        { ids::inGain, "How hard your guitar hits the plugin. If the IN meter stays low, turn it up; if it hits red, turn it down." },
        { ids::limOn, "Safety limiter at the very end: catches peaks so the track never clips. Leave it on." },
        { ids::limCeiling, "Highest level the limiter lets through." },
        { ids::outGain, "Overall volume of everything. Use it to match the level of your other tracks." },
        { ids::octDown, "Level of the added lower octave." },
        { ids::octUp, "Level of the added higher octave (Octaver mode)." },
        { ids::octDry, "Level of your original guitar next to the octaves." },
        { ids::shiftSemitones, "How far the shifted sound is moved, in semitones: -12 is an octave down (a bass line from your guitar), -2 drop D, -5 or +7 a harmony a fourth below or a fifth above, +12 an octave up." },
        { ids::shiftGlide, "How long a change of Interval takes. 0 jumps at once, 50-150 ms is a quick whammy bend, longer is a slow dive." },
        { ids::shiftMix, "0 % = only your guitar, 50 % = guitar and shifted sound equally loud, 100 % = only the shifted sound (drop tuning, bass only)." },
        { ids::pitchTone, "Darkens the shifted sound only. 400-800 Hz turns an octave down into a round bass, fully open keeps it as bright as the guitar." },
        { ids::pedalInput, "Drive into the pedal capture: more gives more distortion." },
        { ids::pedalOutput, "Volume coming out of the pedal, like the level knob on a real pedal." },
        { ids::ampInput, "Gain into the amp capture. Up for more crunch and distortion, down for cleaner." },
        { ids::ampOutput, "Volume of the amp. Adjust after changing the gain." },
        { ids::ampStep, "Steps through the captures of this pack, from the cleanest to the most gain. Input stays as the fine trim on top." },
        { ids::cabLevel, "Volume after the cabinet IR." },
        { ids::cabMic, "Moves the mic across the speaker: towards the centre is brighter and more direct, towards the edge darker and rounder. The middle is the IR as measured." },
        { ids::cabDistance, "Backs the mic off the cabinet: less boom from up close, and a touch of the floor's reflection." },
        { ids::cabResonance, "The cabinet's low thump around 110 Hz: more for a bigger, closed-back feel, less for a tighter low end." },
        { ids::dblMix, "How loud the doubled copies are. 100 % sounds like two guitarists left and right." },
        { ids::dblWidth, "How far apart the copies are spread left and right." },
        { ids::dblSpread, "Time gap between the copies. Short is tight, long sounds looser." },
        { ids::dblHumanize, "How much the copies drift in timing and pitch, like a real second take." },
        { ids::dlyTime, "Time between echoes (used when Tempo sync is off)." },
        { ids::dlyDivision, "Echo spacing in notes when Tempo sync is on; 1/8 dotted is the classic rhythmic delay." },
        { ids::dlyFeedback, "How many echoes you hear: low = one or two, high = a long trail." },
        { ids::dlyMix, "How loud the echoes are compared to your guitar." },
        { ids::dlyTone, "Darkens the echoes so they sit behind the guitar instead of fighting it." },
        { ids::revSize, "Size of the space: small for a booth or room, large for a hall. Bigger also spreads the echoes further apart." },
        { ids::revDecay, "How long the reverb rings after you stop: under 1 s for a room, 2-4 s for a hall." },
        { ids::revPredelay, "Small gap before the reverb starts, keeps the attack clear." },
        { ids::revTone, "Brightness of the reverb tail. Lower is darker and softer." },
        { ids::revMix, "How much reverb you hear." },
        { ids::revLowCut, "Removes low end from the reverb only, so the space does not muddy the guitar." },
        { ids::revHighCut, "Removes the top from the reverb only, for a darker, less splashy space." },
        { ids::revMode, "Algorithmic: a smooth synthetic room you can shape freely. Real space: a measured room, hall or "
                        "cathedral from the OpenAIR library (download them in the Sound kit)." },
        { ids::bassLevel, "Volume of the added bass." },
        { ids::bassTone, "Brightness of the bass: low for a round sub, higher for a growly bass." },
        { ids::bassDrive, "Adds grit to the bass so it is heard on small speakers." },
        { ids::guitarLevel, "Volume of your guitar under the bass. Turn it all the way down to play bass lines only." },
    };
    if (const auto it = help.find (id); it != help.end())
        return it->second;
    for (auto* moduleHelp : { &GateModule::help, &CompModule::help, &EqModule::help })
        if (auto text = moduleHelp (id); text.isNotEmpty())
            return text;
    return {};
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Layout layout;

    addFloat (layout, ids::inGain, "Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addBool (layout, ids::limOn, "Limiter", true);
    addFloat (layout, ids::limCeiling, "Limiter Ceiling", Range (-12.0f, 0.0f, 0.1f), -1.0f, formatDb);
    addFloat (layout, ids::outGain, "Output", Range (-36.0f, 12.0f, 0.1f), 0.0f, formatDb);

    GateModule().addParameters (layout);
    CompModule().addParameters (layout);

    addBool (layout, ids::pitchOn, "Pitch On", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::pitchMode, 1 }, "Pitch Mode",
                                                              juce::StringArray { "Octaver", "Shift", "Sub", "Bass" }, 1));
    addFloat (layout, ids::octDown, "Octave Down", Range (0.0f, 1.0f), 0.7f, formatPercent);
    addFloat (layout, ids::octUp, "Octave Up", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::octDry, "Octave Dry", Range (0.0f, 1.0f), 1.0f, formatPercent);
    addFloat (layout, ids::shiftSemitones, "Shift", Range (-12.0f, 12.0f, 1.0f), -12.0f, formatSemitones);
    addFloat (layout, ids::shiftMix, "Shift Mix", Range (0.0f, 1.0f), 0.5f, formatPercent);

    addBool (layout, ids::pedalOn, "Pedal On", false);
    addFloat (layout, ids::pedalInput, "Pedal Drive", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::pedalOutput, "Pedal Level", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);

    addBool (layout, ids::ampOn, "Amp On", true);
    addFloat (layout, ids::ampInput, "Amp Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::ampOutput, "Amp Output", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addBool (layout, ids::ampNormalise, "Amp Normalise", true);

    addBool (layout, ids::cabOn, "Cab On", false);
    addFloat (layout, ids::cabLevel, "Cab Level", Range (-24.0f, 12.0f, 0.1f), 0.0f, formatDb);

    EqModule().addParameters (layout);

    addBool (layout, ids::dblOn, "Doubler On", false);
    addFloat (layout, ids::dblMix, "Double Mix", Range (0.0f, 1.0f), 0.7f, formatPercent);
    addFloat (layout, ids::dblWidth, "Double Width", Range (0.0f, 1.0f), 1.0f, formatPercent);
    addFloat (layout, ids::dblSpread, "Double Spread", skewed (5.0f, 40.0f, 15.0f), 16.0f, formatMs);
    addFloat (layout, ids::dblHumanize, "Double Humanize", Range (0.0f, 1.0f), 0.5f, formatPercent);

    addBool (layout, ids::dlyOn, "Delay On", false);
    addFloat (layout, ids::dlyTime, "Delay Time", skewed (20.0f, 2000.0f, 350.0f), 380.0f, formatMs);
    addBool (layout, ids::dlySync, "Delay Sync", true);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::dlyDivision, 1 }, "Delay Division",
                                                              delayDivisionNames, 5));
    addFloat (layout, ids::dlyFeedback, "Delay Feedback", Range (0.0f, 0.95f), 0.3f, formatPercent);
    addFloat (layout, ids::dlyMix, "Delay Mix", Range (0.0f, 1.0f), 0.25f, formatPercent);
    addFloat (layout, ids::dlyTone, "Delay Tone", skewed (800.0f, 16000.0f, 3500.0f), 4000.0f, formatHz);
    addBool (layout, ids::dlyPingPong, "Delay Ping-Pong", false);

    addBool (layout, ids::revOn, "Reverb On", false);
    addFloat (layout, ids::revSize, "Reverb Size", Range (0.0f, 1.0f), 0.4f, formatPercent);
    addFloat (layout, ids::revDecay, "Reverb Decay", skewed (0.2f, 10.0f, 1.5f), 1.5f,
              [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; });
    addFloat (layout, ids::revPredelay, "Reverb Pre-delay", Range (0.0f, 150.0f, 0.1f), 15.0f, formatMs);
    addFloat (layout, ids::revTone, "Reverb Tone", skewed (1000.0f, 16000.0f, 5000.0f), 6000.0f, formatHz);
    addFloat (layout, ids::revLowCut, "Reverb Low Cut", skewed (20.0f, 1000.0f, 200.0f), 150.0f, formatHz);
    addFloat (layout, ids::revHighCut, "Reverb High Cut", skewed (1000.0f, 20000.0f, 6000.0f), 9000.0f, formatHz);
    addFloat (layout, ids::revMix, "Reverb Mix", Range (0.0f, 1.0f), 0.2f, formatPercent);

    addBool (layout, ids::bassOn, "Bass On", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::bassMode, 1 }, "Bass Mode",
                                                              juce::StringArray { "Clean (single notes)", "Chords (lo-fi)" }, 0));
    addFloat (layout, ids::bassLevel, "Bass Level", Range (-36.0f, 12.0f, 0.1f), -6.0f, formatDb);
    addFloat (layout, ids::bassTone, "Bass Tone", skewed (120.0f, 1500.0f, 400.0f), 400.0f, formatHz);
    addFloat (layout, ids::bassDrive, "Bass Drive", Range (0.0f, 1.0f), 0.3f, formatPercent);
    addFloat (layout, ids::guitarLevel, "Guitar Level", Range (-60.0f, 6.0f, 0.1f), 0.0f, formatDb);

    // New parameters go at the end, so hosts keep their automation indices.
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { ids::ampStep, 1 }, "Amp Gain Step", 1, maxPackSteps, 1));
    addBool (layout, ids::shiftSteps, "Shift Steps", true);
    addFloat (layout, ids::shiftGlide, "Shift Glide", skewed (0.0f, 1000.0f, 150.0f), 60.0f, formatMs);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::revMode, 1 }, "Reverb Mode",
                                                              juce::StringArray { "Algorithmic", "Real space" }, 0));
    addFloat (layout, ids::pitchTone, "Pitch Tone", skewed (200.0f, 20000.0f, 1500.0f), 20000.0f,
              [] (float v, int) { return v >= 19900.0f ? juce::String ("Open") : (v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000.0f, 1) + " kHz"); });
    addFloat (layout, ids::cabMic, "Cab Mic Position", Range (0.0f, 1.0f), 0.5f, [] (float v, int) {
        const int off = juce::roundToInt (std::abs (v - 0.5f) * 200.0f);
        return off == 0 ? juce::String ("As measured") : juce::String (v < 0.5f ? "Centre " : "Edge ") + juce::String (off) + " %";
    });
    addFloat (layout, ids::cabDistance, "Cab Mic Distance", Range (0.0f, 1.0f), 0.0f,
              [] (float v, int) { return v < 0.005f ? juce::String ("As measured") : juce::String (juce::roundToInt (v * 100.0f)) + " % back"; });
    addFloat (layout, ids::cabResonance, "Cab Resonance", Range (-6.0f, 6.0f, 0.1f), 0.0f, formatDb);

    return layout;
}

} // namespace ampstack
