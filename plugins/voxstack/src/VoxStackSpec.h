#pragma once

#include "shared/chain/ChainProcessor.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/deesser/DeesserModule.h"
#include "shared/modules/delay/DelayModule.h"
#include "shared/modules/doubler/DoublerModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/gate/GateModule.h"
#include "shared/modules/limiter/LimiterModule.h"
#include "shared/modules/saturation/SaturationModule.h"
#include "shared/modules/pitch/PitchModule.h"
#include "shared/modules/reverb/ReverbModule.h"
#include "shared/modules/tune/TuneModule.h"
#include "shared/modules/vocoder/VocoderModule.h"

namespace voxstack
{

using namespace diesl;

// VoxStack (issue #12): AmpStack's idea for vocals, built from the same modules. Gate -> Tune -> Comp -> EQ ->
// Saturation -> De-esser -> Pitch -> Vocoder -> Doubler -> Delay -> Reverb -> Output -> Limiter. Tune comes right after the
// gate: it hears the voice clean and uncoloured, and the compressor, EQ and de-esser after it smooth what the
// correction leaves. Presets first: each one is a whole vocal chain.
inline ChainSpec voxStackSpec()
{
    ChainSpec spec;
    spec.name = "VoxStack";
    spec.description = "A vocal chain in one plugin: pick a preset, sing.";
    spec.colour = 0xff4fd6c8;
    spec.makeModules = [] {
        std::vector<std::unique_ptr<EffectModule>> m;
        m.push_back (std::make_unique<GateModule>());
        m.push_back (std::make_unique<TuneModule>());
        auto comp = std::make_unique<CompModule>();
        comp->sidechainAvailable = false; // the sidechain bus is the Vocoder's synth, not a key to duck under
        m.push_back (std::move (comp));
        m.push_back (std::make_unique<EqModule>());
        m.push_back (std::make_unique<SaturationModule>()); // colour after the dynamics, before the de-esser tames its hiss
        m.push_back (std::make_unique<DeesserModule>());
        m.push_back (std::make_unique<PitchModule>());
        m.push_back (std::make_unique<VocoderModule>()); // its synth comes in on the sidechain (3/4)
        auto doubler = std::make_unique<DoublerModule>();
        doubler->returnAvailable = false;
        m.push_back (std::move (doubler));
        auto delay = std::make_unique<DelayModule>();
        delay->returnAvailable = false; // Return is for FX return tracks, not a chain
        m.push_back (std::move (delay));
        auto reverb = std::make_unique<ReverbModule>();
        reverb->returnAvailable = false;
        m.push_back (std::move (reverb));
        m.push_back (std::make_unique<LimiterModule>());
        return m;
    };
    spec.sidechain = true; // channels 3/4: a synth for the Vocoder's Sidechain carrier
    spec.afterOutput = 1; // the limiter is the very last thing, after the Output level
    spec.group = InstanceRegistry::vox;
    // The strip's groups: clean up and shape the voice, change it, put it in a space, the safety at the end.
    spec.groups = { { "VOICE", 6 }, { "EFFECTS", 3 }, { "SPACE", 2 }, { "OUT", 1 } };

    using G = GateModule::ids;
    using C = CompModule::ids;
    using E = EqModule::ids;
    using D = DeesserModule::ids;
    using P = PitchModule::ids;
    using B = DoublerModule::ids;
    using L = DelayModule::ids;
    using R = ReverbModule::ids;
    using U = TuneModule::ids;
    using V = VocoderModule::ids;
    using S = SaturationModule::ids;
    using T = CompModule::Type;
    const auto type = [] (T t) { return (float) t; };
    // Output: each preset levelled to about the same loudness on a sung test phrase (see the VoxStack tests).
    const auto O = ChainProcessor::ids::outGain;

    // Every preset names the blocks it uses; blocks it does not name stay off (at their defaults).
    spec.presets = {
        { "Pop lead",
          { { O, 2.3f }, { S::on, 1 }, { S::type, 0 }, { S::drive, 3 }, { G::on, 1 }, { G::threshold, -58 }, { G::release, 200 },
            { C::on, 1 }, { C::type, type (T::levelerPeaks) }, { C::threshold, -26 }, { C::ratio, 2.5f }, { C::attack, 10 }, { C::release, 200 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 100 }, { E::mid1, -2.5f }, { E::mid1Freq, 300 }, { E::mid2, 2 }, { E::mid2Freq, 3500 }, { E::high, 2.5f }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 8 },
            { U::on, 1 }, { U::scale, 0 }, { U::speed, 40 }, { U::amount, 0.8f },
            { L::on, 1 }, { L::sync, 1 }, { L::division, 0 }, { L::feedback, 0.25f }, { L::mix, 0.12f }, { L::tone, 3000 }, { L::pingPong, 1 },
            { R::duck, 6 }, { L::duck, 8 }, { R::on, 1 }, { R::size, 0.4f }, { R::decay, 1.6f }, { R::predelay, 40 }, { R::tone, 8000 }, { R::lowCut, 300 }, { R::highCut, 10000 }, { R::mix, 0.15f } },
          "Lead", "polished, gently tuned, modern" },
        { "Rock lead",
          { { O, 0.2f }, { S::on, 1 }, { S::type, 2 }, { S::drive, 8 }, { G::on, 1 }, { G::threshold, -55 }, { G::release, 150 },
            { C::on, 1 }, { C::type, type (T::peaksLeveler) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::attack, 10 }, { C::release, 150 }, { C::makeup, 7 },
            { E::on, 1 }, { E::lowCut, 110 }, { E::mid1, -3 }, { E::mid1Freq, 350 }, { E::mid2, 3 }, { E::mid2Freq, 2500 }, { E::high, 1.5f }, { E::highCut, 16000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 8 },
            { L::on, 1 }, { L::sync, 0 }, { L::time, 95 }, { L::feedback, 0.05f }, { L::mix, 0.15f }, { L::tone, 3000 },
            { R::on, 1 }, { R::size, 0.25f }, { R::decay, 0.7f }, { R::predelay, 10 }, { R::tone, 7000 }, { R::lowCut, 250 }, { R::mix, 0.1f } },
          "Lead", "gritty, cuts through guitars" },
        { "Punk shout",
          { { O, 3.3f }, { S::on, 1 }, { S::type, 1 }, { S::drive, 14 }, { S::tone, 9000 }, { G::on, 1 }, { G::threshold, -50 }, { G::release, 120 },
            { C::on, 1 }, { C::type, type (T::peaksLeveler) }, { C::threshold, -28 }, { C::ratio, 4 }, { C::attack, 10 }, { C::release, 120 }, { C::makeup, 9 },
            { E::on, 1 }, { E::lowCut, 150 }, { E::mid1, -2 }, { E::mid1Freq, 400 }, { E::mid2, 4 }, { E::mid2Freq, 2000 }, { E::high, 1 }, { E::highCut, 14000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6000 }, { D::threshold, -32 }, { D::range, 8 },
            { B::on, 1 }, { B::mix, 0.35f }, { B::width, 0.6f }, { B::spread, 14 }, { B::humanize, 0.4f },
            { L::on, 1 }, { L::sync, 0 }, { L::time, 110 }, { L::feedback, 0.05f }, { L::mix, 0.15f }, { L::tone, 3000 },
            { R::on, 1 }, { R::size, 0.25f }, { R::decay, 0.7f }, { R::predelay, 10 }, { R::tone, 7000 }, { R::lowCut, 250 }, { R::mix, 0.1f } },
          "Lead", "loud, doubled, raw" },
        { "Ballad",
          { { O, -0.5f }, { S::on, 1 }, { S::type, 0 }, { S::drive, 3 }, { G::on, 1 }, { G::threshold, -62 }, { G::release, 250 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::attack, 10 }, { C::release, 200 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 90 }, { E::mid1, -2 }, { E::mid1Freq, 300 }, { E::high, 3 }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 6 },
            { L::on, 1 }, { L::sync, 1 }, { L::division, 0 }, { L::feedback, 0.3f }, { L::mix, 0.15f }, { L::tone, 3000 }, { L::pingPong, 1 },
            { R::duck, 6 }, { L::duck, 8 }, { R::on, 1 }, { R::mode, 1 }, { R::size, 0.5f }, { R::decay, 2.5f }, { R::predelay, 50 }, { R::tone, 7000 }, { R::lowCut, 300 }, { R::highCut, 10000 }, { R::mix, 0.18f } },
          "Lead", "soft, long notes, a real hall", "@Spaces/Spokane Womans Club|spokane_womans_club_ir" },
        // Warm: body without the mud. A little more Low (the shelf at 100 Hz: the chest), the low mid cut only while
        // it builds up (a dynamic band at 330 Hz, up to 6 dB close to the mic, less further away), Tube saturation
        // half blended, Opto for a soft level, the presence lower and wider than Pop lead's, the top a little darker.
        { "Warm lead",
          { { O, 0.3f }, { S::on, 1 }, { S::type, 1 }, { S::drive, 5 }, { S::tone, 8000 }, { S::mix, 0.5f }, { G::on, 1 }, { G::threshold, -58 }, { G::release, 220 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::attack, 15 }, { C::release, 250 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 90 }, { E::low, 2 }, { E::mid1, -6 }, { E::mid1Freq, 330 }, { E::dyn[EqModule::mid1Band], 1 }, { E::threshold[EqModule::mid1Band], -32 },
            { E::mid2, 1 }, { E::mid2Freq, 2000 }, { E::high, 1.5f }, { E::highCut, 16000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 6 },
            { L::on, 1 }, { L::sync, 1 }, { L::division, 0 }, { L::feedback, 0.2f }, { L::mix, 0.1f }, { L::tone, 2500 }, { L::pingPong, 1 },
            { R::duck, 6 }, { L::duck, 8 }, { R::on, 1 }, { R::size, 0.4f }, { R::decay, 1.5f }, { R::predelay, 40 }, { R::tone, 6500 }, { R::lowCut, 400 }, { R::highCut, 9000 }, { R::mix, 0.14f } },
          "Lead", "warm and close, without the mud" },
        { "Rap and spoken",
          { { O, 0.1f }, { S::on, 1 }, { S::type, 2 }, { S::drive, 4 }, { G::on, 1 }, { G::threshold, -50 }, { G::release, 120 },
            { C::on, 1 }, { C::type, type (T::levelerPeaks) }, { C::threshold, -24 }, { C::ratio, 3 }, { C::attack, 10 }, { C::release, 150 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 120 }, { E::mid1, -3 }, { E::mid1Freq, 250 }, { E::mid2, 2 }, { E::mid2Freq, 4000 }, { E::highCut, 18000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6000 }, { D::threshold, -32 }, { D::range, 8 },
            { R::on, 1 }, { R::size, 0.2f }, { R::decay, 0.5f }, { R::predelay, 5 }, { R::tone, 7000 }, { R::lowCut, 300 }, { R::mix, 0.08f } },
          "Lead", "dry, close, every word clear" },
        { "Backing vocals wide",
          { { O, 0.7f }, { S::on, 1 }, { S::type, 0 }, { S::drive, 3 }, { G::on, 1 }, { G::threshold, -55 }, { G::release, 150 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 4 }, { C::attack, 15 }, { C::release, 200 }, { C::makeup, 5 },
            { E::on, 1 }, { E::lowCut, 200 }, { E::low, -3 }, { E::mid2, -1.5f }, { E::mid2Freq, 2500 }, { E::high, 2 }, { E::highCut, 18000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 7000 }, { D::threshold, -32 }, { D::range, 10 },
            { B::on, 1 }, { B::mix, 0.6f }, { B::width, 1.0f }, { B::spread, 20 }, { B::humanize, 0.7f },
            { R::on, 1 }, { R::size, 0.4f }, { R::decay, 1.6f }, { R::predelay, 30 }, { R::tone, 7000 }, { R::lowCut, 300 }, { R::highCut, 10000 }, { R::mix, 0.2f } },
          "Backing", "stacks behind the lead, wide" },
        { "Octave double",
          { { O, 0.3f }, { G::on, 1 }, { G::threshold, -55 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 100 }, { E::mid1, -2 }, { E::mid1Freq, 300 }, { E::high, 2 }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 },
            { P::on, 1 }, { P::semitones, -12 }, { P::mix, 0.25f }, { P::tone, 1500 }, { P::glide, 0 },
            { R::on, 1 }, { R::size, 0.4f }, { R::decay, 1.6f }, { R::predelay, 40 }, { R::tone, 8000 }, { R::lowCut, 300 }, { R::mix, 0.15f } },
          "Effect", "a deep voice under the lead" },
        { "Telephone",
          { { O, -2.2f }, { G::on, 1 }, { G::threshold, -50 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -20 }, { C::ratio, 4 }, { C::attack, 10 }, { C::release, 80 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 400 }, { E::low, -6 }, { E::mid2, 4 }, { E::mid2Freq, 1500 }, { E::high, -6 }, { E::highCut, 3500 }, { E::steep, 1 },
            { L::on, 1 }, { L::sync, 0 }, { L::time, 110 }, { L::feedback, 0.1f }, { L::mix, 0.12f }, { L::tone, 2500 } },
          "Effect", "intros, verses, lo-fi" },
        { "Ambient wash",
          { { O, 0.2f }, { G::on, 1 }, { G::threshold, -60 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::makeup, 5 },
            { E::on, 1 }, { E::lowCut, 150 }, { E::high, 2 }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 8 },
            { L::on, 1 }, { L::sync, 1 }, { L::division, 5 }, { L::feedback, 0.5f }, { L::mix, 0.25f }, { L::tone, 2500 }, { L::pingPong, 1 },
            { R::on, 1 }, { R::mode, 1 }, { R::size, 0.5f }, { R::decay, 10 }, { R::predelay, 30 }, { R::tone, 4500 }, { R::lowCut, 300 }, { R::highCut, 8000 }, { R::mix, 0.35f } },
          "Effect", "a cathedral, long trails", "@Spaces/York Minster|minster1_000_ortf_48k" },
        { "Hard tune",
          { { O, 2.9f }, { S::on, 1 }, { S::type, 1 }, { S::drive, 4 }, { G::on, 1 }, { G::threshold, -55 },
            { C::on, 1 }, { C::type, type (T::levelerPeaks) }, { C::threshold, -26 }, { C::ratio, 2.5f }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 110 }, { E::mid1, -2.5f }, { E::mid1Freq, 300 }, { E::mid2, 2 }, { E::mid2Freq, 3500 }, { E::high, 3 }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 8 },
            { U::on, 1 }, { U::scale, 0 }, { U::speed, 0 }, { U::amount, 1 },
            { L::on, 1 }, { L::sync, 1 }, { L::division, 2 }, { L::feedback, 0.2f }, { L::mix, 0.1f }, { L::tone, 3500 }, { L::pingPong, 1 },
            { R::on, 1 }, { R::size, 0.4f }, { R::decay, 1.4f }, { R::predelay, 30 }, { R::tone, 8000 }, { R::lowCut, 300 }, { R::mix, 0.12f } },
          "Effect", "the robotic snap, set Key on Tune" },
        { "Robot vocoder",
          { { O, 2.4f }, { G::on, 1 }, { G::threshold, -50 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -24 }, { C::ratio, 4 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 100 }, { E::highCut, 20000 }, { E::steep, 1 },
            { V::on, 1 }, { V::carrier, 0 }, { V::bands, 1 }, { V::response, 25 }, { V::sibilance, 0.4f },
            { R::on, 1 }, { R::size, 0.3f }, { R::decay, 0.9f }, { R::predelay, 10 }, { R::tone, 7000 }, { R::lowCut, 250 }, { R::mix, 0.1f } },
          "Effect", "talk and it buzzes on your note" },
        { "Daft chord vocoder",
          { { O, 1.2f }, { G::on, 1 }, { G::threshold, -50 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -24 }, { C::ratio, 4 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 100 }, { E::highCut, 20000 }, { E::steep, 1 },
            { V::on, 1 }, { V::carrier, 1 }, { V::bands, 1 }, { V::response, 40 }, { V::sibilance, 0.5f },
            { B::on, 1 }, { B::mix, 0.4f }, { B::width, 0.8f }, { B::spread, 16 }, { B::humanize, 0.3f },
            { L::on, 1 }, { L::sync, 1 }, { L::division, 1 }, { L::feedback, 0.3f }, { L::mix, 0.15f }, { L::tone, 3000 }, { L::pingPong, 1 } },
          "Effect", "power chord robot, 80s, house" },
        // Dry: for a mix template whose sends bring the space (the Nikous one): no delay and no reverb. Tune is set
        // up but off; the Key button sets its key.
        { "Lead dry",
          { { O, 0.5f }, { S::on, 1 }, { S::type, 2 }, { S::drive, 5 }, { G::on, 1 }, { G::threshold, -50 }, { G::release, 150 },
            { C::on, 1 }, { C::type, type (T::levelerPeaks) }, { C::threshold, -24 }, { C::ratio, 3 }, { C::attack, 8 }, { C::release, 150 }, { C::makeup, 5 },
            { E::on, 1 }, { E::lowCut, 100 }, { E::mid1, -3.5f }, { E::mid1Freq, 350 }, { E::mid2, 3 }, { E::mid2Freq, 3200 }, { E::high, 3 }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 6 },
            { U::scale, 0 }, { U::speed, 40 }, { U::amount, 0.8f } },
          "Dry", "lead vocal, space from sends" },
        { "Warm dry",
          { { O, -0.7f }, { S::on, 1 }, { S::type, 1 }, { S::drive, 5 }, { S::tone, 8000 }, { S::mix, 0.5f }, { G::on, 1 }, { G::threshold, -58 }, { G::release, 220 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -26 }, { C::ratio, 3 }, { C::attack, 15 }, { C::release, 250 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 90 }, { E::low, 2 }, { E::mid1, -6 }, { E::mid1Freq, 330 }, { E::dyn[EqModule::mid1Band], 1 }, { E::threshold[EqModule::mid1Band], -32 },
            { E::mid2, 1 }, { E::mid2Freq, 2000 }, { E::high, 1.5f }, { E::highCut, 16000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 6 },
            { U::scale, 0 }, { U::speed, 40 }, { U::amount, 0.8f } },
          "Dry", "warm lead, no mud, space from sends" },
        { "Whisper dry",
          { { O, -2.8f }, { S::on, 1 }, { S::type, 0 }, { S::drive, 4 }, { G::on, 1 }, { G::threshold, -55 }, { G::release, 250 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -32 }, { C::ratio, 4 }, { C::attack, 10 }, { C::release, 150 }, { C::makeup, 12 },
            { E::on, 1 }, { E::lowCut, 120 }, { E::mid1, -2 }, { E::mid1Freq, 300 }, { E::mid2, 3 }, { E::mid2Freq, 2500 }, { E::high, 4 }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6000 }, { D::threshold, -38 }, { D::range, 12 } },
          "Dry", "close, loud whisper, no tune" },
        { "Shout dry",
          { { O, 2.4f }, { S::on, 1 }, { S::type, 1 }, { S::drive, 14 }, { S::tone, 9000 }, { G::on, 1 }, { G::threshold, -48 }, { G::release, 120 },
            { C::on, 1 }, { C::type, type (T::peaksLeveler) }, { C::threshold, -26 }, { C::ratio, 4 }, { C::attack, 10 }, { C::release, 120 }, { C::makeup, 8 },
            { E::on, 1 }, { E::lowCut, 110 }, { E::mid1, -3 }, { E::mid1Freq, 300 }, { E::mid2, 3 }, { E::mid2Freq, 1500 }, { E::high, 1.5f }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6000 }, { D::threshold, -32 }, { D::range, 8 },
            { U::scale, 0 }, { U::speed, 40 }, { U::amount, 0.8f } },
          "Dry", "punk, shouted, space from sends" },
        { "Backing dry",
          { { O, 1.9f }, { S::on, 1 }, { S::type, 0 }, { S::drive, 3 }, { G::on, 1 }, { G::threshold, -48 }, { G::release, 150 },
            { C::on, 1 }, { C::type, type (T::fet) }, { C::threshold, -22 }, { C::ratio, 6 }, { C::attack, 3 }, { C::release, 60 }, { C::makeup, 6 },
            { E::on, 1 }, { E::lowCut, 150 }, { E::mid1, -4 }, { E::mid1Freq, 350 }, { E::mid2, -1 }, { E::mid2Freq, 3000 }, { E::high, 1.5f }, { E::highCut, 20000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 7000 }, { D::threshold, -32 }, { D::range, 9 },
            { U::scale, 0 }, { U::speed, 30 }, { U::amount, 0.9f } },
          "Dry", "backing vocals, space from sends" },
        { "Choir dry",
          { { O, -1.4f }, { G::on, 1 }, { G::threshold, -50 }, { G::release, 200 },
            { C::on, 1 }, { C::type, type (T::opto) }, { C::threshold, -24 }, { C::ratio, 3 }, { C::attack, 10 }, { C::release, 120 }, { C::makeup, 5 },
            { E::on, 1 }, { E::lowCut, 200 }, { E::mid1, -3 }, { E::mid1Freq, 350 }, { E::mid2, -2 }, { E::mid2Freq, 3000 }, { E::highCut, 14000 }, { E::steep, 1 },
            { D::on, 1 }, { D::freq, 6500 }, { D::threshold, -30 }, { D::range, 6 } },
          "Dry", "choir parts, space from sends" },
    };
    // Block on / off values the presets do not name are off: the default of most blocks, but not the EQ's or the
    // Gate's (on by default), so name them. Done above for every preset; De-esser, Pitch, Doubler, Delay, Reverb
    // default to off.
    return spec;
}

} // namespace voxstack
