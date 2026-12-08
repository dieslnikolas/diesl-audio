#include "TestFramework.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/gate/GateModule.h"
#include "shared/modules/deesser/DeesserModule.h"
#include "shared/modules/tune/TuneModule.h"
#include "shared/modules/saturation/SaturationModule.h"
#include "shared/modules/limiter/LimiterModule.h"
#include "shared/modules/tuner/TunerModule.h"
#include "shared/modules/key/KeyModule.h"
#include "shared/modules/vocoder/VocoderModule.h"
#include "shared/modules/delay/DelayModule.h"
#include "shared/modules/doubler/DoublerModule.h"
#include "shared/modules/pitch/PitchModule.h"
#include "shared/modules/reverb/ReverbModule.h"
#include "shared/modules/chorus/ChorusModule.h"
#include "shared/modules/bitcrush/BitcrushModule.h"
#include "shared/modules/tape/TapeModule.h"
#include "shared/modules/mix/MixModule.h"
#include "shared/modules/space/SpaceModule.h"
#include "shared/modules/drumbus/DrumBusModule.h"
#include "shared/tests/AllocationCounter.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

std::vector<std::function<std::unique_ptr<EffectModule>()>> allModules()
{
    return { [] { return std::make_unique<GateModule>(); },
             [] { return std::make_unique<CompModule>(); },
             [] { return std::make_unique<EqModule>(); },
             [] { return std::make_unique<DoublerModule>(); },
             [] { return std::make_unique<DelayModule>(); },
             [] { return std::make_unique<ReverbModule>(); },
             [] { return std::make_unique<PitchModule>(); },
             [] { return std::make_unique<DeesserModule>(); },
             [] { return std::make_unique<TuneModule>(); },
             [] { return std::make_unique<VocoderModule>(); },
             [] { return std::make_unique<SaturationModule>(); },
             [] { return std::make_unique<LimiterModule>(); },
             [] { return std::make_unique<TunerModule>(); },
             [] { return std::make_unique<KeyModule>(); },
             [] { return std::make_unique<ChorusModule>(); },
             [] { return std::make_unique<BitcrushModule>(); },
             [] { return std::make_unique<TapeModule>(); },
             [] { return std::make_unique<MixModule>(); },
             [] { return std::make_unique<SpaceModule>(); },
             [] { return std::make_unique<DrumBusModule>(); } };
}
} // namespace

TEST ("module plugins: state round trip, bypass passes through, odd block sizes stay sane")
{
    for (auto& make : allModules())
    {
        ModuleProcessor p (make());
        const auto& info = p.getModule().getInfo();
        INFO (info.pluginName);
        CHECK (p.getName() == info.pluginName);

        // Change every parameter, save, load into a fresh instance.
        juce::Random rng (3);
        for (auto* param : p.getParameters())
            param->setValueNotifyingHost (rng.nextFloat());
        juce::MemoryBlock blob;
        p.getStateInformation (blob);
        ModuleProcessor q (make());
        q.setStateInformation (blob.getData(), (int) blob.getSize());
        // Compared as plain values: the state stores those, snapped to each parameter's step.
        auto plain = [] (juce::AudioProcessorParameter* param) {
            auto* r = dynamic_cast<juce::RangedAudioParameter*> (param);
            return r->convertFrom0to1 (r->getValue());
        };
        for (int i = 0; i < p.getParameters().size(); ++i)
            CHECK_NEAR (plain (q.getParameters()[i]), plain (p.getParameters()[i]), 1.0e-4);

        // Off: bit-exact pass-through.
        setParam (q.getState(), info.enableId, 0.0f);
        q.prepareToPlay (sr, 256);
        auto l = sine (330.0, sr, 4000, 0.3f), r = sine (440.0, sr, 4000, 0.2f);
        const auto l0 = l, r0 = r;
        runStereo (q, l, r, 256);
        CHECK (l == l0 && r == r0);

        // On, host blocks larger than prepared and odd sizes: finite, bounded.
        setParam (q.getState(), info.enableId, 1.0f);
        for (int block : { 1, 17, 255, 256, 1000 })
        {
            auto a = sine (110.0, sr, 6000, 0.5f), b = sine (165.0, sr, 6000, 0.5f);
            runStereo (q, a, b, block);
            CHECK (finite (a.data(), (int) a.size()) && finite (b.data(), (int) b.size()));
            CHECK_LT (rms (a), 20.0f);
        }
    }
}

TEST ("module plugins: mono in, mono and stereo out")
{
    for (auto& make : allModules())
    {
        ModuleProcessor p (make());
        // From the plugin's own layout, so a sidechain bus (the Comp's) stays as it is.
        auto monoToStereo = p.getBusesLayout(), stereoToMono = p.getBusesLayout();
        monoToStereo.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        stereoToMono.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        CHECK (p.setBusesLayout (monoToStereo));
        CHECK (! p.checkBusesLayoutSupported (stereoToMono));
        setParam (p.getState(), p.getModule().getInfo().enableId, 0.0f);
        p.prepareToPlay (sr, 512);

        // Off with a mono input: both outputs carry the input.
        auto l = sine (220.0, sr, 2048, 0.25f), r = std::vector<float> (2048, 0.0f);
        const auto l0 = l;
        runStereo (p, l, r, 512);
        CHECK (l == l0 && r == l0);
    }
}

TEST ("module plugins: editor opens and renders")
{
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    for (auto& make : allModules())
    {
        ModuleProcessor p (make());
        p.prepareToPlay (sr, 512);
        setParam (p.getState(), p.getModule().getInfo().enableId, 1.0f);
        if (juce::String (p.getModule().getInfo().enableId) == "rev_on")
            setParam (p.getState(), "rev_duck", 8.0f); // the picture shows the ducked tail
        if (juce::String (p.getModule().getInfo().enableId) == "voc_on")
            setParam (p.getState(), "voc_carrier", 3.0f); // Sidechain synth, nothing routed: the setup hint shows
        if (juce::String (p.getModule().getInfo().enableId) == "mix_on")
            setParam (p.getState(), "mix_dip_depth", -4.0f); // the dip's line on the spectrum
        if (juce::String (p.getModule().getInfo().enableId) == "eq_on")
        {
            // the points: a cut, a boost and a dynamic band
            setParam (p.getState(), "eq_mid1", -5.0f);
            setParam (p.getState(), "eq_mid1_dyn", 1.0f);
            setParam (p.getState(), "eq_mid1_thr", -40.0f);
            setParam (p.getState(), "eq_mid2", 3.0f);
            setParam (p.getState(), "eq_high", 2.0f);
        }
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        CHECK (editor != nullptr);
        CHECK (editor->getWidth() == std::max (p.getModule().getEditorSize().x, ModuleEditor::minWidth));

        // Something to look at in graphs and meters: a decaying pluck every half second.
        for (int k = 0; k < 120; ++k)
        {
            auto l = sine (196.0, sr, 512, 0.4f), r = sine (247.0, sr, 512, 0.3f);
            const float env = std::exp (-(float) (k % 24) / 6.0f);
            for (auto* v : { &l, &r })
                for (auto& s : *v)
                    s *= env;
            runStereo (p, l, r, 512);
            if (k % 4 == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (8);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        CHECK (image.isValid());

        if (shotDir.isNotEmpty())
        {
            const auto file = juce::File (shotDir).getChildFile (juce::String (p.getModule().getInfo().pluginName).replace (" ", "-") + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
}

TEST ("registry link: publishes the output's level and spectrum, the track name and group, and applies posted commands")
{
    InstanceRegistry registry { juce::File() };
    RegistryLink link ("Diesl Comp", InstanceRegistry::none, registry);
    CHECK (link.getSlot() >= 0);
    link.prepare (sr);

    // A 1 kHz sine of 0.5 is -9 dB RMS; its band is the loudest.
    auto l = sine (1000.0, sr, 8192, 0.5f), r = l;
    float* ch[2] { l.data(), r.data() };
    link.process (ch, 2, 8192);
    link.tick();
    auto seen = registry.list();
    CHECK (seen.size() == 1);
    if (seen.size() == 1)
    {
        CHECK (seen[0].plugin == "Diesl Comp" && seen[0].name == "Diesl Comp" && seen[0].group == InstanceRegistry::none);
        CHECK_NEAR (seen[0].levelDb, -9.03, 0.2);
        const auto loudest = std::max_element (seen[0].spectrumDb.begin(), seen[0].spectrumDb.end()) - seen[0].spectrumDb.begin();
        CHECK (loudest == 9); // 974 Hz - 1.5 kHz
    }

    // Nothing processed since the last tick (the host stopped): silence, but still alive.
    link.tick();
    seen = registry.list();
    CHECK (seen.size() == 1 && seen[0].levelDb == -100.0f);

    link.setTrackName ("Lead vox");
    link.setGroup (InstanceRegistry::vox);
    link.tick();
    seen = registry.list();
    CHECK (seen.size() == 1 && seen[0].name == "Lead vox" && seen[0].group == InstanceRegistry::vox);
    link.setTrackName ({});
    CHECK (registry.list()[0].name == "Diesl Comp");

    // Diesl Mix turns it down 6 dB: after the ramp the output is half.
    registry.post (link.getSlot(), InstanceRegistry::Command::gainDb, -6.0206f);
    link.tick();
    CHECK_NEAR (link.getPostedGainDb(), -6.0206, 1.0e-4);
    l = sine (1000.0, sr, 9600, 0.5f);
    r = l;
    float* again[2] { l.data(), r.data() };
    allocations = 0;
    countAllocations = true;
    for (int start = 0; start < 9600; start += 480)
    {
        float* block[2] { again[0] + start, again[1] + start };
        link.process (block, 2, 480);
    }
    countAllocations = false;
    CHECK (allocations.load() == 0);
    CHECK_NEAR (rms (l, 4800), 0.5f / std::sqrt (2.0f) * 0.5f, 1.0e-3);

    registry.post (link.getSlot(), InstanceRegistry::Command::bypass, 1.0f);
    link.tick();
    CHECK (link.isBypassed());
    registry.post (link.getSlot(), InstanceRegistry::Command::bypass, 0.0f);
    link.tick();
    CHECK (! link.isBypassed());
}

TEST ("module plugins: in the registry, the group in the state, a posted bypass passes through")
{
    auto& registry = InstanceRegistry::shared();
    ModuleProcessor p (std::make_unique<SaturationModule>());
    auto& link = p.getRegistryLink();
    CHECK (link.getSlot() >= 0);
    juce::AudioProcessor::TrackProperties track;
    track.name = "Bass DI";
    p.updateTrackProperties (track);
    link.setGroup (InstanceRegistry::bass);
    link.tick();
    bool found = false;
    for (const auto& info : registry.list())
        if (info.slot == link.getSlot())
            found = info.plugin == "Diesl Saturatio" /* the registry keeps 15 bytes */ && info.name == "Bass DI" && info.group == InstanceRegistry::bass;
    CHECK (found);

    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ModuleProcessor q (std::make_unique<SaturationModule>());
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    CHECK (q.getRegistryLink().getGroup() == InstanceRegistry::bass);

    // Saturation on changes the signal; bypassed from Diesl Mix it is a bit-exact pass-through.
    setParam (q.getState(), q.getModule().getInfo().enableId, 1.0f);
    q.prepareToPlay (sr, 256);
    registry.post (q.getRegistryLink().getSlot(), InstanceRegistry::Command::bypass, 1.0f);
    q.getRegistryLink().tick();
    auto l = sine (330.0, sr, 4000, 0.3f), r = sine (440.0, sr, 4000, 0.2f);
    const auto l0 = l, r0 = r;
    runStereo (q, l, r, 256);
    CHECK (l == l0 && r == r0);
}
