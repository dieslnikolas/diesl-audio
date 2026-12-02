// VoxStack (issue #12): the vocal chain built from the shared modules.
#include "TestFramework.h"
#include "VoxStackSpec.h"
#include "shared/chain/ChainEditor.h"
#include "shared/core/LibraryFolder.h"
#include "shared/presets/BlockPresets.h"
#include "shared/tests/ModuleTestHelpers.h"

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

TEST ("voxstack: in the registry as Vox, Diesl Mix's gain and bypass reach it, the group is in the project")
{
    ChainProcessor p (voxstack::voxStackSpec());
    auto& link = p.getRegistryLink();
    CHECK (link.getSlot() >= 0);
    CHECK (link.getGroup() == InstanceRegistry::vox);
    juce::AudioProcessor::TrackProperties track;
    track.name = "Lead vox";
    p.updateTrackProperties (track);
    p.prepareToPlay (sr, 256);

    const auto vocal = syntheticVocal ((int) sr);
    juce::AudioBuffer<float> out;
    const float level = runChain (p, vocal, out);
    link.tick();
    bool found = false;
    for (const auto& info : InstanceRegistry::shared().list())
        if (info.slot == link.getSlot())
            found = info.plugin == "VoxStack" && info.name == "Lead vox" && info.group == InstanceRegistry::vox && info.levelDb > -60.0f;
    CHECK (found);

    // A gain from Diesl Mix comes after everything, the limiter too.
    InstanceRegistry::shared().post (link.getSlot(), InstanceRegistry::Command::gainDb, -6.0f);
    link.tick();
    CHECK_NEAR (runChain (p, vocal, out), level - 6.0f, 0.3);

    // Bypassed: once the gains have ramped to 0 dB, the voice comes out as it went in. One command per tick: the
    // slot keeps only the newest.
    InstanceRegistry::shared().post (link.getSlot(), InstanceRegistry::Command::gainDb, 0.0f);
    link.tick();
    InstanceRegistry::shared().post (link.getSlot(), InstanceRegistry::Command::bypass, 1.0f);
    link.tick();
    CHECK (link.isBypassed());
    runChain (p, vocal, out);
    float worst = 0.0f;
    for (int i = (int) sr / 2; i < (int) sr; ++i)
        worst = std::max (worst, std::abs (out.getSample (0, i) - vocal[(size_t) i]));
    CHECK_LT (worst, 1.0e-5f);

    link.setGroup (InstanceRegistry::drums);
    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ChainProcessor q (voxstack::voxStackSpec());
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    CHECK (q.getRegistryLink().getGroup() == InstanceRegistry::drums);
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

namespace
{
// Energy (dB) of the left channel around a frequency, from a quarter in (after the gate and compressor settle).
double bandDb (const juce::AudioBuffer<float>& b, double hz)
{
    Biquad f[2];
    for (auto& x : f)
        x.set (Biquad::Type::bandPass, sr, hz, 1.4);
    double sum = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float y = f[1].processSample (f[0].processSample (b.getSample (0, i)));
        if (i >= b.getNumSamples() / 4)
            sum += (double) y * y;
    }
    return 10.0 * std::log10 (sum + 1e-20);
}

std::vector<float> closeToTheMic (const std::vector<float>& v)
{
    // Right into a cardioid the low mids swell (proximity effect and the room's box): +6 dB around 320 Hz.
    Biquad shelf;
    shelf.set (Biquad::Type::peak, sr, 320.0, 1.0, 6.0);
    std::vector<float> out (v);
    for (auto& x : out)
        x = shelf.processSample (x);
    return out;
}
} // namespace

TEST ("voxstack: Warm lead keeps the body and takes the mud, more of it close to the mic")
{
    ChainProcessor p (voxstack::voxStackSpec());
    p.prepareToPlay (sr, 256);
    BlockPresets presets (p.getState(), p.chainPresetSpec());
    const auto far = syntheticVocal ((int) sr * 4), close = closeToTheMic (far);

    // Mud (250-450 Hz) against the body (the voice's fundamental, about 150-200 Hz), in dB.
    auto mudOverBody = [&] (const char* preset, const std::vector<float>& in) {
        CHECK (presets.load (preset));
        juce::AudioBuffer<float> out;
        runChain (p, in, out);
        return bandDb (out, 340.0) - bandDb (out, 170.0);
    };
    juce::AudioBuffer<float> inFar (1, (int) far.size()), inClose (1, (int) close.size());
    inFar.copyFrom (0, 0, far.data(), (int) far.size());
    inClose.copyFrom (0, 0, close.data(), (int) close.size());
    const double rawFar = bandDb (inFar, 340.0) - bandDb (inFar, 170.0), rawClose = bandDb (inClose, 340.0) - bandDb (inClose, 170.0);

    auto& eq = dynamic_cast<EqModule&> (p.getModule (3));
    const double popClose = mudOverBody ("Pop lead", close), warmClose = mudOverBody ("Warm lead", close);
    const float amountClose = eq.dynamicAmount[EqModule::mid1Band].load();
    const double warmFar = mudOverBody ("Warm lead", far);
    const float amountFar = eq.dynamicAmount[EqModule::mid1Band].load();
    const double dryClose = mudOverBody ("Warm dry", close);
    INFO ("dynamic low mid at the end: close " << amountClose << ", far " << amountFar);
    INFO ("mud over body: input far " << rawFar << " close " << rawClose << ", Pop lead close " << popClose
          << ", Warm lead close " << warmClose << " far " << warmFar << ", Warm dry close " << dryClose);
    CHECK_LT (warmClose, popClose - 1.0);              // less mud than Pop lead
    CHECK_GT (amountClose, amountFar + 0.1f);          // the dynamic cut works harder close to the mic
    CHECK_LT (warmClose - rawClose, warmFar - rawFar);
    CHECK_LT (dryClose, popClose - 1.0);
}

TEST ("voxstack: the Vocoder plays a synth from the sidechain (3/4), Robot without one")
{
    ChainProcessor p (voxstack::voxStackSpec());
    CHECK (p.getBusCount (true) == 2);
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    CHECK (p.setBusesLayout (layout));
    p.prepareToPlay (sr, 256);
    BlockPresets presets (p.getState(), p.chainPresetSpec());
    CHECK (presets.load ("Robot vocoder"));
    setParam (p.getState(), VocoderModule::ids::carrier, (float) VocoderModule::Carrier::sidechain);
    setParam (p.getState(), VocoderModule::ids::sibilance, 0.0f);
    auto& vocoder = dynamic_cast<VocoderModule&> (p.getModule (7));

    const auto vocal = syntheticVocal ((int) sr * 2);
    auto play = [&] (bool synth) {
        juce::MidiBuffer midi;
        double phase = 0.0, sum = 0.0;
        for (int start = 0; start < (int) vocal.size(); start += 256)
        {
            const int n = std::min (256, (int) vocal.size() - start);
            juce::AudioBuffer<float> block (4, n);
            for (int c = 0; c < 2; ++c)
                block.copyFrom (c, 0, vocal.data() + start, n);
            for (int i = 0; i < n; ++i)
            {
                phase = std::fmod (phase + 110.0 / sr, 1.0); // a saw on A2
                const float saw = synth ? (float) (0.3 * (2.0 * phase - 1.0)) : 0.0f;
                block.setSample (2, i, saw);
                block.setSample (3, i, saw);
            }
            p.processBlock (block, midi);
            if (start >= (int) vocal.size() / 4)
                for (int i = 0; i < n; ++i)
                    sum += (double) block.getSample (0, i) * block.getSample (0, i);
        }
        return 10.0 * std::log10 (sum + 1e-20);
    };
    const double silent = play (false);
    const float routedSilent = vocoder.sidechainPeak.load();
    const double withSynth = play (true);
    INFO ("vocoder with a silent sidechain " << silent << " dB, with a synth " << withSynth << " dB, peak " << vocoder.sidechainPeak.load());
    CHECK (routedSilent == 0.0f);
    CHECK_GT (vocoder.sidechainPeak.load(), 0.2f);
    CHECK_GT (withSynth, silent + 20.0); // the synth is what sings the words

    // No sidechain bus: Robot plays instead, and the page hears that nothing is routed.
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
    p.releaseResources();
    CHECK (p.setBusesLayout (layout));
    p.prepareToPlay (sr, 256);
    juce::AudioBuffer<float> out;
    const float robot = runChain (p, vocal, out);
    INFO ("robot fallback " << robot << " dB");
    CHECK_GT (robot, -40.0f);
    CHECK (vocoder.sidechainPeak.load() < 0.0f);
}
