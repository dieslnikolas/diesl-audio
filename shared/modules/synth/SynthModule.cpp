#include "SynthModule.h"

#include <complex>
#include <optional>

#include "shared/ui/Widgets.h"

#include <map>

namespace diesl
{

using namespace synth;

const ModuleInfo SynthModule::info {
    "Synth", "SYNTH", "Diesl Synth",
    "A small synth for pads, leads and bass: two oscillators or wavetables, one filter, chorus, echo and room.",
    ids::on, 0xffff5fa8
};

const juce::StringArray& SynthModule::waveNames()
{
    static const juce::StringArray names { "Saw", "Square", "Triangle", "Sine", "Wavetable" };
    return names;
}

const juce::StringArray& SynthModule::lfoDivisionNames()
{
    static const juce::StringArray names { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/4 dotted", "1/8 dotted", "1/4 triplet", "1/8 triplet" };
    return names;
}

const juce::StringArray& SynthModule::arpModeNames()
{
    static const juce::StringArray names { "Up", "Down", "Up-down", "Random", "As played" };
    return names;
}

const juce::StringArray& SynthModule::arpStepNames()
{
    static const juce::StringArray names { "Rest", "Note", "Accent" };
    return names;
}

const juce::StringArray& SynthModule::arpDivisionNames()
{
    static const juce::StringArray names { "1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32" };
    return names;
}

SynthModule::SynthModule()
{
    // No Return switches: the effects are part of the instrument here, not an FX return.
    delay.returnAvailable = false;
    reverb.returnAvailable = false;
}

void SynthModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    auto choice = [&layout] (const char* id, const char* name, const juce::StringArray& items, int def) {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    };
    auto formatSemis = [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " st"; };
    auto formatOct = [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " oct"; };
    auto formatCents = [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct"; };
    auto formatTime = [] (float v, int) { return v < 1000.0f ? formatMs (v, 0) : juce::String (v / 1000.0f, 2) + " s"; };

    addBool (layout, ids::on, "Synth On", true);
    static const char* oscNames[2] { "Osc 1", "Osc 2" };
    for (int o = 0; o < 2; ++o)
    {
        const juce::String n (oscNames[o]);
        choice (ids::wave[o], (n + " Wave").toRawUTF8(), waveNames(), 0);
        choice (ids::table[o], (n + " Table").toRawUTF8(), Wavetables::names(), o == 0 ? 0 : 1);
        addFloat (layout, ids::shape[o], (n + " Shape").toRawUTF8(), Range (0.0f, 1.0f), 0.0f, formatPercent);
        addFloat (layout, ids::octave[o], (n + " Octave").toRawUTF8(), Range (-3.0f, 3.0f, 1.0f), 0.0f, formatOct);
        addFloat (layout, ids::semi[o], (n + " Semitones").toRawUTF8(), Range (-12.0f, 12.0f, 1.0f), 0.0f, formatSemis);
        addFloat (layout, ids::fine[o], (n + " Fine").toRawUTF8(), Range (-100.0f, 100.0f, 0.1f), o == 0 ? 0.0f : 7.0f, formatCents);
        addFloat (layout, ids::level[o], (n + " Level").toRawUTF8(), Range (0.0f, 1.0f), o == 0 ? 0.8f : 0.5f, formatPercent);
    }
    addFloat (layout, ids::sub, "Sub", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::noise, "Noise", Range (0.0f, 1.0f), 0.0f, formatPercent);

    choice (ids::filterType, "Filter Type", { "Low-pass", "High-pass", "Band-pass" }, 0);
    addFloat (layout, ids::cutoff, "Cutoff", skewed (20.0f, 20000.0f, 1000.0f), 6000.0f, formatHz);
    addFloat (layout, ids::resonance, "Resonance", Range (0.0f, 1.0f), 0.15f, formatPercent);
    addFloat (layout, ids::drive, "Drive", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::keyTrack, "Key Tracking", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::envAmount, "Filter Env Amount", Range (-48.0f, 48.0f, 0.1f), 0.0f, formatSemis);
    addFloat (layout, ids::fAttack, "Filter Attack", skewed (1.0f, 10000.0f, 200.0f), 3.0f, formatTime);
    addFloat (layout, ids::fDecay, "Filter Decay", skewed (5.0f, 10000.0f, 400.0f), 400.0f, formatTime);
    addFloat (layout, ids::fSustain, "Filter Sustain", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::fRelease, "Filter Release", skewed (5.0f, 15000.0f, 500.0f), 300.0f, formatTime);

    addFloat (layout, ids::attack, "Attack", skewed (1.0f, 10000.0f, 200.0f), 3.0f, formatTime);
    addFloat (layout, ids::decay, "Decay", skewed (5.0f, 10000.0f, 400.0f), 300.0f, formatTime);
    addFloat (layout, ids::sustain, "Sustain", Range (0.0f, 1.0f), 0.8f, formatPercent);
    addFloat (layout, ids::release, "Release", skewed (5.0f, 15000.0f, 500.0f), 250.0f, formatTime);
    addFloat (layout, ids::velocity, "Velocity", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::volume, "Volume", Range (-24.0f, 6.0f, 0.1f), 0.0f, formatDb);

    static const char* lfoNames[2] { "LFO 1", "LFO 2" };
    for (int i = 0; i < 2; ++i)
    {
        const juce::String n (lfoNames[i]);
        choice (ids::lfoShape[i], (n + " Shape").toRawUTF8(), { "Sine", "Triangle", "Square", "Random" }, 0);
        choice (ids::lfoTarget[i], (n + " Target").toRawUTF8(), { "Pitch", "Cutoff", "Shape", "Volume", "Pan" }, i == 0 ? 0 : 1);
        addFloat (layout, ids::lfoRate[i], (n + " Rate").toRawUTF8(), skewed (0.02f, 20.0f, 1.5f), i == 0 ? 5.0f : 0.3f,
                  [] (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1) + " Hz"; });
        addBool (layout, ids::lfoSync[i], (n + " Sync").toRawUTF8(), false);
        choice (ids::lfoDivision[i], (n + " Division").toRawUTF8(), lfoDivisionNames(), 4);
        addFloat (layout, ids::lfoAmount[i], (n + " Amount").toRawUTF8(), Range (0.0f, 1.0f), 0.0f, formatPercent);
    }

    choice (ids::mode, "Voice Mode", { "Poly", "Mono", "Legato" }, 0);
    auto formatUnison = [] (float v, int) { return juce::String (juce::roundToInt (v)) + "x"; };
    addFloat (layout, ids::oscUnison[0], "Osc 1 Unison", Range (1.0f, 8.0f, 1.0f), 1.0f, formatUnison);
    addFloat (layout, ids::oscDetune[0], "Osc 1 Detune", Range (0.0f, 50.0f, 0.1f), 12.0f, formatCents);
    addFloat (layout, ids::width, "Width", Range (0.0f, 1.0f), 0.6f, formatPercent);
    addFloat (layout, ids::glide, "Glide", skewed (0.0f, 2000.0f, 200.0f), 0.0f, [] (float v, int) { return v < 0.5f ? juce::String ("Off") : formatMs (v, 0); });

    addBool (layout, ids::arpOn, "Arp On", false);
    choice (ids::arpMode, "Arp Mode", arpModeNames(), 0);
    choice (ids::arpDivision, "Arp Division", arpDivisionNames(), 3);
    addFloat (layout, ids::arpOctaves, "Arp Octaves", Range (1.0f, 4.0f, 1.0f), 1.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " oct"; });
    addFloat (layout, ids::arpGate, "Arp Gate", Range (0.05f, 1.0f), 0.5f, formatPercent);
    addBool (layout, ids::arpHold, "Arp Hold", false);
    addFloat (layout, ids::arpSteps, "Arp Steps", Range (1.0f, 16.0f, 1.0f), 16.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " steps"; });
    for (int i = 0; i < synth::Arp::maxSteps; ++i)
        choice (ids::arpStep[i], ("Arp Step " + juce::String (i + 1)).toRawUTF8(), arpStepNames(), 1);

    chorus.addParameters (layout);
    delay.addParameters (layout);
    reverb.addParameters (layout);

    // Added 2026-12-08, at the end so saved projects keep their automation.
    for (int o = 0; o < 2; ++o)
        addBool (layout, ids::oscOn[o], o == 0 ? "Osc 1 On" : "Osc 2 On", true);
    addFloat (layout, ids::oscUnison[1], "Osc 2 Unison", Range (1.0f, 8.0f, 1.0f), 1.0f, formatUnison);
    addFloat (layout, ids::oscDetune[1], "Osc 2 Detune", Range (0.0f, 50.0f, 0.1f), 12.0f, formatCents);
}

void SynthModule::upgradeState (juce::ValueTree& tree) const
{
    for (int k = 0; k < 2; ++k)
    {
        const char* from = k == 0 ? ids::oscUnison[0] : ids::oscDetune[0];
        const char* to = k == 0 ? ids::oscUnison[1] : ids::oscDetune[1];
        const auto old = tree.getChildWithProperty ("id", from);
        if (old.isValid() && ! tree.getChildWithProperty ("id", to).isValid())
        {
            juce::ValueTree child ("PARAM");
            child.setProperty ("id", to, nullptr);
            child.setProperty ("value", old.getProperty ("value"), nullptr);
            tree.appendChild (child, nullptr);
        }
    }
}

juce::String SynthModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::wave[0], "The oscillator's wave. Saw: bright, for leads, brass and pads. Square: hollow, for bass and keys. Triangle and "
                        "Sine: soft. Wavetable: one of the tables, moved through with Shape." },
        { ids::table[0], "The wavetable (Wave set to Wavetable). Analog: sine to triangle to saw to square. Vowel: oo, ah, ee. "
                         "Sweep: a resonant peak sweeping up. Organ: drawbars pulled out one by one." },
        { ids::shape[0], "Square: the pulse width (thinner to the right). Wavetable: the position in the table. Saw, Triangle, Sine: bends "
                         "the wave brighter. An LFO on Shape makes it move." },
        { ids::octave[0], "Octaves up or down." },
        { ids::semi[0], "Semitones up or down: +7 is a fifth, +12 an octave." },
        { ids::fine[0], "Fine tuning in cents. A few cents between the two oscillators make them beat and sound wide." },
        { ids::level[0], "How loud the oscillator is; 0 turns it off." },
        { ids::sub, "A sine one octave under Osc 1: weight for bass and leads without more brightness." },
        { ids::noise, "White noise through the filter: breath on pads, a bit of chiff on attacks." },
        { ids::filterType, "Low-pass: takes the highs away (the usual). High-pass: takes the lows away, thin. Band-pass: only a band in "
                           "the middle, nasal." },
        { ids::cutoff, "Where the filter starts working. Lower is darker." },
        { ids::resonance, "A peak at the cutoff: from smooth to a squelchy, whistling filter." },
        { ids::drive, "Overdrives the oscillators into the filter: warmer and fatter, then gritty." },
        { ids::keyTrack, "How much the cutoff follows the keyboard: 100 % keeps high notes as bright as low ones." },
        { ids::envAmount, "How far the filter envelope moves the cutoff, in semitones; negative closes it instead." },
        { ids::fAttack, "How long the filter envelope takes to open." },
        { ids::fDecay, "How long it then takes to fall to its sustain." },
        { ids::fSustain, "Where the filter envelope stays while the key is held." },
        { ids::fRelease, "How long it takes to close after the key is let go." },
        { ids::attack, "How long a note takes to come in: short for plucks and bass, long for pads that swell." },
        { ids::decay, "How long the note takes to fall to the sustain level." },
        { ids::sustain, "How loud the note stays while the key is held." },
        { ids::release, "How long the note rings after the key is let go." },
        { ids::velocity, "How much playing harder makes it louder. 0: every note the same." },
        { ids::volume, "The synth's output level." },
        { ids::lfoShape[0], "The LFO's wave: Sine and Triangle swing smoothly, Square jumps, Random picks a new value each cycle." },
        { ids::lfoTarget[0], "What the LFO moves: Pitch (vibrato), Cutoff (wah), Shape (moving wavetable), Volume (tremolo) or Pan." },
        { ids::lfoRate[0], "How fast the LFO swings (with Sync off)." },
        { ids::lfoSync[0], "Locks the LFO to the song's tempo; Division sets the length of one cycle." },
        { ids::lfoDivision[0], "One LFO cycle in notes, with Sync on." },
        { ids::lfoAmount[0], "How strongly the LFO moves its target: on Pitch 10 % is a gentle vibrato, 100 % is two semitones." },
        { ids::mode, "Poly: chords, 8 notes. Mono: one note, every key starts it again (bass). Legato: one note, held keys slide "
                     "without a new attack (leads)." },
        { ids::oscOn[0], "Switches the oscillator on or off (Level stays where it is)." },
        { ids::oscUnison[0], "Copies of the oscillator per note, detuned against each other: 1 is clean, 3 to 8 the big supersaw." },
        { ids::oscDetune[0], "How far the oscillator's unison copies spread, in cents." },
        { ids::width, "How far the unison copies spread left and right." },
        { ids::glide, "Mono and Legato: the time a note takes to slide to the next one. Off: it jumps." },
        { ids::arpOn, "The arpeggiator: hold a chord and it plays the notes one after another, in the song's tempo." },
        { ids::arpMode, "The order: Up, Down, Up-down (bounces back without repeating the ends), Random, or As played "
                        "(the order the keys went down)." },
        { ids::arpDivision, "How fast: one note per quarter, eighth or sixteenth of a beat, or triplets. 1/16 is the "
                            "classic synthwave arp." },
        { ids::arpOctaves, "How many octaves the pattern climbs before it starts again." },
        { ids::arpGate, "How long each note sounds, as a share of a step: short for plucky arps, 100% for notes that "
                        "touch (in Legato they slide)." },
        { ids::arpHold, "The notes keep playing after you let go of the keys; a new chord replaces them." },
        { ids::arpSteps, "How long the step pattern is: after the last step it starts again from the first." },
        { ids::arpStep[0], "A step of the pattern: click to cycle Note, Accent (louder), Rest (silence, the note order waits); "
                           "drag across steps to paint." },
    };
    auto key = id;
    if (id.startsWith ("syn_arp_s") && id != ids::arpSteps)
        key = ids::arpStep[0];
    for (auto prefix : { "syn_o2_", "syn_l2_" })
        if (id.startsWith (prefix))
            key = id.replace (prefix, juce::String (prefix).replace ("2", "1"));
    if (id == ids::oscUnison[1] || id == ids::oscDetune[1])
        key = id == ids::oscUnison[1] ? ids::oscUnison[0] : ids::oscDetune[0];
    const auto it = texts.find (key);
    return it != texts.end() ? it->second : juce::String();
}

juce::String SynthModule::getHelp (const juce::String& id) const
{
    if (id.startsWith ("chr_"))
        return ChorusModule::help (id);
    if (id.startsWith ("dly_"))
        return DelayModule::help (id);
    if (id.startsWith ("rev_"))
        return ReverbModule::help (id);
    return help (id);
}

juce::StringArray SynthModule::getPresetParameterIds() const
{
    // Every parameter but the synth's own on/off: the effects' switches are part of a sound.
    static const juce::StringArray all = [this] {
        auto names = parameterIdsOf (*this);
        names.removeString (ids::on);
        return names;
    }();
    return all;
}

void SynthModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    for (int o = 0; o < 2; ++o)
        osc[o] = { param (s, ids::wave[o]), param (s, ids::table[o]), param (s, ids::shape[o]), param (s, ids::octave[o]),
                   param (s, ids::semi[o]), param (s, ids::fine[o]), param (s, ids::level[o]),
                   param (s, ids::oscOn[o]), param (s, ids::oscUnison[o]), param (s, ids::oscDetune[o]) };
    for (int i = 0; i < 2; ++i)
        lfo[i] = { param (s, ids::lfoShape[i]), param (s, ids::lfoTarget[i]), param (s, ids::lfoRate[i]), param (s, ids::lfoSync[i]),
                   param (s, ids::lfoDivision[i]), param (s, ids::lfoAmount[i]) };
    sub = param (s, ids::sub);
    noise = param (s, ids::noise);
    filterType = param (s, ids::filterType);
    cutoff = param (s, ids::cutoff);
    resonance = param (s, ids::resonance);
    drive = param (s, ids::drive);
    keyTrack = param (s, ids::keyTrack);
    envAmount = param (s, ids::envAmount);
    fAttack = param (s, ids::fAttack);
    fDecay = param (s, ids::fDecay);
    fSustain = param (s, ids::fSustain);
    fRelease = param (s, ids::fRelease);
    attack = param (s, ids::attack);
    decay = param (s, ids::decay);
    sustain = param (s, ids::sustain);
    release = param (s, ids::release);
    velocity = param (s, ids::velocity);
    volume = param (s, ids::volume);
    mode = param (s, ids::mode);
    width = param (s, ids::width);
    glide = param (s, ids::glide);
    arpOn = param (s, ids::arpOn);
    arpMode = param (s, ids::arpMode);
    arpDivision = param (s, ids::arpDivision);
    arpOctaves = param (s, ids::arpOctaves);
    arpGate = param (s, ids::arpGate);
    arpHold = param (s, ids::arpHold);
    arpSteps = param (s, ids::arpSteps);
    for (int i = 0; i < synth::Arp::maxSteps; ++i)
        arpStep[(size_t) i] = param (s, ids::arpStep[i]);
    chorus.attach (s);
    delay.attach (s);
    reverb.attach (s);
}

Settings SynthModule::readSettings() const
{
    Settings s;
    for (int o = 0; o < 2; ++o)
    {
        auto& d = s.osc[o];
        d.wave = (Wave) juce::roundToInt (val (osc[o].wave));
        d.table = juce::jlimit (0, Wavetables::count() - 1, juce::roundToInt (val (osc[o].table)));
        d.shape = val (osc[o].shape);
        d.octave = val (osc[o].octave);
        d.semitones = val (osc[o].semi);
        d.cents = val (osc[o].fine);
        d.level = val (osc[o].level);
        d.on = val (osc[o].on) > 0.5f;
        d.unison = juce::roundToInt (val (osc[o].unison));
        d.detune = val (osc[o].detune);
    }
    s.sub = val (sub);
    s.noise = val (noise);
    s.filter = (FilterType) juce::roundToInt (val (filterType));
    s.cutoff = val (cutoff);
    s.resonance = val (resonance);
    s.drive = val (drive);
    s.keyTrack = val (keyTrack);
    s.envAmount = val (envAmount);
    s.filterEnv = { val (fAttack), val (fDecay), val (fSustain), val (fRelease) };
    s.amp = { val (attack), val (decay), val (sustain), val (release) };
    s.velocity = val (velocity);
    s.volume = juce::Decibels::decibelsToGain (val (volume));
    for (int i = 0; i < 2; ++i)
    {
        auto& l = s.lfo[i];
        l.shape = (LfoShape) juce::roundToInt (val (lfo[i].shape));
        l.target = (LfoTarget) juce::roundToInt (val (lfo[i].target));
        l.rate = val (lfo[i].rate);
        l.sync = val (lfo[i].sync) > 0.5f;
        l.beats = lfoDivisionBeats[juce::jlimit (0, (int) std::size (lfoDivisionBeats) - 1, juce::roundToInt (val (lfo[i].division)))];
        l.amount = val (lfo[i].amount);
    }
    s.mode = (VoiceMode) juce::roundToInt (val (mode));
    s.width = val (width);
    s.glide = val (glide);
    return s;
}

void SynthModule::prepare (double sampleRate, int maxBlock, int numChannels)
{
    engine.prepare (sampleRate);
    arp.prepare (sampleRate);
    arpWasOn = false;
    scratch.assign ((size_t) maxBlock, 0.0f);
    chorus.prepare (sampleRate, maxBlock, 2);
    delay.prepare (sampleRate, maxBlock, 2);
    reverb.prepare (sampleRate, maxBlock, 2);
    juce::ignoreUnused (numChannels);
}

void SynthModule::reset()
{
    engine.reset();
    arp.reset();
    arpWasOn = false;
    chorus.reset();
    delay.reset();
    reverb.reset();
}

void SynthModule::handleMidi (const juce::MidiMessage& m)
{
    engine.setMode ((synth::VoiceMode) juce::roundToInt (val (mode)));
    updateArp();
    if (m.isNoteOn())
        arp.keyDown (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        arp.keyUp (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        arp.reset();
    if (! arpWasOn || ! (m.isNoteOn() || m.isNoteOff()))
        engine.handleMidi (m);
}

void SynthModule::updateArp()
{
    const bool on = val (arpOn) > 0.5f;
    arp.setSettings ((synth::Arp::Mode) juce::roundToInt (val (arpMode)), juce::roundToInt (val (arpDivision)),
                     juce::roundToInt (val (arpOctaves)), val (arpGate), val (arpHold) > 0.5f);
    uint8_t steps[synth::Arp::maxSteps];
    for (int i = 0; i < synth::Arp::maxSteps; ++i)
        steps[i] = (uint8_t) juce::jlimit (0, 2, juce::roundToInt (val (arpStep[(size_t) i])));
    arp.setPattern (steps, juce::roundToInt (val (arpSteps)));
    if (on == arpWasOn)
        return;
    if (on)
    {
        // The keys held now stop sounding straight and start in the pattern.
        for (int i = 0; i < arp.numHeld(); ++i)
            engine.handleMidi (juce::MidiMessage::noteOff (1, arp.held (i).note));
        arp.forgetSounding();
    }
    else
    {
        // Back to playing straight: the arp's note stops, the keys still down sound again.
        if (arp.soundingNote() >= 0)
            engine.handleMidi (juce::MidiMessage::noteOff (1, arp.soundingNote()));
        arp.forgetSounding();
        for (int i = 0; i < arp.numHeld(); ++i)
            engine.handleMidi (juce::MidiMessage::noteOn (1, arp.held (i).note, arp.held (i).velocity));
    }
    arpWasOn = on;
}

void SynthModule::publishLive()
{
    constexpr auto relaxed = std::memory_order_relaxed;
    for (int i = 0; i < 2; ++i)
    {
        live.lfoPhase[i].store (engine.lfoPhaseNow (i), relaxed);
        live.lfoValue[i].store (engine.lfoValue (i), relaxed);
    }
    const auto env = engine.newestEnvelopes();
    live.ampStage.store (env.ampStage, relaxed);
    live.ampLevel.store (env.ampLevel, relaxed);
    live.filterStage.store (env.filterStage, relaxed);
    live.filterLevel.store (env.filterLevel, relaxed);
    live.voices.store (engine.activeVoices(), relaxed);
}

void SynthModule::playArpEvent (const synth::Arp::Event& e)
{
    if (e.velocity > 0.0f)
        engine.handleMidi (juce::MidiMessage::noteOn (1, e.note, e.velocity));
    else
        engine.handleMidi (juce::MidiMessage::noteOff (1, e.note));
}

void SynthModule::setTempo (double bpm)
{
    if (bpm > 20.0)
        tempo = bpm;
    delay.setTempo (bpm);
}

void SynthModule::process (float* const* channels, int numChannels, int n)
{
    jassert (n <= (int) scratch.size());
    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : scratch.data();
    juce::FloatVectorOperations::clear (left, n);
    juce::FloatVectorOperations::clear (right, n);
    const auto settings = readSettings();
    updateArp();
    if (! arpWasOn)
    {
        engine.render (left, right, n, settings, tempo);
        arpStepNow.store (-1, std::memory_order_relaxed);
    }
    else
    {
        // Render up to each arp note, play it, go on: every note starts on its own sample.
        int done = 0, guard = 0;
        while (done < n)
        {
            arp.advance (0, tempo);
            int run = arp.samplesUntilEvent (n - done);
            if (run == 0)
            {
                synth::Arp::Event events[3];
                const int count = arp.next (events);
                for (int i = 0; i < count; ++i)
                    playArpEvent (events[i]);
                run = arp.samplesUntilEvent (n - done);
                if (run == 0 && (count == 0 || ++guard > 8))
                    run = 1; // never stall: at most a sample late
            }
            if (run > 0)
            {
                engine.render (left + done, right + done, run, settings, tempo);
                arp.advance (run, tempo);
                done += run;
                guard = 0;
            }
        }
        arpStepNow.store (arp.currentStep(), std::memory_order_relaxed);
    }

    publishLive();
    float* stereo[2] { left, right };
    for (EffectModule* fx : { (EffectModule*) &chorus, (EffectModule*) &delay, (EffectModule*) &reverb })
        if (fx->isOn())
            fx->process (stereo, 2, n);
        else
            fx->processBypassed();
    if (numChannels == 1)
    {
        juce::FloatVectorOperations::add (left, right, n);
        juce::FloatVectorOperations::multiply (left, 0.5f, n);
    }
}

size_t SynthModule::getMemoryEstimate (double rate) const
{
    return (size_t) Wavetables::count() * Wavetables::frames * Wavetables::levels * (Wavetables::size + 1) * sizeof (float)
         + delay.getMemoryEstimate (rate) + reverb.getMemoryEstimate (rate);
}

std::vector<FactoryBlockPreset> SynthModule::factoryPresets()
{
    // Choices by index. Wave: 0 Saw, 1 Square, 2 Triangle, 3 Sine, 4 Wavetable. Table: 0 Analog, 1 Vowel, 2 Sweep, 3 Organ.
    // LFO target: 0 Pitch, 1 Cutoff, 2 Shape, 3 Volume, 4 Pan. Mode: 0 Poly, 1 Mono, 2 Legato.
    // LFO shape: 0 Sine, 1 Triangle, 2 Square, 3 Random. LFO division: 0 4 bars, 1 2 bars, 2 1 bar, 3 1/2, 4 1/4, 5 1/8, 6 1/16.
    // Delay division: 0 1/4, 1 1/8 dotted, 2 1/8, 3 1/8 triplet, 4 1/16, 5 1/4 dotted. The effects are off unless a preset turns them on.
    using C = ChorusModule::ids;
    using D = DelayModule::ids;
    using R = ReverbModule::ids;
    std::vector<FactoryBlockPreset> presets {
        { "Init", { { C::on, 0 } }, "Basic", "two saws, nothing else: start here" },

        { "Synthwave lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], 8 }, { ids::level[1], 0.5f },
            { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 15 }, { ids::oscDetune[1], 15 }, { ids::width, 0.7f }, { ids::mode, 2 }, { ids::glide, 60 },
            { ids::cutoff, 2800 }, { ids::resonance, 0.3f }, { ids::envAmount, 18 }, { ids::fDecay, 600 }, { ids::fSustain, 0.3f },
            { ids::attack, 5 }, { ids::sustain, 0.9f }, { ids::release, 300 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.08f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.35f }, { D::mix, 0.22f },
            { R::on, 1 }, { R::mix, 0.18f }, { R::size, 0.5f }, { R::decay, 2.0f }, { ids::volume, -3.6f } },
          "Synthwave", "saw and pulse, glide, dotted echo", "", "Leads" },
        { "Synthwave bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 1 }, { ids::octave[1], -1 }, { ids::fine[1], 0 }, { ids::level[1], 0.4f },
            { ids::sub, 0.5f }, { ids::mode, 1 }, { ids::drive, 0.3f },
            { ids::cutoff, 400 }, { ids::resonance, 0.25f }, { ids::envAmount, 24 }, { ids::fAttack, 1 }, { ids::fDecay, 220 }, { ids::fSustain, 0.15f },
            { ids::attack, 1 }, { ids::decay, 200 }, { ids::sustain, 0.85f }, { ids::release, 80 }, { C::on, 0 } },
          "Synthwave", "plucky octave-down saw, for 8th-note lines", "", "Bass" },

        { "Outrun bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.4f }, { ids::mode, 1 },
            { ids::cutoff, 350 }, { ids::resonance, 0.3f }, { ids::envAmount, 30 }, { ids::fAttack, 1 }, { ids::fDecay, 160 }, { ids::fSustain, 0.1f },
            { ids::attack, 1 }, { ids::decay, 180 }, { ids::sustain, 0.7f }, { ids::release, 60 }, { ids::velocity, 0.3f }, { C::on, 0 }, { ids::volume, 1.3f } },
          "Synthwave", "the driving 16th-note bass, one saw that plucks", "", "Bass" },
        { "Night drive lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.35f }, { ids::wave[1], 0 }, { ids::fine[1], 6 }, { ids::level[1], 0.45f },
            { ids::mode, 2 }, { ids::glide, 90 }, { ids::cutoff, 3500 }, { ids::resonance, 0.2f }, { ids::envAmount, 8 }, { ids::fDecay, 800 },
            { ids::attack, 8 }, { ids::sustain, 0.9f }, { ids::release, 350 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.0f }, { ids::lfoAmount[0], 0.06f },
            { C::on, 1 }, { C::mix, 0.25f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.4f }, { D::mix, 0.25f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, -3.8f } },
          "Synthwave", "hollow pulse lead with glide and a ping-pong echo", "", "Leads" },
        { "Juno pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.25f }, { ids::fine[1], 0 }, { ids::level[1], 0.4f },
            { ids::cutoff, 2200 }, { ids::resonance, 0.1f }, { ids::keyTrack, 0.4f },
            { ids::attack, 400 }, { ids::decay, 1500 }, { ids::sustain, 0.85f }, { ids::release, 1200 },
            { C::on, 1 }, { C::rate, 0.5f }, { C::depth, 0.7f }, { C::mix, 0.6f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.6f }, { R::decay, 3.0f },
            { ids::volume, -3.6f } },
          "Synthwave", "saw and pulse through a lush chorus, the 80s pad", "", "Pads" },
        { "Brass stab",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 9 }, { ids::level[1], 0.6f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 },
            { ids::cutoff, 900 }, { ids::resonance, 0.1f }, { ids::envAmount, 26 }, { ids::fAttack, 40 }, { ids::fDecay, 350 }, { ids::fSustain, 0.4f },
            { ids::fRelease, 200 }, { ids::attack, 15 }, { ids::decay, 400 }, { ids::sustain, 0.75f }, { ids::release, 200 },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.5f }, { R::decay, 1.8f }, { ids::volume, -3.9f } },
          "Synthwave", "synth brass with a swell in the filter", "", "Keys" },
        { "Neon pluck",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::octave[1], 1 }, { ids::level[1], 0.25f },
            { ids::cutoff, 600 }, { ids::resonance, 0.25f }, { ids::envAmount, 36 }, { ids::fAttack, 1 }, { ids::fDecay, 220 }, { ids::fSustain, 0.0f },
            { ids::attack, 1 }, { ids::decay, 450 }, { ids::sustain, 0.0f }, { ids::release, 300 },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.45f }, { D::mix, 0.3f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.5f }, { R::decay, 2.0f }, { ids::volume, 6 } },
          "Synthwave", "short arp pluck with a dotted echo", "", "Plucks & arps" },
        { "Retro sub bass",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.5f }, { ids::octave[0], -1 }, { ids::level[0], 0.5f }, { ids::level[1], 0 }, { ids::sub, 0.8f },
            { ids::mode, 1 }, { ids::cutoff, 500 }, { ids::resonance, 0.05f }, { ids::keyTrack, 0.3f },
            { ids::attack, 2 }, { ids::decay, 300 }, { ids::sustain, 0.9f }, { ids::release, 90 }, { C::on, 0 }, { ids::volume, -3.3f } },
          "Synthwave", "round square and sub, under long notes", "", "Bass" },
        { "Hero lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], -7 }, { ids::level[1], 0.6f }, { ids::unison, 4 }, { ids::oscUnison[1], 4 }, { ids::detune, 20 }, { ids::oscDetune[1], 20 }, { ids::width, 0.8f },
            { ids::mode, 2 }, { ids::glide, 40 }, { ids::cutoff, 5000 }, { ids::resonance, 0.1f },
            { ids::attack, 10 }, { ids::sustain, 1.0f }, { ids::release, 400 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.2f },
            { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.7f }, { R::decay, 3.0f }, { ids::volume, -3.5f } },
          "Synthwave", "wide supersaw for the big chorus melody", "", "Leads" },
        { "Poly sweep",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 8 }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 12 }, { ids::oscDetune[1], 12 },
            { ids::cutoff, 400 }, { ids::resonance, 0.35f }, { ids::envAmount, 30 }, { ids::fAttack, 1800 }, { ids::fDecay, 2500 }, { ids::fSustain, 0.5f },
            { ids::fRelease, 2000 }, { ids::attack, 300 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3.5f }, { ids::volume, -3.2f } },
          "Synthwave", "a pad whose filter opens slowly with every chord", "", "Pads" },
        { "Saw chords",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 10 }, { ids::level[1], 0.6f },
            { ids::cutoff, 1800 }, { ids::resonance, 0.15f }, { ids::envAmount, 14 }, { ids::fDecay, 300 }, { ids::fSustain, 0.3f },
            { ids::attack, 2 }, { ids::decay, 350 }, { ids::sustain, 0.5f }, { ids::release, 250 },
            { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.25f }, { D::mix, 0.15f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.5f }, { R::decay, 2.0f }, { ids::volume, 0 } },
          "Synthwave", "short stabby chords for the offbeat", "", "Keys" },
        { "Dream keys",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::fine[1], 3 }, { ids::level[1], 0.4f },
            { ids::cutoff, 4500 }, { ids::keyTrack, 0.6f }, { ids::attack, 3 }, { ids::decay, 1500 }, { ids::sustain, 0.4f }, { ids::release, 900 },
            { ids::velocity, 0.6f }, { C::on, 1 }, { C::rate, 0.4f }, { C::mix, 0.55f },
            { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.35f }, { D::mix, 0.2f },
            { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3.0f }, { ids::volume, 0 } },
          "Synthwave", "soft electric-piano-like keys in chorus and room", "", "Keys" },
        { "Square arp",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.4f }, { ids::level[1], 0 }, { ids::cutoff, 1200 }, { ids::resonance, 0.3f },
            { ids::envAmount, 24 }, { ids::fDecay, 150 }, { ids::fSustain, 0.1f },
            { ids::attack, 1 }, { ids::decay, 250 }, { ids::sustain, 0.2f }, { ids::release, 150 },
            { C::on, 1 }, { C::mix, 0.25f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 4 }, { D::feedback, 0.35f }, { D::mix, 0.2f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.5f }, { ids::volume, 0.3f } },
          "Synthwave", "a bubbling pulse for fast 16th arpeggios", "", "Plucks & arps" },
        { "Neon pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 9 }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 14 }, { ids::oscDetune[1], 14 }, { ids::width, 0.9f },
            { ids::cutoff, 3000 }, { ids::resonance, 0.1f }, { ids::keyTrack, 0.4f }, { ids::attack, 300 }, { ids::decay, 1500 },
            { ids::sustain, 0.9f }, { ids::release, 1200 }, { C::on, 1 }, { C::mix, 0.55f }, { C::rate, 0.5f }, { R::on, 1 }, { R::mix, 0.3f },
            { R::size, 0.7f }, { R::decay, 3 }, { ids::volume, -3.9f } },
          "Synthwave", "wide, detuned saws in a lush chorus", "", "Pads" },
        { "Strings 1984",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::fine[1], 6 }, { ids::level[1], 0.4f }, { ids::unison, 3 }, { ids::oscUnison[1], 3 },
            { ids::detune, 16 }, { ids::oscDetune[1], 16 }, { ids::cutoff, 3500 }, { ids::keyTrack, 0.5f }, { ids::attack, 250 }, { ids::sustain, 0.9f },
            { ids::release, 1200 }, { C::on, 1 }, { C::mix, 0.6f }, { C::rate, 0.7f }, { C::depth, 0.8f }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.65f }, { R::decay, 2.5f }, { ids::volume, -3.5f } },
          "Synthwave", "the string machine from every 80s ballad", "", "Pads" },
        { "Sunset pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], -5 }, { ids::level[1], 0.5f }, { ids::cutoff, 1500 },
            { ids::resonance, 0.1f }, { ids::keyTrack, 0.4f }, { ids::attack, 700 }, { ids::decay, 2000 }, { ids::sustain, 0.9f },
            { ids::release, 1800 }, { C::on, 1 }, { C::mix, 0.55f }, { C::rate, 0.4f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.7f },
            { R::decay, 3.5f }, { ids::volume, -6.6f } },
          "Synthwave", "warm saw and pulse, slow and golden", "", "Pads" },
        { "Gated pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], 7 }, { ids::level[1], 0.5f }, { ids::cutoff, 2800 },
            { ids::attack, 5 }, { ids::sustain, 1 }, { ids::release, 200 }, { ids::lfoShape[0], 2 }, { ids::lfoTarget[0], 3 },
            { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 6 }, { ids::lfoAmount[0], 1 }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 },
            { R::mix, 0.25f }, { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, -4.4f } },
          "Synthwave", "a pad chopped to 16th notes, the gated 80s rhythm", "", "Pads" },
        { "Chrome pad",
          { { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.55f }, { ids::wave[1], 0 }, { ids::fine[1], 8 }, { ids::level[1], 0.4f },
            { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 }, { ids::cutoff, 6000 }, { ids::attack, 400 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.2f }, { ids::lfoAmount[0], 0.2f }, { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 },
            { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3 }, { ids::volume, 3.1f } },
          "Synthwave", "bright metallic wavetable sheen", "", "Pads" },
        { "Velvet pad",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::fine[1], 6 }, { ids::level[1], 0.3f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 },
            { ids::cutoff, 2000 }, { ids::attack, 500 }, { ids::sustain, 0.9f }, { ids::release, 1500 }, { C::on, 1 }, { C::mix, 0.55f },
            { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3 }, { ids::volume, -3.6f } },
          "Synthwave", "soft triangle and saw, smooth under vocals", "", "Pads" },
        { "Dark city pad",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::wave[1], 0 }, { ids::fine[1], -7 }, { ids::level[1], 0.5f }, { ids::cutoff, 800 },
            { ids::resonance, 0.35f }, { ids::keyTrack, 0.4f }, { ids::attack, 400 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { ids::lfoTarget[1], 1 }, { ids::lfoSync[1], 1 }, { ids::lfoDivision[1], 1 }, { ids::lfoAmount[1], 0.15f }, { C::on, 1 },
            { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.75f }, { R::decay, 3.5f }, { ids::volume, -8 } },
          "Synthwave", "minor-key pulse pad with a resonant edge", "", "Pads" },
        { "Laser choir",
          { { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.5f }, { ids::wave[1], 0 }, { ids::fine[1], 5 }, { ids::level[1], 0.3f },
            { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 12 }, { ids::oscDetune[1], 12 }, { ids::cutoff, 4000 }, { ids::attack, 350 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { C::on, 1 }, { C::mix, 0.55f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.75f }, { R::decay, 3.5f }, { ids::volume, 1.5f } },
          "Synthwave", "a synthetic choir, glossy and wide", "", "Pads" },
        { "Midnight pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.4f }, { ids::fine[1], 6 }, { ids::level[1], 0.5f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 },
            { ids::detune, 10 }, { ids::oscDetune[1], 10 }, { ids::cutoff, 900 }, { ids::resonance, 0.25f }, { ids::attack, 600 }, { ids::sustain, 0.9f },
            { ids::release, 1500 }, { ids::lfoShape[1], 1 }, { ids::lfoTarget[1], 1 }, { ids::lfoSync[1], 1 }, { ids::lfoDivision[1], 1 },
            { ids::lfoAmount[1], 0.3f }, { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.75f }, { R::decay, 3.5f },
            { ids::volume, -7.9f } },
          "Synthwave", "a dark pad that opens over two bars and closes again", "", "Pads" },
        { "Brass pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 8 }, { ids::level[1], 0.6f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 },
            { ids::cutoff, 700 }, { ids::envAmount, 24 }, { ids::fAttack, 600 }, { ids::fDecay, 1500 }, { ids::fSustain, 0.5f },
            { ids::fRelease, 800 }, { ids::attack, 200 }, { ids::sustain, 0.9f }, { ids::release, 900 }, { C::on, 1 }, { C::mix, 0.4f },
            { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.65f }, { R::decay, 2.5f }, { ids::volume, -4.8f } },
          "Synthwave", "soft synth brass that swells on every chord", "", "Pads" },
        { "DX keys",
          { { ids::wave[0], 3 }, { ids::wave[1], 1 }, { ids::shape[1], 0.6f }, { ids::octave[1], 2 }, { ids::level[1], 0.1f }, { ids::cutoff, 6000 },
            { ids::envAmount, 12 }, { ids::fDecay, 300 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 1800 }, { ids::sustain, 0.25f },
            { ids::release, 700 }, { ids::velocity, 0.7f }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.6f },
            { R::decay, 2.5f }, { ids::volume, -1.3f } },
          "Synthwave", "the glassy FM electric piano of the 80s", "", "Keys" },
        { "Retro organ",
          { { ids::wave[0], 4 }, { ids::table[0], 3 }, { ids::shape[0], 0.6f }, { ids::wave[1], 4 }, { ids::table[1], 3 }, { ids::shape[1], 0.3f },
            { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 4000 }, { ids::attack, 5 }, { ids::sustain, 1 }, { ids::release, 150 },
            { C::on, 1 }, { C::mix, 0.5f }, { C::rate, 1.2f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.5f }, { R::decay, 1.5f },
            { ids::volume, -1.8f } },
          "Synthwave", "a chorused combo organ for chords", "", "Keys" },
        { "Glass EP",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 2 }, { ids::level[1], 0.25f }, { ids::cutoff, 5000 }, { ids::envAmount, 8 },
            { ids::fDecay, 500 }, { ids::fSustain, 0.2f }, { ids::attack, 2 }, { ids::decay, 1500 }, { ids::sustain, 0.3f }, { ids::release, 600 },
            { ids::velocity, 0.7f }, { C::on, 1 }, { C::mix, 0.55f }, { C::rate, 0.6f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 },
            { D::feedback, 0.3f }, { D::mix, 0.15f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, 1.3f } },
          "Synthwave", "bright electric piano with a chorus shimmer", "", "Keys" },
        { "Pulse keys",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::wave[1], 1 }, { ids::shape[1], 0.5f }, { ids::fine[1], 6 }, { ids::level[1], 0.4f },
            { ids::cutoff, 1400 }, { ids::envAmount, 20 }, { ids::fDecay, 250 }, { ids::fSustain, 0.3f }, { ids::attack, 2 }, { ids::decay, 600 },
            { ids::sustain, 0.5f }, { ids::release, 300 }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.55f },
            { R::decay, 2 }, { ids::volume, -7.7f } },
          "Synthwave", "hollow pulse chords with a quick filter blip", "", "Keys" },
        { "Arcade bells",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.5f }, { ids::octave[0], 1 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.4f },
            { ids::cutoff, 5000 }, { ids::attack, 1 }, { ids::decay, 900 }, { ids::sustain, 0 }, { ids::release, 600 }, { ids::velocity, 0.5f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.3f }, { D::mix, 0.18f }, { R::on, 1 },
            { R::mix, 0.2f }, { R::size, 0.5f }, { R::decay, 1.8f }, { ids::volume, -3.2f } },
          "Synthwave", "square bells straight from a cabinet", "", "Keys" },
        { "Chorus piano",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::level[1], 0.25f }, { ids::cutoff, 3000 }, { ids::keyTrack, 0.6f },
            { ids::envAmount, 14 }, { ids::fDecay, 350 }, { ids::fSustain, 0.2f }, { ids::attack, 2 }, { ids::decay, 1600 }, { ids::sustain, 0.3f },
            { ids::release, 600 }, { ids::velocity, 0.7f }, { C::on, 1 }, { C::mix, 0.6f }, { C::rate, 0.8f }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, 0.1f } },
          "Synthwave", "a synth piano dipped in chorus", "", "Keys" },
        { "Night bells",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::semi[1], 7 }, { ids::level[1], 0.3f }, { ids::cutoff, 6000 },
            { ids::attack, 1 }, { ids::decay, 1800 }, { ids::sustain, 0 }, { ids::release, 1500 }, { ids::velocity, 0.6f }, { C::on, 1 },
            { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.4f }, { D::mix, 0.22f }, { R::on, 1 },
            { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3 }, { ids::volume, 0.6f } },
          "Synthwave", "sine bells with a fifth, for the quiet verse", "", "Keys" },
        { "Laser lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.4f }, { ids::fine[1], 7 }, { ids::level[1], 0.5f }, { ids::mode, 2 },
            { ids::glide, 70 }, { ids::cutoff, 1800 }, { ids::resonance, 0.5f }, { ids::envAmount, 20 }, { ids::fDecay, 400 },
            { ids::fSustain, 0.4f }, { ids::attack, 3 }, { ids::sustain, 0.9f }, { ids::release, 300 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.25f }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 1 }, { D::feedback, 0.35f }, { D::mix, 0.2f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.55f }, { R::decay, 2 },
            { ids::volume, -2.6f } },
          "Synthwave", "a resonant saw that bites, with a short glide", "", "Leads" },
        { "Bright saw lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 9 }, { ids::level[1], 0.6f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 12 }, { ids::oscDetune[1], 12 },
            { ids::width, 0.7f }, { ids::mode, 2 }, { ids::glide, 50 }, { ids::cutoff, 6000 }, { ids::attack, 5 }, { ids::sustain, 1 },
            { ids::release, 350 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.05f }, { C::on, 0 }, { D::on, 1 },
            { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.2f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.6f },
            { R::decay, 2.5f }, { ids::volume, -3 } },
          "Synthwave", "a big, clean saw for the hook", "", "Leads" },
        { "PWM lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.4f }, { ids::wave[1], 1 }, { ids::shape[1], 0.4f }, { ids::fine[1], -8 },
            { ids::level[1], 0.5f }, { ids::mode, 2 }, { ids::glide, 60 }, { ids::cutoff, 3500 }, { ids::attack, 5 }, { ids::sustain, 0.9f },
            { ids::release, 300 }, { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.6f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.35f }, { D::mix, 0.2f }, { R::on, 1 },
            { R::mix, 0.2f }, { R::size, 0.55f }, { R::decay, 2 }, { ids::volume, -5.8f } },
          "Synthwave", "a pulse whose width sways, thick and vocal", "", "Leads" },
        { "Soft square lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.1f }, { ids::level[1], 0 }, { ids::mode, 2 }, { ids::glide, 90 }, { ids::cutoff, 2200 },
            { ids::keyTrack, 0.6f }, { ids::attack, 10 }, { ids::sustain, 0.9f }, { ids::release, 300 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5 }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 },
            { D::feedback, 0.35f }, { D::mix, 0.22f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.6f }, { R::decay, 2.5f },
            { ids::volume, -1.6f } },
          "Synthwave", "a mellow square melody voice", "", "Leads" },
        { "Reed lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.25f }, { ids::wave[1], 0 }, { ids::level[1], 0.3f }, { ids::noise, 0.04f }, { ids::mode, 2 },
            { ids::glide, 60 }, { ids::cutoff, 1200 }, { ids::resonance, 0.2f }, { ids::envAmount, 18 }, { ids::fAttack, 40 }, { ids::fDecay, 500 },
            { ids::fSustain, 0.5f }, { ids::attack, 20 }, { ids::sustain, 0.9f }, { ids::release, 250 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5 }, { ids::lfoAmount[0], 0.06f }, { C::on, 1 }, { C::mix, 0.2f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 },
            { D::feedback, 0.25f }, { D::mix, 0.15f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.55f }, { R::decay, 2 }, { ids::volume, -4.3f } },
          "Synthwave", "a sax-like reedy lead for the solo", "", "Leads" },
        { "Arp pulse",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::level[1], 0 }, { ids::cutoff, 900 }, { ids::resonance, 0.3f },
            { ids::envAmount, 30 }, { ids::fDecay, 140 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 220 }, { ids::sustain, 0 },
            { ids::release, 150 }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 4 }, { D::feedback, 0.3f },
            { D::mix, 0.2f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.5f }, { R::decay, 1.5f }, { ids::volume, 4.3f } },
          "Synthwave", "a quick pulse pluck for 16th arps", "", "Plucks & arps" },
        { "Dotted pluck",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 8 }, { ids::level[1], 0.5f }, { ids::cutoff, 700 }, { ids::envAmount, 30 },
            { ids::fDecay, 300 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 600 }, { ids::sustain, 0.1f }, { ids::release, 250 },
            { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.45f }, { D::mix, 0.3f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, 5.0f } },
          "Synthwave", "a saw pluck in the dotted-eighth echo", "", "Plucks & arps" },
        { "Crystal pluck",
          { { ids::wave[0], 3 }, { ids::wave[1], 1 }, { ids::shape[1], 0.5f }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 2500 },
            { ids::envAmount, 24 }, { ids::fDecay, 180 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 400 }, { ids::sustain, 0 },
            { ids::release, 300 }, { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.35f },
            { D::mix, 0.22f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, 4 } },
          "Synthwave", "bright, glassy pluck for high arpeggios", "", "Plucks & arps" },
        { "Stab pluck",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], -8 }, { ids::level[1], 0.6f }, { ids::unison, 3 }, { ids::oscUnison[1], 3 }, { ids::detune, 16 }, { ids::oscDetune[1], 16 },
            { ids::width, 0.9f }, { ids::cutoff, 1500 }, { ids::envAmount, 24 }, { ids::fDecay, 180 }, { ids::fSustain, 0.1f }, { ids::attack, 1 },
            { ids::decay, 500 }, { ids::sustain, 0.1f }, { ids::release, 200 }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 2 }, { D::feedback, 0.25f }, { D::mix, 0.15f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.55f }, { R::decay, 2 },
            { ids::volume, 2.6f } },
          "Synthwave", "a short wide supersaw stab", "", "Plucks & arps" },
        { "Bell arp",
          { { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::wave[1], 2 }, { ids::level[1], 0.4f }, { ids::cutoff, 6000 }, { ids::attack, 1 },
            { ids::decay, 500 }, { ids::sustain, 0 }, { ids::release, 400 }, { ids::velocity, 0.5f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 },
            { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.35f }, { D::mix, 0.2f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f },
            { R::decay, 2.5f }, { ids::volume, 4.7f } },
          "Synthwave", "soft bell pluck for slow arps", "", "Plucks & arps" },
        { "Glass arp",
          { { ids::level[0], 1 }, { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.4f }, { ids::wave[1], 1 }, { ids::shape[1], 0.5f },
            { ids::level[1], 0.4f }, { ids::cutoff, 3000 }, { ids::envAmount, 24 }, { ids::fDecay, 200 }, { ids::fSustain, 0 }, { ids::attack, 1 },
            { ids::decay, 500 }, { ids::sustain, 0.1f }, { ids::release, 250 }, { ids::lfoTarget[0], 2 }, { ids::lfoSync[0], 1 },
            { ids::lfoDivision[0], 2 }, { ids::lfoAmount[0], 0.4f }, { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 1 }, { D::feedback, 0.4f }, { D::mix, 0.25f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f },
            { R::decay, 2.5f }, { ids::volume, 4.4f } },
          "Synthwave", "a sweeping wavetable pluck that sparkles", "", "Plucks & arps" },
        { "Pulse bass",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.4f }, { ids::mode, 1 },
            { ids::cutoff, 350 }, { ids::resonance, 0.25f }, { ids::envAmount, 26 }, { ids::fDecay, 180 }, { ids::fSustain, 0.15f },
            { ids::attack, 1 }, { ids::decay, 250 }, { ids::sustain, 0.8f }, { ids::release, 80 }, { C::on, 0 }, { ids::volume, -3.3f } },
          "Synthwave", "a punchy pulse bass with a filter snap", "", "Bass" },
        { "Driven saw bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::fine[1], 8 }, { ids::level[1], 0.5f },
            { ids::sub, 0.3f }, { ids::drive, 0.5f }, { ids::mode, 1 }, { ids::cutoff, 600 }, { ids::resonance, 0.2f }, { ids::envAmount, 18 },
            { ids::fDecay, 200 }, { ids::fSustain, 0.3f }, { ids::attack, 1 }, { ids::decay, 300 }, { ids::sustain, 0.9f }, { ids::release, 90 },
            { C::on, 0 }, { ids::volume, -0.9f } },
          "Synthwave", "a gritty saw bass for the chorus", "", "Bass" },
        { "Rolling bass",
          { { ids::level[0], 1 }, { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.5f }, { ids::mode, 1 },
            { ids::cutoff, 300 }, { ids::resonance, 0.3f }, { ids::envAmount, 28 }, { ids::fDecay, 120 }, { ids::fSustain, 0 }, { ids::attack, 1 },
            { ids::decay, 300 }, { ids::sustain, 0.4f }, { ids::release, 50 }, { ids::velocity, 0.3f }, { C::on, 0 }, { ids::volume, 2.6f } },
          "Synthwave", "short, tight saw notes for a rolling 16th line", "", "Bass" },
        { "Night bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 1 }, { ids::octave[1], -1 }, { ids::shape[1], 0.4f },
            { ids::level[1], 0.4f }, { ids::sub, 0.4f }, { ids::mode, 2 }, { ids::glide, 40 }, { ids::cutoff, 250 }, { ids::resonance, 0.4f },
            { ids::envAmount, 18 }, { ids::fDecay, 400 }, { ids::fSustain, 0.3f }, { ids::attack, 3 }, { ids::sustain, 0.9f }, { ids::release, 120 },
            { C::on, 0 }, { ids::volume, -4.2f } },
          "Synthwave", "a dark, resonant saw bass for long notes", "", "Bass" },
        { "Neon riser",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 12 }, { ids::level[1], 0.6f }, { ids::unison, 3 }, { ids::oscUnison[1], 3 }, { ids::detune, 20 }, { ids::oscDetune[1], 20 },
            { ids::width, 1 }, { ids::noise, 0.15f }, { ids::cutoff, 150 }, { ids::resonance, 0.3f }, { ids::envAmount, 48 }, { ids::fAttack, 4000 },
            { ids::fDecay, 4000 }, { ids::fSustain, 1 }, { ids::attack, 2000 }, { ids::sustain, 1 }, { ids::release, 1500 }, { C::on, 1 },
            { C::mix, 0.5f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.15f }, { R::on, 1 },
            { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3 }, { ids::volume, -3.4f } },
          "Synthwave", "a saw swell that opens over four seconds, into the drop", "", "Textures & FX" },
        { "Starfield",
          { { ids::wave[0], 3 }, { ids::octave[0], 2 }, { ids::level[1], 0 }, { ids::cutoff, 8000 }, { ids::attack, 1 }, { ids::decay, 150 },
            { ids::sustain, 0.3f }, { ids::release, 600 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoSync[0], 1 },
            { ids::lfoDivision[0], 6 }, { ids::lfoAmount[0], 1 }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 },
            { D::feedback, 0.6f }, { D::mix, 0.4f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 5 },
            { ids::volume, 4.4f } },
          "Synthwave", "random high blips drifting in the echo", "", "Textures & FX" },
        { "Engine hum",
          { { ids::wave[0], 0 }, { ids::octave[0], -2 }, { ids::wave[1], 1 }, { ids::octave[1], -1 }, { ids::shape[1], 0.4f },
            { ids::level[1], 0.4f }, { ids::cutoff, 400 }, { ids::resonance, 0.3f }, { ids::keyTrack, 0.2f }, { ids::attack, 800 },
            { ids::sustain, 1 }, { ids::release, 1500 }, { ids::lfoTarget[1], 1 }, { ids::lfoSync[1], 1 }, { ids::lfoDivision[1], 5 },
            { ids::lfoAmount[1], 0.2f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.75f }, { R::decay, 3 },
            { ids::volume, -5.3f } },
          "Synthwave", "a low, pulsing drone like a car at night", "", "Textures & FX" },
        { "Radar ping",
          { { ids::wave[0], 3 }, { ids::octave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 3 }, { ids::level[1], 0.2f }, { ids::cutoff, 10000 },
            { ids::attack, 1 }, { ids::decay, 400 }, { ids::sustain, 0 }, { ids::release, 400 }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 0 }, { D::feedback, 0.65f }, { D::mix, 0.45f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f },
            { R::decay, 5 }, { ids::volume, 5.6f } },
          "Synthwave", "a single high ping that echoes across", "", "Textures & FX" },
        { "Neon rain",
          { { ids::wave[0], 0 }, { ids::level[0], 0.6f }, { ids::level[1], 0 }, { ids::noise, 1 }, { ids::filterType, 2 }, { ids::cutoff, 2000 },
            { ids::resonance, 0.4f }, { ids::keyTrack, 0 }, { ids::attack, 500 }, { ids::sustain, 1 }, { ids::release, 1500 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 1 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 6 }, { ids::lfoAmount[0], 0.4f },
            { C::on, 1 }, { C::mix, 0.5f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.4f }, { D::mix, 0.25f },
            { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.8f }, { R::decay, 4 }, { ids::volume, 6 } },
          "Synthwave", "noise flickering in a resonant band, in tempo", "", "Textures & FX" },
        // Arp presets: hold a chord and the pattern plays in the song's tempo.
        { "Night drive arp",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], 7 }, { ids::level[1], 0.4f },
            { ids::cutoff, 900 }, { ids::resonance, 0.3f }, { ids::envAmount, 28 }, { ids::fAttack, 1 }, { ids::fDecay, 180 }, { ids::fSustain, 0.1f },
            { ids::attack, 1 }, { ids::decay, 300 }, { ids::sustain, 0.3f }, { ids::release, 150 },
            { ids::arpOn, 1 }, { ids::arpMode, 0 }, { ids::arpDivision, 3 }, { ids::arpOctaves, 2 }, { ids::arpGate, 0.5f },
            { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.35f }, { D::mix, 0.22f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.0f }, { ids::volume, 4.1f } },
          "Synthwave", "hold a chord: a 16th saw arp over two octaves, the night-drive classic", "", "Plucks & arps" },
        { "Darksynth arp",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 12 }, { ids::level[1], 0.6f }, { ids::drive, 0.7f },
            { ids::cutoff, 700 }, { ids::resonance, 0.5f }, { ids::envAmount, 32 }, { ids::fAttack, 1 }, { ids::fDecay, 140 }, { ids::fSustain, 0.05f },
            { ids::attack, 1 }, { ids::decay, 200 }, { ids::sustain, 0.4f }, { ids::release, 80 },
            { ids::arpOn, 1 }, { ids::arpMode, 2 }, { ids::arpDivision, 3 }, { ids::arpOctaves, 2 }, { ids::arpGate, 0.4f },
            { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.25f }, { D::mix, 0.15f },
            { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.5f }, { R::decay, 1.5f }, { ids::volume, 6.0f } },
          "Synthwave", "hold a chord: a driven, resonant up-down arp, fast and menacing", "", "Plucks & arps" },
        // A step pattern: the gallop (note, rest, note, note), accented on the beat.
        { "Outrun gallop arp",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], 7 }, { ids::level[1], 0.4f },
            { ids::cutoff, 1100 }, { ids::resonance, 0.3f }, { ids::envAmount, 26 }, { ids::fAttack, 1 }, { ids::fDecay, 160 }, { ids::fSustain, 0.1f },
            { ids::attack, 1 }, { ids::decay, 250 }, { ids::sustain, 0.3f }, { ids::release, 120 }, { ids::velocity, 0.7f },
            { ids::arpOn, 1 }, { ids::arpMode, 0 }, { ids::arpDivision, 3 }, { ids::arpOctaves, 1 }, { ids::arpGate, 0.45f },
            { ids::arpSteps, 16 }, { ids::arpStep[0], 2 }, { ids::arpStep[1], 0 }, { ids::arpStep[4], 2 }, { ids::arpStep[5], 0 },
            { ids::arpStep[8], 2 }, { ids::arpStep[9], 0 }, { ids::arpStep[12], 2 }, { ids::arpStep[13], 0 },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.3f }, { D::mix, 0.18f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.0f }, { ids::volume, 4.5f } },
          "Synthwave", "hold a chord: the galloping 16th pattern with accents on the beat, step by step", "", "Plucks & arps" },
        // 80s analog, alive: the LFOs do the work (pulse-width movement, slow filter sweeps, vibrato, synced tremolo and pan,
        // sample and hold), like the poly synths of the time.
        { "Juno PWM strings",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.35f }, { ids::wave[1], 1 }, { ids::shape[1], 0.35f }, { ids::fine[1], -6 }, { ids::level[1], 0.6f },
            { ids::cutoff, 2600 }, { ids::resonance, 0.1f }, { ids::keyTrack, 0.5f }, { ids::attack, 350 }, { ids::decay, 800 }, { ids::sustain, 0.9f },
            { ids::release, 1200 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.6f }, { ids::lfoAmount[0], 0.6f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.15f }, { ids::lfoAmount[1], 0.1f },
            { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.7f }, { R::decay, 3.0f }, { ids::volume, -13.5f } },
          "Synthwave", "two pulse waves whose width an LFO keeps moving, through a wide chorus: the 80s string pad", "", "Pads" },
        { "Prophet brass",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 6 }, { ids::level[1], 0.6f }, { ids::unison, 2 }, { ids::detune, 8 },
            { ids::oscUnison[1], 2 }, { ids::oscDetune[1], 8 }, { ids::width, 0.6f },
            { ids::cutoff, 900 }, { ids::resonance, 0.15f }, { ids::keyTrack, 0.5f }, { ids::envAmount, 30 }, { ids::fAttack, 60 },
            { ids::fDecay, 500 }, { ids::fSustain, 0.4f }, { ids::attack, 40 }, { ids::sustain, 0.85f }, { ids::release, 350 },
            { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.0f }, { ids::lfoAmount[0], 0.03f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 1 }, { ids::lfoSync[1], 1 }, { ids::lfoDivision[1], 2 }, { ids::lfoAmount[1], 0.08f },
            { C::on, 1 }, { C::mix, 0.25f }, { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.5f }, { R::decay, 1.8f }, { ids::volume, -5.8f } },
          "Synthwave", "poly saw brass that swells open on every chord, a touch of vibrato, the filter breathing with the bar", "", "Keys" },
        { "Rain city lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.2f }, { ids::fine[1], 5 }, { ids::level[1], 0.5f }, { ids::mode, 2 },
            { ids::glide, 80 }, { ids::cutoff, 1500 }, { ids::resonance, 0.2f }, { ids::keyTrack, 0.6f }, { ids::envAmount, 20 }, { ids::fAttack, 150 },
            { ids::fDecay, 900 }, { ids::fSustain, 0.5f }, { ids::attack, 120 }, { ids::sustain, 0.9f }, { ids::release, 700 },
            { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.06f },
            { ids::lfoShape[1], 1 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.25f }, { ids::lfoAmount[1], 0.15f },
            { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.35f }, { D::mix, 0.15f },
            { R::on, 1 }, { R::mix, 0.32f }, { R::size, 0.85f }, { R::decay, 5.0f }, { ids::volume, -1.5f } },
          "Synthwave", "a slow, singing lead that swells in with vibrato, the filter drifting: neon rain, a huge hall", "", "Leads" },
        { "Rain city pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::fine[1], 4 }, { ids::level[1], 0.3f }, { ids::unison, 3 },
            { ids::detune, 14 }, { ids::oscUnison[1], 3 }, { ids::oscDetune[1], 14 }, { ids::width, 0.9f },
            { ids::cutoff, 1400 }, { ids::resonance, 0.15f }, { ids::keyTrack, 0.5f }, { ids::attack, 900 }, { ids::sustain, 0.9f }, { ids::release, 3000 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 1 }, { ids::lfoRate[0], 0.4f }, { ids::lfoAmount[0], 0.12f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 0 }, { ids::lfoRate[1], 0.2f }, { ids::lfoAmount[1], 0.02f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.9f }, { R::decay, 6.0f }, { ids::volume, -3.4f } },
          "Synthwave", "dark detuned saws, the filter stepping at random, the pitch drifting: a city at night in the future", "", "Pads" },
        { "Oberheim sweep",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.25f }, { ids::fine[1], 7 }, { ids::level[1], 0.6f },
            { ids::cutoff, 1200 }, { ids::resonance, 0.35f }, { ids::keyTrack, 0.5f }, { ids::attack, 250 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 1 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 1 }, { ids::lfoAmount[0], 0.35f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 4 }, { ids::lfoRate[1], 0.3f }, { ids::lfoAmount[1], 0.4f },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.22f }, { R::size, 0.7f }, { R::decay, 3.5f }, { ids::volume, -7.6f } },
          "Synthwave", "a resonant filter opening and closing over two bars while the pad sways left and right", "", "Pads" },
        { "Tremolo keys",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.35f },
            { ids::cutoff, 3500 }, { ids::keyTrack, 0.6f }, { ids::attack, 3 }, { ids::decay, 1800 }, { ids::sustain, 0.4f }, { ids::release, 600 },
            { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 3 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 5 }, { ids::lfoAmount[0], 0.6f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 4 }, { ids::lfoSync[1], 1 }, { ids::lfoDivision[1], 2 }, { ids::lfoAmount[1], 0.5f },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.18f }, { R::size, 0.5f }, { R::decay, 2.0f }, { ids::volume, 1.7f } },
          "Synthwave", "soft electric keys pulsing in 8ths with the song, panning across the bar", "", "Keys" },
        { "Filter LFO bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 1 }, { ids::octave[1], -1 }, { ids::level[1], 0.4f }, { ids::sub, 0.35f },
            { ids::mode, 1 }, { ids::cutoff, 320 }, { ids::resonance, 0.4f }, { ids::keyTrack, 0.3f }, { ids::envAmount, 12 }, { ids::fDecay, 300 },
            { ids::fSustain, 0.3f }, { ids::attack, 2 }, { ids::sustain, 0.9f }, { ids::release, 120 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 1 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 3 }, { ids::lfoAmount[0], 0.3f },
            { ids::volume, -4.1f } },
          "Synthwave", "a held bass note whose resonant filter opens and closes every half bar", "", "Bass" },
        { "PWM bass",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.45f }, { ids::mode, 1 },
            { ids::cutoff, 700 }, { ids::resonance, 0.15f }, { ids::envAmount, 18 }, { ids::fDecay, 250 }, { ids::fSustain, 0.25f },
            { ids::attack, 1 }, { ids::sustain, 0.9f }, { ids::release, 100 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.5f }, { ids::volume, -4.1f } },
          "Synthwave", "a pulse bass whose width an LFO keeps moving, round and alive, with a sub", "", "Bass" },
        { "Sample and hold",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], 6 }, { ids::level[1], 0.5f },
            { ids::cutoff, 1500 }, { ids::resonance, 0.6f }, { ids::keyTrack, 0.5f }, { ids::attack, 5 }, { ids::sustain, 1.0f }, { ids::release, 400 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 1 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 6 }, { ids::lfoAmount[0], 0.45f },
            { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.4f }, { D::mix, 0.2f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.5f }, { ids::volume, -8.2f } },
          "Synthwave", "hold a note: a resonant filter jumps to a new place every 16th, the classic computer burble", "", "Textures & FX" },
        { "String machine",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::level[1], 0.45f }, { ids::unison, 4 }, { ids::detune, 10 },
            { ids::oscUnison[1], 4 }, { ids::oscDetune[1], 10 }, { ids::width, 1.0f },
            { ids::cutoff, 3000 }, { ids::keyTrack, 0.5f }, { ids::attack, 200 }, { ids::sustain, 1.0f }, { ids::release, 900 },
            { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 6.0f }, { ids::lfoAmount[0], 0.03f },
            { C::on, 1 }, { C::mix, 0.6f }, { R::on, 1 }, { R::mix, 0.22f }, { R::size, 0.7f }, { R::decay, 3.0f }, { ids::volume, -3.8f } },
          "Synthwave", "the 70s and 80s string ensemble: bright saws, shimmering, a thick chorus", "", "Pads" },
        { "Nostalgia lead",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.4f }, { ids::mode, 2 }, { ids::glide, 50 },
            { ids::cutoff, 4000 }, { ids::keyTrack, 0.6f }, { ids::attack, 30 }, { ids::sustain, 0.9f }, { ids::release, 400 },
            { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.0f }, { ids::lfoAmount[0], 0.05f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 3 }, { ids::lfoRate[1], 5.0f }, { ids::lfoAmount[1], 0.12f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.35f }, { D::mix, 0.2f },
            { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.7f }, { R::decay, 3.0f }, { ids::volume, 0.0f } },
          "Synthwave", "a soft, flute-like lead with vibrato and a gentle wobble, for sunset melodies", "", "Leads" },
        { "Sweeping table pad",
          { { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.4f }, { ids::level[0], 1.0f }, { ids::wave[1], 0 }, { ids::fine[1], 7 },
            { ids::level[1], 0.3f }, { ids::unison, 2 }, { ids::detune, 10 }, { ids::width, 0.9f },
            { ids::cutoff, 5000 }, { ids::keyTrack, 0.5f }, { ids::attack, 700 }, { ids::sustain, 0.9f }, { ids::release, 2500 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 0 }, { ids::lfoAmount[0], 0.8f },
            { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 4 }, { ids::lfoRate[1], 0.2f }, { ids::lfoAmount[1], 0.5f },
            { C::on, 1 }, { C::mix, 0.35f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.8f }, { R::decay, 4.5f }, { ids::volume, 3.9f } },
          "Synthwave", "a resonant sweep through the wavetable over four bars, drifting across the stereo field", "", "Pads" },
        // Darker, harder synthwave (darksynth, the top-down 80s action-game soundtrack) and the warm, nostalgic kind.
        { "Darksynth bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::fine[1], 12 }, { ids::level[1], 0.6f },
            { ids::sub, 0.3f }, { ids::drive, 0.8f }, { ids::mode, 1 }, { ids::cutoff, 500 }, { ids::resonance, 0.45f }, { ids::envAmount, 30 },
            { ids::fAttack, 1 }, { ids::fDecay, 180 }, { ids::fSustain, 0.25f }, { ids::attack, 1 }, { ids::decay, 200 }, { ids::sustain, 0.9f },
            { ids::release, 70 }, { C::on, 0 }, { ids::volume, 1.7f } },
          "Synthwave", "distorted, snarling saw bass for darksynth", "", "Bass" },
        { "Summer chorus bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::octave[1], -1 }, { ids::level[1], 0.4f },
            { ids::mode, 1 }, { ids::cutoff, 700 }, { ids::resonance, 0.15f }, { ids::envAmount, 18 }, { ids::fAttack, 1 }, { ids::fDecay, 300 },
            { ids::fSustain, 0.4f }, { ids::attack, 2 }, { ids::decay, 300 }, { ids::sustain, 0.85f }, { ids::release, 90 },
            { C::on, 1 }, { C::mix, 0.35f }, { ids::volume, -2.7f } },
          "Synthwave", "round, chorused bass for warm, nostalgic songs", "", "Bass" },
        { "Neon blood lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], -9 }, { ids::level[1], 0.6f }, { ids::unison, 4 }, { ids::oscUnison[1], 4 }, { ids::detune, 22 }, { ids::oscDetune[1], 22 },
            { ids::width, 0.8f }, { ids::drive, 0.5f }, { ids::mode, 2 }, { ids::glide, 50 }, { ids::cutoff, 3800 }, { ids::resonance, 0.25f },
            { ids::envAmount, 12 }, { ids::fDecay, 400 }, { ids::fSustain, 0.5f }, { ids::attack, 3 }, { ids::sustain, 1.0f }, { ids::release, 250 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.04f }, { C::on, 0 },
            { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.3f }, { D::mix, 0.18f },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.6f }, { R::decay, 2.0f }, { ids::volume, -0.9f } },
          "Synthwave", "an aggressive, driven supersaw for darksynth hooks", "", "Leads" },
        { "Nostalgia lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.45f }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f },
            { ids::mode, 2 }, { ids::glide, 70 }, { ids::cutoff, 2500 }, { ids::resonance, 0.1f }, { ids::attack, 15 }, { ids::sustain, 0.9f },
            { ids::release, 400 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 5.0f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.4f }, { D::mix, 0.25f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.7f }, { R::decay, 3.0f }, { ids::volume, -3 } },
          "Synthwave", "a soft, singing square melody with a wide echo, warm and wistful", "", "Leads" },
        { "Hallway stab",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.2f }, { ids::fine[1], 10 }, { ids::level[1], 0.5f }, { ids::unison, 3 }, { ids::oscUnison[1], 3 },
            { ids::detune, 18 }, { ids::oscDetune[1], 18 }, { ids::drive, 0.6f }, { ids::cutoff, 1200 }, { ids::resonance, 0.2f }, { ids::envAmount, 30 }, { ids::fAttack, 1 },
            { ids::fDecay, 250 }, { ids::fSustain, 0.1f }, { ids::attack, 1 }, { ids::decay, 350 }, { ids::sustain, 0.15f }, { ids::release, 180 },
            { C::on, 0 }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.5f }, { R::decay, 1.5f }, { ids::volume, 4.1f } },
          "Synthwave", "a hard, driven chord stab for dark, violent tracks", "", "Keys" },
        { "Golden hour keys",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 2 }, { ids::level[1], 0.25f }, { ids::cutoff, 6000 }, { ids::keyTrack, 0.6f },
            { ids::attack, 2 }, { ids::decay, 1800 }, { ids::sustain, 0.3f }, { ids::release, 800 }, { ids::velocity, 0.7f },
            { C::on, 1 }, { C::mix, 0.5f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.18f },
            { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.65f }, { R::decay, 2.5f }, { ids::volume, 1.3f } },
          "Synthwave", "bell-topped electric piano in chorus, for the sunset verse", "", "Keys" },
        { "Cruising pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::fine[1], 7 }, { ids::level[1], 0.35f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 },
            { ids::detune, 14 }, { ids::oscDetune[1], 14 }, { ids::width, 0.9f }, { ids::cutoff, 2500 }, { ids::resonance, 0.1f }, { ids::attack, 500 }, { ids::sustain, 0.9f },
            { ids::release, 1500 }, { ids::lfoTarget[0], 1 }, { ids::lfoRate[0], 0.15f }, { ids::lfoAmount[0], 0.15f },
            { C::on, 1 }, { C::mix, 0.65f }, { C::depth, 0.8f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.7f }, { R::decay, 3.5f },
            { ids::volume, -1.6f } },
          "Synthwave", "big, warm, chorused chords for the night drive", "", "Pads" },
        { "Acid panic",
          { { ids::wave[0], 0 }, { ids::level[1], 0 }, { ids::drive, 0.6f }, { ids::mode, 2 }, { ids::glide, 80 }, { ids::cutoff, 300 },
            { ids::resonance, 0.75f }, { ids::envAmount, 36 }, { ids::fAttack, 1 }, { ids::fDecay, 200 }, { ids::fSustain, 0.05f },
            { ids::attack, 1 }, { ids::decay, 250 }, { ids::sustain, 0.6f }, { ids::release, 80 }, { C::on, 0 },
            { D::on, 1 }, { D::sync, 1 }, { D::division, 4 }, { D::feedback, 0.3f }, { D::mix, 0.15f }, { ids::volume, 1.8f } },
          "Synthwave", "a squelching, resonant acid line for frantic 16ths", "", "Plucks & arps" },
        { "VHS terror",
          { { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.3f }, { ids::wave[1], 0 }, { ids::fine[1], -20 }, { ids::level[1], 0.5f },
            { ids::noise, 0.08f }, { ids::cutoff, 900 }, { ids::resonance, 0.4f }, { ids::attack, 800 }, { ids::sustain, 0.9f }, { ids::release, 2500 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { ids::lfoTarget[1], 1 }, { ids::lfoSync[1], 1 }, { ids::lfoDivision[1], 2 }, { ids::lfoAmount[1], 0.3f },
            { C::on, 0 }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 5.0f }, { ids::volume, 0.3f } },
          "Synthwave", "a warped, detuned horror drone, worn tape in a dark room", "", "Textures & FX" },

        { "Ambient pad",
          { { ids::wave[0], 4 }, { ids::table[0], 0 }, { ids::shape[0], 0.35f }, { ids::level[0], 0.7f },
            { ids::wave[1], 4 }, { ids::table[1], 1 }, { ids::shape[1], 0.5f }, { ids::fine[1], -10 }, { ids::level[1], 0.5f },
            { ids::unison, 3 }, { ids::oscUnison[1], 3 }, { ids::detune, 18 }, { ids::oscDetune[1], 18 }, { ids::width, 0.9f },
            { ids::cutoff, 2500 }, { ids::resonance, 0.1f }, { ids::envAmount, 6 }, { ids::fAttack, 1500 }, { ids::fDecay, 3000 }, { ids::fSustain, 0.6f },
            { ids::fRelease, 3000 }, { ids::attack, 1200 }, { ids::decay, 2000 }, { ids::sustain, 0.85f }, { ids::release, 3500 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.15f }, { ids::lfoAmount[0], 0.5f },
            { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.08f }, { ids::lfoAmount[1], 0.2f },
            { C::on, 1 }, { C::mix, 0.5f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.45f }, { D::mix, 0.2f },
            { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6.0f }, { ids::volume, -1.9f } },
          "Ambient", "slow, moving wavetables in a big room", "", "Pads" },
        { "Glass drift",
          { { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.6f }, { ids::level[0], 1.0f }, { ids::wave[1], 3 }, { ids::octave[1], 1 },
            { ids::fine[1], 4 }, { ids::level[1], 0.6f }, { ids::cutoff, 7000 }, { ids::keyTrack, 0.8f }, { ids::attack, 4 }, { ids::decay, 1800 },
            { ids::sustain, 0.25f }, { ids::release, 2500 }, { ids::velocity, 0.7f }, { ids::volume, 3 },
            { ids::lfoTarget[0], 2 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 2 }, { ids::lfoAmount[0], 0.4f },
            { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.5f }, { D::mix, 0.3f },
            { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.75f }, { R::decay, 4.5f } },
          "Ambient", "bell-like plucks that echo away", "", "Plucks & arps" },

        { "Warm pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 6 }, { ids::unison, 3 }, { ids::oscUnison[1], 3 }, { ids::detune, 14 }, { ids::oscDetune[1], 14 }, { ids::width, 0.9f },
            { ids::cutoff, 1400 }, { ids::resonance, 0.1f }, { ids::keyTrack, 0.4f },
            { ids::attack, 900 }, { ids::decay, 2000 }, { ids::sustain, 0.9f }, { ids::release, 3000 },
            { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.1f }, { ids::lfoAmount[1], 0.15f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.8f }, { R::decay, 5.0f }, { ids::volume, -3.9f } },
          "Ambient", "soft, wide saws: the bed under everything", "", "Pads" },
        { "Dark drone",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 1 }, { ids::shape[1], 0.4f }, { ids::octave[1], -1 }, { ids::fine[1], -5 },
            { ids::sub, 0.3f }, { ids::cutoff, 600 }, { ids::resonance, 0.25f }, { ids::keyTrack, 0.2f },
            { ids::attack, 2500 }, { ids::sustain, 1.0f }, { ids::release, 5000 },
            { ids::lfoShape[1], 1 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.05f }, { ids::lfoAmount[1], 0.35f },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.12f }, { ids::lfoAmount[0], 0.4f },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.9f }, { R::decay, 8.0f }, { ids::volume, -5.7f } },
          "Ambient", "low, slowly breathing drone, hold one note", "", "Textures & FX" },
        { "Shimmer swell",
          { { ids::wave[0], 0 }, { ids::octave[0], 1 }, { ids::wave[1], 3 }, { ids::octave[1], 2 }, { ids::level[1], 0.3f },
            { ids::unison, 3 }, { ids::oscUnison[1], 3 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 }, { ids::width, 1.0f },
            { ids::filterType, 1 }, { ids::cutoff, 400 }, { ids::attack, 2000 }, { ids::sustain, 0.8f }, { ids::release, 4000 },
            { C::on, 1 }, { C::mix, 0.5f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.55f }, { D::mix, 0.3f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.5f }, { R::size, 0.95f }, { R::decay, 9.0f }, { ids::volume, 0 } },
          "Ambient", "bright, airy swells an octave up, endless tail", "", "Pads" },
        { "Breathing choir",
          { { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.3f }, { ids::wave[1], 4 }, { ids::table[1], 1 }, { ids::shape[1], 0.6f },
            { ids::fine[1], 8 }, { ids::level[1], 0.5f }, { ids::noise, 0.08f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 },
            { ids::cutoff, 3000 }, { ids::attack, 700 }, { ids::sustain, 0.9f }, { ids::release, 2500 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.2f }, { ids::lfoAmount[0], 0.35f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6.0f }, { ids::volume, 0.6f } },
          "Ambient", "vowel wavetables that sing oo-ah, with breath", "", "Pads" },
        { "Slow strings",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::fine[1], 5 }, { ids::level[1], 0.35f },
            { ids::unison, 3 }, { ids::oscUnison[1], 3 }, { ids::detune, 16 }, { ids::oscDetune[1], 16 }, { ids::cutoff, 2600 }, { ids::keyTrack, 0.6f },
            { ids::attack, 600 }, { ids::sustain, 0.9f }, { ids::release, 1800 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 4.5f }, { ids::lfoAmount[0], 0.03f },
            { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.75f }, { R::decay, 4.0f }, { ids::volume, -2.8f } },
          "Ambient", "string-machine ensemble, soft attack", "", "Pads" },
        { "Sine bells",
          { { ids::wave[0], 3 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::semi[1], 7 }, { ids::level[1], 0.3f },
            { ids::attack, 2 }, { ids::decay, 2500 }, { ids::sustain, 0.0f }, { ids::release, 2500 }, { ids::velocity, 0.7f },
            { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 5 }, { D::feedback, 0.5f }, { D::mix, 0.3f },
            { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6.0f }, { ids::volume, -1 } },
          "Ambient", "pure bells with a fifth on top, echoing away", "", "Keys" },
        { "Frozen air",
          { { ids::level[0], 0.7f }, { ids::wave[0], 3 }, { ids::level[1], 0 }, { ids::noise, 1.0f },
            { ids::cutoff, 1200 }, { ids::resonance, 0.6f }, { ids::keyTrack, 1.0f },
            { ids::attack, 1500 }, { ids::sustain, 1.0f }, { ids::release, 4000 },
            { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.07f }, { ids::lfoAmount[1], 0.3f },
            { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.5f }, { R::size, 0.95f }, { R::decay, 9.0f }, { ids::volume, -6.1f } },
          "Ambient", "wind: filtered noise over a soft sine, slowly moving", "", "Textures & FX" },
        { "Organ haze",
          { { ids::wave[0], 4 }, { ids::table[0], 3 }, { ids::shape[0], 0.5f }, { ids::wave[1], 4 }, { ids::table[1], 3 }, { ids::shape[1], 0.3f },
            { ids::octave[1], -1 }, { ids::level[1], 0.4f }, { ids::cutoff, 2000 },
            { ids::attack, 500 }, { ids::sustain, 1.0f }, { ids::release, 2500 },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 0.3f }, { ids::lfoAmount[0], 0.15f },
            { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.9f }, { R::decay, 7.0f }, { ids::volume, -1.2f } },
          "Ambient", "a distant church organ in fog", "", "Keys" },
        { "Soft echo pluck",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f },
            { ids::cutoff, 1500 }, { ids::envAmount, 24 }, { ids::fDecay, 300 }, { ids::fSustain, 0.0f },
            { ids::attack, 2 }, { ids::decay, 900 }, { ids::sustain, 0.0f }, { ids::release, 900 }, { ids::velocity, 0.6f },
            { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.6f }, { D::mix, 0.35f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.8f }, { R::decay, 5.0f }, { ids::volume, 5.6f } },
          "Ambient", "gentle pluck that turns into a cloud of echoes", "", "Plucks & arps" },
        { "Sub drone",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::wave[1], 2 }, { ids::fine[1], 3 }, { ids::level[1], 0.3f }, { ids::sub, 0.4f },
            { ids::cutoff, 800 }, { ids::attack, 1500 }, { ids::sustain, 1.0f }, { ids::release, 4000 },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 0.1f }, { ids::lfoAmount[0], 0.2f },
            { C::on, 0 }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.8f }, { R::decay, 5.0f }, { ids::volume, -6.7f } },
          "Ambient", "deep sine foundation that swells and fades", "", "Bass" },
        { "Evolving glass",
          { { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.2f }, { ids::wave[1], 4 }, { ids::table[1], 0 }, { ids::shape[1], 0.5f },
            { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 8 }, { ids::oscDetune[1], 8 }, { ids::cutoff, 6000 },
            { ids::attack, 800 }, { ids::sustain, 0.85f }, { ids::release, 3000 },
            { ids::lfoShape[0], 1 }, { ids::lfoTarget[0], 2 }, { ids::lfoSync[0], 1 }, { ids::lfoDivision[0], 1 }, { ids::lfoAmount[0], 0.6f },
            { ids::lfoTarget[1], 4 }, { ids::lfoRate[1], 0.15f }, { ids::lfoAmount[1], 0.4f },
            { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.4f }, { D::mix, 0.2f },
            { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6.0f }, { ids::volume, 4.2f } },
          "Ambient", "a sweeping wavetable that moves with the tempo and drifts across", "", "Pads" },
        { "Bright pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::fine[1], 5 }, { ids::level[1], 0.4f }, { ids::unison, 3 }, { ids::oscUnison[1], 3 },
            { ids::detune, 12 }, { ids::oscDetune[1], 12 }, { ids::width, 0.9f }, { ids::cutoff, 5000 }, { ids::keyTrack, 0.5f }, { ids::attack, 1000 }, { ids::decay, 2000 },
            { ids::sustain, 0.9f }, { ids::release, 3500 }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f },
            { R::decay, 6 }, { ids::volume, -3.2f } },
          "Ambient", "open saws with an octave of air, for major chords", "", "Pads" },
        { "Dark pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 1 }, { ids::shape[1], 0.3f }, { ids::fine[1], -6 }, { ids::level[1], 0.5f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 },
            { ids::detune, 10 }, { ids::oscDetune[1], 10 }, { ids::width, 0.8f }, { ids::cutoff, 650 }, { ids::resonance, 0.15f }, { ids::keyTrack, 0.3f },
            { ids::attack, 1500 }, { ids::decay, 2000 }, { ids::sustain, 0.9f }, { ids::release, 4000 }, { ids::lfoTarget[1], 1 },
            { ids::lfoRate[1], 0.07f }, { ids::lfoAmount[1], 0.15f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.45f },
            { R::size, 0.9f }, { R::decay, 7 }, { ids::volume, -8.1f } },
          "Ambient", "low, closed saw and pulse, a slow dark bed", "", "Pads" },
        { "Tide pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 7 }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 14 }, { ids::oscDetune[1], 14 }, { ids::width, 0.9f },
            { ids::cutoff, 1200 }, { ids::resonance, 0.2f }, { ids::keyTrack, 0.4f }, { ids::attack, 1200 }, { ids::sustain, 0.9f },
            { ids::release, 3500 }, { ids::lfoShape[1], 0 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.06f }, { ids::lfoAmount[1], 0.4f },
            { ids::lfoTarget[0], 4 }, { ids::lfoRate[0], 0.1f }, { ids::lfoAmount[0], 0.4f }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 },
            { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, -0.6f } },
          "Ambient", "a pad whose brightness comes and goes like waves", "", "Pads" },
        { "Halo choir",
          { { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.6f }, { ids::octave[0], 1 }, { ids::wave[1], 4 }, { ids::table[1], 1 },
            { ids::shape[1], 0.3f }, { ids::fine[1], -8 }, { ids::level[1], 0.5f }, { ids::noise, 0.06f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 },
            { ids::cutoff, 4000 }, { ids::attack, 1200 }, { ids::sustain, 0.9f }, { ids::release, 4000 }, { ids::lfoShape[0], 1 },
            { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.12f }, { ids::lfoAmount[0], 0.4f }, { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 },
            { R::mix, 0.5f }, { R::size, 0.9f }, { R::decay, 8 }, { ids::volume, 0.8f } },
          "Ambient", "high vowel voices with breath, an octave up", "", "Pads" },
        { "Distant strings",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::fine[1], 6 }, { ids::level[1], 0.3f }, { ids::unison, 3 }, { ids::oscUnison[1], 3 },
            { ids::detune, 18 }, { ids::oscDetune[1], 18 }, { ids::width, 1 }, { ids::cutoff, 1800 }, { ids::keyTrack, 0.5f }, { ids::attack, 900 }, { ids::sustain, 0.9f },
            { ids::release, 3000 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 4.5f }, { ids::lfoAmount[0], 0.03f }, { C::on, 1 },
            { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.5f }, { R::size, 0.9f }, { R::decay, 7 }, { R::predelay, 60 }, { ids::volume, -2.1f } },
          "Ambient", "a string section far away in a hall", "", "Pads" },
        { "Cloud pad",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::fine[1], 4 }, { ids::level[1], 0.5f }, { ids::unison, 4 }, { ids::oscUnison[1], 4 },
            { ids::detune, 20 }, { ids::oscDetune[1], 20 }, { ids::width, 1 }, { ids::cutoff, 3000 }, { ids::attack, 1800 }, { ids::sustain, 1 }, { ids::release, 5000 },
            { ids::lfoTarget[0], 4 }, { ids::lfoRate[0], 0.08f }, { ids::lfoAmount[0], 0.5f }, { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 },
            { R::mix, 0.55f }, { R::size, 0.95f }, { R::decay, 9 }, { ids::volume, -1.4f } },
          "Ambient", "soft triangles in a huge room, no edges at all", "", "Pads" },
        { "Glass piano",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.4f }, { ids::cutoff, 5000 }, { ids::keyTrack, 0.7f },
            { ids::envAmount, 8 }, { ids::fDecay, 500 }, { ids::fSustain, 0.2f }, { ids::attack, 2 }, { ids::decay, 2500 }, { ids::sustain, 0.15f },
            { ids::release, 2500 }, { ids::velocity, 0.7f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 },
            { D::feedback, 0.35f }, { D::mix, 0.18f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 5 }, { ids::volume, 0.4f } },
          "Ambient", "clear piano-like notes that ring into the room", "", "Keys" },
        { "Soft mallets",
          { { ids::wave[0], 3 }, { ids::wave[1], 3 }, { ids::octave[1], 2 }, { ids::level[1], 0.15f }, { ids::cutoff, 4000 }, { ids::attack, 1 },
            { ids::decay, 700 }, { ids::sustain, 0 }, { ids::release, 800 }, { ids::velocity, 0.7f }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.35f },
            { R::size, 0.75f }, { R::decay, 4 }, { ids::volume, 2.7f } },
          "Ambient", "round marimba-like mallets, wooden and warm", "", "Keys" },
        { "Celesta haze",
          { { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::wave[1], 2 }, { ids::octave[1], 2 }, { ids::level[1], 0.3f }, { ids::cutoff, 8000 },
            { ids::attack, 1 }, { ids::decay, 1500 }, { ids::sustain, 0 }, { ids::release, 1800 }, { ids::velocity, 0.6f }, { C::on, 0 },
            { D::on, 1 }, { D::sync, 1 }, { D::division, 5 }, { D::feedback, 0.45f }, { D::mix, 0.25f }, { R::on, 1 }, { R::mix, 0.45f },
            { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, -0.2f } },
          "Ambient", "a little celesta, sparkling in the distance", "", "Keys" },
        { "Felt keys",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::level[1], 0.15f }, { ids::cutoff, 1300 }, { ids::keyTrack, 0.6f },
            { ids::envAmount, 12 }, { ids::fDecay, 400 }, { ids::fSustain, 0.2f }, { ids::attack, 3 }, { ids::decay, 2200 }, { ids::sustain, 0.25f },
            { ids::release, 1200 }, { ids::velocity, 0.6f }, { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.7f },
            { R::decay, 4 }, { ids::volume, 0.7f } },
          "Ambient", "muted, felted piano for quiet chords", "", "Keys" },
        { "Chapel organ",
          { { ids::wave[0], 4 }, { ids::table[0], 3 }, { ids::shape[0], 0.7f }, { ids::wave[1], 4 }, { ids::table[1], 3 }, { ids::shape[1], 0.4f },
            { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 3500 }, { ids::attack, 150 }, { ids::sustain, 1 }, { ids::release, 2500 },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 0.4f }, { ids::lfoAmount[0], 0.08f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 },
            { R::mix, 0.5f }, { R::size, 0.95f }, { R::decay, 8 }, { ids::volume, -1.9f } },
          "Ambient", "a soft organ in a stone church", "", "Keys" },
        { "Crystal bells",
          { { ids::level[0], 1 }, { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.8f }, { ids::wave[1], 3 }, { ids::octave[1], 2 },
            { ids::level[1], 0.6f }, { ids::cutoff, 9000 }, { ids::keyTrack, 0.8f }, { ids::attack, 1 }, { ids::decay, 3000 }, { ids::sustain, 0 },
            { ids::release, 3000 }, { ids::velocity, 0.3f }, { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 },
            { D::feedback, 0.5f }, { D::mix, 0.25f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.9f }, { R::decay, 7 },
            { ids::volume, 2.7f } },
          "Ambient", "bright glassy bells with a long shimmer", "", "Keys" },
        { "Misty EP",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 3000 }, { ids::envAmount, 10 },
            { ids::fDecay, 600 }, { ids::fSustain, 0.2f }, { ids::attack, 2 }, { ids::decay, 2500 }, { ids::sustain, 0.35f }, { ids::release, 1500 },
            { ids::velocity, 0.6f }, { ids::lfoTarget[0], 4 }, { ids::lfoRate[0], 0.3f }, { ids::lfoAmount[0], 0.5f }, { C::on, 1 },
            { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.8f }, { R::decay, 5 }, { ids::volume, 0 } },
          "Ambient", "electric-piano chords that pan slowly in the haze", "", "Keys" },
        { "Starlight arp",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 5000 },
            { ids::attack, 5 }, { ids::decay, 900 }, { ids::sustain, 0.2f }, { ids::release, 900 },
            { ids::arpOn, 1 }, { ids::arpMode, 3 }, { ids::arpDivision, 1 }, { ids::arpOctaves, 3 }, { ids::arpGate, 0.8f },
            { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.5f }, { D::mix, 0.3f },
            { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, 3.3f } },
          "Ambient", "hold a chord: soft bell notes in random order over three octaves, in echoes", "", "Plucks & arps" },
        { "Kalimba drift",
          { { ids::wave[0], 3 }, { ids::wave[1], 1 }, { ids::shape[1], 0.5f }, { ids::octave[1], 2 }, { ids::level[1], 0.08f },
            { ids::cutoff, 5000 }, { ids::attack, 1 }, { ids::decay, 600 }, { ids::sustain, 0 }, { ids::release, 700 }, { ids::velocity, 0.7f },
            { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 }, { D::feedback, 0.5f }, { D::mix, 0.3f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.8f }, { R::decay, 5 }, { ids::volume, 3.9f } },
          "Ambient", "thumb-piano plinks that echo away", "", "Keys" },
        { "Flute air",
          { { ids::wave[0], 3 }, { ids::level[1], 0 }, { ids::noise, 0.1f }, { ids::cutoff, 4000 }, { ids::keyTrack, 0.7f }, { ids::mode, 2 },
            { ids::glide, 120 }, { ids::attack, 80 }, { ids::sustain, 0.9f }, { ids::release, 600 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5 }, { ids::lfoAmount[0], 0.04f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 },
            { D::feedback, 0.35f }, { D::mix, 0.2f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 5 }, { ids::volume, -3.1f } },
          "Ambient", "a breathy flute with a slow vibrato", "", "Leads" },
        { "Whistle lead",
          { { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.2f }, { ids::cutoff, 6000 },
            { ids::mode, 2 }, { ids::glide, 150 }, { ids::attack, 40 }, { ids::sustain, 1 }, { ids::release, 500 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5.5f }, { ids::lfoAmount[0], 0.05f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 },
            { D::feedback, 0.4f }, { D::mix, 0.25f }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.8f }, { R::decay, 5 }, { ids::volume, -6 } },
          "Ambient", "a pure, high whistle for a simple tune", "", "Leads" },
        { "Soft saw lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 8 }, { ids::level[1], 0.5f }, { ids::cutoff, 1800 }, { ids::keyTrack, 0.6f },
            { ids::mode, 2 }, { ids::glide, 100 }, { ids::attack, 30 }, { ids::sustain, 0.9f }, { ids::release, 700 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5 }, { ids::lfoAmount[0], 0.04f }, { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 },
            { D::feedback, 0.4f }, { D::mix, 0.22f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 5 }, { ids::volume, -0.7f } },
          "Ambient", "a mellow saw melody, filtered and wide", "", "Leads" },
        { "Glide sine",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::level[1], 0.2f }, { ids::cutoff, 5000 }, { ids::mode, 2 }, { ids::glide, 350 },
            { ids::attack, 60 }, { ids::sustain, 1 }, { ids::release, 800 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 4 },
            { ids::lfoAmount[0], 0.03f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.45f }, { D::mix, 0.25f },
            { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.9f }, { R::decay, 7 }, { ids::volume, -2.6f } },
          "Ambient", "a sine that slides slowly between notes", "", "Leads" },
        { "Vowel lead",
          { { ids::level[0], 1 }, { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.4f }, { ids::level[1], 0 }, { ids::cutoff, 3500 },
            { ids::mode, 2 }, { ids::glide, 120 }, { ids::attack, 50 }, { ids::sustain, 0.9f }, { ids::release, 700 }, { ids::lfoShape[0], 1 },
            { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.3f }, { ids::lfoAmount[0], 0.5f }, { ids::lfoTarget[1], 0 }, { ids::lfoRate[1], 5 },
            { ids::lfoAmount[1], 0.04f }, { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.35f },
            { D::mix, 0.2f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, 4.2f } },
          "Ambient", "a singing lead whose vowel slowly changes", "", "Leads" },
        { "Echo lead",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 4000 }, { ids::mode, 2 },
            { ids::glide, 80 }, { ids::attack, 20 }, { ids::sustain, 0.9f }, { ids::release, 600 }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 1 }, { D::feedback, 0.6f }, { D::mix, 0.35f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.85f },
            { R::decay, 6 }, { ids::volume, 1 } },
          "Ambient", "soft triangle melody in a ping-pong echo cloud", "", "Leads" },
        { "Bowed lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 5 }, { ids::level[1], 0.4f }, { ids::cutoff, 2200 }, { ids::keyTrack, 0.6f },
            { ids::mode, 2 }, { ids::glide, 150 }, { ids::attack, 300 }, { ids::sustain, 1 }, { ids::release, 900 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 5 }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.45f },
            { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, -1.5f } },
          "Ambient", "a slow, bowed string voice for long notes", "", "Leads" },
        { "Glass lead",
          { { ids::wave[0], 4 }, { ids::table[0], 2 }, { ids::shape[0], 0.6f }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f },
            { ids::cutoff, 7000 }, { ids::mode, 2 }, { ids::glide, 250 }, { ids::attack, 20 }, { ids::sustain, 0.9f }, { ids::release, 700 },
            { ids::lfoTarget[0], 2 }, { ids::lfoRate[0], 0.4f }, { ids::lfoAmount[0], 0.3f }, { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 },
            { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.4f }, { D::mix, 0.22f }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.85f },
            { R::decay, 6 }, { ids::volume, 3 } },
          "Ambient", "a bright glassy lead with a long glide", "", "Leads" },
        { "Rain pluck",
          { { ids::level[0], 1 }, { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.4f }, { ids::cutoff, 3000 },
            { ids::envAmount, 18 }, { ids::fDecay, 200 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 600 }, { ids::sustain, 0 },
            { ids::release, 500 }, { ids::velocity, 0.6f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 1 },
            { D::feedback, 0.55f }, { D::mix, 0.35f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6 },
            { ids::volume, 4.7f } },
          "Ambient", "short drops for slow arpeggios, echoing", "", "Plucks & arps" },
        { "Harp drift",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::level[1], 0.15f }, { ids::cutoff, 2500 }, { ids::keyTrack, 0.6f },
            { ids::envAmount, 20 }, { ids::fDecay, 300 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 1500 }, { ids::sustain, 0 },
            { ids::release, 1500 }, { ids::velocity, 0.6f }, { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.85f },
            { R::decay, 6 }, { ids::volume, 3.8f } },
          "Ambient", "a soft harp, notes left to ring", "", "Plucks & arps" },
        { "Crystal arp",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.6f }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 1500 },
            { ids::resonance, 0.2f }, { ids::envAmount, 30 }, { ids::fDecay, 180 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 300 },
            { ids::sustain, 0 }, { ids::release, 400 }, { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 },
            { D::feedback, 0.45f }, { D::mix, 0.3f }, { D::pingPong, 1 }, { R::on, 1 }, { R::mix, 0.35f }, { R::size, 0.8f }, { R::decay, 5 },
            { ids::volume, 1.6f } },
          "Ambient", "thin, bright pulse for quick arpeggios", "", "Plucks & arps" },
        { "Droplets",
          { { ids::level[0], 1 }, { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::wave[1], 3 }, { ids::octave[1], 2 }, { ids::level[1], 0.3f },
            { ids::cutoff, 8000 }, { ids::attack, 1 }, { ids::decay, 400 }, { ids::sustain, 0 }, { ids::release, 300 }, { ids::velocity, 0.6f },
            { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 4 }, { D::feedback, 0.5f }, { D::mix, 0.35f }, { D::pingPong, 1 },
            { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, 2.7f } },
          "Ambient", "tiny high plinks bouncing left and right", "", "Plucks & arps" },
        { "Soft arp",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::level[1], 0.2f }, { ids::cutoff, 1800 }, { ids::envAmount, 20 }, { ids::fDecay, 250 },
            { ids::fSustain, 0 }, { ids::attack, 2 }, { ids::decay, 800 }, { ids::sustain, 0.1f }, { ids::release, 500 }, { C::on, 1 },
            { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.4f }, { D::mix, 0.25f }, { R::on, 1 },
            { R::mix, 0.4f }, { R::size, 0.8f }, { R::decay, 5 }, { ids::volume, 4.8f } },
          "Ambient", "a warm, gentle pluck for steady arps", "", "Plucks & arps" },
        { "Koto echo",
          { { ids::wave[0], 0 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 800 }, { ids::resonance, 0.3f },
            { ids::envAmount, 30 }, { ids::fDecay, 200 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 800 }, { ids::sustain, 0 },
            { ids::release, 800 }, { ids::velocity, 0.6f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 5 }, { D::feedback, 0.5f },
            { D::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.4f }, { R::size, 0.85f }, { R::decay, 6 }, { ids::volume, 5.3f } },
          "Ambient", "a plucked string with a twang, in a long echo", "", "Plucks & arps" },
        { "Deep sine bass",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.4f }, { ids::mode, 1 }, { ids::cutoff, 600 },
            { ids::attack, 10 }, { ids::decay, 500 }, { ids::sustain, 0.9f }, { ids::release, 400 }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.1f },
            { R::size, 0.6f }, { R::decay, 2 }, { ids::volume, -1.7f } },
          "Ambient", "pure sine low end, under pads", "", "Bass" },
        { "Soft round bass",
          { { ids::wave[0], 2 }, { ids::octave[0], -1 }, { ids::wave[1], 3 }, { ids::octave[1], -1 }, { ids::level[1], 0.4f }, { ids::mode, 1 },
            { ids::cutoff, 600 }, { ids::attack, 8 }, { ids::decay, 600 }, { ids::sustain, 0.8f }, { ids::release, 400 }, { C::on, 0 }, { R::on, 1 },
            { R::mix, 0.12f }, { R::size, 0.6f }, { R::decay, 2 }, { ids::volume, -1.8f } },
          "Ambient", "a round triangle bass, soft at the edges", "", "Bass" },
        { "Warm drone bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::fine[1], 6 }, { ids::level[1], 0.5f },
            { ids::sub, 0.3f }, { ids::cutoff, 300 }, { ids::resonance, 0.15f }, { ids::keyTrack, 0.3f }, { ids::attack, 400 }, { ids::sustain, 1 },
            { ids::release, 1500 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.1f }, { ids::lfoAmount[1], 0.1f }, { C::on, 0 }, { R::on, 1 },
            { R::mix, 0.2f }, { R::size, 0.8f }, { R::decay, 4 }, { ids::volume, -6.2f } },
          "Ambient", "a held, dark saw bass that swells in", "", "Bass" },
        { "Pluck bass",
          { { ids::wave[0], 2 }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::level[1], 0.2f }, { ids::sub, 0.3f },
            { ids::mode, 1 }, { ids::cutoff, 300 }, { ids::envAmount, 20 }, { ids::fDecay, 250 }, { ids::fSustain, 0.1f }, { ids::attack, 1 },
            { ids::decay, 1200 }, { ids::sustain, 0.2f }, { ids::release, 500 }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.7f },
            { R::decay, 3 }, { ids::volume, 5.2f } },
          "Ambient", "a plucked bass that fades, for sparse notes", "", "Bass" },
        { "Swell bass",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::wave[1], 2 }, { ids::octave[1], -1 }, { ids::level[1], 0.3f }, { ids::sub, 0.3f },
            { ids::mode, 1 }, { ids::cutoff, 800 }, { ids::attack, 800 }, { ids::sustain, 1 }, { ids::release, 1500 }, { C::on, 0 }, { R::on, 1 },
            { R::mix, 0.15f }, { R::size, 0.7f }, { R::decay, 3 }, { ids::volume, -3.7f } },
          "Ambient", "a sine bass that slowly fades in under the chord", "", "Bass" },
        { "Felt bass",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.4f }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.3f }, { ids::mode, 1 },
            { ids::cutoff, 380 }, { ids::keyTrack, 0.3f }, { ids::attack, 5 }, { ids::decay, 700 }, { ids::sustain, 0.6f }, { ids::release, 300 },
            { ids::velocity, 0.4f }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.1f }, { R::size, 0.6f }, { R::decay, 2 }, { ids::volume, -1.5f } },
          "Ambient", "muffled square bass, soft and woody", "", "Bass" },
        { "Ocean wash",
          { { ids::wave[0], 3 }, { ids::level[0], 0 }, { ids::level[1], 0 }, { ids::noise, 1 }, { ids::cutoff, 3000 }, { ids::resonance, 0.2f },
            { ids::keyTrack, 0 }, { ids::attack, 1500 }, { ids::sustain, 1 }, { ids::release, 4000 }, { ids::lfoShape[0], 0 },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 0.08f }, { ids::lfoAmount[0], 0.4f }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.08f },
            { ids::lfoAmount[1], 0.3f }, { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.5f }, { R::size, 0.95f }, { R::decay, 9 },
            { ids::volume, 6 } },
          "Ambient", "filtered noise that rolls in and out like waves", "", "Textures & FX" },
        { "Rising air",
          { { ids::wave[0], 0 }, { ids::level[0], 0.5f }, { ids::level[1], 0 }, { ids::noise, 1 }, { ids::cutoff, 200 }, { ids::keyTrack, 0 },
            { ids::envAmount, 48 }, { ids::fAttack, 4000 }, { ids::fDecay, 4000 }, { ids::fSustain, 1 }, { ids::attack, 2500 }, { ids::sustain, 1 },
            { ids::release, 2500 }, { C::on, 1 }, { C::mix, 0.4f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.4f },
            { D::mix, 0.2f }, { R::on, 1 }, { R::mix, 0.45f }, { R::size, 0.9f }, { R::decay, 7 }, { ids::volume, 2.3f } },
          "Ambient", "a noise swell that opens over four seconds, for transitions", "", "Textures & FX" },
        { "Space hum",
          { { ids::wave[0], 0 }, { ids::octave[0], -2 }, { ids::wave[1], 1 }, { ids::octave[1], -1 }, { ids::level[1], 0.4f }, { ids::noise, 0.2f },
            { ids::filterType, 2 }, { ids::cutoff, 500 }, { ids::resonance, 0.4f }, { ids::keyTrack, 0.2f }, { ids::attack, 2000 },
            { ids::sustain, 1 }, { ids::release, 4000 }, { ids::lfoShape[1], 1 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.05f },
            { ids::lfoAmount[1], 0.4f }, { C::on, 1 }, { C::mix, 0.5f }, { R::on, 1 }, { R::mix, 0.5f }, { R::size, 0.95f }, { R::decay, 9 },
            { ids::volume, 2.3f } },
          "Ambient", "a low, moving band of hum and hiss", "", "Textures & FX" },

        { "Dusty keys",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::noise, 0.04f },
            { ids::cutoff, 2200 }, { ids::keyTrack, 0.5f }, { ids::attack, 3 }, { ids::decay, 1400 }, { ids::sustain, 0.35f }, { ids::release, 500 },
            { ids::velocity, 0.7f }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.6f }, { ids::lfoAmount[0], 0.04f },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, 0 } },
          "Lo-fi", "soft keys with tape wow, for chords", "", "Keys" },
        { "Tremolo piano",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.35f },
            { ids::cutoff, 2800 }, { ids::envAmount, 10 }, { ids::fDecay, 400 }, { ids::fSustain, 0.2f },
            { ids::attack, 2 }, { ids::decay, 1800 }, { ids::sustain, 0.3f }, { ids::release, 500 }, { ids::velocity, 0.7f },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 4.0f }, { ids::lfoAmount[0], 0.25f },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.45f }, { R::decay, 1.8f }, { ids::volume, -1.2f } },
          "Lo-fi", "electric-piano-ish with a tremolo", "", "Keys" },
        { "Wobbly pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 2 }, { ids::fine[1], 5 }, { ids::level[1], 0.5f }, { ids::noise, 0.05f },
            { ids::cutoff, 1200 }, { ids::attack, 500 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 1.2f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, -4.7f } },
          "Lo-fi", "a warm pad off a worn tape: it drifts", "", "Pads" },
        { "Cassette lead",
          { { ids::wave[0], 2 }, { ids::shape[0], 0.3f }, { ids::level[1], 0 }, { ids::mode, 2 }, { ids::glide, 120 },
            { ids::cutoff, 2000 }, { ids::attack, 15 }, { ids::sustain, 0.9f }, { ids::release, 300 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.7f }, { ids::lfoAmount[0], 0.06f },
            { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.2f }, { D::tone, 2000 },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.5f }, { R::decay, 2.0f }, { ids::volume, 0.4f } },
          "Lo-fi", "a mellow, sliding melody voice, slightly out of tune", "", "Leads" },
        { "Muffled chords",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::wave[1], 0 }, { ids::fine[1], 7 }, { ids::level[1], 0.4f },
            { ids::cutoff, 900 }, { ids::resonance, 0.1f }, { ids::keyTrack, 0.3f },
            { ids::attack, 10 }, { ids::decay, 800 }, { ids::sustain, 0.5f }, { ids::release, 400 },
            { C::on, 1 }, { C::mix, 0.35f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, -4.5f } },
          "Lo-fi", "chords through the wall from the next room", "", "Keys" },
        { "Soft bass",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::wave[1], 2 }, { ids::octave[1], -1 }, { ids::level[1], 0.4f }, { ids::mode, 1 },
            { ids::cutoff, 700 }, { ids::attack, 4 }, { ids::decay, 500 }, { ids::sustain, 0.7f }, { ids::release, 120 }, { ids::velocity, 0.4f },
            { C::on, 0 }, { ids::volume, -1.9f } },
          "Lo-fi", "round, thumby bass that stays out of the way", "", "Bass" },
        { "Bedroom pluck",
          { { ids::wave[0], 2 }, { ids::wave[1], 1 }, { ids::shape[1], 0.4f }, { ids::level[1], 0.25f },
            { ids::cutoff, 700 }, { ids::envAmount, 24 }, { ids::fDecay, 250 }, { ids::fSustain, 0.0f },
            { ids::attack, 1 }, { ids::decay, 600 }, { ids::sustain, 0.0f }, { ids::release, 350 }, { ids::velocity, 0.6f },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.5f }, { ids::lfoAmount[0], 0.03f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.3f }, { D::mix, 0.2f }, { D::tone, 2500 },
            { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.4f }, { ids::volume, 6 } },
          "Lo-fi", "small plucked melody, a bit wonky", "", "Plucks & arps" },
        { "Warped organ",
          { { ids::wave[0], 4 }, { ids::table[0], 3 }, { ids::shape[0], 0.6f }, { ids::level[1], 0 }, { ids::cutoff, 2500 },
            { ids::attack, 15 }, { ids::sustain, 1.0f }, { ids::release, 200 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { ids::lfoTarget[1], 3 }, { ids::lfoRate[1], 6.0f }, { ids::lfoAmount[1], 0.12f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.45f }, { ids::volume, -0.5f } },
          "Lo-fi", "a cheap organ on a warped record", "", "Keys" },
        { "Vinyl choir",
          { { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.2f }, { ids::wave[1], 4 }, { ids::table[1], 1 }, { ids::shape[1], 0.5f },
            { ids::fine[1], 6 }, { ids::level[1], 0.5f }, { ids::noise, 0.1f }, { ids::cutoff, 1600 },
            { ids::attack, 400 }, { ids::sustain, 0.9f }, { ids::release, 1500 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.9f }, { ids::lfoAmount[0], 0.04f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.6f }, { R::decay, 3.0f }, { ids::volume, 1.5f } },
          "Lo-fi", "a sampled choir from an old record", "", "Pads" },
        { "Toy box",
          { { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::wave[1], 1 }, { ids::shape[1], 0.5f }, { ids::octave[1], 2 }, { ids::level[1], 0.15f },
            { ids::cutoff, 3500 }, { ids::attack, 1 }, { ids::decay, 500 }, { ids::sustain, 0.0f }, { ids::release, 400 }, { ids::velocity, 0.5f },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.5f }, { ids::lfoAmount[0], 0.03f },
            { C::on, 0 }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.45f }, { R::decay, 1.8f }, { ids::volume, 2.9f } },
          "Lo-fi", "music-box plinks for a melody on top", "", "Plucks & arps" },
        { "Night keys",
          { { ids::wave[0], 4 }, { ids::table[0], 0 }, { ids::shape[0], 0.15f }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.25f },
            { ids::noise, 0.03f }, { ids::cutoff, 1800 }, { ids::envAmount, 8 }, { ids::fDecay, 600 }, { ids::fSustain, 0.3f },
            { ids::attack, 4 }, { ids::decay, 2000 }, { ids::sustain, 0.4f }, { ids::release, 800 }, { ids::velocity, 0.7f },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.5f }, { ids::lfoAmount[0], 0.03f },
            { C::on, 1 }, { C::mix, 0.35f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.15f }, { D::tone, 2200 },
            { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, -0.5f } },
          "Lo-fi", "late-night chords, dark and warm", "", "Keys" },
        { "Faded pad",
          { { ids::wave[0], 0 }, { ids::wave[1], 2 }, { ids::fine[1], 6 }, { ids::level[1], 0.5f }, { ids::noise, 0.05f }, { ids::cutoff, 900 },
            { ids::attack, 500 }, { ids::sustain, 0.9f }, { ids::release, 1500 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.5f }, { R::decay, 2 }, { ids::volume, -4.6f } },
          "Lo-fi", "a dark saw pad off an old tape, a little hiss", "", "Pads" },
        { "Cassette strings",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::octave[1], 1 }, { ids::fine[1], 5 }, { ids::level[1], 0.3f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 },
            { ids::detune, 12 }, { ids::oscDetune[1], 12 }, { ids::cutoff, 1600 }, { ids::attack, 400 }, { ids::sustain, 0.9f }, { ids::release, 1200 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 },
            { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.5f }, { R::decay, 2 }, { ids::volume, -2.3f } },
          "Lo-fi", "string machine on a worn cassette", "", "Pads" },
        { "Dusty choir",
          { { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.4f }, { ids::wave[1], 4 }, { ids::table[1], 1 }, { ids::shape[1], 0.6f },
            { ids::fine[1], 7 }, { ids::level[1], 0.5f }, { ids::noise, 0.08f }, { ids::cutoff, 1300 }, { ids::attack, 500 }, { ids::sustain, 0.9f },
            { ids::release, 1500 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, 2.4f } },
          "Lo-fi", "muffled choir sample, a bit grainy", "", "Pads" },
        { "Sleepy pad",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::fine[1], 4 }, { ids::level[1], 0.4f }, { ids::cutoff, 1800 },
            { ids::attack, 600 }, { ids::sustain, 0.9f }, { ids::release, 1500 }, { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 0.5f }, { ids::lfoAmount[0], 0.04f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.5f }, { R::decay, 2 }, { ids::volume, -4.5f } },
          "Lo-fi", "soft triangle and sine, a calm bed for chords", "", "Pads" },
        { "Warm tape pad",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.3f }, { ids::wave[1], 0 }, { ids::fine[1], -6 }, { ids::level[1], 0.5f }, { ids::drive, 0.25f },
            { ids::cutoff, 1100 }, { ids::attack, 400 }, { ids::sustain, 0.9f }, { ids::release, 1200 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 },
            { R::mix, 0.25f }, { R::size, 0.5f }, { R::decay, 2 }, { ids::volume, -8.2f } },
          "Lo-fi", "a warm, slightly driven pad that drifts", "", "Pads" },
        { "Rainy window",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::fine[1], 5 }, { ids::level[1], 0.3f }, { ids::noise, 0.12f }, { ids::cutoff, 1400 },
            { ids::attack, 700 }, { ids::sustain, 0.9f }, { ids::release, 1800 }, { ids::lfoTarget[1], 1 }, { ids::lfoRate[1], 0.15f },
            { ids::lfoAmount[1], 0.2f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, -3.5f } },
          "Lo-fi", "a soft pad with rain-like hiss and a slow filter", "", "Pads" },
        { "Mellow organ pad",
          { { ids::wave[0], 4 }, { ids::table[0], 3 }, { ids::shape[0], 0.5f }, { ids::wave[1], 4 }, { ids::table[1], 3 }, { ids::shape[1], 0.3f },
            { ids::octave[1], -1 }, { ids::level[1], 0.4f }, { ids::cutoff, 1300 }, { ids::attack, 350 }, { ids::sustain, 1 },
            { ids::release, 1000 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.45f }, { R::decay, 1.8f }, { ids::volume, -1.6f } },
          "Lo-fi", "an organ swelling slowly in a small room", "", "Pads" },
        { "Lazy strings",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 7 }, { ids::level[1], 0.5f }, { ids::unison, 2 }, { ids::oscUnison[1], 2 }, { ids::detune, 10 }, { ids::oscDetune[1], 10 },
            { ids::cutoff, 1200 }, { ids::attack, 700 }, { ids::sustain, 0.9f }, { ids::release, 1500 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.6f }, { ids::lfoAmount[0], 0.06f }, { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 },
            { R::mix, 0.3f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, -3.7f } },
          "Lo-fi", "slow, dark strings that lean on the beat", "", "Pads" },
        { "Old film pad",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::fine[1], 5 }, { ids::level[1], 0.3f }, { ids::noise, 0.05f }, { ids::cutoff, 1500 },
            { ids::attack, 500 }, { ids::sustain, 0.9f }, { ids::release, 1500 }, { ids::lfoShape[0], 0 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 6 }, { ids::lfoAmount[0], 0.025f }, { ids::lfoShape[1], 3 }, { ids::lfoTarget[1], 3 }, { ids::lfoRate[1], 7 },
            { ids::lfoAmount[1], 0.15f }, { C::on, 1 }, { C::mix, 0.35f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.5f }, { R::decay, 2 },
            { ids::volume, -4.3f } },
          "Lo-fi", "a pad with a projector flutter", "", "Pads" },
        { "Soft haze",
          { { ids::wave[0], 4 }, { ids::table[0], 0 }, { ids::shape[0], 0.25f }, { ids::wave[1], 4 }, { ids::table[1], 0 }, { ids::shape[1], 0.4f },
            { ids::fine[1], -7 }, { ids::level[1], 0.5f }, { ids::cutoff, 1200 }, { ids::attack, 600 }, { ids::sustain, 0.9f },
            { ids::release, 1600 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.45f }, { R::on, 1 }, { R::mix, 0.3f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, -6.3f } },
          "Lo-fi", "a hazy wavetable pad, warm and blurry", "", "Pads" },
        { "Worn EP",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::noise, 0.03f }, { ids::cutoff, 2000 },
            { ids::envAmount, 10 }, { ids::fDecay, 400 }, { ids::fSustain, 0.2f }, { ids::attack, 2 }, { ids::decay, 1600 }, { ids::sustain, 0.3f },
            { ids::release, 500 }, { ids::velocity, 0.7f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f },
            { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.35f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f },
            { ids::volume, -1.7f } },
          "Lo-fi", "an old electric piano with a slight wobble", "", "Keys" },
        { "Felt piano",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::level[1], 0.12f }, { ids::cutoff, 1100 }, { ids::keyTrack, 0.6f },
            { ids::envAmount, 12 }, { ids::fDecay, 350 }, { ids::fSustain, 0.15f }, { ids::attack, 3 }, { ids::decay, 1800 }, { ids::sustain, 0.2f },
            { ids::release, 500 }, { ids::velocity, 0.7f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f },
            { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.25f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f },
            { ids::volume, 0.3f } },
          "Lo-fi", "a muted upright with the felt down", "", "Keys" },
        { "Attic organ",
          { { ids::wave[0], 4 }, { ids::table[0], 3 }, { ids::shape[0], 0.4f }, { ids::wave[1], 4 }, { ids::table[1], 3 }, { ids::shape[1], 0.7f },
            { ids::octave[1], 1 }, { ids::level[1], 0.25f }, { ids::noise, 0.03f }, { ids::cutoff, 1800 }, { ids::attack, 10 }, { ids::sustain, 1 },
            { ids::release, 150 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.2f }, { ids::volume, -1.3f } },
          "Lo-fi", "a small, dusty home organ", "", "Keys" },
        { "Lo-fi vibes",
          { { ids::wave[0], 3 }, { ids::wave[1], 3 }, { ids::octave[1], 2 }, { ids::level[1], 0.15f }, { ids::cutoff, 3500 }, { ids::attack, 1 },
            { ids::decay, 1800 }, { ids::sustain, 0.15f }, { ids::release, 800 }, { ids::velocity, 0.6f }, { ids::lfoShape[1], 0 },
            { ids::lfoTarget[1], 3 }, { ids::lfoRate[1], 4.5f }, { ids::lfoAmount[1], 0.3f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 0.7f }, { ids::lfoAmount[0], 0.03f }, { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.45f }, { R::decay, 1.8f }, { ids::volume, 0.1f } },
          "Lo-fi", "a vibraphone with a slow tremolo", "", "Keys" },
        { "Tape bells",
          { { ids::wave[0], 3 }, { ids::wave[1], 2 }, { ids::octave[1], 1 }, { ids::semi[1], 7 }, { ids::level[1], 0.25f }, { ids::cutoff, 3000 },
            { ids::attack, 1 }, { ids::decay, 1400 }, { ids::sustain, 0 }, { ids::release, 900 }, { ids::velocity, 0.6f }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.9f }, { ids::lfoAmount[0], 0.06f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.18f }, { D::tone, 2000 }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.45f },
            { R::decay, 1.8f }, { ids::volume, -0.5f } },
          "Lo-fi", "soft bells off a warbly tape", "", "Keys" },
        { "Whistle tape",
          { { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::level[1], 0 }, { ids::noise, 0.03f }, { ids::cutoff, 4000 }, { ids::mode, 2 },
            { ids::glide, 100 }, { ids::attack, 30 }, { ids::sustain, 0.9f }, { ids::release, 300 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.07f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.18f }, { D::tone, 2200 }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.45f },
            { R::decay, 1.5f }, { ids::volume, -1.8f } },
          "Lo-fi", "a whistled tune on a wobbly tape", "", "Leads" },
        { "Muted square lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.15f }, { ids::level[1], 0 }, { ids::cutoff, 1100 }, { ids::keyTrack, 0.5f }, { ids::mode, 2 },
            { ids::glide, 80 }, { ids::attack, 15 }, { ids::sustain, 0.9f }, { ids::release, 250 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 },
            { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.25f }, { D::mix, 0.15f }, { D::tone, 2000 }, { R::on, 1 }, { R::mix, 0.2f },
            { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, -1.8f } },
          "Lo-fi", "a soft, muffled square melody", "", "Leads" },
        { "Sleepy flute",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::level[1], 0.3f }, { ids::noise, 0.08f }, { ids::cutoff, 2200 }, { ids::keyTrack, 0.6f },
            { ids::mode, 2 }, { ids::glide, 100 }, { ids::attack, 60 }, { ids::sustain, 0.9f }, { ids::release, 400 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 },
            { D::division, 0 }, { D::feedback, 0.25f }, { D::mix, 0.15f }, { D::tone, 2000 }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.45f },
            { R::decay, 1.8f }, { ids::volume, -0.3f } },
          "Lo-fi", "a breathy, dark flute", "", "Leads" },
        { "Hum lead",
          { { ids::level[0], 1 }, { ids::wave[0], 4 }, { ids::table[0], 1 }, { ids::shape[0], 0.1f }, { ids::level[1], 0 }, { ids::noise, 0.02f },
            { ids::cutoff, 2500 }, { ids::mode, 2 }, { ids::glide, 120 }, { ids::attack, 40 }, { ids::sustain, 0.9f }, { ids::release, 350 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 },
            { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, 4.5f } },
          "Lo-fi", "a hummed oo vowel, warm and close", "", "Leads" },
        { "Wonky saw lead",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 9 }, { ids::level[1], 0.4f }, { ids::cutoff, 1400 }, { ids::resonance, 0.15f },
            { ids::keyTrack, 0.5f }, { ids::mode, 2 }, { ids::glide, 90 }, { ids::attack, 10 }, { ids::sustain, 0.9f }, { ids::release, 300 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 1.2f }, { ids::lfoAmount[0], 0.08f }, { C::on, 1 },
            { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.25f }, { D::mix, 0.15f }, { D::tone, 1800 },
            { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, -1.3f } },
          "Lo-fi", "a filtered saw that never quite stays in tune", "", "Leads" },
        { "Pocket synth lead",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.65f }, { ids::level[1], 0 }, { ids::drive, 0.2f }, { ids::cutoff, 3000 }, { ids::mode, 2 },
            { ids::glide, 40 }, { ids::attack, 3 }, { ids::sustain, 0.9f }, { ids::release, 150 }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 },
            { ids::lfoRate[0], 0.6f }, { ids::lfoAmount[0], 0.04f }, { C::on, 0 }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 },
            { D::feedback, 0.25f }, { D::mix, 0.15f }, { D::tone, 2500 }, { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.35f }, { R::decay, 1.2f },
            { ids::volume, -4.2f } },
          "Lo-fi", "a thin, cheap pocket synth beep", "", "Leads" },
        { "Lullaby lead",
          { { ids::wave[0], 3 }, { ids::octave[0], 1 }, { ids::wave[1], 2 }, { ids::level[1], 0.2f }, { ids::cutoff, 3000 }, { ids::mode, 2 },
            { ids::glide, 200 }, { ids::attack, 40 }, { ids::sustain, 0.9f }, { ids::release, 500 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 },
            { D::sync, 1 }, { D::division, 0 }, { D::feedback, 0.3f }, { D::mix, 0.18f }, { D::tone, 2000 }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.45f }, { R::decay, 1.8f }, { ids::volume, 1.2f } },
          "Lo-fi", "a gentle sine an octave up, gliding", "", "Leads" },
        { "Dusty pluck",
          { { ids::wave[0], 2 }, { ids::wave[1], 0 }, { ids::level[1], 0.2f }, { ids::noise, 0.03f }, { ids::cutoff, 900 }, { ids::envAmount, 20 },
            { ids::fDecay, 220 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 600 }, { ids::sustain, 0 }, { ids::release, 350 },
            { ids::velocity, 0.6f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 }, { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.25f }, { D::mix, 0.15f },
            { D::tone, 2000 }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, 4.9f } },
          "Lo-fi", "a dark pluck for laid-back arps", "", "Plucks & arps" },
        { "Thumb piano",
          { { ids::wave[0], 3 }, { ids::wave[1], 1 }, { ids::shape[1], 0.5f }, { ids::octave[1], 2 }, { ids::level[1], 0.06f },
            { ids::cutoff, 3500 }, { ids::attack, 1 }, { ids::decay, 500 }, { ids::sustain, 0 }, { ids::release, 500 }, { ids::velocity, 0.6f },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.06f }, { C::on, 0 }, { R::on, 1 },
            { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, 3.4f } },
          "Lo-fi", "a little kalimba, a bit out of tune", "", "Plucks & arps" },
        { "Muted pluck",
          { { ids::wave[0], 0 }, { ids::wave[1], 2 }, { ids::level[1], 0.6f }, { ids::cutoff, 400 }, { ids::resonance, 0.1f },
            { ids::envAmount, 24 }, { ids::fDecay, 150 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 450 }, { ids::sustain, 0.1f },
            { ids::release, 200 }, { ids::velocity, 0.6f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f },
            { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.25f }, { R::on, 1 }, { R::mix, 0.15f }, { R::size, 0.35f }, { R::decay, 1.2f },
            { ids::volume, 5.1f } },
          "Lo-fi", "a palm-muted, guitar-ish pluck", "", "Plucks & arps" },
        { "Tape arp",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.35f }, { ids::level[1], 0 }, { ids::cutoff, 800 }, { ids::envAmount, 22 }, { ids::fDecay, 180 },
            { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 300 }, { ids::sustain, 0 }, { ids::release, 250 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 1 }, { C::mix, 0.3f }, { D::on, 1 },
            { D::sync, 1 }, { D::division, 2 }, { D::feedback, 0.4f }, { D::mix, 0.25f }, { D::tone, 1800 }, { R::on, 1 }, { R::mix, 0.15f },
            { R::size, 0.35f }, { R::decay, 1.2f }, { ids::volume, 3 } },
          "Lo-fi", "a square pluck in a dark tape echo", "", "Plucks & arps" },
        { "Small harp",
          { { ids::wave[0], 2 }, { ids::wave[1], 3 }, { ids::octave[1], 1 }, { ids::level[1], 0.3f }, { ids::cutoff, 1600 }, { ids::envAmount, 14 },
            { ids::fDecay, 250 }, { ids::fSustain, 0 }, { ids::attack, 1 }, { ids::decay, 1000 }, { ids::sustain, 0 }, { ids::release, 900 },
            { ids::velocity, 0.6f }, { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f },
            { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.25f }, { R::size, 0.45f }, { R::decay, 1.8f }, { ids::volume, 2.8f } },
          "Lo-fi", "a soft, small harp in a small room", "", "Plucks & arps" },
        { "Pizzicato",
          { { ids::wave[0], 0 }, { ids::wave[1], 0 }, { ids::fine[1], 6 }, { ids::level[1], 0.5f }, { ids::cutoff, 1200 }, { ids::envAmount, 20 },
            { ids::fDecay, 150 }, { ids::fSustain, 0 }, { ids::attack, 2 }, { ids::decay, 400 }, { ids::sustain, 0.05f }, { ids::release, 200 },
            { ids::velocity, 0.6f }, { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { R::decay, 1.5f },
            { ids::volume, 4.6f } },
          "Lo-fi", "short plucked strings for a cute line", "", "Plucks & arps" },
        { "Tape bass",
          { { ids::wave[0], 2 }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::level[1], 0.15f }, { ids::sub, 0.3f },
            { ids::drive, 0.25f }, { ids::mode, 1 }, { ids::cutoff, 500 }, { ids::attack, 3 }, { ids::decay, 500 }, { ids::sustain, 0.8f },
            { ids::release, 120 }, { ids::velocity, 0.4f }, { C::on, 0 }, { ids::volume, -1 } },
          "Lo-fi", "a warm triangle bass, slightly saturated", "", "Bass" },
        { "Upright-ish bass",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::wave[1], 2 }, { ids::octave[1], -1 }, { ids::level[1], 0.5f }, { ids::mode, 1 },
            { ids::cutoff, 600 }, { ids::envAmount, 12 }, { ids::fDecay, 150 }, { ids::fSustain, 0 }, { ids::attack, 3 }, { ids::decay, 700 },
            { ids::sustain, 0.3f }, { ids::release, 200 }, { ids::velocity, 0.5f }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.1f }, { R::size, 0.3f },
            { R::decay, 1 }, { ids::volume, 5.6f } },
          "Lo-fi", "a plucked, woody bass for walking lines", "", "Bass" },
        { "Muted sub",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.5f }, { ids::mode, 1 }, { ids::cutoff, 400 },
            { ids::attack, 5 }, { ids::decay, 500 }, { ids::sustain, 0.85f }, { ids::release, 150 }, { C::on, 0 }, { ids::volume, -2.1f } },
          "Lo-fi", "a soft, low sine that only fills the floor", "", "Bass" },
        { "Warm saw bass",
          { { ids::wave[0], 0 }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.4f }, { ids::mode, 1 }, { ids::cutoff, 320 },
            { ids::keyTrack, 0.3f }, { ids::attack, 4 }, { ids::decay, 500 }, { ids::sustain, 0.8f }, { ids::release, 120 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.8f }, { ids::lfoAmount[0], 0.05f }, { C::on, 0 }, { ids::volume, 1 } },
          "Lo-fi", "a dark, mellow saw bass", "", "Bass" },
        { "Fuzzy bass",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.2f }, { ids::octave[0], -1 }, { ids::level[1], 0 }, { ids::sub, 0.3f }, { ids::drive, 0.5f },
            { ids::mode, 1 }, { ids::cutoff, 550 }, { ids::resonance, 0.1f }, { ids::attack, 2 }, { ids::decay, 400 }, { ids::sustain, 0.8f },
            { ids::release, 100 }, { C::on, 0 }, { ids::volume, -0.7f } },
          "Lo-fi", "a fuzzy square bass from a cheap synth", "", "Bass" },
        { "Plucky round bass",
          { { ids::wave[0], 2 }, { ids::octave[0], -1 }, { ids::wave[1], 3 }, { ids::octave[1], -1 }, { ids::level[1], 0.5f }, { ids::mode, 1 },
            { ids::cutoff, 350 }, { ids::envAmount, 18 }, { ids::fDecay, 120 }, { ids::fSustain, 0.1f }, { ids::attack, 1 }, { ids::decay, 400 },
            { ids::sustain, 0.5f }, { ids::release, 120 }, { ids::velocity, 0.4f }, { C::on, 0 }, { ids::volume, 1.1f } },
          "Lo-fi", "a round bass with a soft attack click", "", "Bass" },
        { "Vinyl hiss",
          { { ids::wave[0], 0 }, { ids::level[0], 0 }, { ids::level[1], 0 }, { ids::noise, 1 }, { ids::filterType, 1 }, { ids::cutoff, 3000 },
            { ids::keyTrack, 0 }, { ids::attack, 200 }, { ids::sustain, 1 }, { ids::release, 800 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 14 }, { ids::lfoAmount[0], 0.6f }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.1f },
            { R::size, 0.3f }, { R::decay, 1 }, { ids::volume, -0.3f } },
          "Lo-fi", "record hiss with a crackly flutter, under a loop", "", "Textures & FX" },
        { "Rain on glass",
          { { ids::wave[0], 0 }, { ids::level[0], 0 }, { ids::level[1], 0 }, { ids::noise, 1 }, { ids::filterType, 2 }, { ids::cutoff, 3000 },
            { ids::resonance, 0.15f }, { ids::keyTrack, 0 }, { ids::attack, 1000 }, { ids::sustain, 1 }, { ids::release, 2000 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 1 }, { ids::lfoRate[0], 9 }, { ids::lfoAmount[0], 0.15f }, { ids::lfoTarget[1], 3 },
            { ids::lfoShape[1], 3 }, { ids::lfoRate[1], 11 }, { ids::lfoAmount[1], 0.2f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 },
            { R::mix, 0.25f }, { R::size, 0.5f }, { R::decay, 2 }, { ids::volume, 6 } },
          "Lo-fi", "gentle rain-like noise in a moving band", "", "Textures & FX" },
        { "Tape drone",
          { { ids::wave[0], 2 }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::fine[1], 5 }, { ids::level[1], 0.3f },
            { ids::noise, 0.04f }, { ids::cutoff, 700 }, { ids::attack, 1500 }, { ids::sustain, 1 }, { ids::release, 2500 }, { ids::lfoShape[0], 3 },
            { ids::lfoTarget[0], 0 }, { ids::lfoRate[0], 0.5f }, { ids::lfoAmount[0], 0.1f }, { C::on, 1 }, { C::mix, 0.4f }, { R::on, 1 },
            { R::mix, 0.3f }, { R::size, 0.55f }, { R::decay, 2.5f }, { ids::volume, -3.3f } },
          "Lo-fi", "a low drone off a warped tape", "", "Textures & FX" },
        { "Radio static",
          { { ids::wave[0], 1 }, { ids::octave[0], 1 }, { ids::level[0], 0.3f }, { ids::level[1], 0 }, { ids::noise, 0.9f }, { ids::filterType, 2 },
            { ids::cutoff, 2000 }, { ids::resonance, 0.3f }, { ids::keyTrack, 0 }, { ids::attack, 300 }, { ids::sustain, 1 }, { ids::release, 800 },
            { ids::lfoShape[0], 3 }, { ids::lfoTarget[0], 1 }, { ids::lfoRate[0], 6 }, { ids::lfoAmount[0], 0.2f }, { ids::lfoShape[1], 3 },
            { ids::lfoTarget[1], 3 }, { ids::lfoRate[1], 9 }, { ids::lfoAmount[1], 0.4f }, { C::on, 0 }, { R::on, 1 }, { R::mix, 0.15f },
            { R::size, 0.35f }, { R::decay, 1.2f }, { ids::volume, 5.4f } },
          "Lo-fi", "a radio between stations, nasal and wobbly", "", "Textures & FX" },
        { "Room tone",
          { { ids::wave[0], 3 }, { ids::octave[0], -1 }, { ids::level[0], 0.4f }, { ids::level[1], 0 }, { ids::noise, 0.6f }, { ids::cutoff, 500 },
            { ids::keyTrack, 0 }, { ids::attack, 1000 }, { ids::sustain, 1 }, { ids::release, 2000 }, { ids::lfoTarget[1], 1 },
            { ids::lfoRate[1], 0.1f }, { ids::lfoAmount[1], 0.2f }, { C::on, 1 }, { C::mix, 0.3f }, { R::on, 1 }, { R::mix, 0.25f },
            { R::size, 0.4f }, { R::decay, 1.5f }, { ids::volume, 1.1f } },
          "Lo-fi", "a quiet, warm room hum to sit a beat in", "", "Textures & FX" },

        { "Indie keys",
          { { ids::wave[0], 2 }, { ids::shape[0], 0.3f }, { ids::wave[1], 4 }, { ids::table[1], 3 }, { ids::shape[1], 0.4f }, { ids::octave[1], 1 },
            { ids::fine[1], 0 }, { ids::level[1], 0.35f }, { ids::cutoff, 4000 }, { ids::resonance, 0.05f }, { ids::keyTrack, 0.7f },
            { ids::envAmount, 10 }, { ids::fDecay, 500 }, { ids::fSustain, 0.2f }, { ids::attack, 2 }, { ids::decay, 1200 },
            { ids::sustain, 0.35f }, { ids::release, 400 }, { ids::velocity, 0.7f },
            { ids::lfoTarget[0], 3 }, { ids::lfoRate[0], 4.5f }, { ids::lfoAmount[0], 0.15f },
            { C::on, 1 }, { C::mix, 0.35f }, { R::on, 1 }, { R::mix, 0.2f }, { R::size, 0.4f }, { ids::volume, 1.3f } },
          "Indie", "soft organ-ish keys with a wobble" },

        { "Punk-friendly bass",
          { { ids::wave[0], 1 }, { ids::shape[0], 0.15f }, { ids::octave[0], -1 }, { ids::wave[1], 0 }, { ids::octave[1], -1 }, { ids::fine[1], 5 },
            { ids::level[1], 0.6f }, { ids::sub, 0.35f }, { ids::drive, 0.6f }, { ids::mode, 1 },
            { ids::cutoff, 1200 }, { ids::resonance, 0.15f }, { ids::envAmount, 12 }, { ids::fDecay, 150 }, { ids::fSustain, 0.4f },
            { ids::attack, 1 }, { ids::decay, 150 }, { ids::sustain, 0.9f }, { ids::release, 60 }, { C::on, 0 }, { ids::volume, -0.5f } },
          "Punk", "driven square and saw that sits with guitars" },
    };
    // The menu shows the styles as Style > Category > preset, the categories in this order.
    static const juce::StringArray categories { "Pads", "Keys", "Leads", "Plucks & arps", "Bass", "Textures & FX" };
    std::stable_sort (presets.begin(), presets.end(), [] (const auto& a, const auto& b) {
        return categories.indexOf (a.category) < categories.indexOf (b.category);
    });
    return presets;
}

// --- Page -------------------------------------------------------------------------------------------

namespace
{
    juce::ComboBox* styledBox (juce::ComboBox* box)
    {
        box->setColour (juce::ComboBox::backgroundColourId, palette::panelRaised);
        box->setColour (juce::ComboBox::outlineColourId, palette::outline);
        box->setColour (juce::ComboBox::textColourId, palette::text);
        box->setColour (juce::ComboBox::arrowColourId, palette::textDim);
        return box;
    }

    // The pictures above the sections: what the knobs do now, and what the sound does as it plays (the LFOs move,
    // the envelopes follow the newest note, detuned copies drift against each other). Each repaints only when what
    // it shows changes, at most 30 times a second.
    class LivePicture : public juce::Component, private juce::Timer
    {
    public:
        LivePicture (juce::AudioProcessorValueTreeState& s, const SynthModule& m, juce::Colour c) : state (s), module (m), colour (c)
        {
            setInterceptsMouseClicks (false, false);
            startTimerHz (30);
        }

    protected:
        float v (const char* id) const { return state.getRawParameterValue (id)->load(); }
        // A number that changes whenever the picture would; animated pictures add the time while they move.
        virtual double signature() const = 0;
        static double now() { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }

        juce::Rectangle<float> frame (juce::Graphics& g) const
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 6.0f);
            return r.reduced (8.0f, 6.0f);
        }
        void dot (juce::Graphics& g, juce::Point<float> p) const
        {
            g.setColour (colour.withAlpha (0.25f));
            g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (p));
            g.setColour (palette::text);
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (p));
        }

        juce::AudioProcessorValueTreeState& state;
        const SynthModule& module;
        juce::Colour colour;

    private:
        void timerCallback() override
        {
            if (const double s = signature(); s != last)
            {
                last = s;
                repaint();
            }
        }
        double last = -1.0;
    };

    // One oscillator: its wave as set now, Shape and wavetable included, squeezed by Octave and Semi (one cycle at the
    // note, two an octave up), and detuned copies (Fine, Unison) drifting against it as fast as they beat.
    class OscPicture : public LivePicture
    {
    public:
        OscPicture (juce::AudioProcessorValueTreeState& s, const SynthModule& m, int index, juce::Colour c) : LivePicture (s, m, c), osc (index) {}

        void paint (juce::Graphics& g) override
        {
            using I = SynthModule::ids;
            const auto wave = (Wave) juce::roundToInt (v (I::wave[osc]));
            const int table = juce::roundToInt (v (I::table[osc]));
            const float shape = v (I::shape[osc]), level = v (I::level[osc]);
            const float cycles = juce::jlimit (0.5f, 4.0f, std::pow (2.0f, (v (I::octave[osc]) * 12.0f + v (I::semi[osc])) / 12.0f));
            auto r = frame (g);
            g.setColour (palette::outline);
            g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
            const auto& tables = Wavetables::get();
            auto path = [&] (float offset) {
                juce::Path p;
                for (int i = 0; i <= 240; ++i)
                {
                    const float x = (float) i / 240.0f, ph = std::fmod (x * cycles + offset + 8.0f, 1.0f);
                    const float y = wave == Wave::table ? tables.sample (table, shape, std::min (ph, 0.9999f), 3) : basicWave (wave, ph, 0.0f, shape);
                    const juce::Point<float> pt (r.getX() + x * r.getWidth(), r.getCentreY() - 0.42f * r.getHeight() * y);
                    i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
                }
                return p;
            };
            const float alpha = level > 0.001f && v (I::oscOn[osc]) > 0.5f ? 1.0f : 0.3f;
            if (const float d = drift(); d != 0.0f)
                for (float sign : { -1.0f, 1.0f })
                {
                    g.setColour (colour.withAlpha (0.28f * alpha));
                    g.strokePath (path (sign * d), juce::PathStrokeType (1.5f));
                }
            g.setColour (colour.withAlpha (alpha));
            g.strokePath (path (0.0f), juce::PathStrokeType (2.0f));
        }

    private:
        // How far the detuned copies have slid, as a share of a cycle: a slowed-down picture of the beating.
        float drift() const
        {
            using I = SynthModule::ids;
            const float cents = std::abs (v (I::fine[osc])) + (v (I::oscUnison[osc]) > 1.5f ? v (I::oscDetune[osc]) : 0.0f);
            if (cents < 0.05f)
                return 0.0f;
            return (float) std::fmod (now() * 0.04 * cents, 1.0) * 0.5f;
        }
        double signature() const override
        {
            using I = SynthModule::ids;
            double s = 0.0;
            for (const char* id : { I::wave[osc], I::table[osc], I::shape[osc], I::level[osc], I::octave[osc], I::semi[osc], I::oscOn[osc] })
                s = s * 1.618 + v (id);
            return s + drift() * 1000.0;
        }
        int osc;
    };

    // Sub (a sine an octave below) and noise, as much of each as is set; the noise fizzes.
    class SubNoisePicture : public LivePicture
    {
    public:
        using LivePicture::LivePicture;
        void paint (juce::Graphics& g) override
        {
            const float sub = v (SynthModule::ids::sub), noise = v (SynthModule::ids::noise);
            auto r = frame (g);
            juce::Path p;
            juce::Random rng ((juce::int64) (now() * 12.0));
            for (int i = 0; i <= 120; ++i)
            {
                const float x = (float) i / 120.0f;
                const float y = sub * std::sin (juce::MathConstants<float>::twoPi * x) + noise * (rng.nextFloat() * 2.0f - 1.0f) * 0.6f;
                const juce::Point<float> pt (r.getX() + x * r.getWidth(), r.getCentreY() - 0.42f * r.getHeight() * juce::jlimit (-1.0f, 1.0f, y));
                i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
            }
            g.setColour (colour.withAlpha (sub + noise > 0.001f ? 1.0f : 0.3f));
            g.strokePath (p, juce::PathStrokeType (1.6f));
        }

    private:
        double signature() const override
        {
            const float noise = v (SynthModule::ids::noise);
            return v (SynthModule::ids::sub) * 7.0 + noise + (noise > 0.001f ? std::floor (now() * 12.0) : 0.0);
        }
    };

    // The filter's response; while a note plays, a bright copy where the envelope has moved the cutoff to.
    class FilterPicture : public LivePicture
    {
    public:
        using LivePicture::LivePicture;
        void paint (juce::Graphics& g) override
        {
            using I = SynthModule::ids;
            auto r = frame (g);
            const float cutoff = v (I::cutoff);
            g.setColour (palette::outline);
            for (float f : { 100.0f, 1000.0f, 10000.0f })
                g.drawVerticalLine ((int) xFor (f, r), r.getY(), r.getBottom());
            g.setColour (colour.withAlpha (0.35f));
            g.strokePath (curve (cutoff, r), juce::PathStrokeType (1.5f));
            const float moved = movedCutoff();
            g.setColour (colour);
            g.strokePath (curve (moved, r), juce::PathStrokeType (2.0f));
        }

    private:
        float movedCutoff() const
        {
            const auto& live = module.getLive();
            if (live.voices.load (std::memory_order_relaxed) == 0)
                return v (SynthModule::ids::cutoff);
            const float semis = v (SynthModule::ids::envAmount) * live.filterLevel.load (std::memory_order_relaxed);
            return juce::jlimit (20.0f, 20000.0f, v (SynthModule::ids::cutoff) * std::pow (2.0f, semis / 12.0f));
        }
        static float xFor (float hz, juce::Rectangle<float> r)
        {
            return r.getX() + r.getWidth() * (std::log10 (hz / 20.0f) / 3.0f);
        }
        juce::Path curve (float fc, juce::Rectangle<float> r) const
        {
            const int type = juce::roundToInt (v (SynthModule::ids::filterType));
            const float q = 0.7f + 9.0f * std::pow (v (SynthModule::ids::resonance), 2.0f);
            juce::Path p;
            for (int i = 0; i <= 120; ++i)
            {
                const float hz = 20.0f * std::pow (1000.0f, (float) i / 120.0f), w = hz / fc;
                const std::complex<float> den (1.0f - w * w, w / q);
                const std::complex<float> num = type == 0 ? std::complex<float> (1.0f) : type == 1 ? std::complex<float> (-w * w) : std::complex<float> (0.0f, w / q);
                const float db = juce::Decibels::gainToDecibels (std::abs (num / den), -60.0f);
                const float y = r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, (12.0f - db) / 48.0f);
                const juce::Point<float> pt (xFor (hz, r), y);
                i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
            }
            return p;
        }
        double signature() const override
        {
            using I = SynthModule::ids;
            return movedCutoff() + v (I::resonance) * 1.0e5 + v (I::filterType) * 1.0e6;
        }
    };

    // An ADSR as set (times on a square-root scale, so short and long both show), the dot where the newest note is.
    class EnvPicture : public LivePicture
    {
    public:
        EnvPicture (juce::AudioProcessorValueTreeState& s, const SynthModule& m, juce::Colour c, bool filterEnvelope)
            : LivePicture (s, m, c), filter (filterEnvelope) {}

        void paint (juce::Graphics& g) override
        {
            auto r = frame (g);
            const auto e = shape (r);
            juce::Path p;
            p.startNewSubPath (e.start);
            p.lineTo (e.peak);
            p.quadraticTo ({ e.peak.x, e.sustain.y }, e.sustain);
            p.lineTo (e.held);
            p.quadraticTo ({ e.held.x, e.end.y }, e.end);
            auto fill = p;
            fill.lineTo (e.start);
            fill.closeSubPath();
            g.setColour (colour.withAlpha (0.15f));
            g.fillPath (fill);
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (2.0f));
            if (const auto at = where (e, r); at.has_value())
                dot (g, *at);
        }

    private:
        struct Shape
        {
            juce::Point<float> start, peak, sustain, held, end;
        };
        const char* id (int k) const
        {
            using I = SynthModule::ids;
            static const char* amp[] { I::attack, I::decay, I::sustain, I::release };
            static const char* flt[] { I::fAttack, I::fDecay, I::fSustain, I::fRelease };
            return filter ? flt[k] : amp[k];
        }
        Shape shape (juce::Rectangle<float> r) const
        {
            const float a = std::sqrt (std::max (1.0f, v (id (0)))), d = std::sqrt (std::max (1.0f, v (id (1)))),
                        rel = std::sqrt (std::max (1.0f, v (id (3)))), hold = 0.25f * (a + d + rel) + 4.0f;
            const float total = a + d + hold + rel, w = r.getWidth() / total, sus = v (id (2));
            const float x0 = r.getX(), y0 = r.getBottom(), top = r.getY(), ys = y0 - sus * r.getHeight();
            return { { x0, y0 }, { x0 + a * w, top }, { x0 + (a + d) * w, ys }, { x0 + (a + d + hold) * w, ys }, { r.getRight(), y0 } };
        }
        std::optional<juce::Point<float>> where (const Shape& e, juce::Rectangle<float> r) const
        {
            const auto& live = module.getLive();
            const int stage = (filter ? live.filterStage : live.ampStage).load (std::memory_order_relaxed);
            const float level = (filter ? live.filterLevel : live.ampLevel).load (std::memory_order_relaxed);
            const float y = r.getBottom() - level * r.getHeight();
            const float sus = v (id (2));
            switch (stage)
            {
                case 1: return juce::Point<float> (e.start.x + level * (e.peak.x - e.start.x), y);
                case 2:
                {
                    const float k = 1.0f - (level - sus) / std::max (1.0e-3f, 1.0f - sus);
                    return juce::Point<float> (e.peak.x + juce::jlimit (0.0f, 1.0f, k) * (e.sustain.x - e.peak.x), y);
                }
                case 3: return juce::Point<float> ((e.sustain.x + e.held.x) * 0.5f, y);
                case 4:
                {
                    const float k = 1.0f - level / std::max (1.0e-3f, std::max (sus, level));
                    return juce::Point<float> (e.held.x + juce::jlimit (0.0f, 1.0f, k) * (e.end.x - e.held.x), y);
                }
                default: return std::nullopt;
            }
        }
        double signature() const override
        {
            const auto& live = module.getLive();
            double s = 0.0;
            for (int k = 0; k < 4; ++k)
                s = s * 1.618 + v (id (k));
            return s + (filter ? live.filterLevel : live.ampLevel).load (std::memory_order_relaxed) * 1.0e6
                   + (filter ? live.filterStage : live.ampStage).load (std::memory_order_relaxed) * 1.0e7;
        }
        bool filter;
    };

    // One LFO cycle in its shape, as tall as Amount (a faint outline at 0), the dot where it is now.
    class LfoPicture : public LivePicture
    {
    public:
        LfoPicture (juce::AudioProcessorValueTreeState& s, const SynthModule& m, int index, juce::Colour c) : LivePicture (s, m, c), lfo (index) {}

        void paint (juce::Graphics& g) override
        {
            auto r = frame (g);
            const float amount = v (SynthModule::ids::lfoAmount[lfo]), height = 0.15f + 0.85f * amount;
            g.setColour (palette::outline);
            g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
            juce::Path p;
            for (int i = 0; i <= 160; ++i)
            {
                const float x = (float) i / 160.0f;
                const juce::Point<float> pt (r.getX() + x * r.getWidth(), r.getCentreY() - 0.45f * r.getHeight() * height * value (x));
                i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
            }
            g.setColour (colour.withAlpha (amount > 0.001f ? 1.0f : 0.35f));
            g.strokePath (p, juce::PathStrokeType (2.0f));
            const auto& live = module.getLive();
            const float phase = live.lfoPhase[lfo].load (std::memory_order_relaxed), now = live.lfoValue[lfo].load (std::memory_order_relaxed);
            dot (g, { r.getX() + phase * r.getWidth(), r.getCentreY() - 0.45f * r.getHeight() * height * now });
        }

    private:
        float value (float x) const
        {
            switch (juce::roundToInt (v (SynthModule::ids::lfoShape[lfo])))
            {
                case 0: return std::sin (juce::MathConstants<float>::twoPi * x);
                case 1: return 1.0f - 4.0f * std::abs (x - 0.5f);
                case 2: return x < 0.5f ? 1.0f : -1.0f;
                default:
                {
                    static const float steps[] { 0.6f, -0.3f, 0.9f, -0.8f, 0.1f, -0.5f, 0.4f, -0.1f };
                    return steps[std::min (7, (int) (x * 8.0f))];
                }
            }
        }
        double signature() const override
        {
            const auto& live = module.getLive();
            return live.lfoPhase[lfo].load (std::memory_order_relaxed) * 1000.0 + v (SynthModule::ids::lfoShape[lfo]) * 1.0e4
                   + v (SynthModule::ids::lfoAmount[lfo]) * 1.0e5;
        }
        int lfo;
    };

    // The unison copies across the stereo field (Width) and in pitch (each oscillator's Detune), and eight lights for
    // the voices playing.
    class VoicesPicture : public LivePicture
    {
    public:
        using LivePicture::LivePicture;
        void paint (juce::Graphics& g) override
        {
            using I = SynthModule::ids;
            auto r = frame (g);
            auto lights = r.removeFromRight (34.0f);
            r.removeFromRight (8.0f);
            const float width = v (I::width);
            g.setColour (palette::outline);
            g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());
            g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
            // Both oscillators' unison copies (Osc 2 paler): left-right by Width, up-down by their Detune.
            for (int o = 1; o >= 0; --o)
            {
                if (v (I::oscOn[o]) < 0.5f || v (I::level[o]) < 0.001f)
                    continue;
                const int unison = juce::roundToInt (v (I::oscUnison[o]));
                const float detune = v (I::oscDetune[o]);
                const auto c = o == 0 ? colour : colour.withMultipliedSaturation (0.5f).brighter (0.4f);
                for (int k = 0; k < unison; ++k)
                {
                    const float spread = synth::Engine::unisonSpread (k, unison);
                    const float x = r.getCentreX() + 0.45f * r.getWidth() * spread * width;
                    const float y = r.getCentreY() - 0.42f * r.getHeight() * spread * juce::jlimit (0.0f, 1.0f, detune / 50.0f);
                    g.setColour (c.withAlpha (0.25f));
                    g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ x, y }));
                    g.setColour (c);
                    g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, y }));
                }
            }
            const int playing = module.getLive().voices.load (std::memory_order_relaxed);
            const float cell = lights.getHeight() / 4.0f;
            for (int i = 0; i < synth::Engine::maxVoices; ++i)
            {
                const auto led = juce::Rectangle<float> (lights.getX() + (float) (i % 2) * 17.0f, lights.getY() + (float) (i / 2) * cell, 14.0f, cell - 3.0f);
                g.setColour (i < playing ? colour : palette::panelRaised);
                g.fillRoundedRectangle (led, 2.0f);
            }
        }

    private:
        double signature() const override
        {
            using I = SynthModule::ids;
            double s = module.getLive().voices.load (std::memory_order_relaxed);
            for (const char* id : { I::width, I::oscUnison[0], I::oscDetune[0], I::oscUnison[1], I::oscDetune[1], I::oscOn[0], I::oscOn[1],
                                    I::level[0], I::level[1] })
                s = s * 1.618 + v (id);
            return s;
        }
    };

    // The effects as a timeline: the chorus wobbles, the echoes fall away by Repeats, the room's tail by Size.
    class EffectsPicture : public LivePicture
    {
    public:
        using LivePicture::LivePicture;
        void paint (juce::Graphics& g) override
        {
            auto r = frame (g);
            const bool chorusOn = v (ChorusModule::ids::on) > 0.5f, delayOn = v (DelayModule::ids::on) > 0.5f, reverbOn = v (ReverbModule::ids::on) > 0.5f;
            // The room: a tail from the start, as long as Size, as tall as its mix.
            const float size = v (ReverbModule::ids::size), rmix = v (ReverbModule::ids::mix);
            juce::Path tail;
            tail.startNewSubPath (r.getBottomLeft());
            const float len = r.getWidth() * (0.3f + 0.7f * size), top = r.getHeight() * juce::jlimit (0.1f, 1.0f, 0.2f + 1.6f * rmix);
            for (int i = 0; i <= 60; ++i)
            {
                const float x = (float) i / 60.0f;
                tail.lineTo (r.getX() + x * len, r.getBottom() - top * std::exp (-4.0f * x));
            }
            tail.lineTo (r.getX() + len, r.getBottom());
            tail.closeSubPath();
            g.setColour (juce::Colour (ReverbModule::info.colour).withAlpha (reverbOn ? 0.3f : 0.08f));
            g.fillPath (tail);
            // The echoes.
            const float fb = v (DelayModule::ids::feedback), dmix = v (DelayModule::ids::mix);
            g.setColour (palette::text.withAlpha (0.7f));
            g.fillRect (juce::Rectangle<float> (r.getX(), r.getY(), 3.0f, r.getHeight()));
            float h = juce::jlimit (0.15f, 1.0f, 0.2f + 1.6f * dmix);
            for (int k = 1; k <= 8 && h > 0.03f; ++k, h *= fb)
            {
                const float x = r.getX() + (float) k * r.getWidth() / 8.5f;
                g.setColour (juce::Colour (DelayModule::info.colour).withAlpha (delayOn ? 0.9f : 0.2f));
                g.fillRect (juce::Rectangle<float> (x, r.getBottom() - h * r.getHeight(), 3.0f, h * r.getHeight()));
            }
            // The chorus: a wobbling line along the top.
            const float cmix = v (ChorusModule::ids::mix);
            juce::Path wobble;
            const double t = chorusOn ? now() : 0.0;
            for (int i = 0; i <= 80; ++i)
            {
                const float x = (float) i / 80.0f;
                const float y = r.getY() + 5.0f + 4.0f * cmix * (float) std::sin (juce::MathConstants<double>::twoPi * (x * 3.0 + t * 0.6));
                i == 0 ? wobble.startNewSubPath (r.getX() + x * r.getWidth(), y) : wobble.lineTo (r.getX() + x * r.getWidth(), y);
            }
            g.setColour (juce::Colour (ChorusModule::info.colour).withAlpha (chorusOn ? 0.9f : 0.2f));
            g.strokePath (wobble, juce::PathStrokeType (1.5f));
        }

    private:
        double signature() const override
        {
            double s = 0.0;
            for (const char* id : { ChorusModule::ids::on, ChorusModule::ids::mix, DelayModule::ids::on, DelayModule::ids::feedback,
                                    DelayModule::ids::mix, ReverbModule::ids::on, ReverbModule::ids::size, ReverbModule::ids::mix })
                s = s * 1.618 + v (id);
            return s + (v (ChorusModule::ids::on) > 0.5f ? std::floor (now() * 30.0) * 1.0e3 : 0.0);
        }
    };

    // The arp's step pattern: one cell per step, a bar as long as the gate (tall for an accent, none for a rest), the
    // step that plays now lit. Click a cell to cycle Note, Accent, Rest; drag to paint; right-click for a rest.
    class ArpGrid : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        ArpGrid (juce::AudioProcessorValueTreeState& s, const SynthModule& m, juce::Colour c) : state (s), module (m), colour (c)
        {
            for (int i = 0; i < synth::Arp::maxSteps; ++i)
                steps[(size_t) i] = state.getParameter (SynthModule::ids::arpStep[i]);
            setTooltip (module.getHelp (SynthModule::ids::arpStep[0]));
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            const auto snap = read();
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 6.0f);
            r = r.reduced (6.0f, 6.0f);
            const auto labels = r.removeFromBottom (12.0f);
            const float alpha = snap.on ? 1.0f : 0.45f;
            for (int i = 0; i < synth::Arp::maxSteps; ++i)
            {
                const auto cell = cellBounds (i, r);
                const bool used = i < snap.count;
                const auto base = used ? palette::panelRaised : palette::panel;
                g.setColour (base.brighter (i % 4 == 0 ? 0.12f : 0.0f).withMultipliedAlpha (alpha));
                g.fillRoundedRectangle (cell, 3.0f);
                const int v = snap.value[(size_t) i];
                const auto c = colour.withMultipliedAlpha (alpha * (used ? 1.0f : 0.3f));
                if (v == synth::Arp::rest)
                {
                    g.setColour (palette::textDim.withMultipliedAlpha (alpha * (used ? 0.6f : 0.25f)));
                    g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (cell.getCentre()));
                }
                else
                {
                    const float h = cell.getHeight() * (v == synth::Arp::accent ? 0.92f : 0.55f);
                    auto bar = cell.reduced (2.0f, 0.0f).withTop (cell.getBottom() - h).withTrimmedBottom (2.0f);
                    bar = bar.withWidth (std::max (3.0f, bar.getWidth() * snap.gate));
                    g.setColour (c.withMultipliedAlpha (v == synth::Arp::accent ? 1.0f : 0.75f));
                    g.fillRoundedRectangle (bar, 2.0f);
                }
                if (i == snap.now)
                {
                    g.setColour (palette::text.withAlpha (0.9f));
                    g.drawRoundedRectangle (cell.expanded (1.0f), 3.0f, 1.5f);
                }
            }
            g.setColour (palette::textDim.withMultipliedAlpha (alpha));
            g.setFont (DieslLookAndFeel::font (9.5f, true));
            for (int i = 0; i < synth::Arp::maxSteps; i += 4)
                g.drawText (juce::String (i + 1), cellBounds (i, r).withY (labels.getY()).withHeight (labels.getHeight()).toNearestInt(),
                            juce::Justification::centred);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int i = cellAt (e.position);
            if (i < 0)
                return;
            const int current = juce::roundToInt (steps[(size_t) i]->convertFrom0to1 (steps[(size_t) i]->getValue()));
            painting = e.mods.isPopupMenu() ? (int) synth::Arp::rest : (current + 1) % 3;
            set (i);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (const int i = cellAt (e.position); i >= 0 && painting >= 0)
                set (i);
        }
        void mouseUp (const juce::MouseEvent&) override { painting = -1; }

    private:
        struct Snapshot
        {
            std::array<int, synth::Arp::maxSteps> value {};
            int count = 16, now = -1;
            float gate = 0.5f;
            bool on = false;
            bool operator!= (const Snapshot& o) const
            {
                return value != o.value || count != o.count || now != o.now || std::abs (gate - o.gate) > 0.005f || on != o.on;
            }
        };
        Snapshot read() const
        {
            using I = SynthModule::ids;
            Snapshot snap;
            for (int i = 0; i < synth::Arp::maxSteps; ++i)
                snap.value[(size_t) i] = juce::roundToInt (state.getRawParameterValue (I::arpStep[i])->load());
            snap.count = juce::roundToInt (state.getRawParameterValue (I::arpSteps)->load());
            snap.gate = state.getRawParameterValue (I::arpGate)->load();
            snap.on = state.getRawParameterValue (I::arpOn)->load() > 0.5f;
            snap.now = snap.on ? module.getArpStep() : -1;
            return snap;
        }
        juce::Rectangle<float> cellBounds (int i, juce::Rectangle<float> r) const
        {
            const float gap = 3.0f, w = (r.getWidth() - gap * (synth::Arp::maxSteps - 1)) / synth::Arp::maxSteps;
            return { r.getX() + (float) i * (w + gap), r.getY(), w, r.getHeight() };
        }
        int cellAt (juce::Point<float> p) const
        {
            const auto r = getLocalBounds().toFloat().reduced (6.0f, 6.0f);
            if (p.x < r.getX() || p.x >= r.getRight())
                return -1;
            return juce::jlimit (0, synth::Arp::maxSteps - 1, (int) ((p.x - r.getX()) / r.getWidth() * synth::Arp::maxSteps));
        }
        void set (int i)
        {
            auto* param = steps[(size_t) i];
            const float to = param->convertTo0to1 ((float) painting);
            if (std::abs (param->getValue() - to) < 1.0e-4f)
                return;
            param->beginChangeGesture();
            param->setValueNotifyingHost (to);
            param->endChangeGesture();
            repaint();
        }
        void timerCallback() override
        {
            if (const auto snap = read(); snap != last)
            {
                last = snap;
                repaint();
            }
        }

        juce::AudioProcessorValueTreeState& state;
        const SynthModule& module;
        juce::Colour colour;
        std::array<juce::RangedAudioParameter*, synth::Arp::maxSteps> steps {};
        Snapshot last;
        int painting = -1;
    };

    // A titled box on the page: a picture, a few lines of menus and switches, then its knobs.
    class Section : public juce::Component
    {
    public:
        Section (juce::AudioProcessorValueTreeState& s, const SynthModule& m, const juce::String& t, juce::Colour c)
            : state (s), module (m), title (t), colour (c) {}

        void knob (const char* id, const char* label)
        {
            addAndMakeVisible (knobs.add (new Knob (state, id, label, colour, module.getHelp (id))));
        }
        void choice (int line, const char* id, const juce::StringArray& items)
        {
            auto* box = styledBox (boxes.add (new juce::ComboBox()));
            box->addItemList (items, 1);
            box->setTooltip (module.getHelp (id));
            boxAttachments.add (new juce::AudioProcessorValueTreeState::ComboBoxAttachment (state, id, *box));
            add (line, box);
        }
        void toggle (int line, const char* id, const char* label)
        {
            auto* b = buttons.add (new OnOffButton (label));
            b->setTooltip (module.getHelp (id));
            buttonAttachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (state, id, *b));
            add (line, b);
        }
        void picture (std::unique_ptr<juce::Component> c, int height)
        {
            pic = std::move (c);
            picHeight = height;
            addAndMakeVisible (*pic);
        }
        int numLines() const { return (int) lines.size(); }
        int pictureHeight() const { return pic != nullptr ? picHeight : 0; }
        // Lines and picture this section shares with its row, so the knobs line up.
        int rowLines = 0, rowPicture = 0;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::panelRaised.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (palette::outline);
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            auto head = getLocalBounds().reduced (12, 8).removeFromTop (18);
            g.setColour (colour);
            g.fillRoundedRectangle (head.removeFromLeft (4).toFloat().reduced (0.0f, 2.0f), 2.0f);
            head.removeFromLeft (8);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (12.5f, true));
            g.drawText (title, head, juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 8);
            r.removeFromTop (24);
            if (rowPicture > 0)
            {
                auto p = r.removeFromTop (rowPicture);
                if (pic != nullptr)
                    pic->setBounds (p);
                r.removeFromTop (8);
            }
            for (int l = 0; l < rowLines; ++l)
            {
                auto line = r.removeFromTop (28);
                r.removeFromTop (6);
                if (l >= (int) lines.size())
                    continue;
                const int count = (int) lines[(size_t) l].size();
                const int w = (line.getWidth() - 6 * (count - 1)) / std::max (1, count);
                for (auto* c : lines[(size_t) l])
                {
                    c->setBounds (line.removeFromLeft (w));
                    line.removeFromLeft (6);
                }
            }
            Knob::layoutRow (knobs, r);
        }

    private:
        void add (int line, juce::Component* c)
        {
            if ((int) lines.size() <= line)
                lines.resize ((size_t) line + 1);
            lines[(size_t) line].push_back (c);
            addAndMakeVisible (c);
        }

        juce::AudioProcessorValueTreeState& state;
        const SynthModule& module;
        juce::String title;
        juce::Colour colour;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<juce::ComboBox> boxes;
        juce::OwnedArray<OnOffButton> buttons;
        juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> boxAttachments;
        juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachments;
        std::vector<std::vector<juce::Component*>> lines;
        std::unique_ptr<juce::Component> pic;
        int picHeight = 0;
    };

    // Three rows: the sources and the arp, the filter and envelopes, then modulation, voicing and the effects
    // (docs/UI.md: no empty boxes, sections in a row share their lines so the knobs line up).
    class SynthPage : public juce::Component
    {
    public:
        SynthPage (juce::AudioProcessorValueTreeState& s, const SynthModule& m)
        {
            using I = SynthModule::ids;
            const juce::Colour pink (SynthModule::info.colour), violet (0xff9b7bff), cyan (0xff4fd6e8), amber (0xfff5a524);
            for (int o = 0; o < 2; ++o)
            {
                auto* osc = section (0, s, m, o == 0 ? "OSC 1" : "OSC 2", pink, 7);
                osc->picture (std::make_unique<OscPicture> (s, m, o, pink), 64);
                osc->toggle (0, I::oscOn[o], o == 0 ? "OSC 1" : "OSC 2");
                osc->choice (0, I::wave[o], SynthModule::waveNames());
                osc->choice (0, I::table[o], Wavetables::names());
                osc->knob (I::octave[o], "Octave");
                osc->knob (I::semi[o], "Semi");
                osc->knob (I::fine[o], "Fine");
                osc->knob (I::shape[o], "Shape");
                osc->knob (I::oscUnison[o], "Unison");
                osc->knob (I::oscDetune[o], "Detune");
                osc->knob (I::level[o], "Level");
            }
            auto* arpeggio = section (0, s, m, "ARP", amber, 7);
            arpeggio->picture (std::make_unique<ArpGrid> (s, m, amber), 64);
            arpeggio->toggle (0, I::arpOn, "ARP");
            arpeggio->toggle (0, I::arpHold, "HOLD");
            arpeggio->choice (0, I::arpMode, SynthModule::arpModeNames());
            arpeggio->choice (0, I::arpDivision, SynthModule::arpDivisionNames());
            arpeggio->knob (I::arpOctaves, "Octaves");
            arpeggio->knob (I::arpGate, "Gate");
            arpeggio->knob (I::arpSteps, "Steps");

            auto* extra = section (1, s, m, "SUB / NOISE", pink, 2);
            extra->picture (std::make_unique<SubNoisePicture> (s, m, pink), 48);
            extra->knob (I::sub, "Sub");
            extra->knob (I::noise, "Noise");

            auto* filter = section (1, s, m, "FILTER", cyan, 5);
            filter->picture (std::make_unique<FilterPicture> (s, m, cyan), 48);
            filter->choice (0, I::filterType, { "Low-pass", "High-pass", "Band-pass" });
            filter->knob (I::cutoff, "Cutoff");
            filter->knob (I::resonance, "Reso");
            filter->knob (I::drive, "Drive");
            filter->knob (I::keyTrack, "Key");
            filter->knob (I::envAmount, "Env");
            auto* fenv = section (1, s, m, "FILTER ENVELOPE", cyan, 4);
            fenv->picture (std::make_unique<EnvPicture> (s, m, cyan, true), 48);
            fenv->knob (I::fAttack, "Attack");
            fenv->knob (I::fDecay, "Decay");
            fenv->knob (I::fSustain, "Sustain");
            fenv->knob (I::fRelease, "Release");
            auto* amp = section (1, s, m, "AMP", amber, 6);
            amp->picture (std::make_unique<EnvPicture> (s, m, amber, false), 48);
            amp->knob (I::attack, "Attack");
            amp->knob (I::decay, "Decay");
            amp->knob (I::sustain, "Sustain");
            amp->knob (I::release, "Release");
            amp->knob (I::velocity, "Velocity");
            amp->knob (I::volume, "Volume");

            for (int i = 0; i < 2; ++i)
            {
                auto* lfo = section (2, s, m, i == 0 ? "LFO 1" : "LFO 2", violet, 3);
                lfo->picture (std::make_unique<LfoPicture> (s, m, i, violet), 48);
                lfo->choice (0, I::lfoShape[i], { "Sine", "Triangle", "Square", "Random" });
                lfo->choice (0, I::lfoTarget[i], { "Pitch", "Cutoff", "Shape", "Volume", "Pan" });
                lfo->toggle (1, I::lfoSync[i], "SYNC");
                lfo->choice (1, I::lfoDivision[i], SynthModule::lfoDivisionNames());
                lfo->knob (I::lfoRate[i], "Rate");
                lfo->knob (I::lfoAmount[i], "Amount");
            }
            auto* voice = section (2, s, m, "VOICES", violet, 3);
            voice->picture (std::make_unique<VoicesPicture> (s, m, violet), 48);
            voice->choice (0, I::mode, { "Poly", "Mono", "Legato" });
            voice->knob (I::width, "Width");
            voice->knob (I::glide, "Glide");
            auto* fx = section (2, s, m, "EFFECTS", juce::Colour (ReverbModule::info.colour), 5);
            fx->picture (std::make_unique<EffectsPicture> (s, m, juce::Colour (ReverbModule::info.colour)), 48);
            fx->toggle (0, ChorusModule::ids::on, "CHORUS");
            fx->toggle (0, DelayModule::ids::on, "DELAY");
            fx->toggle (0, ReverbModule::ids::on, "REVERB");
            fx->choice (1, DelayModule::ids::division, DelayModule::divisionNames());
            fx->knob (ChorusModule::ids::mix, "Chorus");
            fx->knob (DelayModule::ids::feedback, "Repeats");
            fx->knob (DelayModule::ids::mix, "Delay");
            fx->knob (ReverbModule::ids::size, "Size");
            fx->knob (ReverbModule::ids::mix, "Reverb");

            for (auto& row : rows)
            {
                int lines = 0, picture = 0;
                for (auto& [sec, weight] : row)
                {
                    lines = std::max (lines, sec->numLines());
                    picture = std::max (picture, sec->pictureHeight());
                }
                for (auto& [sec, weight] : row)
                {
                    sec->rowLines = lines;
                    sec->rowPicture = picture;
                }
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();
            int fixed = 0;
            for (auto& row : rows)
                fixed += height (row);
            const int gap = std::max (8, (r.getHeight() - fixed) / 2);
            for (auto& row : rows)
            {
                auto line = r.removeFromTop (height (row));
                r.removeFromTop (gap);
                int total = 0;
                for (auto& [sec, weight] : row)
                    total += weight;
                const int room = line.getWidth() - 10 * ((int) row.size() - 1);
                for (auto& [sec, weight] : row)
                {
                    sec->setBounds (line.removeFromLeft (room * weight / total));
                    line.removeFromLeft (10);
                }
            }
        }

    private:
        Section* section (int row, juce::AudioProcessorValueTreeState& s, const SynthModule& m, const char* title, juce::Colour c, int weight)
        {
            auto* sec = sections.add (new Section (s, m, title, c));
            addAndMakeVisible (sec);
            rows[(size_t) row].push_back ({ sec, weight });
            return sec;
        }
        static int height (const std::vector<std::pair<Section*, int>>& row)
        {
            const auto* sec = row.front().first;
            return 16 + 24 + (sec->rowPicture > 0 ? sec->rowPicture + 8 : 0) + sec->rowLines * 34 + Knob::rowHeight;
        }

        juce::OwnedArray<Section> sections;
        std::array<std::vector<std::pair<Section*, int>>, 3> rows;
    };
} // namespace

std::unique_ptr<juce::Component> SynthModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    return std::make_unique<SynthPage> (state, *this);
}

} // namespace diesl
