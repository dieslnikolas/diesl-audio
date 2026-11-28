#pragma once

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
// Drive (only above its crossover) -> EQ -> Output -> Limiter. The octave sits in front, where an octave pedal hears
// the clean note it tracks best.
inline ChainSpec bassStackSpec()
{
    ChainSpec spec;
    spec.name = "BassStack";
    spec.description = "A bass rig in one plugin: octave, comp, grit that keeps the lows clean. Pick a preset, play.";
    spec.colour = 0xfff5a524;
    spec.makeModules = [] {
        std::vector<std::unique_ptr<EffectModule>> m;
        m.push_back (std::make_unique<GateModule>());
        m.push_back (std::make_unique<PitchModule>());
        auto comp = std::make_unique<CompModule>();
        comp->sidechainAvailable = false;
        m.push_back (std::move (comp));
        m.push_back (std::make_unique<BassDriveModule>());
        m.push_back (std::make_unique<EqModule>());
        m.push_back (std::make_unique<LimiterModule>());
        return m;
    };
    spec.afterOutput = 1;
    spec.groups = { { "IN", 3 }, { "TONE", 2 }, { "OUT", 1 } };

    using G = GateModule::ids;
    using P = PitchModule::ids;
    using C = CompModule::ids;
    using D = BassDriveModule::ids;
    using E = EqModule::ids;
    using T = CompModule::Type;
    const auto type = [] (T t) { return (float) t; };
    const auto O = ChainProcessor::ids::outGain;

    // Every preset names the blocks it uses (Gate and EQ are on by default, so each one says). Output levels
    // each preset to about the same loudness on a test bass line (see the BassStack tests).
    spec.presets = {
        { "Punk rock",
          { { O, 0.0f }, { G::on, 1 }, { G::threshold, -60 }, { G::release, 80 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -20 }, { C::ratio, 4 }, { C::attack, 8 }, { C::release, 100 }, { C::makeup, 4 },
            { D::on, 1 }, { D::drive, 22 }, { D::crossover, 250 }, { D::blend, 1.0f }, { D::tone, 4500 },
            { E::on, 1 }, { E::lowCut, 35 }, { E::low, 1 }, { E::mid1, -2 }, { E::mid1Freq, 400 }, { E::mid2, 4 }, { E::mid2Freq, 1500 }, { E::high, 2 }, { E::highCut, 12000 }, { E::steep, 1 } },
          "Genre", "pick, grit on top, tight lows" },
        { "Indie",
          { { O, 0.3f }, { G::on, 1 }, { G::threshold, -62 }, { G::release, 120 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -22 }, { C::ratio, 4 }, { C::attack, 15 }, { C::release, 180 }, { C::makeup, 4 },
            { D::on, 1 }, { D::drive, 8 }, { D::crossover, 200 }, { D::blend, 0.6f }, { D::tone, 4000 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 2 }, { E::mid1, -2 }, { E::mid1Freq, 300 }, { E::high, -3 }, { E::highCut, 6000 }, { E::steep, 1 } },
          "Genre", "round, warm, a little growl" },
        { "Ambient",
          { { O, 2.1f }, { G::on, 1 }, { G::threshold, -66 }, { G::release, 250 },
            { P::on, 1 }, { P::semitones, -12 }, { P::mix, 0.25f }, { P::tone, 400 }, { P::glide, 0 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::attack, 20 }, { C::release, 300 }, { C::makeup, 5 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 2 }, { E::mid1, -3 }, { E::mid1Freq, 400 }, { E::high, -4 }, { E::highCut, 4000 }, { E::steep, 1 } },
          "Genre", "soft, deep, a sub under it" },
        { "Synthwave",
          { { O, 1.9f }, { G::on, 1 }, { G::threshold, -60 }, { G::release, 60 },
            { P::on, 1 }, { P::semitones, -12 }, { P::mix, 0.35f }, { P::tone, 400 }, { P::glide, 0 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -24 }, { C::ratio, 6 }, { C::attack, 3 }, { C::release, 80 }, { C::makeup, 5 },
            { D::on, 1 }, { D::drive, 6 }, { D::crossover, 300 }, { D::blend, 0.5f }, { D::tone, 6000 },
            { E::on, 1 }, { E::lowCut, 30 }, { E::low, 4 }, { E::mid1, -4 }, { E::mid1Freq, 400 }, { E::mid2, 2 }, { E::mid2Freq, 2500 }, { E::highCut, 12000 }, { E::steep, 1 } },
          "Genre", "even, punchy, octave sub" },
    };
    return spec;
}

} // namespace bassstack
