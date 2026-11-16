#include "Parameters.h"

#include <map>

namespace ampstack
{

const std::array<ModuleInfo, numModules>& moduleInfos()
{
    static const std::array<ModuleInfo, numModules> infos { {
        { Module::gate, "Noise Gate", "GATE", ids::gateOn, 0xff3ec9b6 },
        { Module::comp, "Compressor", "COMP", ids::compOn, 0xff4f9dff },
        { Module::pitch, "Pitch", "PITCH", ids::pitchOn, 0xffa57bff },
        { Module::pedal, "Pedal", "PEDAL", ids::pedalOn, 0xffc9d13e },
        { Module::amp, "Amp", "AMP", ids::ampOn, 0xfff5a524 },
        { Module::cab, "Cabinet IR", "CAB", ids::cabOn, 0xffff7a45 },
        { Module::eq, "Equalizer", "EQ", ids::eqOn, 0xff7bd88f },
        { Module::doubler, "Doubler", "DOUBLE", ids::dblOn, 0xffff6fae },
        { Module::delay, "Delay", "DELAY", ids::dlyOn, 0xff5ec8ff },
        { Module::reverb, "Reverb", "REVERB", ids::revOn, 0xff8f8cff },
        { Module::bass, "Bass Sim", "BASS", ids::bassOn, 0xffe8505b },
    } };
    return infos;
}

const ModuleInfo& infoFor (Module m) { return moduleInfos()[(size_t) m]; }

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using Range = juce::NormalisableRange<float>;
    using Attributes = juce::AudioParameterFloatAttributes;

    juce::String formatDb (float v, int) { return juce::String (v, 1) + " dB"; }
    juce::String formatMs (float v, int) { return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; }
    juce::String formatHz (float v, int)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    }
    juce::String formatPercent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    juce::String formatRatio (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + ":1"; }
    juce::String formatSemitones (float v, int)
    {
        const int s = juce::roundToInt (v);
        return (s > 0 ? "+" : "") + juce::String (s) + " st";
    }

    Range skewed (float min, float max, float centre)
    {
        Range r (min, max);
        r.setSkewForCentre (centre);
        return r;
    }

    void addFloat (Layout& layout, const char* id, const char* name, Range range, float def,
                   juce::String (*format) (float, int))
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def, Attributes().withStringFromValueFunction (format)));
    }

    void addBool (Layout& layout, const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
} // namespace

juce::String parameterHelp (const juce::String& id)
{
    static const std::map<juce::String, juce::String> help {
        { ids::inGain, "How hard your guitar hits the plugin. If the IN meter stays low, turn it up; if it hits red, turn it down." },
        { ids::limOn, "Safety limiter at the very end: catches peaks so the track never clips. Leave it on." },
        { ids::limCeiling, "Highest level the limiter lets through." },
        { ids::outGain, "Overall volume of everything. Use it to match the level of your other tracks." },
        { ids::gateThreshold, "Below this level the sound is muted, which kills hum and hiss between notes. Raise it until the noise is gone, lower it if note endings get cut." },
        { ids::gateAttack, "How fast the gate opens when you hit a string. Fast keeps the pick attack, slower gives a soft swell." },
        { ids::gateRelease, "How fast the gate closes after you stop playing. Short is tight for metal, long lets notes ring out." },
        { ids::compThreshold, "Level where squeezing starts. Lower it for a more even, sustaining sound." },
        { ids::compRatio, "How hard loud notes are pushed down. 2:1 is gentle, 8:1 and more is a strong squash." },
        { ids::compAttack, "How fast the compressor grabs a note. Slower lets the pick attack through." },
        { ids::compRelease, "How fast it lets go again. Faster sounds livelier, slower smoother." },
        { ids::compMakeup, "Brings the volume back up after compressing." },
        { ids::octDown, "Level of the added lower octave." },
        { ids::octUp, "Level of the added higher octave (Octaver mode)." },
        { ids::octDry, "Level of your original guitar next to the octaves." },
        { ids::shiftSemitones, "How far everything is moved: -2 is drop D on a standard tuned guitar, +12 an octave up." },
        { ids::shiftMix, "100 % = only the shifted sound, lower values blend your original back in." },
        { ids::pedalInput, "Drive into the pedal capture: more gives more distortion." },
        { ids::pedalOutput, "Volume coming out of the pedal, like the level knob on a real pedal." },
        { ids::ampInput, "Gain into the amp capture. Up for more crunch and distortion, down for cleaner." },
        { ids::ampOutput, "Volume of the amp. Adjust after changing the gain." },
        { ids::cabLevel, "Volume after the cabinet IR." },
        { ids::eqLowCut, "Removes rumble below this frequency. 80-120 Hz keeps guitars out of the bass's way." },
        { ids::eqLow, "Bass: more for a fuller sound, less if it is boomy." },
        { ids::eqMid1, "Low mids: cut for a tighter, less muddy sound, boost for warmth." },
        { ids::eqMid1Freq, "Which low-mid frequency the Low mid knob works on." },
        { ids::eqMid2, "High mids: boost to cut through the mix, cut if it sounds honky or harsh." },
        { ids::eqMid2Freq, "Which high-mid frequency the High mid knob works on." },
        { ids::eqHigh, "Treble: more for sparkle, less if it is fizzy." },
        { ids::eqHighCut, "Removes fizz above this frequency. 8-10 kHz is typical for distorted guitars." },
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
        { ids::bassLevel, "Volume of the added bass." },
        { ids::bassTone, "Brightness of the bass: low for a round sub, higher for a growly bass." },
        { ids::bassDrive, "Adds grit to the bass so it is heard on small speakers." },
        { ids::guitarLevel, "Volume of your guitar under the bass. Turn it all the way down to play bass lines only." },
    };
    const auto it = help.find (id);
    return it != help.end() ? it->second : juce::String();
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Layout layout;

    addFloat (layout, ids::inGain, "Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addBool (layout, ids::limOn, "Limiter", true);
    addFloat (layout, ids::limCeiling, "Limiter Ceiling", Range (-12.0f, 0.0f, 0.1f), -1.0f, formatDb);
    addFloat (layout, ids::outGain, "Output", Range (-36.0f, 12.0f, 0.1f), 0.0f, formatDb);

    addBool (layout, ids::gateOn, "Gate On", true);
    addFloat (layout, ids::gateThreshold, "Gate Threshold", Range (-90.0f, -20.0f, 0.1f), -60.0f, formatDb);
    addFloat (layout, ids::gateAttack, "Gate Attack", skewed (0.1f, 50.0f, 2.0f), 0.8f, formatMs);
    addFloat (layout, ids::gateRelease, "Gate Release", skewed (5.0f, 500.0f, 60.0f), 60.0f, formatMs);

    addBool (layout, ids::compOn, "Comp On", false);
    addFloat (layout, ids::compThreshold, "Comp Threshold", Range (-50.0f, 0.0f, 0.1f), -24.0f, formatDb);
    addFloat (layout, ids::compRatio, "Comp Ratio", skewed (1.0f, 20.0f, 4.0f), 4.0f, formatRatio);
    addFloat (layout, ids::compAttack, "Comp Attack", skewed (0.1f, 100.0f, 10.0f), 8.0f, formatMs);
    addFloat (layout, ids::compRelease, "Comp Release", skewed (10.0f, 1000.0f, 150.0f), 120.0f, formatMs);
    addFloat (layout, ids::compMakeup, "Comp Makeup", Range (0.0f, 24.0f, 0.1f), 6.0f, formatDb);

    addBool (layout, ids::pitchOn, "Pitch On", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::pitchMode, 1 }, "Pitch Mode",
                                                              juce::StringArray { "Octaver", "Shift", "Sub" }, 0));
    addFloat (layout, ids::octDown, "Octave Down", Range (0.0f, 1.0f), 0.7f, formatPercent);
    addFloat (layout, ids::octUp, "Octave Up", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::octDry, "Octave Dry", Range (0.0f, 1.0f), 1.0f, formatPercent);
    addFloat (layout, ids::shiftSemitones, "Shift", Range (-12.0f, 12.0f, 1.0f), -2.0f, formatSemitones);
    addFloat (layout, ids::shiftMix, "Shift Mix", Range (0.0f, 1.0f), 1.0f, formatPercent);

    addBool (layout, ids::pedalOn, "Pedal On", false);
    addFloat (layout, ids::pedalInput, "Pedal Drive", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::pedalOutput, "Pedal Level", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);

    addBool (layout, ids::ampOn, "Amp On", true);
    addFloat (layout, ids::ampInput, "Amp Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::ampOutput, "Amp Output", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addBool (layout, ids::ampNormalise, "Amp Normalise", true);

    addBool (layout, ids::cabOn, "Cab On", false);
    addFloat (layout, ids::cabLevel, "Cab Level", Range (-24.0f, 12.0f, 0.1f), 0.0f, formatDb);

    addBool (layout, ids::eqOn, "EQ On", true);
    addFloat (layout, ids::eqLowCut, "Low Cut", skewed (20.0f, 400.0f, 80.0f), 70.0f, formatHz);
    addFloat (layout, ids::eqLow, "Low", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::eqMid1, "Low Mid", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::eqMid1Freq, "Low Mid Freq", skewed (150.0f, 1500.0f, 450.0f), 450.0f, formatHz);
    addFloat (layout, ids::eqMid2, "High Mid", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::eqMid2Freq, "High Mid Freq", skewed (800.0f, 6000.0f, 2000.0f), 2000.0f, formatHz);
    addFloat (layout, ids::eqHigh, "High", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::eqHighCut, "High Cut", skewed (2000.0f, 20000.0f, 8000.0f), 12000.0f, formatHz);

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

    return layout;
}

} // namespace ampstack
