#include "TestFramework.h"

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>

using namespace ampstack;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

void set (AmpStackProcessor& p, const char* id, float value)
{
    auto* param = p.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

float get (AmpStackProcessor& p, const char* id) { return p.getState().getRawParameterValue (id)->load(); }

juce::File exampleModel (const char* name) { return juce::File (NAM_EXAMPLE_MODELS).getChildFile (name); }

// A synthetic cabinet IR: a decaying low-passed click.
juce::File writeTestImpulse()
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-test-ir.wav");
    juce::AudioBuffer<float> ir (1, 2048);
    float lp = 0.0f;
    juce::Random rng (7);
    for (int i = 0; i < ir.getNumSamples(); ++i)
    {
        lp += 0.2f * ((rng.nextFloat() * 2.0f - 1.0f) - lp);
        ir.setSample (0, i, lp * std::exp (-i / 300.0f) + (i == 0 ? 1.0f : 0.0f));
    }
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (new juce::FileOutputStream (file), sr, 1, 24, {}, 0));
    writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    return file;
}

// Runs a sine through the processor in host-like blocks, returns the stereo output.
juce::AudioBuffer<float> run (AmpStackProcessor& p, int blockSize, int totalSamples, float amp = 0.2f, double freq = 196.0)
{
    juce::AudioBuffer<float> out (2, totalSamples);
    juce::MidiBuffer midi;
    for (int start = 0; start < totalSamples; start += blockSize)
    {
        const int n = std::min (blockSize, totalSamples - start);
        juce::AudioBuffer<float> block (2, n);
        for (int i = 0; i < n; ++i)
        {
            const float s = amp * (float) std::sin (2.0 * std::numbers::pi * freq * (start + i) / sr);
            block.setSample (0, i, s);
            block.setSample (1, i, s);
        }
        p.processBlock (block, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, start, block, c, 0, n);
    }
    return out;
}

void pumpMessages (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}
} // namespace

TEST ("processor: every module on, odd block sizes, output stays sane")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    p.loadModel (exampleModel ("wavenet_a1_standard.nam"));
    CHECK (p.waitForModel (10000));
    CHECK (p.getModelStatus().state == AmpStackProcessor::LoadState::ready);
    p.loadImpulse (writeTestImpulse());

    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn, ids::bassOn })
        set (p, id, 1.0f);

    for (int mode : { 0, 1 })
    {
        set (p, ids::pitchMode, (float) mode);
        for (int block : { 1, 17, 64, 512, 2048 })
        {
            auto out = run (p, block, 24000);
            const bool ok = finite (out.getReadPointer (0), out.getNumSamples()) && finite (out.getReadPointer (1), out.getNumSamples());
            CHECK (ok);
            const float level = rms (out.getReadPointer (0, 12000), 12000);
            if (block == 512)
                INFO ("mode " << mode << ": level " << db (level) << " dB, peak " << db (out.getMagnitude (0, 24000)) << " dB");
            CHECK_GT (level, 1.0e-4f);
            CHECK_LT (out.getMagnitude (0, 24000), 8.0f);
        }
    }
}

TEST ("processor: bypassed chain is a clean pass-through")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn, ids::bassOn })
        set (p, id, 0.0f);
    auto out = run (p, 256, 9600);
    const auto in = sine (196.0, sr, 9600, 0.2f);
    float maxDiff = 0.0f;
    for (int i = 0; i < 9600; ++i)
        maxDiff = std::max (maxDiff, std::abs (out.getSample (0, i) - in[(size_t) i]));
    CHECK_LT (maxDiff, 1.0e-4f);
}

TEST ("processor: bass sim adds an octave below")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn })
        set (p, id, 0.0f);
    set (p, ids::bassOn, 1.0f);
    set (p, ids::bassLevel, 0.0f);
    auto out = run (p, 512, 48000, 0.2f, 110.0);
    const float sub = tone (out.getReadPointer (0, 9600), 38400, 55.0, sr);
    INFO ("55 Hz component " << db (sub) << " dB");
    CHECK_GT (db (sub), -30.0);
}

TEST ("processor: tuner mutes the output and sees the input")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    p.tunerActive = true;
    p.tunerMute = true;
    auto out = run (p, 512, 9600, 0.2f, 110.0);
    CHECK (out.getMagnitude (0, 9600) == 0.0f);

    std::vector<float> input (4096);
    p.readTunerInput (input.data(), 4096);
    PitchDetector d;
    CHECK_NEAR (d.detect (input.data(), 4096, sr), 110.0, 0.2);

    p.tunerMute = false;
    out = run (p, 512, 9600, 0.2f, 110.0);
    CHECK_GT (out.getMagnitude (0, 9600), 0.01f);
}

TEST ("processor: pitch modes add no reported latency")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    set (p, ids::pitchOn, 1.0f);
    for (float mode : { 0.0f, 1.0f })
    {
        set (p, ids::pitchMode, mode);
        pumpMessages (300);
        CHECK (p.getLatencySamples() == 0);
    }
}

TEST ("processor: host state round trip keeps parameters and files")
{
    juce::MemoryBlock blob;
    const auto model = exampleModel ("A2.nam");
    const auto ir = writeTestImpulse();
    {
        AmpStackProcessor p;
        p.prepareToPlay (sr, 512);
        set (p, ids::eqLow, 4.5f);
        set (p, ids::dblOn, 1.0f);
        set (p, ids::shiftSemitones, -5.0f);
        p.loadModel (model);
        p.waitForModel (10000);
        p.loadImpulse (ir);
        p.selectedModule = (int) Module::eq;
        p.getStateInformation (blob);
    }
    AmpStackProcessor q;
    q.prepareToPlay (sr, 512);
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    q.waitForModel (10000);
    CHECK_NEAR (get (q, ids::eqLow), 4.5, 0.05);
    CHECK_NEAR (get (q, ids::dblOn), 1.0, 0.01);
    CHECK_NEAR (get (q, ids::shiftSemitones), -5.0, 0.01);
    CHECK (q.getModelStatus().file == model);
    CHECK (q.getModelStatus().state == AmpStackProcessor::LoadState::ready);
    CHECK (q.getImpulseStatus().file == ir);
    CHECK (q.selectedModule == (int) Module::eq);
}

TEST ("presets: factory set exists, save, load, dirty flag, delete")
{
    AmpStackProcessor p;
    auto& presets = p.getPresets();
    const auto names = presets.getPresetNames();
    INFO (names.size() << " presets: " << names.joinIntoString (", "));
    CHECK (names.contains ("Clean Stereo"));
    CHECK (names.contains ("Guitar + Bass"));

    CHECK (presets.load ("Guitar + Bass"));
    CHECK_NEAR (get (p, ids::bassOn), 1.0, 0.01);
    pumpMessages (300);
    CHECK (! presets.isDirty());

    set (p, ids::bassLevel, -12.0f);
    pumpMessages (300);
    CHECK (presets.isDirty());

    CHECK (presets.save ("My Test Tone"));
    CHECK (! presets.isDirty());
    set (p, ids::bassLevel, 0.0f);
    CHECK (presets.load ("My Test Tone"));
    CHECK_NEAR (get (p, ids::bassLevel), -12.0, 0.05);

    presets.step (1);
    CHECK (presets.getCurrentName() != "My Test Tone");
    CHECK (presets.remove ("My Test Tone"));
    CHECK (! presets.getPresetNames().contains ("My Test Tone"));
}

TEST ("presets: every shipped genre preset loads its model and plays")
{
    const auto dir = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets");
    const auto files = dir.findChildFiles (juce::File::findFiles, false, "*.ampstack");
    INFO (files.size() << " presets in " << dir.getFullPathName());
    for (const auto& f : files)
    {
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr);
        if (xml == nullptr)
            continue;
        const juce::File model (xml->getStringAttribute ("model"));
        if (! model.existsAsFile())
        {
            INFO ("skipped (model not on this machine): " << f.getFileName());
            continue;
        }
        AmpStackProcessor p;
        p.prepareToPlay (sr, 256);
        p.applyStateXml (*xml, true);
        CHECK (p.waitForModel (20000));
        const bool ready = p.getModelStatus().state == AmpStackProcessor::LoadState::ready;
        CHECK (ready);
        auto out = run (p, 256, 48000);
        const float level = db (rms (out.getReadPointer (0, 24000), 24000));
        INFO (f.getFileNameWithoutExtension() << ": " << level << " dB");
        CHECK (finite (out.getReadPointer (0), out.getNumSamples()));
        CHECK_GT (level, -40.0);
        CHECK_LT (out.getMagnitude (0, 48000), 4.0f);
    }
}

TEST ("library: scans folders, favourites, recent, stepping")
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-lib");
    root.deleteRecursively();
    for (auto rel : { "Marshall/crunch.nam", "Marshall/lead.nam", "Fender/clean.nam", "Fender/readme.txt" })
        root.getChildFile (rel).create();

    Library lib (root.getChildFile ("settings.xml"));
    lib.addFolder (Library::Kind::amp, root);
    int inRoot = 0;
    for (const auto& item : lib.getItems (Library::Kind::amp))
        inRoot += item.file.isAChildOf (root) ? 1 : 0;
    CHECK (inRoot == 3); // the .txt is ignored

    const auto lead = root.getChildFile ("Marshall/lead.nam");
    lib.setFavourite (lead, true);
    CHECK (lib.isFavourite (lead));
    lib.markUsed (Library::Kind::amp, lead);
    CHECK (lib.getRecent (Library::Kind::amp)[0] == lead.getFullPathName());

    const auto next = lib.step (Library::Kind::amp, lead, 1);
    const auto prev = lib.step (Library::Kind::amp, next, -1);
    CHECK (next.existsAsFile() && next != lead);
    CHECK (prev == lead);
    root.deleteRecursively();
}

TEST ("editor: opens, renders, survives switching every module")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    CHECK (editor != nullptr);
    CHECK (editor->getWidth() >= 900);

    if (auto* e = dynamic_cast<AmpStackEditor*> (editor.get()))
    {
        for (int m = 0; m < numModules; ++m)
        {
            e->selectModule ((Module) m);
            auto image = e->createComponentSnapshot (e->getLocalBounds());
            CHECK (image.isValid());
        }
    }

    // AMPSTACK_SCREENSHOT=dir writes one PNG per module, for docs and visual review.
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    if (auto* e = dynamic_cast<AmpStackEditor*> (editor.get()); e != nullptr && shotDir.isNotEmpty())
    {
        p.loadModel (exampleModel ("A2.nam"));
        p.waitForModel (10000);
        pumpMessages (200);
        for (int m = 0; m < numModules; ++m)
        {
            e->selectModule ((Module) m);
            pumpMessages (50);
            const auto file = juce::File (shotDir).getChildFile (juce::String ("ampstack-") + infoFor ((Module) m).shortName + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
        }
        e->setTunerOpen (true);
        const auto file = juce::File (shotDir).getChildFile ("ampstack-TUNER.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
        e->setTunerOpen (false);
    }
}

// AMPSTACK_BENCH_MODEL=/path/model.nam measures the whole chain with a real capture.
TEST ("benchmark: full chain CPU (optional)")
{
    const auto model = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_BENCH_MODEL", {});
    if (model.isEmpty())
        return;

    for (bool everything : { false, true })
    {
        AmpStackProcessor p;
        p.prepareToPlay (sr, 128);
        p.loadModel (juce::File (model));
        p.waitForModel (20000);
        for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::cabOn, ids::eqOn, ids::dblOn, ids::bassOn })
            set (p, id, everything ? 1.0f : 0.0f);
        set (p, ids::gateOn, 1.0f);
        set (p, ids::eqOn, 1.0f);
        p.loadImpulse (writeTestImpulse());

        const int seconds = 10;
        const auto t0 = std::chrono::steady_clock::now();
        run (p, 128, (int) sr * seconds);
        const double used = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        INFO ((everything ? "every block on" : "gate + amp + EQ") << ", 128-sample buffers: "
              << used / seconds * 100.0 << " % of one core");
    }
}
