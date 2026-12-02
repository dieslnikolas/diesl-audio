#pragma once

#include "DrumKit.h"

#include <atomic>

namespace diesl::drums
{

// A pad's knobs as the engine takes them.
struct PadSettings
{
    bool on = true;
    float gain = 1.0f;  // linear
    float pan = 0.0f;   // -1 left .. 1 right (the close mic; the overheads and room get a balance)
    float tune = 0.0f;  // semitones
    float decay = 1.0f; // 1: the hit rings as recorded; lower fades it out sooner
};

struct MixSettings
{
    std::array<PadSettings, numPieces> pads;
    float overheads = 1.0f, room = 1.0f, master = 1.0f; // linear
};

// Plays the kit: up to 64 hits at once, each a recorded sample picked by velocity (with round robin), resampled to the
// host's rate and tuned, mixed from its close, overhead and room stems. Hits of a choke group cut each other off.
// Real-time safe: no allocation, no locks. The kit must stay alive and unchanged while it is set.
class Engine
{
public:
    static constexpr int maxVoices = 64;
    // Ringing copies of one hit at most; a new one fades the oldest out.
    static constexpr int maxPerHit = 4;

    void prepare (double sampleRate);
    void reset();
    // A different kit (or generation of it) stops every voice: their samples belong to the old one.
    void setKit (const Kit* kit, int generation);
    const Kit* getKit() const { return kit; }

    // velocity 0..1; notes outside the map are ignored.
    void noteOn (int note, float velocity, const MixSettings&);
    void trigger (Hit, float velocity, const MixSettings&);
    void render (float* left, float* right, int numSamples, const MixSettings&);

    int activeVoices() const;
    // The sample the last hit of this kind played, -1 before any (the tests check velocity layers and round robin).
    int lastPick (Hit h) const { return lastPicks[(size_t) h]; }
    // Counts up with every hit of a piece, for the pads' flash (read from the message thread).
    std::array<std::atomic<int>, numPieces> hitCounts {};

private:
    struct Voice
    {
        const Sample* sample = nullptr;
        Hit hit = Hit::kick;
        bool hasClose = true;
        double position = 0.0, step = 1.0;
        float gain = 1.0f;          // velocity
        float env = 1.0f, envCoef = 1.0f;
        int hold = 0;               // samples before the decay starts
        float fade = 1.0f, fadeStep = 0.0f; // choke / steal fade-out
        juce::uint32 age = 0;
        bool active = false;
    };
    void startFade (Voice&, float seconds);

    std::array<Voice, maxVoices> voices;
    std::array<int, numHits> lastPicks {};
    const Kit* kit = nullptr;
    int kitGeneration = -1;
    double sampleRate = 48000.0;
    juce::uint32 counter = 0;
    juce::Random random { 0x5eed };
};

} // namespace diesl::drums
