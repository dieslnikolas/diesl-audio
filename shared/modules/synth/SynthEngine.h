#pragma once

#include "SynthDsp.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace diesl::synth
{

enum class LfoShape { sine, triangle, square, random };
enum class LfoTarget { pitch, cutoff, shape, volume, pan };
enum class VoiceMode { poly, mono, legato };

// Everything the knobs set, as plain values. The module fills it from the parameters before each block.
struct Settings
{
    struct Osc
    {
        Wave wave = Wave::saw;
        int table = 0;
        float shape = 0.0f, octave = 0.0f, semitones = 0.0f, cents = 0.0f, level = 0.8f;
        bool on = true;
        int unison = 1;       // copies of the oscillator per note
        float detune = 12.0f; // cents between the outermost unison copies and the note
    };
    struct Env
    {
        float attack = 3.0f, decay = 300.0f, sustain = 0.8f, release = 250.0f; // ms, sustain 0..1
    };
    struct Lfo
    {
        LfoShape shape = LfoShape::sine;
        LfoTarget target = LfoTarget::pitch;
        float rate = 5.0f; // Hz, or the note length when synced
        bool sync = false;
        float beats = 1.0f; // the synced cycle in quarter notes
        float amount = 0.0f;
    };

    Osc osc[2] { {}, { Wave::saw, 0, 0.0f, 0.0f, 0.0f, 7.0f, 0.5f, true, 1, 12.0f } };
    float sub = 0.0f, noise = 0.0f;
    FilterType filter = FilterType::lowPass;
    float cutoff = 6000.0f, resonance = 0.15f, drive = 0.0f, keyTrack = 0.5f, envAmount = 0.0f; // envAmount in semitones
    Env amp, filterEnv { 3.0f, 400.0f, 0.5f, 300.0f };
    float velocity = 0.5f; // how much the velocity changes the level
    Lfo lfo[2] { {}, { LfoShape::sine, LfoTarget::cutoff, 0.3f, false, 4.0f, 0.0f } };
    VoiceMode mode = VoiceMode::poly;
    float width = 0.6f, glide = 0.0f; // glide in ms
    float volume = 1.0f; // gain
};

// The voices: 8 notes (or one, in Mono / Legato), each with up to 8 unison copies per oscillator, sub and noise,
// through a stereo state-variable filter. Plays MIDI note on / off, pitch bend (+-2 semitones) and the sustain pedal.
//
// No clicks by construction: oscillators run freely (a note never resets their phase), envelopes start from where
// they are, a stolen voice keeps its level and glides on, and knob values are smoothed. Idle voices are skipped
// and their filters cleared, so a silent synth costs nothing and leaves no denormals behind. Real-time safe.
class Engine
{
public:
    static constexpr int maxVoices = 8, maxUnison = 8, controlRate = 16;

    void prepare (double sampleRate);
    void reset();
    void handleMidi (const juce::MidiMessage&);
    // Poly, Mono or Legato; a change lets the old notes ring out and starts the new mode clean. render() takes the
    // mode from its settings too, but MIDI that comes before the first block needs it set already.
    void setMode (VoiceMode);
    // Adds the voices to left / right (which the caller cleared).
    void render (float* left, float* right, int numSamples, const Settings&, double bpm);

    int activeVoices() const;
    // The unison copies' offsets in units of Detune (-1..1, symmetric around the note; 0 for one copy).
    static float unisonSpread (int index, int count) { return count <= 1 ? 0.0f : 2.0f * (float) index / (float) (count - 1) - 1.0f; }
    // The LFOs right now (-1..1) and where they are in their cycle (0..1), for the page.
    float lfoValue (int i) const { return lfoOut[i]; }
    float lfoPhaseNow (int i) const { return (float) lfoPhase[i]; }
    // The newest sounding note's envelopes, for the page (audio thread; the module publishes them).
    struct EnvelopeView
    {
        int ampStage = 0, filterStage = 0; // Adsr::Stage: idle, attack, decay, sustain, release
        float ampLevel = 0.0f, filterLevel = 0.0f;
    };
    EnvelopeView newestEnvelopes() const;

private:
    struct Voice
    {
        int note = -1;
        float velocity = 0.0f, velocityGain = 0.0f;
        float pitch = 60.0f, targetPitch = 60.0f; // semitones, glides towards the target
        bool held = false, sustained = false;
        uint32_t age = 0;
        Adsr amp, filterEnv;
        Svf filter[2];
        float phase[2][maxUnison] {}, subPhase = 0.0f;
        Noise noise;
        bool isActive() const { return amp.isActive(); }
    };

    void noteOn (int note, float velocity);
    void noteOff (int note);
    void startVoice (Voice&, int note, float velocity, bool retrigger);
    void renderVoice (Voice&, float* left, float* right, int numSamples, const Settings&, const float* lfo);
    void advanceLfos (const Settings&, double bpm, int numSamples);
    Voice* findVoice();

    double rate = 48000.0;
    VoiceMode mode = VoiceMode::poly;
    Voice voices[maxVoices];
    uint32_t ageCounter = 0;
    int heldNotes[16] {};
    int numHeld = 0;
    bool sustainPedal = false;
    float bend = 0.0f, bendSmoothed = 0.0f; // semitones
    double lfoPhase[2] {};
    float lfoRandom[2] {}, lfoOut[2] {};
    Noise lfoNoise;
    // Knob values smoothed per control tick (about 5 ms), so turning one does not step.
    struct Smoothed
    {
        float cutoff = 6000.0f, resonance = 0.15f, drive = 0.0f, level[2] {}, shape[2] {}, sub = 0.0f, noise = 0.0f, width = 0.6f,
              detune[2] {}, volume = 1.0f;
    } smooth;
    bool firstBlock = true;
};

} // namespace diesl::synth
