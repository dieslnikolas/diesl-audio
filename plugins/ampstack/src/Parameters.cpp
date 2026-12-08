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
        from (Module::pitch, PitchModule::info),
        { Module::pedal, "Pedal", "PEDAL", ids::pedalOn, 0xffc9d13e },
        { Module::amp, "Amp", "AMP", ids::ampOn, 0xfff5a524 },
        { Module::cab, "Cabinet IR", "CAB", ids::cabOn, 0xffff7a45 },
        from (Module::eq, EqModule::info),
        from (Module::doubler, DoublerModule::info),
        from (Module::delay, DelayModule::info),
        from (Module::reverb, ReverbModule::info),
    } };
    return infos;
}

const BlockInfo& infoFor (Module m) { return moduleInfos()[(size_t) m]; }

std::optional<diesl::BlockPresetSpec> blockPresetSpec (Module m)
{
    switch (m)
    {
        case Module::gate: return diesl::BlockPresetSpec::forModule (GateModule());
        case Module::comp: return diesl::BlockPresetSpec::forModule (CompModule());
        case Module::eq: return diesl::BlockPresetSpec::forModule (EqModule());
        case Module::pitch: return diesl::BlockPresetSpec::forModule (PitchModule());
        case Module::doubler: return diesl::BlockPresetSpec::forModule (DoublerModule());
        case Module::delay: return diesl::BlockPresetSpec::forModule (DelayModule());
        // Without building a ReverbModule (it starts a loader thread); the page wires the space in.
        case Module::reverb: return diesl::BlockPresetSpec { "Reverb", "rev_", ids::revOn, ReverbModule::factoryPresets() };
        default: return std::nullopt;
    }
}

namespace
{
    using namespace diesl::params;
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
        { ids::pedalInput, "Drive into the pedal capture: more gives more distortion." },
        { ids::pedalOutput, "Volume coming out of the pedal, like the level knob on a real pedal." },
        { "pedal2_input", "Drive into the pedal capture: more gives more distortion." },
        { "pedal2_output", "Volume coming out of the pedal, like the level knob on a real pedal." },
        { "pedal3_input", "Drive into the pedal capture: more gives more distortion." },
        { "pedal3_output", "Volume coming out of the pedal, like the level knob on a real pedal." },
        { ids::ampInput, "Gain into the amp capture. Up for more crunch and distortion, down for cleaner." },
        { ids::ampOutput, "Volume of the amp. Adjust after changing the gain." },
        { ids::ampStep, "Steps through the captures of this pack, from the cleanest to the most gain. Input stays as the fine trim on top." },
        { ids::cabLevel, "Volume after the cabinet IR." },
        { ids::cabMic, "Moves the mic across the speaker: towards the centre is brighter and more direct, towards the edge darker and rounder. The middle is the IR as measured." },
        { ids::cabDistance, "Backs the mic off the cabinet: less boom from up close, and a touch of the floor's reflection." },
        { ids::cabResonance, "The cabinet's low thump around 110 Hz: more for a bigger, closed-back feel, less for a tighter low end." },
        { ids::bassLevel, "Volume of the added bass." },
        { ids::bassTone, "Brightness of the bass: low for a round sub, higher for a growly bass." },
        { ids::bassDrive, "Adds grit to the bass so it is heard on small speakers." },
        { ids::guitarLevel, "Volume of your guitar under the bass. Turn it all the way down to play bass lines only." },
    };
    if (const auto it = help.find (id); it != help.end())
        return it->second;
    for (auto* moduleHelp : { &GateModule::help, &CompModule::help, &EqModule::help, &PitchModule::help, &DoublerModule::help,
                              &DelayModule::help, &ReverbModule::help })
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
    for (auto id : { CompModule::ids::on, CompModule::ids::threshold, CompModule::ids::ratio, CompModule::ids::attack,
                     CompModule::ids::release, CompModule::ids::makeup })
        CompModule::addParameter (layout, id);

    PitchModule::addParameter (layout, ids::pitchOn);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::pitchMode, 1 }, "Pitch Mode",
                                                              juce::StringArray { "Octaver", "Shift", "Sub", "Bass" }, 1));
    addFloat (layout, ids::octDown, "Octave Down", Range (0.0f, 1.0f), 0.7f, formatPercent);
    addFloat (layout, ids::octUp, "Octave Up", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::octDry, "Octave Dry", Range (0.0f, 1.0f), 1.0f, formatPercent);
    PitchModule::addParameter (layout, ids::shiftSemitones);
    PitchModule::addParameter (layout, ids::shiftMix);

    addBool (layout, ids::pedalOn, "Pedal On", false);
    addFloat (layout, ids::pedalInput, "Pedal Drive", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::pedalOutput, "Pedal Level", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    // Slot 1's drive and level are the two above; each slot is on by default, so the PEDAL block alone decides.
    for (int i = 0; i < numPedals; ++i)
    {
        const auto name = [i] (const char* what) { return "Pedal " + juce::String (i + 1) + " " + what; };
        addBool (layout, ids::pedalSlotOn[i], name ("On").toRawUTF8(), true);
        if (i > 0)
        {
            addFloat (layout, ids::pedalSlotInput[i], name ("Drive").toRawUTF8(), Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
            addFloat (layout, ids::pedalSlotOutput[i], name ("Level").toRawUTF8(), Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
        }
    }

    addBool (layout, ids::ampOn, "Amp On", true);
    addFloat (layout, ids::ampInput, "Amp Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::ampOutput, "Amp Output", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addBool (layout, ids::ampNormalise, "Amp Normalise", true);

    addBool (layout, ids::cabOn, "Cab On", false);
    addFloat (layout, ids::cabLevel, "Cab Level", Range (-24.0f, 12.0f, 0.1f), 0.0f, formatDb);

    EqModule::addCoreParameters (layout);

    {
        DoublerModule doubler;
        doubler.returnAvailable = false; // Return is for ADT tracks in a DAW, not a block in the chain
        doubler.addParameters (layout);
    }
    DelayModule::addCoreParameters (layout);
    for (auto id : { ids::revOn, ids::revSize, ids::revDecay, ids::revPredelay, ids::revTone, ids::revLowCut, ids::revHighCut, ids::revMix })
        ReverbModule::addParameter (layout, id);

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
    PitchModule::addParameter (layout, ids::shiftGlide);
    ReverbModule::addParameter (layout, ids::revMode);
    PitchModule::addParameter (layout, ids::pitchTone);
    EqModule::addSteepParameter (layout);
    addFloat (layout, ids::cabMic, "Cab Mic Position", Range (0.0f, 1.0f), 0.5f, [] (float v, int) {
        const int off = juce::roundToInt (std::abs (v - 0.5f) * 200.0f);
        return off == 0 ? juce::String ("As measured") : juce::String (v < 0.5f ? "Centre " : "Edge ") + juce::String (off) + " %";
    });
    addFloat (layout, ids::cabDistance, "Cab Mic Distance", Range (0.0f, 1.0f), 0.0f,
              [] (float v, int) { return v < 0.005f ? juce::String ("As measured") : juce::String (juce::roundToInt (v * 100.0f)) + " % back"; });
    addFloat (layout, ids::cabResonance, "Cab Resonance", Range (-6.0f, 6.0f, 0.1f), 0.0f, formatDb);

    // Compressor characters and parallel mix (#27); ducking is there for the Diesl Comp's sidechain only.
    for (auto id : { CompModule::ids::type, CompModule::ids::mix, CompModule::ids::sidechain })
        CompModule::addParameter (layout, id);
    // Ducking of the delay and the reverb.
    DelayModule::addDuckParameters (layout);
    ReverbModule::addParameter (layout, ids::revDuck);
    ReverbModule::addParameter (layout, ids::revDuckRelease);
    // Dynamic EQ bands.
    EqModule::addDynamicParameters (layout);
    // Gated reverb.
    ReverbModule::addParameter (layout, ReverbModule::ids::gate);

    return layout;
}

} // namespace ampstack
