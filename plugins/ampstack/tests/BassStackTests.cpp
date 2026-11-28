// BassStack: the bass rig built from the shared modules (gate, octave, comp, crossover drive, EQ).
#include "BassStackSpec.h"
#include "TestFramework.h"
#include "shared/chain/ChainEditor.h"
#include "shared/presets/BlockPresets.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <cstdlib>
#include <new>
#include <numbers>

// Counts heap allocations on the thread that asks for it, for the "no allocation in processBlock" check. Every
// other allocation passes straight through to malloc.
namespace
{
thread_local bool countAllocations = false;
std::atomic<int> allocations { 0 };
} // namespace

void* operator new (std::size_t size)
{
    if (countAllocations)
        ++allocations;
    if (void* p = std::malloc (size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace diesl;
using namespace bassstack;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// A bass line stand-in: plucked notes (E1, A1, D2, G2, a quarter at 120 BPM each) with decaying harmonics.
std::vector<float> syntheticBass (int n, double rate = sr)
{
    static const double notes[] { 41.2, 55.0, 73.4, 98.0 };
    std::vector<float> v ((size_t) n);
    const int noteLength = (int) (rate * 0.5);
    for (int i = 0; i < n; ++i)
    {
        const double f0 = notes[(i / noteLength) % 4], t = (i % noteLength) / rate;
        double x = 0.0;
        for (int h = 1; h <= 12; ++h)
            x += std::exp (-t * (2.0 + h)) / h * std::sin (2.0 * std::numbers::pi * f0 * h * t);
        v[(size_t) i] = (float) (0.3 * x);
    }
    return v;
}

float runChain (juce::AudioProcessor& p, const std::vector<float>& in, juce::AudioBuffer<float>& out, int block = 256)
{
    out.setSize (2, (int) in.size());
    juce::MidiBuffer midi;
    for (int start = 0; start < (int) in.size(); start += block)
    {
        const int n = std::min (block, (int) in.size() - start);
        juce::AudioBuffer<float> b (2, n);
        for (int c = 0; c < 2; ++c)
            b.copyFrom (c, 0, in.data() + start, n);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, start, b, c, 0, n);
    }
    return db (rms (out.getReadPointer (0) + out.getNumSamples() / 4, out.getNumSamples() * 3 / 4));
}

// Only the named blocks on (the rest off), everything else at its default.
void only (ChainProcessor& p, std::initializer_list<const char*> on)
{
    for (int i = 0; i < p.getNumModules(); ++i)
    {
        const juce::String id (p.getModule (i).getInfo().enableId);
        setParam (p.getState(), id.toRawUTF8(), std::find_if (on.begin(), on.end(), [&] (const char* s) { return id == s; }) != on.end() ? 1.0f : 0.0f);
    }
}

} // namespace

TEST ("bassstack: the chain is the modules in order, every genre preset loads and they sit at a similar level")
{
    ChainProcessor p (bassStackSpec());
    const char* order[] { "GATE", "PITCH", "COMP", "DRIVE", "EQ", "LIMITER" };
    CHECK (p.getNumModules() == 6);
    for (int i = 0; i < 6; ++i)
        CHECK (juce::String (p.getModule (i).getInfo().shortName) == order[i]);
    p.prepareToPlay (sr, 256);

    BlockPresets presets (p.getState(), p.chainPresetSpec());
    const auto bass = syntheticBass ((int) sr * 4);
    float lo = 100.0f, hi = -100.0f;
    for (const char* name : { "Punk rock", "Indie", "Ambient", "Synthwave" })
    {
        CHECK (presets.load (name));
        CHECK (presets.findMatch (name) == juce::String (name));
        juce::AudioBuffer<float> out;
        const float level = runChain (p, bass, out);
        INFO (name << ": " << level << " dB RMS, peak " << db (out.getMagnitude (0, out.getNumSamples())) << " dB");
        CHECK (finite (out.getReadPointer (0), out.getNumSamples()) && finite (out.getReadPointer (1), out.getNumSamples()));
        lo = std::min (lo, level);
        hi = std::max (hi, level);
    }
    INFO ("spread " << hi - lo << " dB");
    CHECK_LT (hi - lo, 1.5); // levelled with Output in each preset
}

TEST ("bassstack: the Drive keeps the lows clean and distorts only above the crossover")
{
    ChainProcessor p (bassStackSpec());
    p.prepareToPlay (sr, 256);
    only (p, { BassDriveModule::ids::on });
    setParam (p.getState(), BassDriveModule::ids::drive, 30.0f);
    setParam (p.getState(), BassDriveModule::ids::crossover, 250.0f);
    setParam (p.getState(), BassDriveModule::ids::tone, 12000.0f);

    // 50 Hz: through untouched (the crossover sums flat), no harmonics to speak of.
    juce::AudioBuffer<float> out;
    const auto low = sine (50.0, sr, (int) sr, 0.3f);
    runChain (p, low, out);
    std::vector<float> l (out.getReadPointer (0) + (int) sr / 2, out.getReadPointer (0) + (int) sr);
    CHECK_NEAR (db (tone (l, 50.0, sr)), db (0.3f), 0.5);
    CHECK_LT (db (tone (l, 150.0, sr)) - db (tone (l, 50.0, sr)), -40.0);

    // 1 kHz: driven hard, strong harmonics.
    const auto high = sine (1000.0, sr, (int) sr, 0.3f);
    runChain (p, high, out);
    std::vector<float> h (out.getReadPointer (0) + (int) sr / 2, out.getReadPointer (0) + (int) sr);
    const float harmonics = std::max (tone (h, 2000.0, sr), tone (h, 3000.0, sr));
    CHECK_GT (db (harmonics) - db (tone (h, 1000.0, sr)), -20.0);
}

TEST ("bassstack: the octave adds a sub an octave under a bass note")
{
    ChainProcessor p (bassStackSpec());
    p.prepareToPlay (sr, 256);
    only (p, { PitchModule::ids::on });
    setParam (p.getState(), PitchModule::ids::semitones, -12.0f);
    setParam (p.getState(), PitchModule::ids::mix, 1.0f);
    setParam (p.getState(), PitchModule::ids::tone, 20000.0f);
    juce::AudioBuffer<float> out;
    runChain (p, sine (82.4, sr, (int) sr * 2, 0.3f), out); // E2, the open E of a bass an octave up
    std::vector<float> l (out.getReadPointer (0) + (int) sr, out.getReadPointer (0) + (int) sr * 2);
    INFO ("41.2 Hz " << db (tone (l, 41.2, sr)) << " dB, 82.4 Hz " << db (tone (l, 82.4, sr)) << " dB");
    CHECK_GT (db (tone (l, 41.2, sr)), db (0.3f) - 3.0f);
    CHECK_LT (db (tone (l, 82.4, sr)), db (0.3f) - 20.0f);
}

TEST ("bassstack: processBlock does not allocate, with every block on")
{
    ChainProcessor p (bassStackSpec());
    p.prepareToPlay (sr, 256);
    BlockPresets (p.getState(), p.chainPresetSpec()).load ("Synthwave"); // gate, octave, comp, drive, EQ on
    const auto bass = syntheticBass ((int) sr);
    juce::AudioBuffer<float> out;
    runChain (p, bass, out); // warm up: blocks switching on

    // The counter counts (a vector on this thread), then nothing in 100 blocks.
    countAllocations = true;
    {
        static volatile std::uintptr_t sink = 0;
        std::vector<float> probe (16);
        sink = (std::uintptr_t) probe.data(); // escapes, so the allocation is not optimised away
    }
    countAllocations = false;
    CHECK (allocations.exchange (0) >= 1);
    juce::AudioBuffer<float> b (2, 256);
    juce::MidiBuffer midi;
    for (int block = 0; block < 100; ++block)
    {
        for (int c = 0; c < 2; ++c)
            b.copyFrom (c, 0, bass.data() + (block % 100) * 256, 256);
        countAllocations = true;
        p.processBlock (b, midi);
        countAllocations = false;
    }
    CHECK (allocations.load() == 0);
    CHECK (finite (b.getReadPointer (0), 256));
}

TEST ("bassstack: the editor opens on every block and renders")
{
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    ChainProcessor p (bassStackSpec());
    p.prepareToPlay (sr, 256);
    p.loadPreset ("Punk rock");
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<ChainEditor*> (editor.get());
    CHECK (e != nullptr);
    const auto bass = syntheticBass ((int) sr / 2);
    for (int block = 0; block < p.getNumModules(); ++block)
    {
        e->selectBlock (block);
        juce::AudioBuffer<float> out;
        runChain (p, bass, out);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        CHECK (image.isValid());
        if (p.getModule (block).isOn())
        {
            INFO (p.getModule (block).getInfo().name << ": " << e->getBlockPresetText());
            CHECK (! e->getBlockPresetText().startsWith ("- "));
        }
        const auto name = juce::String (p.getModule (block).getInfo().shortName);
        if (shotDir.isNotEmpty() && (name == "DRIVE" || name == "COMP"))
        {
            const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (shotDir).getChildFile ("bassstack-" + name + ".png");
            f.deleteFile();
            juce::FileOutputStream stream (f);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
}

TEST ("bassstack: the built VST3 loads in a host and plays")
{
    const juce::File bundle (BASSSTACK_BUILT_VST3);
    INFO (bundle.getFullPathName());
    CHECK (bundle.exists());
    if (! bundle.exists())
        return;
    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat().findAllTypesForFile (found, bundle.getFullPathName());
    CHECK (found.size() == 1);
    if (found.isEmpty())
        return;
    CHECK (found[0]->name == "BassStack");
    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());
    juce::String error;
    auto plugin = formats.createPluginInstance (*found[0], sr, 512, error);
    CHECK (plugin != nullptr);
    if (plugin == nullptr)
        return;
    plugin->prepareToPlay (sr, 512);
    juce::AudioBuffer<float> out;
    runChain (*plugin, syntheticBass (512 * 40), out, 512);
    CHECK_GT (out.getMagnitude (0, 0, out.getNumSamples()), 0.01f);
    CHECK_LT (out.getMagnitude (0, 0, out.getNumSamples()), 1.0f);
    plugin->releaseResources();
}
