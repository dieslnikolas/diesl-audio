#pragma once

#include <vector>

namespace ampstack
{

// Whammy-style pitch shift (Pitch > Shift): -12..+12 semitones, stepped or free, with glide.
//
// A delay line read at the pitch ratio: the read head runs faster (up) or slower (down) than the write
// head, so its delay drifts. Before it leaves the allowed range the head jumps by a whole number of
// periods of the input and the jump is crossfaded. The jump length is chosen by normalised
// cross-correlation (with sub-sample refinement), so on a held note the two heads are in phase and the
// splice is inaudible. Unlike the band shifter this keeps every harmonic of a single note exact (no
// unresolved partials beating inside a band) and plays the pick attack as it came in, only resampled.
// Chords splice at a compromise lag and get a slight chorus at large intervals, like the hardware.
//
// The delay stays between about 4 ms and 4 ms plus one period of the note (12 ms on a low E), so the
// latency is about 3-12 ms, lower on high notes. Silence and new pick attacks pull a downshift back to
// the shortest delay. No allocation after prepare; the lag search runs only when a splice is due.
class PitchShifter
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();

    // semitones is the target position; with steps on it snaps to whole semitones. glideMs is how long
    // a move from one position to the next takes (0 = jump).
    void process (float* data, int numSamples, float semitones, float mix, bool steps = true, float glideMs = 0.0f);

    // Where the shift currently is (follows the glide), for the UI.
    float currentSemitones() const { return position; }

    // The delay of the shifted sound right now, and its range, in milliseconds.
    double delayMs() const { return delayA * 1000.0 / rate; }
    double minDelayMs() const { return minDelay * 1000.0 / rate; }

private:
    float read (double delay) const;
    double findLag (double delay, int minLag, int maxLag, int direction, double& score);
    void startSplice (double newDelay, double maxFade);

    double rate = 48000.0;
    std::vector<float> ring, scratch, scores;
    int mask = 0, window = 0, minLagSamples = 0, maxLagSamples = 0, fadeSamples = 0, shortFade = 0;
    long long writePos = 0;
    double minDelay = 0.0;

    double delayA = 0.0, delayB = 0.0, fade = 0.0, fadeStep = 0.0;
    bool fading = false;
    int searchCountdown = 0;

    float position = 0.0f, target = 0.0f, glideStep = 0.0f;
    double ratio = 1.0;
    bool fresh = true;

    float fastEnv = 0.0f, slowEnv = 0.0f, fastCoef = 0.0f, slowCoef = 0.0f;
    int onsetHold = 0;
};

} // namespace ampstack
