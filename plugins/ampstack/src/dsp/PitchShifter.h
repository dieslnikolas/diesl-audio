#pragma once

#include <algorithm>
#include <vector>

#include "shared/core/Biquad.h"

namespace ampstack
{

// The Pitch block: -12..+12 semitones, with Dry / Wet, Tone (a low-pass on the shifted sound) and Glide.
//
// A delay line read at the pitch ratio: the read head runs faster (up) or slower (down) than the write
// head, so its delay drifts. Before it leaves the allowed range the head jumps by a whole number of
// periods of the input and the jump is crossfaded. The jump length is chosen by normalised
// cross-correlation (with sub-sample refinement), so on a held note the two heads are in phase and the
// splice is inaudible. This keeps every harmonic of a single note exact and plays the pick attack as it
// came in, only resampled: an octave down sounds like the same string an octave lower (a bass), not like
// a guitar with a sub added. Chords splice at a compromise lag and get a slight chorus at large intervals.
//
// Jumps are at least 13 ms (two periods of a mid note rather than one), crossfaded over half the jump:
// half as many splices as jumping single periods, measured as half the pitch wobble (issue #17). The delay
// floats between about 4 and 30 ms on a sustained low note; silence and new pick attacks pull the head to
// about 10.6 ms, so attacks come out after that at every interval. That is the latency reported to the
// host, and the dry part of Dry / Wet is delayed by the same so both line up. No allocation after prepare;
// the lag search runs only when a splice is due.
//
// Fast (AmpStack's Low latency mode, issue #28): jumps of a single period and 2 ms crossfades. Attacks come
// out after about 3.3 ms and a held note floats only between about 2 ms and one period of it above that,
// for about twice the pitch wobble on sustained notes.
class PitchShifter
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();

    // semitones is the target position; with steps on it snaps to whole semitones. glideMs is how long
    // a move from one position to the next takes (0 = jump). toneHz low-passes the shifted sound (20 kHz
    // and above: open).
    void process (float* data, int numSamples, float semitones, float mix, bool steps = true, float glideMs = 0.0f,
                  float toneHz = 20000.0f);

    // Delay of the dry part and of pick attacks in the shifted sound, for the host.
    int latencySamples() const { return dryDelay; }

    // Fast: the low-latency setting. Safe to call between blocks on the audio thread (no allocation);
    // the shifter starts over when it changes.
    void setFast (bool on);
    bool isFast() const { return fast; }

    // Where the shift currently is (follows the glide), for the UI.
    float currentSemitones() const { return position; }

    // The delay of the shifted sound right now, and its range, in milliseconds.
    double delayMs() const { return delayA * 1000.0 / rate; }
    double minDelayMs() const { return minDelay * 1000.0 / rate; }

    // For comparing renders: the crossfade of a jump as a share of the jump (0 = a fixed 4 ms), and the
    // shortest jump. Call after prepare.
    void setFadeShare (double share) { fadeShare = share; }
    void setMinJumpMs (double ms)
    {
        minLagSamples = std::max (4, (int) (ms * rate / 1000.0));
        dryDelay = std::min ((int) std::lround (attackDelay()), (int) dryRing.size() - 1);
    }

    // A held note's delay in the last process() call, lowest and highest, in milliseconds (for tests).
    double heldMinMs() const { return heldMin * 1000.0 / rate; }
    double heldMaxMs() const { return heldMax * 1000.0 / rate; }

private:
    float read (double delay) const;
    double attackDelay() const { return minDelay + 0.5 * minLagSamples; }
    void configure(); // the timing that depends on rate and fast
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
    double fadeShare = 0.5;

    std::vector<float> dryRing;
    int dryDelay = 0, dryMask = 0;
    float lastTone = -1.0f;
    bool toneOn = false;
    diesl::Biquad tone1, tone2;

    float fastEnv = 0.0f, slowEnv = 0.0f, fastCoef = 0.0f, slowCoef = 0.0f;
    int onsetHold = 0, onsetHoldSamples = 0;
    bool fast = false;
    double acceptScore = 0.97;
    double heldMin = 0.0, heldMax = 0.0;
};

} // namespace ampstack
