// VoxStack (issue #12): the vocal chain built from the shared modules.
#include "TestFramework.h"
#include "VoxStackSpec.h"
#include "shared/chain/ChainEditor.h"
#include "shared/core/LibraryFolder.h"
#include "shared/presets/BlockPresets.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <juce_audio_processors/juce_audio_processors.h>

#include <numbers>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// A sung phrase stand-in: a gliding voice (harmonics with a formant bump), syllables, and short S bursts.
std::vector<float> syntheticVocal (int n)
{
    std::vector<float> v ((size_t) n);
    juce::Random rng (11);
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const double f0 = 196.0 * std::pow (2.0, 0.25 * std::sin (2.0 * std::numbers::pi * 0.4 * t));
        phase += 2.0 * std::numbers::pi * f0 / sr;
        double x = 0.0;
        for (int h = 1; h <= 20; ++h)
        {
            const double fh = f0 * h, formant = std::exp (-std::pow ((fh - 700.0) / 600.0, 2.0)) + 0.5 * std::exp (-std::pow ((fh - 2500.0) / 800.0, 2.0));
            x += (0.6 / h + 0.4 * formant) * std::sin (h * phase);
        }
        const double syllable = 0.5 + 0.5 * std::sin (2.0 * std::numbers::pi * 2.5 * t);
        const bool s = std::fmod (t, 1.6) > 1.45; // an S every 1.6 s
        v[(size_t) i] = (float) (0.12 * x * syllable) + (s ? 0.08f * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f);
    }
    return v;
}

float runChain (ChainProcessor& p, const std::vector<float>& in, juce::AudioBuffer<float>& out)
{
    out.setSize (2, (int) in.size());
    juce::MidiBuffer midi;
    for (int start = 0; start < (int) in.size(); start += 256)
    {
        const int n = std::min (256, (int) in.size() - start);
        juce::AudioBuffer<float> block (2, n);
        for (int c = 0; c < 2; ++c)
            block.copyFrom (c, 0, in.data() + start, n);
        p.processBlock (block, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, start, block, c, 0, n);
    }
    double sum = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = out.getNumSamples() / 4; i < out.getNumSamples(); ++i)
            sum += (double) out.getSample (c, i) * out.getSample (c, i);
    return (float) (10.0 * std::log10 (sum / (2.0 * out.getNumSamples() * 0.75) + 1e-20));
}
} // namespace

TEST ("voxstack: the chain is the modules in order, every preset plays and they sit at a similar level")
{
    ChainProcessor p (voxstack::voxStackSpec());
    CHECK (p.getNumModules() == 12);
    const char* order[] { "GATE", "TUNE", "COMP", "EQ", "SATURATE", "DE-ESS", "PITCH", "VOCODER", "DOUBLE", "DELAY", "REVERB", "LIMITER" };
    for (int i = 0; i < 12; ++i)
        CHECK (juce::String (p.getModule (i).getInfo().shortName) == order[i]);
    p.prepareToPlay (sr, 256);

    BlockPresets presets (p.getState(), p.chainPresetSpec());
    const auto vocal = syntheticVocal ((int) sr * 4);
    float lo = 100.0f, hi = -100.0f;
    for (const auto& preset : p.getSpec().presets)
    {
        CHECK (presets.load (preset.name));
        CHECK (presets.findMatch (preset.name) == juce::String (preset.name));
        juce::AudioBuffer<float> out;
        const float level = runChain (p, vocal, out);
        const float peak = out.getMagnitude (0, out.getNumSamples());
        INFO (preset.name << ": " << level << " dB RMS, peak " << db (peak) << " dB");
        CHECK (finite (out.getReadPointer (0), out.getNumSamples()) && finite (out.getReadPointer (1), out.getNumSamples()));
        lo = std::min (lo, level);
        hi = std::max (hi, level);
    }
    INFO ("spread " << hi - lo << " dB");
    CHECK_LT (hi - lo, 1.5); // levelled with Output in each preset
}

TEST ("voxstack: state keeps the space and the selected block; Pitch's latency counts only while it is on")
{
    const auto spaceDir = libraryFolder().getChildFile ("Spaces/Vox Test Room");
    spaceDir.createDirectory();
    const auto file = spaceDir.getChildFile ("vox_room.wav");
    {
        juce::AudioBuffer<float> ir (2, 4800);
        juce::Random rng (2);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4800; ++i)
                ir.setSample (c, i, (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-i / 800.0f));
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (file);
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    }

    ChainProcessor p (voxstack::voxStackSpec());
    p.prepareToPlay (sr, 256);
    auto& reverb = dynamic_cast<ReverbModule&> (p.getModule (10));
    reverb.loadSpaceReference ("@Spaces/Vox Test Room|vox_room");
    CHECK (reverb.waitForSpace (10000));
    p.selectedBlock = 3;
    juce::MemoryBlock blob;
    p.getStateInformation (blob);

    ChainProcessor q (voxstack::voxStackSpec());
    q.prepareToPlay (sr, 256);
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    auto& reverb2 = dynamic_cast<ReverbModule&> (q.getModule (10));
    CHECK (reverb2.waitForSpace (10000));
    CHECK (reverb2.getSpaceReference() == "@Spaces/Vox Test Room|vox_room");
    CHECK (q.selectedBlock == 3);

    // Pitch off: no latency; on: its 10.6 ms (reported from the message thread).
    CHECK (q.getLatencySamples() == 0);
    auto* pitchOn = q.getState().getParameter (PitchModule::ids::on);
    pitchOn->setValueNotifyingHost (1.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    CHECK_NEAR (q.getLatencySamples() * 1000.0 / sr, 10.6, 0.2);
    spaceDir.deleteRecursively();
}

TEST ("voxstack: the editor opens on every block and renders")
{
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    ChainProcessor p (voxstack::voxStackSpec());
    p.prepareToPlay (sr, 256);
    BlockPresets (p.getState(), p.chainPresetSpec()).load ("Pop lead");
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<ChainEditor*> (editor.get());
    CHECK (e != nullptr);
    const auto vocal = syntheticVocal ((int) sr);
    for (int block = 0; block < p.getNumModules(); ++block)
    {
        e->selectBlock (block);
        juce::AudioBuffer<float> out;
        runChain (p, vocal, out);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        CHECK (image.isValid());
        // Every block "Pop lead" switches on shows a preset name, at least the chain preset's own.
        if (p.getModule (block).isOn())
        {
            INFO (p.getModule (block).getInfo().name << ": " << e->getBlockPresetText());
            CHECK (! e->getBlockPresetText().startsWith ("- "));
            CHECK (! e->getBlockPresetText().endsWith ("*"));
        }
        if (shotDir.isNotEmpty() && (block == 0 || block == 1 || block == 4 || block == 5 || block == 11))
        {
            const auto name = juce::String (p.getModule (block).getInfo().shortName);
            const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (shotDir).getChildFile ("voxstack-" + name + ".png");
            f.deleteFile();
            juce::FileOutputStream stream (f);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
}

TEST ("voxstack: the built VST3 loads in a host and plays")
{
    const juce::File bundle (VOXSTACK_BUILT_VST3);
    INFO (bundle.getFullPathName());
    CHECK (bundle.exists());
    if (! bundle.exists())
        return;
    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat().findAllTypesForFile (found, bundle.getFullPathName());
    CHECK (found.size() == 1);
    if (found.isEmpty())
        return;
    CHECK (found[0]->name == "VoxStack");
    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());
    juce::String error;
    auto plugin = formats.createPluginInstance (*found[0], sr, 512, error);
    CHECK (plugin != nullptr);
    if (plugin == nullptr)
        return;
    plugin->prepareToPlay (sr, 512);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> b (2, 512);
    const auto vocal = syntheticVocal (512 * 40);
    float peak = 0.0f;
    for (int block = 0; block < 40; ++block)
    {
        for (int c = 0; c < 2; ++c)
            b.copyFrom (c, 0, vocal.data() + block * 512, 512);
        plugin->processBlock (b, midi);
        peak = std::max (peak, b.getMagnitude (0, 0, 512));
    }
    CHECK_GT (peak, 0.01f);
    CHECK_LT (peak, 1.0f);
    plugin->releaseResources();
}

TEST ("voxstack: like AmpStack - latency readout, Low latency mode, unsaved changes, tuner, the preset in the project")
{
    ChainProcessor p (voxstack::voxStackSpec());
    p.setLowLatency (false);
    p.prepareToPlay (sr, 256);
    p.loadPreset ("Hard tune");
    CHECK (p.getCurrentPreset() == "Hard tune");
    CHECK (! p.isDirty());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);

    // Tune is on in Hard tune: its 18 ms are reported and listed; Low latency brings them to ~3 ms.
    const int normal = p.getLatencySamples();
    INFO (p.describeLatency().joinIntoString (" | "));
    CHECK_NEAR (normal * 1000.0 / sr, 18.9, 0.3); // Tune 18.3 + the saturation's oversampling 0.6
    CHECK (p.describeLatency()[0].startsWith ("Tune"));
    p.setLowLatency (true);
    CHECK_LT (p.getLatencySamples() * 1000.0 / sr, 4.5);
    p.setLowLatency (false);
    CHECK (p.getLatencySamples() == normal);

    // An edit makes the preset dirty and is described by block.
    auto* drive = p.getState().getParameter (SaturationModule::ids::drive);
    drive->setValueNotifyingHost (drive->convertTo0to1 (12.0f));
    CHECK (p.isDirty());
    INFO (p.describeUnsavedChanges());
    CHECK (p.describeUnsavedChanges().contains ("Saturation: 1 change"));

    // The preset's name travels with the project.
    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ChainProcessor q (voxstack::voxStackSpec());
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    CHECK (q.getCurrentPreset() == "Hard tune");
    CHECK (q.isDirty());

    // The tuner hears the input and, muting, silences the output.
    p.tunerActive = true;
    p.tunerMute = true;
    juce::AudioBuffer<float> b (2, 256);
    juce::MidiBuffer midi;
    for (int i = 0; i < 256; ++i)
        for (int c = 0; c < 2; ++c)
            b.setSample (c, i, 0.3f * std::sin (0.05f * (float) i));
    p.processBlock (b, midi);
    CHECK (b.getMagnitude (0, 256) == 0.0f);
    std::vector<float> heard (256);
    p.tunerInput.read (heard.data(), 256);
    CHECK_GT (rms (heard.data(), 256), 0.1f);
    p.tunerActive = false;

    // The editor: T opens the tuner, Tab moves to the next block.
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<ChainEditor*> (editor.get());
    e->selectBlock (0);
    CHECK (e->keyPressed (juce::KeyPress ('t', {}, 't')));
    CHECK (e->isTunerOpen() && p.tunerActive.load());
    CHECK (e->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (! e->isTunerOpen());
    CHECK (e->keyPressed (juce::KeyPress (juce::KeyPress::tabKey)));
    CHECK (e->getSelectedBlock() == 1);
}
