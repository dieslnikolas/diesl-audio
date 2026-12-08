#pragma once

#include "BassAmpModule.h"
#include "BassDriveModule.h"
#include "shared/chain/ChainProcessor.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/gate/GateModule.h"
#include "shared/modules/limiter/LimiterModule.h"
#include "shared/modules/pitch/PitchModule.h"

namespace bassstack
{

using namespace diesl;

// BassStack: a real bass rig from the shared modules. Gate -> Octave (the Pitch shifter, an octave down) -> Comp ->
// Drive (only above its crossover) -> Amp (NAM capture and cab, the clean DI from before the Drive blended in) ->
// EQ -> Output -> Limiter. The octave sits in front, where an octave pedal hears the clean note it tracks best.
inline ChainSpec bassStackSpec()
{
    ChainSpec spec;
    spec.name = "BassStack";
    spec.description = "A bass rig in one plugin: DI, amp capture, cab and grit. Pick a preset, play.";
    spec.colour = 0xfff5a524;
    spec.makeModules = [] {
        std::vector<std::unique_ptr<EffectModule>> m;
        auto tap = std::make_shared<DiTap>();
        m.push_back (std::make_unique<GateModule>());
        m.push_back (std::make_unique<PitchModule>());
        auto comp = std::make_unique<CompModule>();
        comp->sidechainAvailable = false;
        m.push_back (std::move (comp));
        auto drive = std::make_unique<BassDriveModule>();
        drive->diTap = tap;
        m.push_back (std::move (drive));
        auto amp = std::make_unique<BassAmpModule>();
        amp->diTap = tap;
        m.push_back (std::move (amp));
        m.push_back (std::make_unique<EqModule>());
        m.push_back (std::make_unique<LimiterModule>());
        return m;
    };
    spec.afterOutput = 1;
    spec.group = InstanceRegistry::bass;
    // The Sound kit's Check loads each capture the way the Amp block does.
    spec.loadCapture = [] (const juce::File& f) {
        std::string error;
        return ampstack::NamAmp::load (f.getFullPathName().toStdString(), 48000.0, 512, error) == nullptr ? juce::String (error) : juce::String();
    };
    spec.groups = { { "IN", 3 }, { "TONE", 3 }, { "OUT", 1 } };

    using G = GateModule::ids;
    using P = PitchModule::ids;
    using C = CompModule::ids;
    using D = BassDriveModule::ids;
    using A = BassAmpModule::ids;
    using E = EqModule::ids;
    using T = CompModule::Type;
    const auto type = [] (T t) { return (float) t; };
    const auto O = ChainProcessor::ids::outGain;
    // The free TONE3000 downloads of BassStack's Sound kit (BassAmpModule::kitItems): capture, then cab.
    constexpr auto svt = "@Amps/Bass/Ampeg SVT-CL|\n@Cabs/Bass/Ampeg 8x10|";
    constexpr auto sansamp = "@Amps/Bass/SansAmp Bass Driver|\n@Cabs/Bass/Ampeg 8x10|";

    // Every preset names the blocks it uses (Gate, Amp and EQ are on by default, so each one says). Output levels
    // each preset to about the same loudness on a test bass line (see the BassStack tests).
    spec.presets = {
        { "Punk rock",
          { { O, 1.5f }, { G::on, 1 }, { G::threshold, -60 }, { G::release, 80 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -20 }, { C::ratio, 4 }, { C::attack, 8 }, { C::release, 100 }, { C::makeup, 4 },
            { D::on, 1 }, { D::drive, 22 }, { D::crossover, 250 }, { D::blend, 1.0f }, { D::tone, 4500 },
            { A::on, 1 }, { A::blend, 0.35f }, { A::lowCut, 120 }, { A::highCut, 6000 }, { A::cab, 1 },
            { E::on, 1 }, { E::lowCut, 35 }, { E::low, 1 }, { E::mid1, -2 }, { E::mid1Freq, 400 }, { E::mid2, 4 }, { E::mid2Freq, 1500 }, { E::high, 2 }, { E::highCut, 12000 }, { E::steep, 1 } },
          "Genre", "pick, grit on top, tight lows", sansamp },
        { "Indie",
          { { O, -0.2f }, { G::on, 1 }, { G::threshold, -62 }, { G::release, 120 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -22 }, { C::ratio, 4 }, { C::attack, 15 }, { C::release, 180 }, { C::makeup, 4 },
            { D::on, 1 }, { D::drive, 8 }, { D::crossover, 200 }, { D::blend, 0.6f }, { D::tone, 4000 },
            { A::on, 1 }, { A::blend, 0.4f }, { A::lowCut, 80 }, { A::highCut, 20000 }, { A::cab, 1 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 2 }, { E::mid1, -2 }, { E::mid1Freq, 300 }, { E::high, -3 }, { E::highCut, 6000 }, { E::steep, 1 } },
          "Genre", "round, warm, a little growl", svt },
        { "Ambient",
          { { O, 0.7f }, { G::on, 1 }, { G::threshold, -66 }, { G::release, 250 },
            { P::on, 1 }, { P::semitones, -12 }, { P::mix, 0.25f }, { P::tone, 400 }, { P::glide, 0 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::attack, 20 }, { C::release, 300 }, { C::makeup, 5 },
            { A::on, 1 }, { A::blend, 0.6f }, { A::lowCut, 60 }, { A::highCut, 4000 }, { A::cab, 1 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 2 }, { E::mid1, -3 }, { E::mid1Freq, 400 }, { E::high, -4 }, { E::highCut, 4000 }, { E::steep, 1 } },
          "Genre", "soft, deep, a sub under it", svt },
        { "Synthwave",
          { { O, 2.4f }, { G::on, 1 }, { G::threshold, -60 }, { G::release, 60 },
            { P::on, 1 }, { P::semitones, -12 }, { P::mix, 0.35f }, { P::tone, 400 }, { P::glide, 0 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -24 }, { C::ratio, 6 }, { C::attack, 3 }, { C::release, 80 }, { C::makeup, 5 },
            { D::on, 1 }, { D::drive, 6 }, { D::crossover, 300 }, { D::blend, 0.5f }, { D::tone, 6000 },
            { A::on, 1 }, { A::blend, 0.5f }, { A::lowCut, 100 }, { A::highCut, 8000 }, { A::cab, 1 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 4 }, { E::mid1, -4 }, { E::mid1Freq, 400 }, { E::mid2, 2 }, { E::mid2Freq, 2500 }, { E::highCut, 12000 }, { E::steep, 1 } },
          "Genre", "even, punchy, octave sub", svt },
        { "Fingers DI",
          { { O, -1.8f }, { G::on, 1 }, { G::threshold, -64 }, { G::release, 150 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -22 }, { C::ratio, 4 }, { C::attack, 15 }, { C::release, 180 }, { C::makeup, 4 },
            { A::on, 1 }, { A::blend, 0.7f }, { A::lowCut, 20 }, { A::highCut, 20000 }, { A::cab, 1 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::mid1, -1.5f }, { E::mid1Freq, 250 }, { E::highCut, 12000 }, { E::steep, 1 } },
          "Clean", "fingers, mostly DI, natural", svt },
        { "Slap",
          { { O, -1.1f }, { G::on, 1 }, { G::threshold, -60 }, { G::release, 80 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -26 }, { C::ratio, 8 }, { C::attack, 1 }, { C::release, 60 }, { C::makeup, 6 },
            { A::on, 1 }, { A::blend, 0.6f }, { A::lowCut, 20 }, { A::highCut, 20000 }, { A::cab, 1 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 3 }, { E::mid1, -5 }, { E::mid1Freq, 500 }, { E::high, 4 }, { E::highCut, 16000 }, { E::steep, 1 } },
          "Clean", "scooped, fast comp, pops", svt },
    };
    return spec;
}

} // namespace bassstack
