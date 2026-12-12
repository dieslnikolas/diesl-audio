#include "TestFramework.h"

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "shared/plugin/ModuleProcessor.h"
#include "SoundKit.h"
#include "Tone3000.h"
#include "PluginEditor.h"
#include "shared/ui/UnsavedPanel.h"
#include "shared/core/Spectrum.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <map>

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

    p.loadPedal (exampleModel ("wavenet_a1_standard.nam"));
    CHECK (p.waitForModel (10000));
    CHECK (p.getPedalStatus().state == AmpStackProcessor::LoadState::ready);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn,
                     ids::dlyOn, ids::dlySync, ids::revOn, ids::bassOn })
        set (p, id, 1.0f);

    for (int mode : { -12, 7 })
    {
        set (p, ids::shiftSemitones, (float) mode);
        for (int block : { 1, 17, 64, 512, 2048 })
        {
            auto out = run (p, block, 24000);
            const bool ok = finite (out.getReadPointer (0), out.getNumSamples()) && finite (out.getReadPointer (1), out.getNumSamples());
            CHECK (ok);
            const float level = rms (out.getReadPointer (0, 12000), 12000);
            if (block == 512)
                INFO ("interval " << mode << ": level " << db (level) << " dB, peak " << db (out.getMagnitude (0, 24000)) << " dB");
            CHECK_GT (level, 1.0e-4f);
            CHECK_LT (out.getMagnitude (0, 24000), 8.0f);
        }
    }
}

TEST ("processor: bypassed chain is a clean pass-through")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn,
                     ids::dlyOn, ids::revOn, ids::bassOn })
        set (p, id, 0.0f);
    auto out = run (p, 256, 9600);
    const auto in = sine (196.0, sr, 9600, 0.2f);
    float maxDiff = 0.0f;
    for (int i = 0; i < 9600; ++i)
        maxDiff = std::max (maxDiff, std::abs (out.getSample (0, i) - in[(size_t) i]));
    CHECK_LT (maxDiff, 1.0e-4f);
}

TEST ("processor: Pitch at -12 adds an octave below")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    for (auto id : { ids::gateOn, ids::compOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn, ids::dlyOn, ids::revOn })
        set (p, id, 0.0f);
    set (p, ids::pitchOn, 1.0f);
    set (p, ids::shiftSemitones, -12.0f);
    set (p, ids::shiftMix, 0.5f);
    set (p, ids::pitchTone, 600.0f);
    auto out = run (p, 512, 48000, 0.2f, 110.0);
    const float sub = tone (out.getReadPointer (0, 9600), 38400, 55.0, sr);
    const float dry = tone (out.getReadPointer (0, 9600), 38400, 110.0, sr);
    INFO ("55 Hz " << db (sub) << " dB, 110 Hz " << db (dry) << " dB");
    CHECK_GT (db (sub), -30.0);
    CHECK_GT (db (dry), -30.0);
}

namespace
{
// An old preset (all parameters at their defaults) with these values changed, loaded into p.
void loadOld (AmpStackProcessor& p, const std::vector<std::pair<const char*, double>>& values)
{
    AmpStackProcessor fresh;
    auto xml = fresh.getState().copyState().createXml();
    for (auto* child : xml->getChildIterator())
        for (auto& [id, v] : values)
            if (child->getStringAttribute ("id") == id)
                child->setAttribute ("value", v);
    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*xml, block);
    p.setStateInformation (block.getData(), (int) block.getSize());
}
} // namespace

TEST ("presets: an old Bass Sim preset moves to Pitch, an octave down with its tone")
{
    AmpStackProcessor p;
    loadOld (p, { { ids::bassOn, 1.0 }, { ids::pitchOn, 0.0 }, { ids::bassLevel, -6.0 }, { ids::bassTone, 400.0 } });
    CHECK_NEAR (get (p, ids::pitchOn), 1.0, 0.01);
    CHECK_NEAR (get (p, ids::pitchMode), 1.0, 0.01);
    CHECK_NEAR (get (p, ids::bassOn), 0.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftSemitones), -12.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftMix), 0.334, 0.01); // bass -6 dB under the guitar at 0 dB
    CHECK_NEAR (get (p, ids::pitchTone), 400.0, 1.0);
}

TEST ("presets: old Octaver, Sub, Bass and Shift settings land on Interval, Dry / Wet and Tone")
{
    AmpStackProcessor p;
    // Octaver: octave down 0.8 next to dry 0.8.
    loadOld (p, { { ids::pitchOn, 1.0 }, { ids::pitchMode, 0.0 }, { ids::octDown, 0.8 }, { ids::octUp, 0.0 }, { ids::octDry, 0.8 } });
    CHECK_NEAR (get (p, ids::pitchMode), 1.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftSemitones), -12.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftMix), 0.5, 0.01);
    CHECK_GT (get (p, ids::pitchTone), 19000.0);
    // Octaver with only the octave up.
    loadOld (p, { { ids::pitchOn, 1.0 }, { ids::pitchMode, 0.0 }, { ids::octDown, 0.0 }, { ids::octUp, 0.6 }, { ids::octDry, 1.0 } });
    CHECK_NEAR (get (p, ids::shiftSemitones), 12.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftMix), 0.375, 0.01);
    // Sub: a round octave down.
    loadOld (p, { { ids::pitchOn, 1.0 }, { ids::pitchMode, 2.0 }, { ids::octDown, 1.0 }, { ids::octDry, 0.0 } });
    CHECK_NEAR (get (p, ids::shiftSemitones), -12.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftMix), 1.0, 0.01);
    CHECK_NEAR (get (p, ids::pitchTone), 400.0, 1.0);
    // Bass only (guitar level at the bottom), its tone kept.
    loadOld (p, { { ids::pitchOn, 1.0 }, { ids::pitchMode, 3.0 }, { ids::bassLevel, 0.0 }, { ids::bassTone, 500.0 }, { ids::guitarLevel, -60.0 } });
    CHECK_NEAR (get (p, ids::shiftSemitones), -12.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftMix), 1.0, 0.01);
    CHECK_NEAR (get (p, ids::pitchTone), 500.0, 1.0);
    CHECK_NEAR (get (p, ids::guitarLevel), 0.0, 0.01);
    // Shift keeps its interval and mix.
    loadOld (p, { { ids::pitchOn, 1.0 }, { ids::pitchMode, 1.0 }, { ids::shiftSemitones, -5.0 }, { ids::shiftMix, 0.7 } });
    CHECK_NEAR (get (p, ids::shiftSemitones), -5.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftMix), 0.7, 0.01);
    // Pitch off: only the mode moves, the shift settings stay.
    loadOld (p, { { ids::pitchOn, 0.0 }, { ids::pitchMode, 0.0 }, { ids::shiftSemitones, -2.0 } });
    CHECK_NEAR (get (p, ids::pitchMode), 1.0, 0.01);
    CHECK_NEAR (get (p, ids::shiftSemitones), -2.0, 0.01);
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

TEST ("processor: Pitch reports its latency, and it matches the delay of a pick attack")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    for (auto id : { ids::gateOn, ids::compOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn, ids::dlyOn, ids::revOn,
                     ids::limOn })
        set (p, id, 0.0f);
    pumpMessages (300);
    CHECK (p.getLatencySamples() == 0);
    set (p, ids::pitchOn, 1.0f);
    pumpMessages (300);
    const int latency = p.getLatencySamples();
    INFO ("reported " << latency << " samples: " << p.describeLatency().joinIntoString (" | "));
    CHECK (latency > 100 && latency < 700);

    // A pluck after silence, through only the dry part and only the shifted part.
    for (float semitones : { -12.0f, -2.0f, 7.0f })
        for (float mix : { 0.0f, 1.0f })
        {
            set (p, ids::shiftSemitones, semitones);
            set (p, ids::shiftMix, mix);
            p.prepareToPlay (sr, 256);
            const int n = 24000, at = 9600;
            juce::AudioBuffer<float> buf (2, n);
            buf.clear();
            for (int i = at; i < n; ++i)
            {
                const double t = (i - at) / sr;
                float v = 0.0f;
                for (int h = 1; h <= 8; ++h)
                    v += (float) (0.3 / h * std::exp (-3.0 * t) * std::sin (2.0 * std::numbers::pi * 110.0 * h * t));
                buf.setSample (0, i, v);
                buf.setSample (1, i, v);
            }
            juce::MidiBuffer midi;
            for (int i = 0; i < n; i += 256)
            {
                juce::AudioBuffer<float> part (buf.getArrayOfWritePointers(), 2, i, std::min (256, n - i));
                p.processBlock (part, midi);
            }
            const float peak = buf.getMagnitude (0, 0, n);
            int onset = -1;
            for (int i = 0; i < n && onset < 0; ++i)
                if (std::abs (buf.getSample (0, i)) > 0.1f * peak)
                    onset = i;
            INFO ("interval " << semitones << ", mix " << mix << ": attack after " << (onset - at) << " samples");
            CHECK (std::abs (onset - at - latency) <= 48); // within 1 ms
        }
}

TEST ("processor: low latency mode runs captures without the resampler")
{
    AmpStackProcessor p;
    p.setLowLatency (false);
    p.prepareToPlay (44100.0, 512); // the example captures are 48 kHz
    p.loadModel (exampleModel ("wavenet_a1_standard.nam"));
    CHECK (p.waitForModel (10000));
    pumpMessages (300);
    const int normal = p.getLatencySamples();
    INFO ("normal " << normal << ": " << p.describeLatency().joinIntoString (" | "));
    CHECK (normal > 0);
    CHECK (p.describeLatency()[0].contains ("resampled"));

    p.setLowLatency (true);
    CHECK (p.waitForModel (10000));
    pumpMessages (300);
    INFO (p.describeLatency().joinIntoString (" | "));
    CHECK (p.getLatencySamples() == 0);
    CHECK (p.describeLatency()[0].contains ("host rate"));

    // It still plays.
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 512; ++i)
        block.setSample (0, i, 0.3f * std::sin (0.05f * (float) i));
    block.copyFrom (1, 0, block, 0, 0, 512);
    p.processBlock (block, midi);
    CHECK (std::isfinite (block.getMagnitude (0, 512)));
    p.setLowLatency (false); // the setting is shared with other instances
}

TEST ("processor: low latency mode switches Pitch to its fast shifter, and the host is told (#28)")
{
    AmpStackProcessor p;
    p.setLowLatency (false);
    p.prepareToPlay (48000.0, 256);
    set (p, ids::pitchOn, 1.0f);
    set (p, ids::shiftSemitones, -12.0f);
    juce::AudioBuffer<float> block (2, 256);
    juce::MidiBuffer midi;
    auto play = [&] {
        block.clear();
        p.processBlock (block, midi);
        pumpMessages (300); // latency is reported from a 5 Hz timer
    };
    play();
    const int normal = p.getLatencySamples();
    p.setLowLatency (true);
    play();
    const int fast = p.getLatencySamples();
    INFO ("pitch latency " << normal << " -> " << fast << " samples: " << p.describeLatency().joinIntoString (" | "));
    CHECK_NEAR (normal * 1000.0 / 48000.0, 10.6, 0.2);
    CHECK_LT (fast * 1000.0 / 48000.0, 3.5);
    p.setLowLatency (false); // the setting is shared with other instances
    play();
    CHECK (p.getLatencySamples() == normal);
}

TEST ("presets: parameters missing from an older preset fall back to defaults")
{
    AmpStackProcessor p;
    set (p, ids::revOn, 1.0f);
    set (p, ids::dlyMix, 0.9f);
    // An old preset knows nothing about delay or reverb.
    auto xml = juce::XmlDocument::parse ("<AmpStack><PARAM id=\"eq_low\" value=\"3.0\"/></AmpStack>");
    p.applyStateXml (*xml, true);
    CHECK_NEAR (get (p, ids::eqLow), 3.0, 0.05);
    CHECK_NEAR (get (p, ids::revOn), 0.0, 0.01);
    CHECK_NEAR (get (p, ids::dlyMix), 0.25, 0.01);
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
        p.loadPedal (exampleModel ("wavenet_a1_standard.nam"));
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
    CHECK (q.getPedalStatus().file == exampleModel ("wavenet_a1_standard.nam"));
    CHECK (q.selectedModule == (int) Module::eq);
}

TEST ("pedalboard: three pedals in series, each with its own switch, presets and projects store every slot (#4)")
{
    const auto drive = exampleModel ("wavenet_a1_standard.nam"), fuzz = exampleModel ("A2.nam");
    auto differs = [] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) {
        float d = 0.0f;
        for (int i = 4800; i < a.getNumSamples(); ++i)
            d = std::max (d, std::abs (a.getSample (0, i) - b.getSample (0, i)));
        return d;
    };
    juce::MemoryBlock blob;
    {
        AmpStackProcessor p;
        p.prepareToPlay (sr, 256);
        for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn, ids::dlyOn, ids::revOn })
            set (p, id, 0.0f);
        set (p, ids::pedalOn, 1.0f);
        const auto dry = run (p, 256, 9600);

        p.loadPedal (0, drive);
        p.loadPedal (2, fuzz);
        CHECK (p.waitForModel (10000));
        CHECK (p.getPedalStatus (0).file == drive);
        CHECK (p.getPedalStatus (1).state == AmpStackProcessor::LoadState::empty);
        CHECK (p.getPedalStatus (2).file == fuzz);
        const auto both = run (p, 256, 9600);
        CHECK_GT (differs (both, dry), 1.0e-3f);

        // Each pedal switches on its own: without the fuzz the drive alone plays, and the other way round.
        set (p, ids::pedalSlotOn[2], 0.0f);
        const auto driveOnly = run (p, 256, 9600);
        CHECK_GT (differs (driveOnly, both), 1.0e-3f);
        CHECK_GT (differs (driveOnly, dry), 1.0e-3f);
        set (p, ids::pedalSlotOn[0], 0.0f);
        set (p, ids::pedalSlotOn[2], 1.0f);
        const auto fuzzOnly = run (p, 256, 9600);
        CHECK_GT (differs (fuzzOnly, both), 1.0e-3f);
        CHECK_GT (differs (fuzzOnly, driveOnly), 1.0e-3f);
        set (p, ids::pedalSlotOn[2], 0.0f);
        CHECK_LT (differs (run (p, 256, 9600), dry), 1.0e-4f);
        set (p, ids::pedalSlotOn[0], 1.0f);
        set (p, ids::pedalSlotOn[2], 1.0f);

        // Each pedal has its own drive and level.
        set (p, ids::pedalSlotInput[2], 12.0f);
        const auto driven = run (p, 256, 9600);
        CHECK_GT (differs (driven, both), 1.0e-3f);
        set (p, ids::pedalSlotOutput[2], -12.0f);
        const auto quieter = run (p, 256, 9600);
        CHECK_LT (quieter.getRMSLevel (0, 4800, 4800), driven.getRMSLevel (0, 4800, 4800) * 0.5f);
        set (p, ids::pedalSlotOutput[1], -12.0f); // slot 2 is empty: its level changes nothing
        CHECK_LT (differs (run (p, 256, 9600), quieter), 1.0e-4f);
        set (p, ids::pedalSlotOutput[1], 0.0f);

        // Unsaved changes (the preset snapshot) see every slot: its parameters and its capture file.
        p.markPresetClean();
        CHECK (p.describeUnsavedChanges().isEmpty());
        set (p, ids::pedalSlotOn[1], 0.0f);
        CHECK (p.describeUnsavedChanges() == "1 change: Pedal");
        set (p, ids::pedalSlotOn[1], 1.0f);
        CHECK (p.describeUnsavedChanges().isEmpty());
        p.loadPedal (1, fuzz);
        CHECK (p.waitForModel (10000));
        CHECK (p.describeUnsavedChanges() == "1 change: Pedal");
        p.loadPedal (2, drive);
        CHECK (p.waitForModel (10000));
        CHECK (p.describeUnsavedChanges() == "2 changes: Pedal (2)");
        set (p, ids::pedalSlotOutput[2], -6.0f);
        CHECK (p.describeUnsavedChanges() == "3 changes: Pedal (3)");
        p.loadPedal (2, fuzz);
        CHECK (p.waitForModel (10000));
        p.clearPedal (1);
        set (p, ids::pedalSlotOutput[2], -12.0f);
        CHECK (p.describeUnsavedChanges().isEmpty());

        // The library loads into the selected pedal.
        p.setSelectedPedal (1);
        p.loadFile (Library::Kind::pedal, drive);
        CHECK (p.waitForModel (10000));
        CHECK (p.getPedalStatus (1).file == drive);
        CHECK (p.getStatus (Library::Kind::pedal).file == drive);
        CHECK (p.getPedalStatus (2).file == fuzz);
        p.getStateInformation (blob);
    }

    AmpStackProcessor q;
    q.prepareToPlay (sr, 256);
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    CHECK (q.waitForModel (10000));
    CHECK (q.getPedalStatus (0).file == drive);
    CHECK (q.getPedalStatus (1).file == drive);
    CHECK (q.getPedalStatus (2).file == fuzz);
    CHECK_NEAR (get (q, ids::pedalSlotInput[2]), 12.0, 0.05);
    CHECK_NEAR (get (q, ids::pedalSlotOutput[2]), -12.0, 0.05);
    CHECK (q.getSelectedPedal() == 1);

    // A project saved before the board has only "pedal": slots 2-3 empty, slot 1 its pedal.
    {
        AmpStackProcessor r;
        r.prepareToPlay (sr, 256);
        r.setStateInformation (blob.getData(), (int) blob.getSize());
        CHECK (r.waitForModel (10000));
        auto older = r.createStateXml (true);
        older->removeAttribute ("pedal2");
        older->removeAttribute ("pedal3");
        older->setAttribute ("pedal", fuzz.getFullPathName());
        r.applyStateXml (*older, false);
        CHECK (r.waitForModel (10000));
        CHECK (r.getPedalStatus (0).file == fuzz);
        CHECK (r.getPedalStatus (1).state == AmpStackProcessor::LoadState::empty);
        CHECK (r.getPedalStatus (2).state == AmpStackProcessor::LoadState::empty);
    }

    // A preset names its whole board: a slot it leaves empty is emptied.
    auto preset = q.createStateXml (true);
    preset->setAttribute ("pedal", "");
    preset->setAttribute ("pedal2", "");
    q.applyStateXml (*preset, true);
    CHECK (q.waitForModel (10000));
    CHECK (q.getPedalStatus (0).state == AmpStackProcessor::LoadState::empty);
    CHECK (q.getPedalStatus (1).state == AmpStackProcessor::LoadState::empty);
    CHECK (q.getPedalStatus (2).file == fuzz);
    // A preset from before the board (one pedal) lands on slot 1, its drive and level with it.
    auto old = q.createStateXml (false);
    old->setAttribute ("pedal", drive.getFullPathName());
    if (auto* param = old->getChildByAttribute ("id", ids::pedalInput))
        param->setAttribute ("value", 6.0);
    q.applyStateXml (*old, true);
    CHECK (q.waitForModel (10000));
    CHECK (q.getPedalStatus (0).file == drive);
    CHECK (q.getPedalStatus (2).state == AmpStackProcessor::LoadState::empty);
    CHECK_NEAR (get (q, ids::pedalInput), 6.0, 0.05);
    // One that names no pedal at all (chain-only, no pedal used) keeps the board.
    auto none = q.createStateXml (false);
    q.applyStateXml (*none, true);
    CHECK (q.getPedalStatus (0).file == drive);

    // Remove takes the capture out of a slot, and the saved state forgets it.
    q.clearPedal (0);
    CHECK (q.getPedalStatus (0).state == AmpStackProcessor::LoadState::empty);
    CHECK (q.createStateXml (true)->getStringAttribute ("pedal").isEmpty());
}

TEST ("pedalboard: the reported latency counts only the pedals that play (#4)")
{
    AmpStackProcessor p;
    p.setLowLatency (false);
    p.prepareToPlay (44100.0, 256); // the example captures are 48 kHz, so each pedal is resampled
    set (p, ids::pedalOn, 0.0f);
    pumpMessages (300);
    const int base = p.getLatencySamples();
    p.loadPedal (0, exampleModel ("wavenet_a1_standard.nam"));
    p.loadPedal (1, exampleModel ("A2.nam"));
    CHECK (p.waitForModel (10000));
    pumpMessages (300);
    CHECK (p.getLatencySamples() == base); // the board is off

    set (p, ids::pedalOn, 1.0f);
    pumpMessages (300);
    const int both = p.getLatencySamples();
    INFO ("base " << base << ", both " << both << ": " << p.describeLatency().joinIntoString (" | "));
    CHECK_GT (both, base);
    set (p, ids::pedalSlotOn[1], 0.0f);
    pumpMessages (300);
    const int one = p.getLatencySamples();
    CHECK_GT (one, base);
    CHECK_LT (one, both);
    set (p, ids::pedalSlotOn[0], 0.0f);
    pumpMessages (300);
    CHECK (p.getLatencySamples() == base);
    set (p, ids::pedalSlotOn[0], 1.0f);
    set (p, ids::pedalSlotOn[1], 1.0f);
    pumpMessages (300);
    CHECK (p.getLatencySamples() == both);
}

TEST ("cab: Mic, Distance and Resonance start neutral, so older presets sound as before (#29)")
{
    AmpStackProcessor p;
    CHECK (p.getCabVoicing().neutral());
    auto xml = p.createStateXml (false);
    for (auto id : { ids::cabMic, ids::cabDistance, ids::cabResonance })
        if (auto* child = xml->getChildByAttribute ("id", id))
            xml->removeChildElement (child, true);
    set (p, ids::cabMic, 0.0f);
    set (p, ids::cabResonance, 4.0f);
    p.applyStateXml (*xml, true);
    CHECK (p.getCabVoicing().neutral());
}

namespace
{
// A copy of an example capture with its gear_type set (null: the key is there without a value).
juce::File writeCaptureWithGear (const juce::File& dest, const char* gearType)
{
    auto json = juce::JSON::parse (exampleModel ("wavenet.nam"));
    auto* root = json.getDynamicObject();
    auto* meta = root->getProperty ("metadata").getDynamicObject();
    meta->setProperty ("gear_type", gearType != nullptr ? juce::var (gearType) : juce::var());
    dest.getParentDirectory().createDirectory();
    dest.replaceWithText (juce::JSON::toString (json, true));
    return dest;
}
} // namespace

TEST ("full rig: told apart by the NAM metadata, else by the name (#18)")
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-rig-test");
    dir.deleteRecursively();
    CHECK (Library::isFullRig (writeCaptureWithGear (dir.getChildFile ("plain name a.nam"), "amp_cab")));
    CHECK (Library::isFullRig (writeCaptureWithGear (dir.getChildFile ("plain name b.nam"), "amp_pedal_cab")));
    CHECK (! Library::isFullRig (writeCaptureWithGear (dir.getChildFile ("Marshall 4x12 full rig.nam"), "amp")));   // metadata wins
    CHECK (Library::isFullRig (writeCaptureWithGear (dir.getChildFile ("Plexi 4x12 SM57.nam"), nullptr)));      // no value: the name
    CHECK (! Library::isFullRig (writeCaptureWithGear (dir.getChildFile ("Marshall 2203 no cab.nam"), nullptr)));
    CHECK (! Library::isFullRig (exampleModel ("wavenet.nam"))); // gear_type amp
    CHECK (Library::nameSaysFullRig ("Twin Reverb - full rig"));
    CHECK (Library::nameSaysFullRig ("JCM800 + cab"));
    CHECK (! Library::nameSaysFullRig ("5150 head only 4x12 ready"));
    CHECK (! Library::nameSaysFullRig ("01. Pedal Clean - Gain 1, Treble 6"));
    dir.deleteRecursively();
}

TEST ("full rig: picking one switches CAB off, an amp head after it switches CAB back on (#18)")
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-rig-test2");
    dir.deleteRecursively();
    const auto rig = writeCaptureWithGear (dir.getChildFile ("rig.nam"), "amp_cab");
    const auto head = writeCaptureWithGear (dir.getChildFile ("head.nam"), "amp");

    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    set (p, ids::cabOn, 1.0f);
    p.loadFile (Library::Kind::amp, rig);
    CHECK (p.waitForModel (10000));
    CHECK (get (p, ids::cabOn) == 0.0f);
    CHECK (p.isAmpFullRig());
    p.loadFile (Library::Kind::amp, head);
    CHECK (p.waitForModel (10000));
    CHECK (get (p, ids::cabOn) == 1.0f);
    CHECK (! p.isAmpFullRig());

    // CAB on by hand with a full rig stays on for the session's next head; CAB off by hand stays off.
    p.loadFile (Library::Kind::amp, rig);
    set (p, ids::cabOn, 1.0f); // stacking a second cabinet on purpose
    p.loadFile (Library::Kind::amp, head);
    CHECK (get (p, ids::cabOn) == 1.0f);
    set (p, ids::cabOn, 0.0f);
    p.loadFile (Library::Kind::amp, head);
    CHECK (get (p, ids::cabOn) == 0.0f);

    // A preset keeps its own CAB setting, whatever capture it names.
    auto xml = p.createStateXml (true);
    xml->setAttribute ("model", rig.getFullPathName());
    if (auto* child = xml->getChildByAttribute ("id", ids::cabOn))
        child->setAttribute ("value", 1.0);
    p.applyStateXml (*xml, true);
    CHECK (p.waitForModel (10000));
    CHECK (get (p, ids::cabOn) == 1.0f);
    dir.deleteRecursively();
}

TEST ("compressor: the #27 parameters sit at the end of AmpStack's list, older states play Clean at 100 %")
{
    AmpStackProcessor p;
    const auto& params = p.getParameters();
    auto idAt = [&params] (int i) { return dynamic_cast<juce::RangedAudioParameter*> (params[i])->paramID; };
    const int n = params.size();
    // Appended in this order: the compressor's (#27), then ducking of the delay and the reverb.
    CHECK (idAt (n - 16) == CompModule::ids::type);
    CHECK (idAt (n - 15) == CompModule::ids::mix);
    CHECK (idAt (n - 14) == CompModule::ids::sidechain);
    CHECK (idAt (n - 13) == DelayModule::ids::duck);
    CHECK (idAt (n - 12) == DelayModule::ids::duckRelease);
    CHECK (idAt (n - 11) == ReverbModule::ids::duck);
    CHECK (idAt (n - 10) == ReverbModule::ids::duckRelease);
    CHECK (idAt (n - 9) == EqModule::ids::dyn[0]); // then the dynamic EQ bands
    CHECK (idAt (n - 2) == EqModule::ids::threshold[3]);
    CHECK (idAt (n - 1) == ReverbModule::ids::gate); // then the reverb's gate

    auto xml = p.createStateXml (false);
    for (auto id : { CompModule::ids::type, CompModule::ids::mix })
        if (auto* child = xml->getChildByAttribute ("id", id))
            xml->removeChildElement (child, true);
    set (p, CompModule::ids::type, 2.0f);
    set (p, CompModule::ids::mix, 0.3f);
    p.applyStateXml (*xml, true);
    CHECK (get (p, CompModule::ids::type) == 0.0f);
    CHECK (get (p, CompModule::ids::mix) == 1.0f);
}

TEST ("presets: factory set exists, save, load, dirty flag, delete")
{
    AmpStackProcessor p;
    auto& presets = p.getPresets();
    const auto names = presets.getPresetNames();
    INFO (names.size() << " presets: " << names.joinIntoString (", "));
    CHECK (names.contains ("General - Clean Stereo"));
    CHECK (names.contains ("General - Guitar + Bass"));

    CHECK (presets.load ("General - Guitar + Bass"));
    CHECK_NEAR (get (p, ids::shiftSemitones), -12.0, 0.01); // the bass is Pitch an octave down, darkened
    CHECK_NEAR (get (p, ids::pitchTone), 450.0, 1.0);
    pumpMessages (300);
    CHECK (! presets.isDirty());

    set (p, ids::shiftMix, 0.25f);
    pumpMessages (300);
    CHECK (presets.isDirty());

    CHECK (presets.save ("My Test Tone"));
    CHECK (! presets.isDirty());
    set (p, ids::shiftMix, 1.0f);
    CHECK (presets.load ("My Test Tone"));
    CHECK_NEAR (get (p, ids::shiftMix), 0.25, 0.01);

    presets.step (1);
    CHECK (presets.getCurrentName() != "My Test Tone");
    CHECK (presets.remove ("My Test Tone"));
    CHECK (! presets.getPresetNames().contains ("My Test Tone"));
}

TEST ("presets: a General preset changes only the chain, the amp, cab and levels stay (#22)")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    const auto ir = writeTestImpulse();
    p.loadModel (exampleModel ("wavenet_a1_standard.nam"));
    CHECK (p.waitForModel (10000));
    p.loadImpulse (ir);
    set (p, ids::cabOn, 1.0f);
    set (p, ids::ampInput, 4.0f);
    set (p, ids::outGain, 3.0f);
    set (p, ids::dlyOn, 1.0f); // a chain setting the preset does not name goes back to its default

    CHECK (p.getPresets().load ("General - Guitar + Bass"));
    pumpMessages (300);
    CHECK (p.getModelStatus().file == exampleModel ("wavenet_a1_standard.nam"));
    CHECK (p.getImpulseStatus().file == ir);
    CHECK (get (p, ids::cabOn) == 1.0f);
    CHECK_NEAR (get (p, ids::ampInput), 4.0, 0.01);
    CHECK_NEAR (get (p, ids::outGain), 3.0, 0.01);
    CHECK (get (p, ids::pitchOn) == 1.0f);
    CHECK_NEAR (get (p, ids::shiftSemitones), -12.0, 0.01);
    CHECK (get (p, ids::dlyOn) == 0.0f);
    CHECK (! p.getPresets().isDirty());
}

TEST ("presets: every factory preset has an amp and a cab, or is chain-only (#22)")
{
    AmpStackProcessor p; // writes the General presets
    auto files = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets").findChildFiles (juce::File::findFiles, true, "*.ampstack");
    const auto special = p.getPresets().fileFor ("General - Clean Stereo");
    CHECK (special.existsAsFile());
    files.addArray (special.getParentDirectory().findChildFiles (juce::File::findFiles, false, "General*.ampstack"));
    int chainOnly = 0;
    for (const auto& f : files)
    {
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr);
        if (xml == nullptr)
            continue;
        if (xml->getBoolAttribute ("chain", false))
        {
            ++chainOnly;
            // It must not touch the rig at all.
            for (auto* child : xml->getChildIterator())
                CHECK (! AmpStackProcessor::isRigParameter (child->getStringAttribute ("id")));
            continue;
        }
        auto value = [&xml] (const char* id) {
            auto* child = xml->getChildByAttribute ("id", id);
            return child != nullptr ? child->getDoubleAttribute ("value") : -1.0;
        };
        // Amp off is a choice (acoustic, bass DI, bass from guitar); amp on needs a capture and a cab, or a full-rig
        // capture with CAB off (never a second cabinet on top of the one inside, #18).
        const bool ampOn = value (ids::ampOn) > 0.5;
        const auto modelRef = xml->getStringAttribute ("model");
        const auto model = Library::resolve (modelRef);
        const bool fullRig = model.existsAsFile() ? Library::isFullRig (model) : Library::nameSaysFullRig (modelRef);
        const bool ok = ! ampOn || (modelRef.isNotEmpty()
                                    && (fullRig ? value (ids::cabOn) < 0.5
                                                : xml->getStringAttribute ("impulse").isNotEmpty() && value (ids::cabOn) > 0.5));
        if (! ok)
            INFO (f.getFileName() << ": amp on without a capture and a cab, or a full rig with a second cab");
        CHECK (ok);
    }
    CHECK (chainOnly == 6);
}

TEST ("presets: the unsaved-changes question says what changed, per block")
{
    AmpStackProcessor p;
    CHECK (p.getPresets().load ("General - Guitar + Bass"));
    CHECK (p.describeUnsavedChanges().isEmpty());

    set (p, ids::eqLow, 4.0f);
    set (p, ids::eqHigh, -3.0f);
    set (p, ids::ampInput, 3.0f);
    set (p, ids::outGain, -2.0f);
    const auto text = p.describeUnsavedChanges();
    INFO (text);
    CHECK (text.startsWith ("4 changes: "));
    CHECK (text.contains ("EQ (2)"));
    CHECK (text.contains ("Amp"));
    CHECK (text.contains ("Levels"));

    p.markPresetClean();
    CHECK (p.describeUnsavedChanges().isEmpty());
}

// A realistic guitar DI: plucked strings (Karplus-Strong) playing a power chord, a single-note riff and an
// open chord, scaled to -20 dB RMS like a recorded take. Sines fool loudness matching: a high-gain amp
// flattens a sine into something much quieter than a strummed chord through the same amp.
std::vector<float> guitarDI()
{
    std::vector<float> out ((size_t) (sr * 6), 0.0f);
    juce::Random rng (11);
    auto pluck = [&] (double freq, double start, double length, float amp) {
        const int period = juce::jmax (2, (int) std::round (sr / freq));
        std::vector<float> line ((size_t) period);
        for (auto& v : line)
            v = rng.nextFloat() * 2.0f - 1.0f;
        const int from = (int) (start * sr), n = (int) (length * sr);
        for (int i = 0; i < n && from + i < (int) out.size(); ++i)
        {
            const size_t k = (size_t) (i % period), k1 = (size_t) ((i + 1) % period);
            line[k] = 0.4985f * (line[k] + line[k1]);
            out[(size_t) (from + i)] += amp * line[k];
        }
    };
    auto midi = [] (int m) { return 440.0 * std::pow (2.0, (m - 69) / 12.0); };
    for (double t : { 0.0, 0.5, 1.0, 1.5 })                    // E5 power chord, strummed
        for (int s = 0; s < 3; ++s)
            pluck (midi (std::array<int, 3> { 40, 47, 52 }[(size_t) s]), t + s * 0.008, 0.48, 0.5f);
    double t = 2.0;                                              // single-note riff
    for (int m : { 45, 48, 50, 52, 50, 48, 45, 43 })
    {
        pluck (midi (m), t, 0.25, 0.6f);
        t += 0.25;
    }
    for (int s = 0; s < 6; ++s)                                  // open G chord, let ring
        pluck (midi (std::array<int, 6> { 43, 47, 50, 55, 59, 67 }[(size_t) s]), 4.0 + s * 0.012, 2.0, 0.35f);

    const float gain = 0.1f / std::max (1.0e-6f, rms (out.data(), (int) out.size())); // -20 dB RMS
    for (auto& v : out)
        v *= gain;
    return out;
}

// Rough perceived loudness: RMS after a low cut and a presence lift (a cheap K-weighting).
float loudness (const juce::AudioBuffer<float>& b)
{
    double sum = 0.0;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        Biquad hp, shelf;
        hp.set (Biquad::Type::highPass, sr, 80.0, 0.7);
        shelf.set (Biquad::Type::highShelf, sr, 1500.0, 0.7, 4.0);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = shelf.processSample (hp.processSample (b.getSample (c, i)));
            sum += (double) v * v;
        }
    }
    return db ((float) std::sqrt (sum / (b.getNumSamples() * b.getNumChannels())));
}

TEST ("presets: every shipped genre preset loads its model and plays")
{
    // Shipped presets, plus AMPSTACK_EXTRA_PRESETS (a folder of own presets to level-match the same way).
    const auto dir = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets");
    auto files = dir.findChildFiles (juce::File::findFiles, true, "*.ampstack");
    if (const auto extra = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_EXTRA_PRESETS", {}); extra.isNotEmpty())
        files.addArray (juce::File (extra).findChildFiles (juce::File::findFiles, true, "*.ampstack"));
    INFO (files.size() << " presets in " << dir.getFullPathName());
    for (const auto& f : files)
    {
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr);
        if (xml == nullptr)
            continue;
        const auto model = Library::resolve (xml->getStringAttribute ("model"));
        const bool usesAmp = xml->getStringAttribute ("model").isNotEmpty();
        const bool usesCab = xml->getStringAttribute ("impulse").isNotEmpty();
        const bool usesSpace = xml->getStringAttribute ("space").isNotEmpty();
        const bool usesPedal = xml->getStringAttribute ("pedal").isNotEmpty();
        if ((usesAmp && ! model.existsAsFile()) || (usesCab && ! Library::resolve (xml->getStringAttribute ("impulse")).existsAsFile())
            || (usesSpace && ! Library::resolve (xml->getStringAttribute ("space")).existsAsFile())
            || (usesPedal && ! Library::resolve (xml->getStringAttribute ("pedal")).existsAsFile()))
        {
            INFO ("skipped (sound kit not downloaded here): " << f.getFileName());
            continue;
        }
        AmpStackProcessor p;
        p.prepareToPlay (sr, 256);
        p.applyStateXml (*xml, true);
        CHECK (p.waitForModel (20000));
        const bool ready = ! usesAmp || p.getModelStatus().state == AmpStackProcessor::LoadState::ready;
        CHECK (ready);
        CHECK (! usesPedal || p.getPedalStatus().state == AmpStackProcessor::LoadState::ready);
        if (usesSpace)
            CHECK (p.waitForSpace (20000));
        // The cab IR loads on JUCE's convolution thread and swaps in while audio runs: give it time, then
        // play some silence so the swap (and its crossfade) is over before the take, or the level is random.
        juce::MidiBuffer midi;
        pumpMessages (500);
        for (int i = 0; i < 40; ++i)
        {
            juce::AudioBuffer<float> silence (2, 256);
            silence.clear();
            p.processBlock (silence, midi);
            if (i == 20)
                juce::Thread::sleep (200);
        }
        const auto di = guitarDI();
        juce::AudioBuffer<float> out (2, (int) di.size());
        for (int start = 0; start < out.getNumSamples(); start += 256)
        {
            const int n = std::min (256, out.getNumSamples() - start);
            juce::AudioBuffer<float> block (2, n);
            for (int c = 0; c < 2; ++c)
                block.copyFrom (c, 0, di.data() + start, n);
            p.processBlock (block, midi);
            for (int c = 0; c < 2; ++c)
                out.copyFrom (c, start, block, c, 0, n);
        }
        const float level = loudness (out);
        const float peak = db (out.getMagnitude (0, out.getNumSamples()));
        INFO (f.getFileNameWithoutExtension() << ": " << level << " dB  (peak " << peak << " dB)");
        CHECK (finite (out.getReadPointer (0), out.getNumSamples()));
        CHECK_GT (level, -40.0);
        CHECK_LT (peak, -0.5); // no clipping on a normal take
    }
}

TEST ("presets: every factory preset points into the sound kit, at a concrete file once it is downloaded")
{
    juce::StringArray kitFolders;
    for (const auto& item : soundKit())
        kitFolders.add (item.folder);
    kitFolders.add ("Cabs/Guitar/Diesl Acoustic Body"); // written by AmpStack itself (the acoustic sim's guitar bodies)

    const auto dir = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets");
    int checked = 0, resolved = 0;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, true, "*.ampstack"))
    {
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr);
        if (xml == nullptr)
            continue;
        for (auto attr : { "model", "pedal", "impulse", "space" })
        {
            const auto ref = xml->getStringAttribute (attr);
            if (ref.isEmpty())
                continue;
            ++checked;
            // No absolute paths in shipped presets: they must work on any machine.
            const bool isRef = Library::isReference (ref);
            if (! isRef)
                INFO (f.getFileName() << ": " << attr << " is not a library reference: " << ref);
            CHECK (isRef);
            const auto folder = ref.substring (1).upToFirstOccurrenceOf ("|", false, false);
            const bool known = kitFolders.contains (folder);
            if (! known)
                INFO (f.getFileName() << ": " << folder << " is not a sound kit folder");
            CHECK (known);

            // Where the kit is downloaded, the keyword must hit a real file (no silent fallback).
            const auto kitDir = Library::dataDirectory().getChildFile (folder);
            if (juce::File (kitDir).findChildFiles (juce::File::findFiles, true, "*.nam;*.wav").isEmpty())
                continue;
            const auto file = Library::resolve (ref, true);
            if (! file.existsAsFile())
                INFO (f.getFileName() << ": " << ref << " matches no file in " << kitDir.getFullPathName());
            CHECK (file.existsAsFile());
            resolved += file.existsAsFile() ? 1 : 0;
        }
    }
    INFO (checked << " references checked, " << resolved << " resolved to downloaded files");
    CHECK_GT (checked, 30);
}

TEST ("reverb block presets: a Real space preset loads its space, saving keeps the space (#7)")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    auto spec = blockPresetSpec (Module::reverb);
    CHECK (spec.has_value());
    spec->currentFile = [&p] { return p.getSpaceReference(); };
    spec->loadFile = [&p] (const juce::String& ref) { p.loadSpaceReference (ref); };
    diesl::BlockPresets presets (p.getState(), *spec);

    // The space is not downloaded in the test library: the reference is kept and named in the message.
    CHECK (presets.load ("Cathedral"));
    CHECK (get (p, ids::revMode) == 1.0f);
    CHECK (p.getSpaceReference() == "@Spaces/York Minster|minster1_000_ortf_48k");
    CHECK (p.getSpaceStatus().state == AmpStackProcessor::LoadState::failed);
    CHECK (p.getSpaceStatus().message.contains ("York Minster"));
    CHECK (presets.findMatch ("Cathedral") == "Cathedral");

    // Another space under the same values is no longer that preset.
    p.loadSpaceReference ("@Spaces/Stairway York|stairwell_ortf");
    CHECK (presets.findMatch ("Cathedral") != "Cathedral");

    // A user preset stores the space the block plays, and brings it back.
    CHECK (presets.save ("My stairwell"));
    p.loadSpaceReference ("@Spaces/York Minster|minster1_000_ortf_48k");
    CHECK (presets.load ("My stairwell"));
    CHECK (p.getSpaceReference() == "@Spaces/Stairway York|stairwell_ortf");
    CHECK (presets.remove ("My stairwell"));

    // Algorithmic presets leave the space alone.
    CHECK (presets.load ("Plate"));
    CHECK (get (p, ids::revMode) == 0.0f);
    CHECK (p.getSpaceReference() == "@Spaces/Stairway York|stairwell_ortf");
}

TEST ("sound kit: dropped downloads land in the right folder")
{
    auto byName = [] (const char* name) {
        const auto* item = kitItemForFile (juce::File::getCurrentWorkingDirectory().getChildFile (name));
        return item != nullptr ? juce::String (item->id) : juce::String ("none");
    };
    // File and zip names as TONE3000 gives them (the zip is named after the tone's title).
    CHECK (byName ("ac30s1-head-only-10-pack-eq-neutral.zip") == "ac30");
    CHECK (byName ("CLEAN - Fender Deluxe Reverb 1965 [Hyper Accuracy].nam") == "deluxe");
    CHECK (byName ("Marshall 1959BJA SUPER BOWL SETTINGS.nam") == "plexi");
    CHECK (byName ("JCM800 2203 - P5 B5 M5 T5 MV6 G10 - AZG - 700.nam") == "jcm800");
    CHECK (byName ("Orange Rockerverb MK3 - Crunch G5 - Canov+Arnold.nam") == "orange");
    CHECK (byName ("6505+ Gain Range Pack (High Gain).zip") == "6505");
    CHECK (byName ("Ibanez TS9 Tube Screamer Drive 0 Tone 7 Level 7.nam") == "ts9");
    CHECK (byName ("1966 Bassman Cabinet with Jensen C12NA - C414 - Cap.wav") == "bassman");
    CHECK (byName ("Celestion Greenback Marshall 1960TV SM57.wav") == "greenback");
    CHECK (byName ("Mesa_OS_4x12_57_m160.wav") == "v30");
    CHECK (byName ("02. Historic Chime - Gain 2.nam") == "none");      // the pack's captures do not say AC30
    CHECK (byName ("APP-6505Plus-Scooped-Gain-05.nam") == "6505");
    CHECK (byName ("Orange Rockerverb MK3 - Clean.wav") == "none");    // an IR is never an amp
    CHECK (byName ("Acoustic.nam") == "ac3");                          // the acoustic simulator capture
    // Full rigs (#34): their tone's own phrases win over the head and cab rows the same name hits.
    CHECK (byName ("FNDR BFSR VB Edge WRM2 CAB FREE.nam") == "superreverb");
    CHECK (byName ("Fender Super Reverb 1965 - Edge of Breakup - A2.zip") == "superreverb");
    CHECK (byName ("Marshall Jcm800 + V30 1960.zip") == "jcm800rig");
    CHECK (byName ("Full Rig Peavey 5150 Maxon Mesa OS SM57 - jp_is_out_of_tune.nam") == "5150rig");
    CHECK (byName ("Full Rig Peavey 5150 + Mesa 4x12.zip") == "5150rig");
    CHECK (byName ("Peavey 5150 Mesa OS SM57.wav") == "v30");          // an IR is the cab it names
    CHECK (byName ("SLAMMIN_DUMBLE_FORD_OD_FORD_S.nam") == "dumble");
    CHECK (byName ("VOX AC30 BLUE 1.wav") == "alnicoblue");           // the AC30's cab, not the AC30 amp
    CHECK (byName ("VOX AC30 BLUE 2.wav") == "alnicoblue");
    CHECK (byName ("Vox AC30 Mix Ready.wav") == "alnicoblue");
    CHECK (byName ("AC30 CH Hyper Accuracy - Vox.nam") == "ac30");     // an AC30 capture still goes to the amp

    AmpStackProcessor p;
    diesl::SoundKitPanel panel (kitItemsWithChecks(), kitOptions (p));
    const auto src = juce::File::createTempFile ("kitdrop");
    src.createDirectory();
    const auto capture = src.getChildFile ("JCM800 2203 - P5 B5 M5 T5 MV6 G10 - AZG - 700.nam");
    const auto chime = src.getChildFile ("02. Historic Chime - Gain 2.nam");
    capture.replaceWithText ("{}");
    chime.replaceWithText ("{}");
    const auto lib = Library::dataDirectory();

    INFO (panel.addFiles ({ capture.getFullPathName() }, -1));
    CHECK (lib.getChildFile ("Amps/Guitar/Marshall JCM800 2203/JCM800 2203 - P5 B5 M5 T5 MV6 G10 - AZG - 700.nam").existsAsFile());
    CHECK (panel.addFiles ({ chime.getFullPathName() }, -1).contains ("drop it onto its row"));
    panel.addFiles ({ chime.getFullPathName() }, 1); // row 1 = the AC30 pack
    CHECK (lib.getChildFile ("Amps/Guitar/Vox AC30/02. Historic Chime - Gain 2.nam").existsAsFile());
    CHECK (panel.addFiles ({ chime.getFullPathName() }, 7).contains ("wrong kind")); // row 7 is a cabinet

    lib.getChildFile ("Amps/Guitar/Marshall JCM800 2203/JCM800 2203 - P5 B5 M5 T5 MV6 G10 - AZG - 700.nam").deleteFile();
    lib.getChildFile ("Amps/Guitar/Vox AC30/02. Historic Chime - Gain 2.nam").deleteFile();
    src.deleteRecursively();
}

TEST ("sound kit: the rows scroll and none hides under the Done bar")
{
    AmpStackProcessor p;
    diesl::SoundKitPanel panel (kitItemsWithChecks(), kitOptions (p));
    panel.setSize (1148, 624); // the editor's default size, as in the SOUNDKIT screenshot
    juce::Viewport* view = nullptr;
    juce::Component* done = nullptr;
    for (auto* c : panel.getChildren())
    {
        if (auto* v = dynamic_cast<juce::Viewport*> (c))
            view = v;
        if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == "Done")
            done = b;
    }
    CHECK (view != nullptr && done != nullptr);
    if (view == nullptr || done == nullptr)
        return;
    CHECK (view->getBottom() <= done->getY());

    auto* list = view->getViewedComponent();
    juce::Component* lastCheck = nullptr;
    int checks = 0;
    for (auto* c : list->getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == "Check")
        {
            ++checks;
            CHECK (list->getLocalBounds().contains (b->getBounds()));
            lastCheck = b;
        }
    CHECK (checks == (int) soundKit().size());
    CHECK (list->getHeight() > view->getHeight()); // 18 rows no longer fit: the list scrolls
    view->setViewPosition (0, list->getHeight());
    CHECK (lastCheck != nullptr && view->getViewArea().contains (lastCheck->getBounds()));
}

TEST ("state: a missing sound-kit file is reported and its reference survives saving")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    auto xml = juce::XmlDocument::parse ("<AmpStack model=\"@Amps/Not Downloaded|red\" impulse=\"@Cabs/Nothing|sm57\"/>");
    p.applyStateXml (*xml, true);
    CHECK (p.getModelStatus().state == AmpStackProcessor::LoadState::failed);
    const bool mentionsKit = p.getModelStatus().message.contains ("Sound kit");
    CHECK (mentionsKit);
    CHECK (p.getImpulseStatus().state == AmpStackProcessor::LoadState::failed);

    auto saved = p.createStateXml (true);
    CHECK (saved->getStringAttribute ("model") == "@Amps/Not Downloaded|red");
    CHECK (saved->getStringAttribute ("impulse") == "@Cabs/Nothing|sm57");
}

TEST ("eq: delta plays only what the EQ removes, compare bypasses it")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::dblOn,
                     ids::dlyOn, ids::revOn, ids::bassOn })
        set (p, id, 0.0f);
    set (p, ids::eqOn, 1.0f);
    set (p, ids::eqLowCut, 400.0f); // removes a 60 Hz tone almost completely

    auto low = [&] { return rms (run (p, 512, 24000, 0.2f, 60.0).getReadPointer (0, 12000), 12000); };
    const float eqOnly = low();
    p.getEq().delta = true;
    const float delta = low();
    p.getEq().delta = false;
    p.getEq().compare = true;
    const float bypassed = low();
    p.getEq().compare = false;
    INFO ("60 Hz: EQ " << db (eqOnly) << " dB, delta " << db (delta) << " dB, compare " << db (bypassed) << " dB");
    CHECK_LT (db (eqOnly), db (0.2f / std::sqrt (2.0f)) - 20.0);    // the cut works
    CHECK_NEAR (db (delta), db (0.2f / std::sqrt (2.0f)), 1.0);      // delta = what was cut = nearly all of it
    CHECK_NEAR (db (bypassed), db (0.2f / std::sqrt (2.0f)), 0.5);   // compare = untouched
}

// AMPSTACK_DIAG=<preset name>: prints the spectrum balance of a factory preset with and without its cabinet.
TEST ("diagnose: cabinet really shapes the preset (optional)")
{
    const auto name = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_DIAG", {});
    if (name.isEmpty())
        return;
    const auto dir = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets");
    juce::File file;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, true, "*.ampstack"))
        if (f.getFileNameWithoutExtension() == name)
            file = f;
    CHECK (file.existsAsFile());
    auto xml = juce::XmlDocument::parse (file);

    for (bool cab : { true, false })
    {
        AmpStackProcessor p;
        p.prepareToPlay (sr, 256);
        p.applyStateXml (*xml, true);
        p.waitForModel (20000);
        pumpMessages (500); // the convolution loads its IR on a background thread
        set (p, ids::cabOn, cab ? 1.0f : 0.0f);
        const auto di = guitarDI();
        juce::AudioBuffer<float> out (2, (int) di.size());
        juce::MidiBuffer midi;
        for (int start = 0; start < out.getNumSamples(); start += 256)
        {
            const int n = std::min (256, out.getNumSamples() - start);
            juce::AudioBuffer<float> block (2, n);
            for (int c = 0; c < 2; ++c)
                block.copyFrom (c, 0, di.data() + start, n);
            p.processBlock (block, midi);
            out.copyFrom (0, start, block, 0, 0, n);
        }
        auto band = [&] (double lo, double hi) {
            Biquad a, b;
            a.set (Biquad::Type::highPass, sr, lo, 0.7);
            b.set (Biquad::Type::lowPass, sr, hi, 0.7);
            double sum = 0;
            for (int i = 0; i < out.getNumSamples(); ++i)
            {
                const float v = b.processSample (a.processSample (out.getSample (0, i)));
                sum += (double) v * v;
            }
            return db ((float) std::sqrt (sum / out.getNumSamples()));
        };
        INFO ((cab ? "with cab:    " : "without cab: ") << "model " << p.getModelStatus().file.getFileName() << " | IR "
              << p.getImpulseStatus().file.getFileName() << " | 100-500 Hz " << band (100, 500) << " dB, 1-3 kHz " << band (1000, 3000)
              << " dB, 5-12 kHz " << band (5000, 12000) << " dB");
    }
}

// A real cabinet IR must shape white noise like its own spectrum: highs well below the mids.
TEST ("cab: the convolution keeps the IR's tone")
{
    // Synthetic cab-like IR: a decaying 2-pole low-pass ringing (strong high-frequency roll-off).
    const auto irFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-lp-ir.wav");
    {
        juce::AudioBuffer<float> ir (1, 2400);
        Biquad lp;
        lp.set (Biquad::Type::lowPass, sr, 2500.0, 0.9);
        for (int i = 0; i < ir.getNumSamples(); ++i)
            ir.setSample (0, i, lp.processSample (i == 0 ? 1.0f : 0.0f));
        irFile.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (irFile), sr, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    }

    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn, ids::ampOn, ids::eqOn, ids::dblOn,
                     ids::dlyOn, ids::revOn, ids::bassOn, ids::limOn })
        set (p, id, 0.0f);
    set (p, ids::cabOn, 1.0f);
    const auto realIr = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_DIAG_IR", {});
    p.loadImpulse (realIr.isNotEmpty() ? juce::File (realIr) : irFile);
    pumpMessages (300);

    juce::Random rng (5);
    const int len = (int) sr * 2;
    juce::AudioBuffer<float> out (1, len);
    juce::MidiBuffer midi;
    for (int start = 0; start < len; start += 256)
    {
        juce::AudioBuffer<float> block (2, 256);
        for (int i = 0; i < 256; ++i)
        {
            const float v = 0.2f * (rng.nextFloat() * 2.0f - 1.0f);
            block.setSample (0, i, v);
            block.setSample (1, i, v);
        }
        p.processBlock (block, midi);
        out.copyFrom (0, start, block, 0, 0, 256);
        if (start % 4096 == 0)
            pumpMessages (2);
    }
    auto band = [&] (double lo, double hi) {
        Biquad a, b;
        a.set (Biquad::Type::highPass, sr, lo, 0.7);
        b.set (Biquad::Type::lowPass, sr, hi, 0.7);
        double sum = 0;
        for (int i = len / 2; i < len; ++i)
        {
            const float v = b.processSample (a.processSample (out.getSample (0, i)));
            sum += (double) v * v;
        }
        return db ((float) std::sqrt (sum / (len / 2)));
    };
    if (realIr.isNotEmpty())
    {
        // Dump the output for an exact transfer function check outside (input = same seeded noise).
        const auto dump = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-cab-out.wav");
        dump.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (dump), sr, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, 0, len);
    }
    const float mids = band (500, 1500), highs = band (6000, 12000);
    INFO ("noise through a 2.5 kHz low-pass IR: 0.5-1.5 kHz " << mids << " dB, 6-12 kHz " << highs << " dB");
    // White noise has more energy in the wider 6-12 kHz band (+7.8 dB); the IR takes ~20 dB off there.
    if (realIr.isEmpty())
        CHECK_GT (mids - highs, 8.0);
}

TEST ("eq: the after-EQ spectrum shows a high cut")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::dblOn,
                     ids::dlyOn, ids::revOn, ids::bassOn, ids::limOn })
        set (p, id, 0.0f);
    set (p, ids::eqOn, 1.0f);
    set (p, ids::eqHighCut, 2000.0f);
    p.getEq().tapIn.active = true;
    p.getEq().tapOut.active = true;

    // Pink-ish noise: a guitar-like spectrum, strong lows.
    juce::Random rng (9);
    juce::MidiBuffer midi;
    float lp = 0.0f;
    for (int start = 0; start < (int) sr; start += 512)
    {
        juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 512; ++i)
        {
            lp += 0.05f * ((rng.nextFloat() * 2.0f - 1.0f) - lp);
            const float v = 0.3f * lp + 0.02f * (rng.nextFloat() * 2.0f - 1.0f);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        p.processBlock (b, midi);
    }

    constexpr int points = 240;
    SpectrumAnalyser<points> analyser;
    std::vector<float> samples (SpectrumAnalyser<points>::size);
    std::array<float, points> before {}, after {};
    p.getEq().tapIn.read (samples.data(), (int) samples.size());
    analyser.analyse (samples.data(), sr, before);
    p.getEq().tapOut.read (samples.data(), (int) samples.size());
    analyser.analyse (samples.data(), sr, after);

    auto at = [&] (const std::array<float, points>& v, double f) {
        return v[(size_t) juce::jlimit (0, points - 1, (int) (std::log (f / 20.0) / std::log (1000.0) * points))];
    };
    INFO ("500 Hz: before " << at (before, 500) << " after " << at (after, 500) << " | 10 kHz: before " << at (before, 10000)
          << " after " << at (after, 10000));
    CHECK_NEAR (at (after, 500), at (before, 500), 3.0);
    CHECK_GT (at (before, 10000) - at (after, 10000), 20.0); // a 2 kHz high cut is ~28 dB down at 10 kHz
}

TEST ("library: guitar packs live in Amps/Guitar and Cabs/Guitar; old references and loose packs move along")
{
    CHECK (diesl::libraryPath ("Amps/Marshall JCM800") == "Amps/Guitar/Marshall JCM800");
    CHECK (diesl::libraryPath ("Cabs/Mesa OS 4x12 V30") == "Cabs/Guitar/Mesa OS 4x12 V30");
    CHECK (diesl::libraryPath ("Amps/Bass/Ampeg SVT-CL") == "Amps/Bass/Ampeg SVT-CL");
    CHECK (diesl::libraryPath ("Amps/Guitar/Vox AC30") == "Amps/Guitar/Vox AC30");
    CHECK (diesl::libraryPath ("Spaces/York Minster") == "Spaces/York Minster");
    CHECK (Library::standardFolder (Library::Kind::amp) == Library::dataDirectory().getChildFile ("Amps/Guitar"));

    // A library from before: packs loose in Amps and Cabs, bass already in its folder.
    const auto root = juce::File::createTempFile ("oldlib");
    root.getChildFile ("Amps/Old Plexi/plexi crunch.nam").create();
    root.getChildFile ("Amps/Bass/SVT/svt.nam").create();
    root.getChildFile ("Cabs/Old 4x12/sm57.wav").create();
    root.getChildFile ("Cabs/Guitar/Old 4x12/r121.wav").create(); // already there: the loose one adds its files
    diesl::tidyLibrary (root);
    CHECK (root.getChildFile ("Amps/Guitar/Old Plexi/plexi crunch.nam").existsAsFile());
    CHECK (! root.getChildFile ("Amps/Old Plexi").exists());
    CHECK (root.getChildFile ("Amps/Bass/SVT/svt.nam").existsAsFile());
    CHECK (root.getChildFile ("Cabs/Guitar/Old 4x12/sm57.wav").existsAsFile());
    CHECK (root.getChildFile ("Cabs/Guitar/Old 4x12/r121.wav").existsAsFile());
    CHECK (! root.getChildFile ("Cabs/Old 4x12").exists());
    root.deleteRecursively();

    // An old reference finds the pack in its new place.
    const auto pack = Library::dataDirectory().getChildFile ("Amps/Guitar/Ref Test/ref crunch.nam");
    pack.create();
    CHECK (Library::resolve ("@Amps/Ref Test|crunch", true) == pack);
    CHECK (Library::resolve ("@Amps/Guitar/Ref Test|crunch", true) == pack);
    pack.getParentDirectory().deleteRecursively();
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

namespace
{
// A capture pack in the test library: four steps out of order on disk, one capture without an order.
juce::Array<juce::File> writeTestPack (const juce::File& dir)
{
    dir.deleteRecursively();
    dir.createDirectory();
    const std::pair<const char*, const char*> steps[] {
        { "10. Cytherea Soak - Gain 10, Treble 4.nam", "wavenet_a1_standard.nam" },
        { "02. Historic Chime - Gain 2, Treble 5.8.nam", "A2.nam" },
        { "01. Pedal Clean - Gain 1, Treble 6.nam", "wavenet_a1_standard.nam" },
        { "03. Edge of Breakup - Gain 3, Treble 5.5.nam", "A2.nam" },
        { "Notes.nam", "A2.nam" },
    };
    for (auto [name, model] : steps)
        exampleModel (model).copyFileTo (dir.getChildFile (name));
    return { dir.getChildFile (steps[2].first), dir.getChildFile (steps[1].first), dir.getChildFile (steps[3].first),
             dir.getChildFile (steps[0].first) };
}

// The first visible component with this id, depth first.
juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id && c.isVisible())
        return &c;
    for (auto* child : c.getChildren())
        if (auto* found = findById (*child, id))
            return found;
    return nullptr;
}

// A sine that keeps its phase across calls, so block borders add no jump of their own. Returns the left output.
struct SineRunner
{
    std::vector<float> run (AmpStackProcessor& p, int total, int block = 256)
    {
        std::vector<float> out ((size_t) total);
        juce::MidiBuffer midi;
        for (int start = 0; start < total; start += block)
        {
            const int n = std::min (block, total - start);
            juce::AudioBuffer<float> buf (2, n);
            for (int i = 0; i < n; ++i, ++pos)
                for (int c = 0; c < 2; ++c)
                    buf.setSample (c, i, amp * (float) std::sin (2.0 * std::numbers::pi * freq * (double) pos / sr));
            p.processBlock (buf, midi);
            std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, out.begin() + start);
        }
        return out;
    }
    long long pos = 0;
    // Quiet low E: a hard switch between the two test captures jumps about ten times more than either plays.
    static constexpr float amp = 0.02f;
    static constexpr double freq = 82.4;
};

float maxJump (const std::vector<float>& v, size_t from, size_t to)
{
    float m = 0.0f;
    for (size_t i = std::max<size_t> (from, 1); i < std::min (to, v.size()); ++i)
        m = std::max (m, std::abs (v[i] - v[i - 1]));
    return m;
}

int stepParam (AmpStackProcessor& p) { return juce::roundToInt (get (p, ids::ampStep)); }

bool waitFor (const std::function<bool()>& done, int timeoutMs)
{
    for (int waited = 0; waited < timeoutMs; waited += 10)
    {
        if (done())
            return true;
        juce::Thread::sleep (10);
    }
    return done();
}
} // namespace

TEST ("library: capture packs are found and ordered by their names")
{
    CHECK (Library::packOrder ("01. Pedal Clean - Gain 1, Treble 6, Bass 6") == 1);
    CHECK (Library::packOrder ("10. Cytherea Soak - Gain 10, Treble 4, Bass 4") == 10);
    CHECK (Library::packOrder ("Crunch Gain 3") == 3);
    CHECK (Library::packOrder ("Lead gain_7") == 7);
    CHECK (Library::packOrder ("EVH 5150 III Blue Balanced") == -1);
    CHECK (Library::packOrder ("Marshall 2203 no cab") == -1);
    CHECK (Library::packOrder ("2203 Lead") == -1);
    CHECK (Library::packOrder ("A2") == -1);
    CHECK (Library::packStepName ("04. Hair Clip - Gain 4, Treble 5, Bass 5") == "Hair Clip");
    CHECK (Library::packStepName ("Crunch Gain 3") == "Crunch Gain 3");

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-pack");
    const auto steps = writeTestPack (dir);
    const auto pack = Library::findPack (steps[2]);
    CHECK (pack.isPack());
    CHECK (pack.files == steps); // numeric order: 1, 2, 3, 10; "Notes" has no order and is left out
    CHECK (pack.index == 2);
    CHECK (! Library::findPack (dir.getChildFile ("Notes.nam")).isPack());

    // One numbered capture alone is not a pack.
    const auto solo = dir.getChildFile ("solo/01. Only - Gain 1.nam");
    solo.getParentDirectory().createDirectory();
    exampleModel ("A2.nam").copyFileTo (solo);
    CHECK (! Library::findPack (solo).isPack());
    dir.deleteRecursively();
}

TEST ("library: a capture pack is one entry, other files stay single")
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-lib-packs");
    root.deleteRecursively();
    const auto steps = writeTestPack (root.getChildFile ("Vox AC30S1"));
    // Flavours without an order (like the EVH 5150 III captures) stay file by file.
    root.getChildFile ("EVH 5150 III").createDirectory();
    for (auto rel : { "EVH 5150 III/Blue Balanced.nam", "EVH 5150 III/Red Tight.nam" })
        exampleModel ("A2.nam").copyFileTo (root.getChildFile (rel));

    Library lib (root.getChildFile ("settings.xml"));
    lib.addFolder (Library::Kind::amp, root);
    juce::Array<Library::Item> mine;
    for (const auto& item : lib.getEntries (Library::Kind::amp))
        if (item.file.isAChildOf (root))
            mine.add (item);
    CHECK (mine.size() == 4); // the pack, Notes and the two flavours
    int packs = 0;
    for (const auto& item : mine)
        if (item.isPack())
        {
            ++packs;
            CHECK (item.name == "Vox AC30S1 - 4 steps");
            CHECK (item.steps == steps);
            CHECK (item.file == steps[0]);
        }
    CHECK (packs == 1);
    // The scanned file list is unchanged: every capture on its own.
    int files = 0;
    for (const auto& item : lib.getItems (Library::Kind::amp))
        files += item.file.isAChildOf (root) ? 1 : 0;
    CHECK (files == 7);

    // Every step is listed under the pack's entry; picking it loads the step played last, else the first.
    const int packEntry = lib.entryIndex (Library::Kind::amp, steps[2]);
    CHECK (packEntry >= 0 && packEntry == lib.entryIndex (Library::Kind::amp, steps[0]));
    const auto entry = lib.getEntries (Library::Kind::amp)[packEntry];
    const auto notes = root.getChildFile ("Vox AC30S1/Notes.nam");
    CHECK (lib.fileFor (Library::Kind::amp, entry, notes) == steps[0]);
    CHECK (lib.fileFor (Library::Kind::amp, entry, steps[1]) == steps[1]); // already playing: stays
    lib.rememberStep (steps[2]);
    CHECK (lib.fileFor (Library::Kind::amp, entry, notes) == steps[2]);

    // The arrows skip over a pack as one entry.
    const auto after = lib.step (Library::Kind::amp, steps[2], 1);
    CHECK (! entry.contains (after));
    CHECK (lib.step (Library::Kind::amp, after, -1) == steps[2]);
    root.deleteRecursively();
}

TEST ("library panel: shows a pack as one row, picking it loads a step")
{
    const auto dir = Library::standardFolder (Library::Kind::amp).getChildFile ("Panel Pack");
    const auto steps = writeTestPack (dir);
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    p.getLibrary().rescan (Library::Kind::amp);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<AmpStackEditor*> (editor.get());
    CHECK (e != nullptr);
    if (e == nullptr)
        return;
    e->setKitOpen (false);
    e->setLibraryOpen (true, false);
    pumpMessages (50);

    std::function<juce::ListBox* (juce::Component&)> findList = [&] (juce::Component& c) -> juce::ListBox* {
        if (auto* lb = dynamic_cast<juce::ListBox*> (&c); lb != nullptr && lb->getName() == "library")
            return lb;
        for (auto* child : c.getChildren())
            if (auto* found = findList (*child))
                return found;
        return nullptr;
    };
    auto* list = findList (*e);
    CHECK (list != nullptr);
    if (list == nullptr)
        return;
    auto* model = list->getListBoxModel();
    int packRow = -1, notesRow = -1, packRows = 0;
    for (int row = 0; row < model->getNumRows(); ++row)
    {
        const auto tip = model->getTooltipForRow (row).replaceCharacter ('\\', '/'); // Windows paths use backslashes
        if (tip.contains ("A pack of 4 captures") && tip.contains ("Panel Pack"))
        {
            packRow = row;
            ++packRows;
        }
        if (tip.contains ("Panel Pack/Notes.nam"))
            notesRow = row;
    }
    CHECK (packRows == 1);
    CHECK (notesRow >= 0);
    CHECK (model->getNumRows() == p.getLibrary().getEntries (Library::Kind::amp).size());

    list->selectRow (packRow);
    CHECK (p.waitForModel (10000));
    pumpMessages (50);
    CHECK (p.getModelStatus().file == steps[0]);
    CHECK (p.getAmpPack().isPack());

    // Turn Gain to step 3, go elsewhere and come back: the pack returns to step 3.
    set (p, ids::ampStep, 3.0f);
    CHECK (p.waitForModel (10000));
    CHECK (p.getModelStatus().file == steps[2]);
    pumpMessages (50);
    CHECK (list->getSelectedRow() == packRow); // the row stays lit while Gain steps
    list->selectRow (notesRow);
    CHECK (p.waitForModel (10000));
    CHECK (p.getModelStatus().file == dir.getChildFile ("Notes.nam"));
    pumpMessages (50);
    list->selectRow (packRow);
    CHECK (p.waitForModel (10000));
    CHECK (p.getModelStatus().file == steps[2]);

    // A search for one step's name finds the pack.
    std::function<juce::TextEditor* (juce::Component&)> findSearch = [&] (juce::Component& c) -> juce::TextEditor* {
        if (auto* te = dynamic_cast<juce::TextEditor*> (&c))
            return te;
        for (auto* child : c.getChildren())
            if (auto* found = findSearch (*child))
                return found;
        return nullptr;
    };
    if (auto* search = findSearch (*list->getParentComponent()))
    {
        search->setText ("historic chime", true);
        pumpMessages (20);
        CHECK (model->getNumRows() == 1);
        CHECK (model->getTooltipForRow (0).contains ("A pack of 4 captures"));
        search->setText ({}, true);
    }
    editor.reset();
    dir.deleteRecursively();
    p.getLibrary().rescan (Library::Kind::amp);
}

TEST ("cab: the IR's length, rate and response curve for the Cab page")
{
    auto writeIr = [] (const juce::File& file, const std::function<float (int)>& sample, int length) {
        juce::AudioBuffer<float> ir (1, length);
        for (int i = 0; i < length; ++i)
            ir.setSample (0, i, sample (i));
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), sr, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (ir, 0, length);
    };
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);

    // A single click is flat: every point at 0 dB.
    const auto click = tmp.getChildFile ("ampstack-click-ir.wav");
    writeIr (click, [] (int i) { return i == 0 ? 0.5f : 0.0f; }, 2400);
    const auto flat = ImpulseInfo::analyse (click);
    CHECK (flat.length == 2400);
    CHECK (flat.sampleRate == sr);
    CHECK (flat.channels == 1);
    CHECK_NEAR (flat.lengthMs(), 50.0, 0.01);
    CHECK ((int) flat.responseDb.size() == ImpulseInfo::responsePoints);
    for (auto v : flat.responseDb)
        CHECK_NEAR (v, 0.0, 0.1);

    // A 2.5 kHz low-pass: flat in the lows, far down at 10 kHz (a 2-pole filter is 24 dB down there, a bit more
    // as a digital biquad).
    const auto lowPass = tmp.getChildFile ("ampstack-lp-curve-ir.wav");
    Biquad lp;
    lp.set (Biquad::Type::lowPass, sr, 2500.0, 0.707);
    writeIr (lowPass, [&lp] (int i) { return lp.processSample (i == 0 ? 1.0f : 0.0f); }, 2400);
    const auto info = ImpulseInfo::analyse (lowPass);
    auto at = [&info] (float hz) {
        int best = 0;
        for (int i = 0; i < ImpulseInfo::responsePoints; ++i)
            if (std::abs (std::log (ImpulseInfo::frequencyAt (i) / hz)) < std::abs (std::log (ImpulseInfo::frequencyAt (best) / hz)))
                best = i;
        return info.responseDb[(size_t) best];
    };
    CHECK_NEAR (at (100.0f), 0.0, 0.5);
    CHECK_NEAR (at (2500.0f), -3.0, 1.0);
    CHECK_NEAR (at (10000.0f), -26.5, 2.5);
    CHECK (ImpulseInfo::frequencyAt (0) == 20.0f);
    CHECK_NEAR (ImpulseInfo::frequencyAt (ImpulseInfo::responsePoints - 1), 20000.0, 1.0);

    // The processor measures the loaded IR off the message thread.
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    p.loadImpulse (lowPass);
    CHECK (waitFor ([&p] { return p.getImpulseInfo().length == 2400; }, 5000));
    CHECK_NEAR (p.getImpulseInfo().responseDb.back(), info.responseDb.back(), 0.01);
    p.clearImpulse();
    CHECK (p.getImpulseInfo().responseDb.empty());
    click.deleteFile();
    lowPass.deleteFile();
}

TEST ("amp: capture info for the Amp page")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    CHECK (! p.getAmpInfo().loaded);
    p.loadModel (exampleModel ("A2.nam"));
    CHECK (p.waitForModel (10000));
    const auto info = p.getAmpInfo();
    CHECK (info.loaded);
    CHECK (info.trainedRate > 0.0);
    // The normalisation shown is the one applied: -18 dB minus the stored loudness.
    if (! std::isnan (info.loudnessDb))
        CHECK_NEAR (info.normalisationDb, -18.0 - info.loudnessDb, 0.01);
    else
        CHECK_NEAR (info.normalisationDb, 0.0, 0.01);

    // The meter sees the level after Input (only the amp on, so nothing before it changes the level).
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn })
        set (p, id, 0.0f);
    set (p, ids::ampInput, -6.0f);
    run (p, 512, 24000, 0.5f); // Input glides to -6 dB first
    p.ampInputPeak = 0.0f;
    run (p, 512, 24000, 0.5f);
    CHECK_NEAR (juce::Decibels::gainToDecibels (p.ampInputPeak.load()), juce::Decibels::gainToDecibels (0.5f) - 6.0f, 3.0);
}

TEST ("processor: Gain steps through a capture pack with a crossfade, no click")
{
    const auto dir = Library::standardFolder (Library::Kind::amp).getChildFile ("Test Pack");
    const auto steps = writeTestPack (dir);

    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    juce::XmlElement preset (*p.createStateXml (true));
    preset.setAttribute ("model", "@Amps/Test Pack|01. pedal clean");
    p.applyStateXml (preset, true);
    CHECK (p.waitForModel (10000));
    CHECK (p.getModelStatus().file == steps[0]);
    CHECK (p.getAmpPack().files == steps);
    CHECK (stepParam (p) == 1);
    CHECK (waitFor ([&p] { return p.getPreloadedCount() == 1; }, 10000)); // step 2 is loaded ahead

    SineRunner sine;
    const auto before = sine.run (p, 24000);
    CHECK (! p.isAmpCrossfading());

    set (p, ids::ampStep, 2.0f);
    CHECK (p.waitForModel (10000));
    CHECK (p.getModelStatus().file == steps[1]);
    CHECK (p.isAmpCrossfading()); // waits for the audio thread
    const auto during = sine.run (p, 24000);
    CHECK (! p.isAmpCrossfading());
    CHECK (p.getPlayingModelFile() == steps[1]);

    // The fade (40 ms) jumps no more than either capture does on its own on the same sine.
    const auto fadeEnd = (size_t) (sr * AmpStackProcessor::ampFadeSeconds) + 512;
    const float steady = std::max (maxJump (before, 12000, 24000), maxJump (during, 12000, 24000));
    const float fade = maxJump (during, 0, fadeEnd);
    INFO ("max jump: steady " << steady << ", during the fade " << fade);
    CHECK (finite (during.data(), (int) during.size()));
    CHECK_LT (fade, steady * 1.5f + 1.0e-4f);

    // The saved reference follows the step, so the preset keeps pointing into the pack.
    auto saved = p.createStateXml (true);
    CHECK (saved->getStringAttribute ("model").startsWith ("@Amps/Test Pack|02. Historic Chime"));
    CHECK (Library::resolve (saved->getStringAttribute ("model")) == steps[1]);

    // A step without a preloaded capture loads it; quick steps in a row end on the last one.
    set (p, ids::ampStep, 3.0f);
    set (p, ids::ampStep, 4.0f);
    CHECK (p.waitForModel (10000));
    sine.run (p, 12000);
    CHECK (p.getModelStatus().file == steps[3]);
    CHECK (p.getPlayingModelFile() == steps[3]);
    CHECK (stepParam (p) == 4);

    // A step is a new capture: one change of the Amp block, not two.
    p.markPresetClean();
    set (p, ids::ampStep, 3.0f);
    CHECK (p.describeUnsavedChanges() == "1 change: Amp");
    CHECK (p.waitForModel (10000));

    // Host state: the file plays and the step follows it, also from a state saved before steps existed.
    auto state = p.createStateXml (true);
    for (bool withStep : { true, false })
    {
        juce::XmlElement xml (*state);
        if (! withStep)
            if (auto* child = xml.getChildByAttribute ("id", ids::ampStep))
                xml.removeChildElement (child, true);
        AmpStackProcessor q;
        q.prepareToPlay (sr, 256);
        q.applyStateXml (xml, false);
        CHECK (q.waitForModel (10000));
        CHECK (q.getModelStatus().file == steps[2]);
        CHECK (stepParam (q) == 3);
        CHECK (q.describeUnsavedChanges().isEmpty());
    }

    // Picking a pack file by hand moves the step there.
    p.loadFile (Library::Kind::amp, steps[0]);
    CHECK (stepParam (p) == 1);
    CHECK (p.waitForModel (10000));
    dir.deleteRecursively();
}

TEST ("processor: a capture outside a pack has no Gain step")
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-pack-ui");
    const auto steps = writeTestPack (dir);

    AmpStackProcessor p;
    p.prepareToPlay (sr, 512);
    p.loadModel (exampleModel ("A2.nam"));
    CHECK (p.waitForModel (10000));
    CHECK (! p.getAmpPack().isPack());
    set (p, ids::ampStep, 3.0f);
    CHECK (p.getModelStatus().file == exampleModel ("A2.nam"));

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<AmpStackEditor*> (editor.get());
    CHECK (e != nullptr);
    if (e == nullptr)
        return;
    e->selectModule (Module::amp);
    pumpMessages (50);
    std::function<juce::Component* (juce::Component&)> stepKnob = [&] (juce::Component& c) -> juce::Component* {
        if (c.getComponentID() == ids::ampStep && c.isVisible())
            return &c;
        for (auto* child : c.getChildren())
            if (auto* found = stepKnob (*child))
                return found;
        return nullptr;
    };
    // Without a pack the Gain knob stays on the page, greyed, and says why.
    auto* greyed = dynamic_cast<diesl::Knob*> (stepKnob (*e));
    CHECK (greyed != nullptr);
    if (greyed != nullptr)
    {
        CHECK (! greyed->isEnabled());
        CHECK (greyed->slider.getTooltip() == ModulePanel::noGainStepsHelp);
        CHECK (greyed->slider.getTextFromValue (greyed->slider.getValue()) == "-");
    }
    auto* stepName = dynamic_cast<juce::Label*> (findById (*e, "amp_step_name"));
    CHECK (stepName != nullptr && stepName->getText().isEmpty());
    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        e->setKitOpen (false);
        pumpMessages (50);
        const auto file = juce::File (shotDir).getChildFile ("ampstack-AMP-NOPACK.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
    }

    // A pack capture enables the Gain step knob, showing the place in the pack and the step's name under it.
    p.loadModel (steps[3]);
    CHECK (p.waitForModel (10000));
    pumpMessages (100);
    auto* knob = dynamic_cast<diesl::Knob*> (stepKnob (*e));
    CHECK (knob != nullptr);
    if (knob != nullptr)
    {
        CHECK (knob->isEnabled());
        CHECK (knob->slider.getMaximum() == 4.0);
        CHECK (knob->slider.getTextFromValue (knob->slider.getValue()) == "4 / 4");
    }
    stepName = dynamic_cast<juce::Label*> (findById (*e, "amp_step_name"));
    CHECK (stepName != nullptr);
    if (stepName != nullptr && knob != nullptr)
    {
        CHECK (stepName->getText() == "Cytherea Soak");
        CHECK (stepName->getTooltip() == steps[3].getFileName());
        // Under the knob, never wider than a little more than it.
        CHECK (stepName->getY() >= knob->getBottom() - 1 && stepName->getWidth() <= knob->getWidth() + 30);
    }

    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        e->setKitOpen (false);
        pumpMessages (50);
        const auto file = juce::File (shotDir).getChildFile ("ampstack-AMP-PACK.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
    }
    editor.reset();
    dir.deleteRecursively();
}

TEST ("block presets: AmpStack and the Diesl plugin share them; loading changes only that block")
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-block-presets-test");
    root.deleteRecursively();
    AmpStackProcessor p;

    // Every block with presets: shipped values exist, belong to the block and are not clamped by the range.
    int blocksWithPresets = 0;
    for (int m = 0; m < numModules; ++m)
        if (auto spec = blockPresetSpec ((Module) m))
        {
            ++blocksWithPresets;
            INFO (spec->folder);
            CHECK (spec->enableId == infoFor ((Module) m).enableId);
            diesl::BlockPresets presets (p.getState(), *spec, root);
            CHECK ((int) presets.getFactoryNames().size() == (int) spec->factory.size());
            for (const auto& preset : spec->factory)
            {
                for (const auto& [id, value] : preset.values)
                {
                    // Return (wet only) exists only in the Diesl Reverb / Delay plugins; AmpStack ignores it.
                    if (juce::String (id).endsWith ("_return"))
                        continue;
                    auto* param = p.getState().getParameter (id);
                    CHECK (param != nullptr && presets.getParameterIds().contains (id));
                    if (param != nullptr)
                        CHECK_NEAR (param->convertFrom0to1 (param->convertTo0to1 (value)), value, 0.051);
                }
                INFO (preset.name);
                CHECK (presets.load (preset.name) && presets.findMatch (preset.name) == juce::String (preset.name));
            }
        }
    CHECK (blocksWithPresets == 7); // gate, comp, pitch, EQ, doubler, delay, reverb

    // Loading a delay preset leaves every other parameter of the chain alone.
    auto delay = diesl::BlockPresets (p.getState(), *blockPresetSpec (Module::delay), root);
    set (p, ids::eqLow, 3.0f);
    set (p, ids::revMix, 0.33f);
    std::map<juce::String, float> before;
    for (auto* param : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param))
            before[r->paramID] = r->getValue();
    CHECK (delay.load ("Slapback"));
    for (auto* param : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param); r != nullptr && ! r->paramID.startsWith ("dly_"))
            CHECK (r->getValue() == before[r->paramID]);
    CHECK (get (p, ids::dlyOn) > 0.5f && get (p, ids::dlySync) < 0.5f);
    CHECK_NEAR (get (p, ids::dlyTime), 110.0, 0.5);

    // An EQ saved in AmpStack loads in Diesl EQ with the same values, and back.
    set (p, ids::eqMid1, -3.0f);
    set (p, ids::eqMid1Freq, 700.0f);
    diesl::BlockPresets ampEq (p.getState(), *blockPresetSpec (Module::eq), root);
    CHECK (ampEq.save ("From AmpStack"));
    diesl::ModuleProcessor q (std::make_unique<diesl::EqModule>());
    diesl::BlockPresets pluginEq (q.getState(), diesl::BlockPresetSpec::forModule (q.getModule()), root);
    CHECK (pluginEq.getUserNames().contains ("From AmpStack"));
    CHECK (pluginEq.load ("From AmpStack"));
    for (const auto& id : ampEq.getParameterIds())
        CHECK_NEAR (q.getState().getRawParameterValue (id)->load(), get (p, id.toRawUTF8()), 1.0e-3);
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
            // Blocks with their own presets show the preset strip on their page.
            std::function<bool (juce::Component&)> hasBar = [&] (juce::Component& c) {
                if (auto* bar = dynamic_cast<diesl::BlockPresetBar*> (&c))
                    return bar->isVisible() && bar->getWidth() > 200;
                for (auto* child : c.getChildren())
                    if (hasBar (*child))
                        return true;
                return false;
            };
            CHECK (hasBar (*e) == blockPresetSpec ((Module) m).has_value());
        }
    }

    // AMPSTACK_SCREENSHOT=dir writes one PNG per module, for docs and visual review.
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    if (auto* e = dynamic_cast<AmpStackEditor*> (editor.get()); e != nullptr && shotDir.isNotEmpty())
    {
        // A capture pack (one row in the library, Gain steps on the Amp page) and a cabinet IR.
        const auto packDir = Library::standardFolder (Library::Kind::amp).getChildFile ("Vox AC30S1");
        const auto packSteps = writeTestPack (packDir);
        p.getLibrary().rescan (Library::Kind::amp);
        p.loadModel (packSteps[1]);
        p.waitForModel (10000);
        p.loadImpulse (writeTestImpulse());
        // A board with two pedals, the middle slot empty and selected.
        p.loadPedal (0, exampleModel ("wavenet_a1_standard.nam"));
        p.loadPedal (2, exampleModel ("A2.nam"));
        p.setSelectedPedal (1);
        p.waitForModel (10000);
        waitFor ([&p] { return p.getImpulseInfo().length > 0; }, 5000);
        pumpMessages (200);
        e->setKitOpen (false);
        // The Pitch page as a bass from the guitar.
        set (p, ids::shiftSemitones, -12.0f);
        set (p, ids::pitchTone, 600.0f);
        for (int m = 0; m < numModules; ++m)
        {
            e->selectModule ((Module) m);
            // Play a guitar take through the chain while the page is open, so graphs and spectra show something.
            {
                const auto di = guitarDI();
                juce::MidiBuffer midi;
                for (auto id : { ids::gateOn, ids::compOn, ids::eqOn })
                    set (p, id, 1.0f);
                // A cut that shows on the EQ page: low cut, a low-mid dip and a high cut.
                const bool shapedEq = (Module) m == Module::eq;
                set (p, ids::eqLowCut, shapedEq ? 150.0f : 70.0f);
                set (p, ids::eqMid1, shapedEq ? -9.0f : 0.0f);
                set (p, ids::eqMid1Freq, 450.0f);
                set (p, ids::eqHighCut, shapedEq ? 4000.0f : 12000.0f);
                // The Cab page with the mic moved, so the picture shows both curves.
                const bool cabPage = (Module) m == Module::cab;
                set (p, ids::cabMic, cabPage ? 0.25f : 0.5f);
                set (p, ids::cabDistance, cabPage ? 0.4f : 0.0f);
                for (int start = 0; start + 512 <= (int) di.size() / 2; start += 512)
                {
                    juce::AudioBuffer<float> block (2, 512);
                    for (int c = 0; c < 2; ++c)
                        block.copyFrom (c, 0, di.data() + start, 512);
                    p.processBlock (block, midi);
                    if (start % (512 * 4) == 0)
                        pumpMessages (8);
                }
            }
            pumpMessages (50);
            const auto file = juce::File (shotDir).getChildFile (juce::String ("ampstack-") + infoFor ((Module) m).shortName + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
        }
        e->selectModule (Module::amp);
        e->setLibraryOpen (false, false);
        {
            const auto hidden = juce::File (shotDir).getChildFile ("ampstack-LIBRARY-HIDDEN.png");
            hidden.deleteFile();
            juce::FileOutputStream hs (hidden);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), hs);
        }
        e->setLibraryOpen (true, false);
        e->setKitOpen (true);
        {
            const auto kitShot = juce::File (shotDir).getChildFile ("ampstack-SOUNDKIT.png");
            kitShot.deleteFile();
            juce::FileOutputStream ks (kitShot);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), ks);
        }
        {
            // Scrolled to the end: the last rows sit above the Done bar.
            e->getKit().showRow ((int) soundKit().size() - 1);
            const auto kitShot = juce::File (shotDir).getChildFile ("ampstack-SOUNDKIT-END.png");
            kitShot.deleteFile();
            juce::FileOutputStream ks (kitShot);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), ks);
        }
        e->setKitOpen (false);
        {
            UnsavedPanel question;
            question.ask (*e, "Pop Punk - Rhythm L", "3 changes: EQ (2), Amp", false, {});
            const auto askShot = juce::File (shotDir).getChildFile ("ampstack-UNSAVED.png");
            askShot.deleteFile();
            juce::FileOutputStream as (askShot);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), as);
            e->removeChildComponent (&question);
        }
        e->setTunerOpen (true);
        const auto file = juce::File (shotDir).getChildFile ("ampstack-TUNER.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
        e->setTunerOpen (false);
        editor.reset();
        packDir.deleteRecursively();
        p.getLibrary().rescan (Library::Kind::amp);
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

// Loads the built VST3 the way a host does and checks that a capture really plays inside it.
// This is what catches link-time problems (NAM architectures not registered in the plugin binary).
TEST ("vst3: the built plugin loads a capture and processes it")
{
    const juce::File bundle (AMPSTACK_BUILT_VST3);
    if (! bundle.exists())
    {
        INFO ("skipped, not built: " << bundle.getFullPathName());
        return;
    }

    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());
    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (found, bundle.getFullPathName());
    CHECK (found.size() == 1);
    if (found.isEmpty())
        return;

    juce::String error;
    auto plugin = formats.createPluginInstance (*found[0], sr, 512, error);
    CHECK (plugin != nullptr);
    if (plugin == nullptr)
    {
        INFO (error);
        return;
    }

    // Host-style state: amp only, A2 capture, everything else off.
    juce::String xml = "<AmpStack model=\"" + exampleModel ("A2.nam").getFullPathName() + "\" impulse=\"\" pedal=\"\">";
    for (auto id : { ids::gateOn, ids::eqOn })
        xml << "<PARAM id=\"" << id << "\" value=\"0.0\"/>";
    xml << "<PARAM id=\"amp_on\" value=\"1.0\"/></AmpStack>";
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary (*juce::XmlDocument::parse (xml), blob);

    plugin->setStateInformation (blob.getData(), (int) blob.getSize());
    plugin->prepareToPlay (sr, 512);

    // Without a model the chain is a pass-through; with the capture the output must differ from the input.
    juce::MidiBuffer midi;
    double maxDiff = 0.0;
    for (int block = 0; block < 400 && maxDiff < 0.01; ++block)
    {
        juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 512; ++i)
        {
            const float s = 0.2f * (float) std::sin (2.0 * std::numbers::pi * 196.0 * (block * 512 + i) / sr);
            b.setSample (0, i, s);
            b.setSample (1, i, s);
        }
        juce::AudioBuffer<float> in (b);
        plugin->processBlock (b, midi);
        for (int i = 0; i < 512; ++i)
            maxDiff = std::max (maxDiff, (double) std::abs (b.getSample (0, i) - in.getSample (0, i)));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
    INFO ("max difference from dry input: " << maxDiff);
    CHECK_GT (maxDiff, 0.01);
    plugin->releaseResources();
}

// Every effect block is a shared module. Its parameters inside AmpStack must be exactly the ones the
// standalone plugin has, so presets, projects and automation mean the same in both.
TEST ("modules: AmpStack's effect blocks have the standalone plugins' own parameters")
{
    AmpStackProcessor p;
    const std::pair<Module, std::function<std::unique_ptr<EffectModule>()>> modules[] {
        { Module::gate, [] { return std::make_unique<GateModule>(); } },
        { Module::comp, [] { return std::make_unique<CompModule>(); } },
        { Module::pitch, [] { return std::make_unique<PitchModule>(); } },
        { Module::eq, [] { return std::make_unique<EqModule>(); } },
        { Module::doubler, [] { auto d = std::make_unique<DoublerModule>(); d->returnAvailable = false; return d; } },
        // The Return switch is only in the Diesl plugins (FX return tracks), AmpStack leaves it out.
        { Module::delay, [] { auto d = std::make_unique<DelayModule>(); d->returnAvailable = false; return d; } },
        { Module::reverb, [] { auto r = std::make_unique<ReverbModule>(); r->returnAvailable = false; return r; } },
    };
    for (auto& [m, make] : modules)
    {
        CHECK (p.getEffectModule (m) != nullptr);
        diesl::ModuleProcessor standalone (make());
        const auto& info = standalone.getModule().getInfo();
        CHECK (juce::String (infoFor (m).name) == info.name);
        CHECK (juce::String (infoFor (m).enableId) == info.enableId);
        CHECK (ModulePanel::descriptionFor (m) == info.description);

        int matched = 0, frame = 0;
        for (auto* sp : standalone.getParameters())
        {
            auto* own = dynamic_cast<juce::RangedAudioParameter*> (sp);
            // The plugin window's IN / OUT gain belongs to the standalone plugin, not to the block.
            if (own->paramID.startsWith ("io_"))
            {
                ++frame;
                continue;
            }
            auto* inStack = dynamic_cast<juce::RangedAudioParameter*> (p.getState().getParameter (own->paramID));
            CHECK (inStack != nullptr);
            if (inStack == nullptr)
                continue;
            ++matched;
            CHECK (inStack->getName (64) == own->getName (64));
            CHECK_NEAR (inStack->getDefaultValue(), own->getDefaultValue(), 1.0e-6);
            for (float x : { 0.0f, 0.25f, 0.5f, 0.9f, 1.0f })
            {
                CHECK_NEAR (inStack->convertFrom0to1 (x), own->convertFrom0to1 (x), 1.0e-5);
                CHECK (inStack->getText (x, 32) == own->getText (x, 32));
            }
            CHECK (parameterHelp (own->paramID).isNotEmpty() || own->paramID == info.enableId);
        }
        CHECK (frame == (standalone.getModule().isInstrument() ? 1 : 2));
        CHECK (matched + frame == standalone.getParameters().size());
    }
}

// The standalone module plugins as built: a host finds them, they load and process.
TEST ("vst3: the built Diesl plugins load and process")
{
    for (auto name : { "Diesl Gate", "Diesl Comp", "Diesl EQ", "Diesl Doubler", "Diesl Delay", "Diesl Reverb", "Diesl Pitch", "Diesl De-esser", "Diesl Tune", "Diesl Vocoder", "Diesl Saturation", "Diesl Tuner", "Diesl Key" })
    {
        const auto bundle = juce::File (DIESL_MODULES_BUILD_DIR).getChildFile (juce::String (name).removeCharacters (" -") + "_artefacts")
                                .getChildFile (DIESL_BUILD_CONFIG).getChildFile ("VST3").getChildFile (juce::String (name) + ".vst3");
        INFO (bundle.getFullPathName());
        CHECK (bundle.exists());
        if (! bundle.exists())
            continue;

        juce::AudioPluginFormatManager formats;
        formats.addFormat (new juce::VST3PluginFormat());
        juce::OwnedArray<juce::PluginDescription> found;
        juce::VST3PluginFormat().findAllTypesForFile (found, bundle.getFullPathName());
        CHECK (found.size() == 1);
        if (found.isEmpty())
            continue;
        CHECK (found[0]->name == name);

        juce::String error;
        auto plugin = formats.createPluginInstance (*found[0], sr, 512, error);
        CHECK (plugin != nullptr);
        if (plugin == nullptr)
            continue;
        plugin->prepareToPlay (sr, 512);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (2, 512);
        float peak = 0.0f;
        for (int block = 0; block < 50; ++block)
        {
            for (int i = 0; i < 512; ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, 0.3f * (float) std::sin (2.0 * std::numbers::pi * 196.0 * (block * 512 + i) / sr));
            plugin->processBlock (b, midi);
            peak = std::max (peak, b.getMagnitude (0, 0, 512));
        }
        CHECK_GT (peak, 0.01);
        CHECK_LT (peak, 4.0);
        plugin->releaseResources();
    }
}

// --- Reverb: real spaces ------------------------------------------------------------------------

namespace
{
// A space in the test library: stereo decaying noise (RT60 1.2 s) after 30 ms of silence, at 96 kHz like most
// OpenAIR files.
juce::File writeTestSpace (const char* folder = "Test Hall", const char* name = "test_hall_ortf.wav")
{
    const auto file = spacesFolder().getChildFile (folder).getChildFile (name);
    file.getParentDirectory().createDirectory();
    const double rate = 96000.0;
    juce::AudioBuffer<float> ir (2, (int) (rate * 2.5));
    ir.clear();
    juce::Random rng (5);
    const int lead = (int) (rate * 0.03);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = lead; i < ir.getNumSamples(); ++i)
            ir.setSample (ch, i, 0.5f * (rng.nextFloat() * 2.0f - 1.0f) * std::pow (10.0f, -3.0f * (float) ((i - lead) / rate) / 1.2f));
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (new juce::FileOutputStream (file), rate, 2, 24, {}, 0));
    writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    return file;
}

// Only the reverb on.
void reverbOnly (AmpStackProcessor& p)
{
    for (auto id : { ids::gateOn, ids::compOn, ids::pitchOn, ids::pedalOn, ids::ampOn, ids::cabOn, ids::eqOn, ids::dblOn,
                     ids::dlyOn, ids::bassOn, ids::limOn })
        set (p, id, 0.0f);
    set (p, ids::revOn, 1.0f);
}

// An impulse through the processor; returns the left and right response.
juce::AudioBuffer<float> impulseResponse (AmpStackProcessor& p, int samples, bool click = true)
{
    juce::AudioBuffer<float> out (2, samples);
    juce::MidiBuffer midi;
    for (int start = 0; start < samples; start += 256)
    {
        const int n = std::min (256, samples - start);
        juce::AudioBuffer<float> block (2, n);
        block.clear();
        if (start == 0 && click)
            block.setSample (0, 0, 0.5f), block.setSample (1, 0, 0.5f);
        p.processBlock (block, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, start, block, c, 0, n);
    }
    return out;
}

// Energy of the response between two times (seconds).
double energyBetween (const juce::AudioBuffer<float>& b, double from, double to)
{
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i)
            e += (double) b.getSample (c, i) * b.getSample (c, i);
    return e;
}

// Runs silence until the convolution has swapped in what the loader shaped.
void settleSpace (AmpStackProcessor& p)
{
    CHECK (p.waitForSpace (10000));
    impulseResponse (p, (int) sr / 2, false);
    juce::Thread::sleep (100);
    impulseResponse (p, (int) sr * 7, false); // and lets any earlier tail die away
}
} // namespace

TEST ("reverb: an old preset (no mode) plays the algorithmic reverb, unchanged")
{
    AmpStackProcessor src;
    reverbOnly (src);
    set (src, ids::revMix, 0.4f);
    CHECK (get (src, ids::revMode) == 0.0f);
    const auto withMode = src.createStateXml (false);
    // An older preset knows nothing about the mode.
    auto old = src.createStateXml (false);
    if (auto* child = old->getChildByAttribute ("id", ids::revMode))
        old->removeChildElement (child, true);

    AmpStackProcessor a, b;
    a.applyStateXml (*withMode, true);
    set (b, ids::revMode, 1.0f);
    b.applyStateXml (*old, true);
    CHECK (get (b, ids::revMode) == 0.0f);
    a.prepareToPlay (sr, 256);
    b.prepareToPlay (sr, 256);

    const auto outA = run (a, 256, 48000), outB = run (b, 256, 48000);
    float maxDiff = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 48000; ++i)
            maxDiff = std::max (maxDiff, std::abs (outA.getSample (c, i) - outB.getSample (c, i)));
    INFO ("max difference " << maxDiff);
    CHECK (maxDiff == 0.0f);
    CHECK_GT (outA.getRMSLevel (0, 24000, 24000), 0.01f);
}

TEST ("eq: an old preset (no steep cuts) keeps 12 dB/oct, a fresh instance has 24")
{
    AmpStackProcessor src;
    CHECK (get (src, EqModule::ids::steep) == 1.0f);
    auto old = src.createStateXml (false);
    if (auto* child = old->getChildByAttribute ("id", EqModule::ids::steep))
        old->removeChildElement (child, true);
    AmpStackProcessor p;
    p.applyStateXml (*old, true);
    CHECK (get (p, EqModule::ids::steep) == 0.0f);
}

TEST ("reverb: real space plays the library space; Decay, Size and pre-delay shape it")
{
    const auto file = writeTestSpace();
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    reverbOnly (p);
    set (p, ids::revMode, 1.0f);
    set (p, ids::revMix, 1.0f);
    set (p, ids::revPredelay, 25.0f);
    set (p, ids::revDecay, 10.0f); // above the space's own: plays it as measured
    set (p, ids::revSize, 0.5f);
    set (p, ids::revTone, 16000.0f);
    set (p, ids::revLowCut, 20.0f);
    set (p, ids::revHighCut, 20000.0f);

    // Before a space arrives only the dry part plays.
    const auto none = impulseResponse (p, 4800);
    CHECK_LT (energyBetween (none, 0.001, 0.1), 1.0e-12);

    p.loadSpace (file);
    settleSpace (p);
    CHECK (p.getSpaceStatus().state == AmpStackProcessor::LoadState::ready);
    const auto shape = p.getSpaceShape();
    INFO ("space RT60 " << shape.naturalRt60 << " s, plays " << shape.seconds << " s");
    CHECK_NEAR (shape.naturalRt60, 1.2, 0.15);

    const auto full = impulseResponse (p, (int) sr * 2);
    // The file's lead-in silence is trimmed: the space starts at the pre-delay.
    int onset = -1;
    for (int i = 1; i < full.getNumSamples() && onset < 0; ++i)
        if (std::abs (full.getSample (0, i)) > 1.0e-4f)
            onset = i;
    INFO ("onset " << onset / sr * 1000.0 << " ms");
    CHECK_NEAR (onset / sr * 1000.0, 26.0, 2.0);
    juce::AudioBuffer<float> tail (2, full.getNumSamples() - onset);
    for (int c = 0; c < 2; ++c)
        tail.copyFrom (c, 0, full, c, onset, tail.getNumSamples());
    CHECK_NEAR (SpaceReverb::measureRt60 (tail, sr), 1.2, 0.2);

    // Decay shortens the tail (shaped again off the audio thread, picked up by the timer).
    set (p, ids::revDecay, 0.4f);
    pumpMessages (400);
    settleSpace (p);
    const auto shortTail = impulseResponse (p, (int) sr * 2);
    CHECK_NEAR (p.getSpaceShape().rt60, 0.4, 1.0e-3);
    INFO ("energy after 0.5 s: full " << db ((float) energyBetween (full, 0.5, 1.5)) << ", short "
                                      << db ((float) energyBetween (shortTail, 0.5, 1.5)));
    CHECK_LT (energyBetween (shortTail, 0.5, 1.5), 0.01 * energyBetween (full, 0.5, 1.5));

    // Size stretches it.
    set (p, ids::revDecay, 10.0f);
    set (p, ids::revSize, 1.0f);
    pumpMessages (400);
    settleSpace (p);
    CHECK_GT (p.getSpaceShape().seconds, 1.4f * shape.seconds);
    CHECK_GT (p.getSpaceShape().naturalRt60, 1.4f * shape.naturalRt60);

    // Mix 0: the dry signal, untouched.
    set (p, ids::revMix, 0.0f);
    const auto dry = run (p, 256, 9600);
    const auto in = sine (196.0, sr, 9600, 0.2f);
    float maxDiff = 0.0f;
    for (int i = 0; i < 9600; ++i)
        maxDiff = std::max (maxDiff, std::abs (dry.getSample (0, i) - in[(size_t) i]));
    CHECK_LT (maxDiff, 1.0e-6f);

    // No reported latency.
    CHECK (p.getLatencySamples() == 0);
}

TEST ("reverb: a space is saved as a library reference and comes back")
{
    const auto file = writeTestSpace();
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    p.loadSpace (file);
    CHECK (p.waitForSpace (10000));
    auto xml = p.createStateXml (true);
    CHECK (xml->getStringAttribute ("space") == "@Spaces/Test Hall|test_hall_ortf");

    AmpStackProcessor q;
    q.prepareToPlay (sr, 256);
    q.applyStateXml (*xml, true);
    CHECK (q.waitForSpace (10000));
    CHECK (q.getSpaceStatus().file == file);
    CHECK (q.createStateXml (true)->getStringAttribute ("space") == "@Spaces/Test Hall|test_hall_ortf");

    // Host state (not a preset) without a space clears it.
    auto plain = q.createStateXml (true);
    plain->setAttribute ("space", "");
    q.applyStateXml (*plain, false);
    CHECK (q.getSpaceStatus().file == juce::File());
}

TEST ("reverb: a missing space is reported and its reference survives saving")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    auto xml = juce::XmlDocument::parse ("<AmpStack space=\"@Spaces/Not Downloaded|minster\"/>");
    p.applyStateXml (*xml, true);
    CHECK (p.getSpaceStatus().state == AmpStackProcessor::LoadState::failed);
    const bool mentionsKit = p.getSpaceStatus().message.contains ("Sound kit");
    CHECK (mentionsKit);
    CHECK (p.createStateXml (true)->getStringAttribute ("space") == "@Spaces/Not Downloaded|minster");

    // Real space without a space: the dry part, no noise, no crash.
    reverbOnly (p);
    set (p, ids::revMode, 1.0f);
    auto out = run (p, 256, 4800);
    CHECK (finite (out.getReadPointer (0), 4800));
}

TEST ("sound kit: the list scrolls, every row can be reached and none hides under the Done bar")
{
    AmpStackProcessor p;
    diesl::SoundKitPanel panel (kitItemsWithChecks(), kitOptions (p));
    panel.setBounds (0, 0, 1248, 640); // about the editor's kit area
    juce::Viewport* viewport = nullptr;
    juce::TextButton* done = nullptr;
    for (auto* child : panel.getChildren())
    {
        if (auto* v = dynamic_cast<juce::Viewport*> (child))
            viewport = v;
        if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText() == "Done")
            done = b;
    }
    CHECK (viewport != nullptr && done != nullptr);
    if (viewport == nullptr || done == nullptr)
        return;
    CHECK_LT (viewport->getBottom(), done->getY());
    CHECK_GT (viewport->getViewedComponent()->getHeight(), viewport->getHeight()); // more rows than fit: it scrolls

    // The last row comes into view and its buttons stay inside the shown part of the list.
    panel.showRow ((int) soundKit().size() - 1);
    const auto* list = viewport->getViewedComponent();
    CHECK (list->getChildren().size() == (int) soundKit().size() * 3);
    const auto last = list->getChildren().getLast()->getBounds();
    const int shownTop = viewport->getViewPositionY(), shownBottom = shownTop + viewport->getMaximumVisibleHeight();
    CHECK (last.getY() >= shownTop);
    CHECK (last.getBottom() <= shownBottom);
    panel.showRow (0);
    CHECK (viewport->getViewPositionY() == 0);
}

TEST ("sound kit: the full-rig rows are optional, each with a ready-to-play preset and the Cab off (#34)")
{
    for (const auto* id : { "superreverb", "jcm800rig", "5150rig" })
    {
        const KitItem* item = nullptr;
        for (const auto& k : soundKit())
            if (juce::String (k.id) == id)
                item = &k;
        CHECK (item != nullptr);
        if (item == nullptr)
            continue;
        CHECK (item->optional);
        CHECK (kindOf (*item) == Library::Kind::amp);
        CHECK (t3k::toneIdFromUrl (item->url) > 0);
        CHECK (Library::nameSaysFullRig (item->folder)); // the presets know it is a full rig before the download
        int presets = 0;
        const auto dir = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets");
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, true, "*.ampstack"))
            if (auto xml = juce::XmlDocument::parse (f))
                if (xml->getStringAttribute ("model").startsWith (juce::String ("@") + item->folder + "|"))
                {
                    ++presets;
                    CHECK (f.getFileName().contains ("Full Rig"));
                    CHECK (xml->getStringAttribute ("impulse").isEmpty());
                    auto* cab = xml->getChildByAttribute ("id", ids::cabOn);
                    CHECK (cab != nullptr && cab->getDoubleAttribute ("value") < 0.5);
                }
        INFO (id << ": " << presets << " presets");
        CHECK (presets == 1);
    }
}

TEST ("sound kit: the Dumble and the Alnico Blue cab are optional rows with a preset each")
{
    for (const auto* id : { "dumble", "alnicoblue" })
    {
        const KitItem* item = nullptr;
        for (const auto& k : soundKit())
            if (juce::String (k.id) == id)
                item = &k;
        CHECK (item != nullptr);
        if (item == nullptr)
            continue;
        CHECK (item->optional);
        CHECK (t3k::toneIdFromUrl (item->url) > 0);
        int presets = 0;
        const auto dir = juce::File (AMPSTACK_SOURCE_DIR).getChildFile ("presets");
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, true, "*.ampstack"))
            if (auto xml = juce::XmlDocument::parse (f))
                for (auto attr : { "model", "impulse" })
                    if (xml->getStringAttribute (attr).startsWith (juce::String ("@") + item->folder + "|"))
                        ++presets;
        INFO (id << ": " << presets << " presets");
        CHECK (presets == 1);
    }
}

TEST ("sound kit: the OpenAIR spaces are optional rows with credits")
{
    int spaces = 0;
    for (const auto& item : soundKit())
        if (juce::String (item.folder).startsWith ("Spaces/"))
        {
            ++spaces;
            CHECK (item.optional);
            CHECK (kindOf (item) == Library::Kind::cab);
            const juce::String credit (item.credit);
            CHECK (credit.contains ("CC BY 4.0"));
            CHECK (juce::String (item.url).startsWith ("https://webfiles.york.ac.uk/OPENAIR/IRs/"));
        }
    CHECK (spaces == 4);
    const auto* item = kitItemForFile (juce::File ("/tmp/minster1_000_ortf_48k.wav"));
    CHECK (item != nullptr && juce::String (item->id) == "minster");
}

TEST ("reverb: Real space page shows the space, its credit and the empty state")
{
    AmpStackProcessor p;
    p.prepareToPlay (sr, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<AmpStackEditor*> (editor.get());
    CHECK (e != nullptr);
    if (e == nullptr)
        return;
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    auto shot = [&] (const char* name) {
        pumpMessages (100);
        if (shotDir.isEmpty())
            return;
        const auto file = juce::File (shotDir).getChildFile (name);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
    };

    spacesFolder().deleteRecursively();
    e->setKitOpen (false);
    set (p, ids::revOn, 1.0f);
    set (p, ids::revMode, 1.0f);
    e->selectModule (Module::reverb);
    shot ("ampstack-REVERB-EMPTY.png");

    // A kit space (synthetic content in its folder): the page names it with its credit and draws its envelope.
    const auto file = writeTestSpace ("York Minster", "minster1_000_ortf_48k.wav");
    p.loadSpace (file);
    CHECK (p.waitForSpace (10000));
    set (p, ids::revDecay, 10.0f);
    set (p, ids::revMix, 0.3f);
    pumpMessages (1700); // the picker looks at the folder every 1.5 s
    CHECK (p.getSpaceShape().envelopeDb.size() == (size_t) SpaceReverb::envelopePoints);
    shot ("ampstack-REVERB-SPACE.png");
    editor.reset();
    spacesFolder().deleteRecursively();
}

TEST ("module plugins: one frame - IN / OUT gain work, the version in the window is the release's")
{
    CHECK (juce::String (diesl::dieslVersion) == DIESL_VERSION);

    diesl::ModuleProcessor p (std::make_unique<diesl::EqModule>());
    p.prepareToPlay (sr, 256);
    auto run = [&p] {
        juce::AudioBuffer<float> b (2, 256);
        juce::MidiBuffer midi;
        float last = 0.0f;
        for (int k = 0; k < 40; ++k) // past the 30 ms smoothing
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                    b.setSample (c, i, 0.1f * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (k * 256 + i) / sr));
            p.processBlock (b, midi);
            last = b.getMagnitude (0, 0, 256);
        }
        return last;
    };
    const float flat = run();
    CHECK (std::abs (flat) > 0.05f);
    auto setDb = [&p] (const char* id, float db) {
        auto* param = p.getState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (db));
    };
    setDb (diesl::ModuleProcessor::inGainId, 6.0f);
    CHECK_NEAR (run() / flat, juce::Decibels::decibelsToGain (6.0f), 0.02);
    setDb (diesl::ModuleProcessor::inGainId, 0.0f);
    setDb (diesl::ModuleProcessor::outGainId, -12.0f);
    CHECK_NEAR (run() / flat, juce::Decibels::decibelsToGain (-12.0f), 0.01);

    // The window: menu, IN / OUT, footer; it renders.
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    CHECK (editor != nullptr && editor->getWidth() >= diesl::ModuleEditor::minWidth);
    CHECK (editor->createComponentSnapshot (editor->getLocalBounds()).isValid());
}
