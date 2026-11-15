#include "Parameters.h"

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

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Layout layout;

    addFloat (layout, ids::inGain, "Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::outGain, "Output", Range (-36.0f, 12.0f, 0.1f), 0.0f, formatDb);

    addBool (layout, ids::gateOn, "Gate On", true);
    addFloat (layout, ids::gateThreshold, "Gate Threshold", Range (-90.0f, -20.0f, 0.1f), -60.0f, formatDb);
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
    addBool (layout, ids::dlySync, "Delay Sync", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::dlyDivision, 1 }, "Delay Division",
                                                              delayDivisionNames, 1));
    addFloat (layout, ids::dlyFeedback, "Delay Feedback", Range (0.0f, 0.95f), 0.3f, formatPercent);
    addFloat (layout, ids::dlyMix, "Delay Mix", Range (0.0f, 1.0f), 0.25f, formatPercent);
    addFloat (layout, ids::dlyTone, "Delay Tone", skewed (800.0f, 16000.0f, 3500.0f), 4000.0f, formatHz);
    addBool (layout, ids::dlyPingPong, "Delay Ping-Pong", false);

    addBool (layout, ids::revOn, "Reverb On", false);
    addFloat (layout, ids::revSize, "Reverb Size", Range (0.0f, 1.0f), 0.4f, formatPercent);
    addFloat (layout, ids::revPredelay, "Reverb Pre-delay", Range (0.0f, 150.0f, 0.1f), 15.0f, formatMs);
    addFloat (layout, ids::revTone, "Reverb Tone", skewed (1000.0f, 16000.0f, 5000.0f), 6000.0f, formatHz);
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
