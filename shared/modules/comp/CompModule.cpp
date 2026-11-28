#include "CompModule.h"

#include "shared/modules/dynamics/DynamicsGraph.h"
#include "shared/ui/ModulePage.h"

namespace diesl
{

const ModuleInfo CompModule::info {
    "Compressor", "COMP", "Diesl Comp",
    "Evens out dynamics: Clean, Opto, FET, Bus glue, Leveler + peaks or Limiter, with parallel Mix. Pick a preset and play.",
    ids::on, 0xff4f9dff
};

const juce::StringArray& CompModule::typeNames()
{
    static const juce::StringArray names { "Clean", "Opto", "FET", "Bus glue", "Leveler + peaks", "Limiter", "Peaks + leveler" };
    return names;
}

void CompModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    for (auto id : { ids::on, ids::threshold, ids::ratio, ids::attack, ids::release, ids::makeup, ids::type, ids::mix, ids::sidechain })
        addParameter (layout, id);
}

void CompModule::addParameter (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const juce::String& id)
{
    using namespace params;
    if (id == ids::on)
        addBool (layout, ids::on, "Comp On", false);
    else if (id == ids::threshold)
        addFloat (layout, ids::threshold, "Comp Threshold", Range (-50.0f, 0.0f, 0.1f), -24.0f, formatDb);
    else if (id == ids::ratio)
        addFloat (layout, ids::ratio, "Comp Ratio", skewed (1.0f, 20.0f, 4.0f), 4.0f, formatRatio);
    else if (id == ids::attack)
        addFloat (layout, ids::attack, "Comp Attack", skewed (0.1f, 100.0f, 10.0f), 8.0f, formatMs);
    else if (id == ids::release)
        addFloat (layout, ids::release, "Comp Release", skewed (10.0f, 1000.0f, 150.0f), 120.0f, formatMs);
    else if (id == ids::makeup)
        addFloat (layout, ids::makeup, "Comp Makeup", Range (0.0f, 24.0f, 0.1f), 6.0f, formatDb);
    else if (id == ids::type)
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::type, 1 }, "Comp Type", typeNames(), 0));
    else if (id == ids::mix)
        addFloat (layout, ids::mix, "Comp Mix", Range (0.0f, 1.0f), 1.0f, formatPercent);
    else if (id == ids::sidechain)
        addBool (layout, ids::sidechain, "Comp Ducking", false);
    else
        jassertfalse;
}

juce::String CompModule::help (const juce::String& id)
{
    if (id == ids::threshold)
        return "Level where squeezing starts. Lower it for a more even, sustaining sound.";
    if (id == ids::ratio)
        return "How hard loud notes are pushed down. 2:1 is gentle, 8:1 and more is a strong squash.";
    if (id == ids::attack)
        return "How fast the compressor grabs a note. Slower lets the pick attack through.";
    if (id == ids::release)
        return "How fast it lets go again. Faster sounds livelier, slower smoother.";
    if (id == ids::makeup)
        return "Brings the volume back up after compressing.";
    if (id == ids::type)
        return "Character. Clean: neutral. Opto: smooth and slow to let go (vocals, bass). FET: fast and punchy with a little "
               "grit (drums, aggressive guitars). Bus glue: holds a mix or a bus together. Leveler + peaks: an opto that "
               "levels, then a fast stage that catches what still jumps out (the two-compressor trick for vocals). "
               "Limiter: nothing gets over the threshold. Peaks + leveler: the classic studio pair the other way round, a fast "
               "FET catches the peaks first (1176 style), then the opto levels what is left (LA-2A style): more upfront and bitey.";
    if (id == ids::mix)
        return "Parallel compression: below 100 % the untouched sound is mixed back in, so it stays lively while the "
               "compressed part adds weight. 30-50 % on drums is the New York trick.";
    if (id == ids::sidechain)
        return "Ducking: another track (on the plugin's sidechain input, channels 3/4 in Reaper) drives the compressor, "
               "so this track dips while that one plays, e.g. guitars under the vocal or bass under the kick.";
    return {};
}

void CompModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    threshold = param (s, ids::threshold);
    ratio = param (s, ids::ratio);
    attack = param (s, ids::attack);
    release = param (s, ids::release);
    makeup = param (s, ids::makeup);
    type = param (s, ids::type);
    mix = param (s, ids::mix);
    sidechain = param (s, ids::sidechain);
}

void CompModule::prepare (double sampleRate, int maxBlock, int numChannels)
{
    comp.prepare (sampleRate);
    peaks.prepare (sampleRate);
    blockSize = maxBlock;
    dry.assign ((size_t) (maxBlock * std::max (1, numChannels)), 0.0f);
}

namespace
{
    // The second stage of Leveler + peaks: a fast limiter this far above the leveler's threshold.
    constexpr float peakStageAboveDb = 6.0f, peakStageAttackMs = 3.0f, peakStageReleaseMs = 60.0f;
    // The first stage of Peaks + leveler: a FET at 4:1 that takes the peaks down before the opto.
    constexpr float fetStageAboveDb = 6.0f, fetStageRatio = 4.0f, fetStageReleaseMs = 50.0f;

    Compressor::Type firstStage (CompModule::Type t)
    {
        switch (t)
        {
            case CompModule::Type::opto:
            case CompModule::Type::levelerPeaks:
            case CompModule::Type::peaksLeveler: return Compressor::Type::opto;
            case CompModule::Type::fet: return Compressor::Type::fet;
            case CompModule::Type::glue: return Compressor::Type::glue;
            case CompModule::Type::limiter: return Compressor::Type::limiter;
            case CompModule::Type::clean: break;
        }
        return Compressor::Type::clean;
    }
} // namespace

void CompModule::process (float* const* channels, int numChannels, int n)
{
    numChannels = std::min (numChannels, (int) dry.size() / std::max (1, blockSize));
    const auto t = getType();
    const bool twoStage = t == Type::levelerPeaks;
    const float wet = val (mix);
    comp.setType (firstStage (t));
    comp.setParameters (val (threshold), val (ratio), val (attack), val (release), twoStage ? 0.0f : val (makeup));
    storeMax (inputPeak, peakOf (channels, numChannels, n));
    const bool fetFirst = t == Type::peaksLeveler;

    if (wet < 1.0f)
        for (int c = 0; c < numChannels; ++c)
            std::copy (channels[c], channels[c] + n, dry.data() + (size_t) (c * blockSize));

    const bool duck = sidechainAvailable && val (sidechain) > 0.5f && key != nullptr && keyChannels > 0;
    float reductionDb = 0.0f;
    if (fetFirst)
    {
        peaks.setType (Compressor::Type::fet);
        peaks.setParameters (val (threshold) + fetStageAboveDb, fetStageRatio, peakStageAttackMs, fetStageReleaseMs, 0.0f);
        peaks.process (channels, numChannels, n, duck ? key : nullptr, duck ? keyChannels : 0);
        reductionDb += peaks.reduction.load();
    }
    comp.process (channels, numChannels, n, duck ? key : nullptr, duck ? keyChannels : 0);
    reductionDb += comp.reduction.load();
    if (twoStage)
    {
        peaks.setType (Compressor::Type::limiter);
        peaks.setParameters (val (threshold) + peakStageAboveDb, 20.0f, peakStageAttackMs, peakStageReleaseMs, val (makeup));
        peaks.process (channels, numChannels, n);
        reductionDb += peaks.reduction.load();
    }

    if (wet < 1.0f)
        for (int c = 0; c < numChannels; ++c)
        {
            const float* d = dry.data() + (size_t) (c * blockSize);
            for (int i = 0; i < n; ++i)
                channels[c][i] = d[i] + wet * (channels[c][i] - d[i]);
        }
    storeMin (maxReduction, reductionDb);
}

float CompModule::transferDb (float in) const
{
    // A steady level through the stages (the RMS and peak detectors read a steady level the same).
    const auto t = getType();
    auto stage = [] (Compressor::Type type, float inDb, float thresholdDb, float ratioValue) {
        const auto ch = Compressor::characterFor (type);
        const float slope = Compressor::slopeFor (ch.fixedRatio > 0.0f ? ch.fixedRatio : ratioValue);
        float out = inDb - Compressor::reductionFor (inDb - thresholdDb, slope, ch.kneeDb);
        if (ch.drive > 0.0f)
            out = gainToDb (std::tanh (ch.drive * dbToGain (out)) / ch.drive);
        return out;
    };
    float out = in;
    if (t == Type::peaksLeveler)
        out = stage (Compressor::Type::fet, out, thresholdDb() + fetStageAboveDb, fetStageRatio);
    out = stage (firstStage (t), out, thresholdDb(), val (ratio));
    if (t == Type::levelerPeaks)
        out = stage (Compressor::Type::limiter, out, thresholdDb() + peakStageAboveDb, 20.0f);
    out += val (makeup);
    if (const float wet = val (mix); wet < 1.0f)
        out = gainToDb ((1.0f - wet) * dbToGain (in) + wet * dbToGain (out));
    return out;
}

std::unique_ptr<juce::Component> CompModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<DynamicsGraph> (*this, juce::Colour (info.colour)), 190);
    page->addChoice (ids::type, typeNames(), "Character: Clean, Opto (smooth), FET (punchy), Bus glue, Leveler + peaks (two stages), Limiter");
    if (sidechainAvailable)
        page->addSwitch (ids::sidechain, "Ducking", "The sidechain input (channels 3/4) drives the compressor: this track dips while that one plays");
    page->addKnob (ids::threshold, "Threshold");
    page->addKnob (ids::ratio, "Ratio");
    page->addKnob (ids::attack, "Attack");
    page->addKnob (ids::release, "Release");
    page->addKnob (ids::makeup, "Makeup");
    page->addKnob (ids::mix, "Mix");
    return page;
}

std::vector<FactoryBlockPreset> CompModule::getFactoryPresets() const
{
    return {
        // The Nikous Mix template's settings, so its tracks show a name.
        { "Master glue", { { ids::type, 3.0f }, { ids::threshold, -10.0f }, { ids::ratio, 2.0f }, { ids::attack, 30.0f }, { ids::release, 150.0f }, { ids::makeup, 0.0f } }, "Bus", "master: slow, gentle glue" },
        { "Vocal bus glue", { { ids::type, 3.0f }, { ids::threshold, -10.0f }, { ids::ratio, 2.0f }, { ids::attack, 20.0f }, { ids::release, 150.0f }, { ids::makeup, 1.0f } }, "Bus", "vocal / acoustic bus" },
        { "Backing bus glue", { { ids::type, 3.0f }, { ids::threshold, -12.0f }, { ids::ratio, 3.0f }, { ids::attack, 15.0f }, { ids::release, 120.0f }, { ids::makeup, 2.0f } }, "Bus", "backing vocals together" },
        { "Choir bus glue", { { ids::type, 3.0f }, { ids::threshold, -12.0f }, { ids::ratio, 2.0f }, { ids::attack, 30.0f }, { ids::release, 200.0f }, { ids::makeup, 1.0f } }, "Bus", "slow, choir and stacks" },
        { "Rhythm bus glue", { { ids::type, 3.0f }, { ids::threshold, -10.0f }, { ids::ratio, 2.0f }, { ids::attack, 30.0f }, { ids::release, 100.0f }, { ids::makeup, 1.0f } }, "Bus", "rhythm guitars together" },
        { "Lead guitar bus glue", { { ids::type, 3.0f }, { ids::threshold, -10.0f }, { ids::ratio, 2.0f }, { ids::attack, 20.0f }, { ids::release, 120.0f }, { ids::makeup, 1.0f } }, "Bus", "leads, gentle" },
        { "Bass bus glue", { { ids::type, 3.0f }, { ids::threshold, -12.0f }, { ids::ratio, 3.0f }, { ids::attack, 30.0f }, { ids::release, 150.0f }, { ids::makeup, 2.0f } }, "Bus", "bass, slow 3:1" },
        { "Synth bus glue", { { ids::type, 3.0f }, { ids::threshold, -10.0f }, { ids::ratio, 2.0f }, { ids::attack, 30.0f }, { ids::release, 200.0f }, { ids::makeup, 1.0f } }, "Bus", "synths, slow release" },
        { "Drums bus", { { ids::type, 3.0f }, { ids::threshold, -15.0f }, { ids::ratio, 4.0f }, { ids::attack, 30.0f }, { ids::release, 100.0f }, { ids::makeup, 3.0f } }, "Drums", "4:1, transients stay" },
        { "Pump (sidechain kick)", { { ids::type, 0.0f }, { ids::threshold, -30.0f }, { ids::ratio, 8.0f }, { ids::attack, 1.0f }, { ids::release, 120.0f }, { ids::makeup, 0.0f }, { ids::sidechain, 1.0f } }, "Bus", "ducks under the key on 3/4" },
        { "Duck under vocal", { { ids::type, 0.0f }, { ids::threshold, -32.0f }, { ids::ratio, 2.5f }, { ids::attack, 10.0f }, { ids::release, 150.0f }, { ids::makeup, 0.0f }, { ids::sidechain, 1.0f } }, "Bus", "dips while the vocal sings" },
        { "Parallel crush", { { ids::type, 2.0f }, { ids::threshold, -24.0f }, { ids::ratio, 8.0f }, { ids::attack, 1.0f }, { ids::release, 80.0f }, { ids::makeup, 6.0f } }, "Bus", "parallel return: 8:1 fast" },
        { "Kick punch", { { ids::type, 2.0f }, { ids::threshold, -15.0f }, { ids::ratio, 4.0f }, { ids::attack, 20.0f }, { ids::release, 80.0f }, { ids::makeup, 3.0f } }, "Drums", "4:1, the click through" },
        { "Snare punch", { { ids::type, 2.0f }, { ids::threshold, -15.0f }, { ids::ratio, 4.0f }, { ids::attack, 10.0f }, { ids::release, 80.0f }, { ids::makeup, 3.0f } }, "Drums", "4:1, fast attack" },
        { "Overheads control", { { ids::type, 0.0f }, { ids::threshold, -12.0f }, { ids::ratio, 2.0f }, { ids::attack, 30.0f }, { ids::release, 150.0f }, { ids::makeup, 1.0f } }, "Drums", "slow 2:1" },
        { "Room smash", { { ids::type, 2.0f }, { ids::threshold, -25.0f }, { ids::ratio, 8.0f }, { ids::attack, 1.0f }, { ids::release, 60.0f }, { ids::makeup, 6.0f } }, "Drums", "8:1, blend it low" },
        { "Drum crush", { { ids::type, 2.0f }, { ids::threshold, -30.0f }, { ids::ratio, 10.0f }, { ids::attack, 1.0f }, { ids::release, 50.0f }, { ids::makeup, 6.0f } }, "Drums", "10:1 parallel smash" },
        { "Synth bass control", { { ids::type, 0.0f }, { ids::threshold, -18.0f }, { ids::ratio, 4.0f }, { ids::attack, 10.0f }, { ids::release, 100.0f }, { ids::makeup, 3.0f } }, "Instruments", "even synth bass" },
        { "Game SFX bus", { { ids::type, 0.0f }, { ids::threshold, -14.0f }, { ids::ratio, 3.0f }, { ids::attack, 5.0f }, { ids::release, 80.0f }, { ids::makeup, 2.0f } }, "Game", "a group of sounds together" },
        { "Radio squash", { { ids::type, 2.0f }, { ids::threshold, -24.0f }, { ids::ratio, 6.0f }, { ids::attack, 3.0f }, { ids::release, 60.0f }, { ids::makeup, 3.0f } }, "Game", "squashed radio voice" },
        { "Robot control", { { ids::type, 0.0f }, { ids::threshold, -18.0f }, { ids::ratio, 4.0f }, { ids::attack, 5.0f }, { ids::release, 80.0f }, { ids::makeup, 3.0f } }, "Game", "machine voice even" },

        { "Gentle leveling", { { ids::threshold, -18.0f }, { ids::ratio, 2.0f }, { ids::attack, 15.0f }, { ids::release, 200.0f }, { ids::makeup, 3.0f } }, "Guitar", "cleans, even dynamics" },
        { "Country squash", { { ids::threshold, -30.0f }, { ids::ratio, 8.0f }, { ids::attack, 2.0f }, { ids::release, 100.0f }, { ids::makeup, 9.0f } }, "Guitar", "chicken picking, clean leads" },
        { "Sustain for leads", { { ids::threshold, -32.0f }, { ids::ratio, 6.0f }, { ids::attack, 20.0f }, { ids::release, 400.0f }, { ids::makeup, 9.0f } }, "Guitar", "solos, long notes" },
        { "Funk clean", { { ids::threshold, -26.0f }, { ids::ratio, 4.0f }, { ids::attack, 5.0f }, { ids::release, 80.0f }, { ids::makeup, 6.0f } }, "Guitar", "funk strumming" },
        { "Vocal leveler", { { ids::threshold, -22.0f }, { ids::ratio, 3.0f }, { ids::attack, 10.0f }, { ids::release, 150.0f }, { ids::makeup, 4.0f } },
          "Vox", "even lead vocal" },
        { "Vocal upfront", { { ids::threshold, -28.0f }, { ids::ratio, 5.0f }, { ids::attack, 4.0f }, { ids::release, 90.0f }, { ids::makeup, 8.0f } },
          "Vox", "punk, rock, loud mixes" },
        { "Vocal gentle", { { ids::threshold, -14.0f }, { ids::ratio, 1.8f }, { ids::attack, 20.0f }, { ids::release, 250.0f }, { ids::makeup, 2.0f } },
          "Vox", "soft singing, acoustic" },
        // Characters (#27): pick one and play; the type does most of the work.
        { "Opto smooth", { { ids::type, (float) Type::opto }, { ids::threshold, -24.0f }, { ids::ratio, 3.0f }, { ids::attack, 10.0f },
                           { ids::release, 150.0f }, { ids::makeup, 5.0f } }, "Guitar", "cleans, arpeggios, even and warm" },
        { "FET punch", { { ids::type, (float) Type::fet }, { ids::threshold, -22.0f }, { ids::ratio, 4.0f }, { ids::attack, 20.0f },
                         { ids::release, 90.0f }, { ids::makeup, 5.0f } }, "Guitar", "rhythm with snap, funk" },
        { "Vocal opto (LA-2A style)", { { ids::type, (float) Type::opto }, { ids::threshold, -26.0f }, { ids::ratio, 3.0f }, { ids::attack, 10.0f },
                                        { ids::release, 200.0f }, { ids::makeup, 6.0f } }, "Vox", "smooth lead vocal" },
        { "Vocal FET (1176 style)", { { ids::type, (float) Type::fet }, { ids::threshold, -24.0f }, { ids::ratio, 4.0f }, { ids::attack, 30.0f },
                                      { ids::release, 70.0f }, { ids::makeup, 7.0f } }, "Vox", "rock vocal, upfront" },
        { "Vocal leveler + peaks", { { ids::type, (float) Type::levelerPeaks }, { ids::threshold, -26.0f }, { ids::ratio, 2.5f }, { ids::attack, 10.0f },
                                     { ids::release, 200.0f }, { ids::makeup, 6.0f } }, "Vox", "two-stage trick, any vocal" },
        { "Bass opto", { { ids::type, (float) Type::opto }, { ids::threshold, -24.0f }, { ids::ratio, 4.0f }, { ids::attack, 15.0f },
                         { ids::release, 200.0f }, { ids::makeup, 5.0f } }, "Instruments", "bass guitar, even notes" },
        // Bass by playing style (BassStack): fingers want even notes, a pick its click, slap the pops held down fast.
        { "Bass fingers", { { ids::type, (float) Type::opto }, { ids::threshold, -22.0f }, { ids::ratio, 4.0f }, { ids::attack, 15.0f },
                            { ids::release, 180.0f }, { ids::makeup, 4.0f } }, "Bass", "fingerstyle, even and round" },
        { "Bass pick", { { ids::type, (float) Type::fet }, { ids::threshold, -20.0f }, { ids::ratio, 4.0f }, { ids::attack, 8.0f },
                         { ids::release, 100.0f }, { ids::makeup, 4.0f } }, "Bass", "pick, the click comes through" },
        { "Bass slap", { { ids::type, (float) Type::fet }, { ids::threshold, -26.0f }, { ids::ratio, 8.0f }, { ids::attack, 1.0f },
                         { ids::release, 60.0f }, { ids::makeup, 6.0f } }, "Bass", "slap and pop, fast and firm" },
        { "Bus glue gentle", { { ids::type, (float) Type::glue }, { ids::threshold, -18.0f }, { ids::ratio, 2.0f }, { ids::attack, 30.0f },
                            { ids::release, 150.0f }, { ids::makeup, 2.0f } }, "Bus", "mix bus, guitar bus, gentle glue" },
        { "Duck under the vocal", { { ids::type, (float) Type::glue }, { ids::sidechain, 1.0f }, { ids::threshold, -30.0f }, { ids::ratio, 3.0f },
                                    { ids::attack, 10.0f }, { ids::release, 180.0f }, { ids::makeup, 0.0f } }, "Bus", "guitars, vocal on the sidechain" },
        { "Drums parallel smash", { { ids::type, (float) Type::fet }, { ids::threshold, -32.0f }, { ids::ratio, 10.0f }, { ids::attack, 10.0f },
                                    { ids::release, 60.0f }, { ids::makeup, 10.0f }, { ids::mix, 0.4f } }, "Drums", "New York compression" },
        { "Drums FET punch", { { ids::type, (float) Type::fet }, { ids::threshold, -20.0f }, { ids::ratio, 4.0f }, { ids::attack, 30.0f },
                               { ids::release, 80.0f }, { ids::makeup, 4.0f } }, "Drums", "snare, kick, room" },
        { "Peak limiter", { { ids::type, (float) Type::limiter }, { ids::threshold, -6.0f }, { ids::attack, 1.0f }, { ids::release, 80.0f },
                            { ids::makeup, 3.0f } }, "Bus", "catch peaks, louder bus" },
    };
}

} // namespace diesl
