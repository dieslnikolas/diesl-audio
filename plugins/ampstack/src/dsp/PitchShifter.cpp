#include "PitchShifter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ampstack
{

namespace
{
    constexpr double fadeMs = 4.0;     // the crossfade of a jump (and so the shortest delay)
    constexpr double windowMs = 12.0;  // correlation window: a whole period of a low E, mostly already played
    constexpr double minLagMs = 13.0;  // shortest jump; mid and high notes jump by several periods
    constexpr double maxLagMs = 30.0;  // longest jump: two periods of a low E (or drop D), the common period of most chords
    constexpr double shortFadeMs = 1.5; // jumps over silence or just before a pick attack
    constexpr double accept = 0.97;    // a downshift jumps early only to a lag this well matched
    constexpr double onsetHoldMs = 50.0; // after an attack, the next one counts this much later at the earliest

    // Fast: the shortest jump is a high note's single period, the crossfade half as long, and the head sits
    // closer to where an attack must start.
    constexpr double fastFadeMs = 2.0, fastMinLagMs = 2.5, fastOnsetHoldMs = 25.0, fastShortFadeMs = 0.7;
    // A downshift jumps back as soon as a lag matches this well, and at the latest after 20 ms (a period of
    // anything above 50 Hz): a real DI rarely matches 0.97, so it used to float up to the 30 ms limit.
    constexpr double fastAccept = 0.85, fastMaxLagMs = 20.0;
} // namespace

void PitchShifter::configure()
{
    const auto samples = [this] (double ms) { return (int) std::lround (ms * rate / 1000.0); };
    fadeSamples = std::max (8, samples (fast ? fastFadeMs : fadeMs));
    minLagSamples = std::max (4, samples (fast ? fastMinLagMs : minLagMs));
    onsetHoldSamples = samples (fast ? fastOnsetHoldMs : onsetHoldMs);
    shortFade = samples (fast ? fastShortFadeMs : shortFadeMs);
    maxLagSamples = samples (fast ? fastMaxLagMs : maxLagMs);
    acceptScore = fast ? fastAccept : accept;
    minDelay = fadeSamples + 4.0;
    dryDelay = std::min ((int) std::lround (attackDelay()), (int) dryRing.size() - 1);
}

void PitchShifter::setFast (bool on)
{
    if (on == fast)
        return;
    fast = on;
    configure();
    reset();
}

void PitchShifter::prepare (double sampleRate, int)
{
    rate = sampleRate;
    const auto samples = [sampleRate] (double ms) { return (int) std::lround (ms * sampleRate / 1000.0); };
    window = std::max (8, samples (windowMs) / 8 * 8); // a multiple of 8 for the vectorised correlation
    maxLagSamples = samples (maxLagMs); // the longest of both settings: the buffers are sized for it
    // The dry ring holds the longer (normal) delay, so switching to fast and back never allocates.
    const double normalAttack = std::max (8, samples (fadeMs)) + 4.0 + 0.5 * std::max (4, samples (minLagMs));

    int size = 1;
    while (size < (int) (sampleRate * 0.25))
        size <<= 1;
    ring.assign ((size_t) size, 0.0f);
    mask = size - 1;
    scratch.assign ((size_t) (maxLagSamples + window + 16), 0.0f);
    scores.assign ((size_t) (maxLagSamples + 1), 0.0f);
    dryRing.assign (256, 0.0f);
    while ((double) dryRing.size() <= normalAttack + 1.0)
        dryRing.resize (dryRing.size() * 2);
    dryMask = (int) dryRing.size() - 1;
    configure();
    fadeShare = 0.5;
    lastTone = -1.0f;

    fastCoef = 1.0f - (float) std::exp (-1.0 / (0.005 * sampleRate));
    slowCoef = 1.0f - (float) std::exp (-1.0 / (0.1 * sampleRate));
    reset();
}

void PitchShifter::reset()
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    std::fill (dryRing.begin(), dryRing.end(), 0.0f);
    tone1.reset();
    tone2.reset();
    writePos = 0;
    delayA = delayB = attackDelay();
    fading = false;
    fade = fadeStep = 0.0;
    searchCountdown = 0;
    fresh = true;
    fastEnv = slowEnv = 0.0f;
    onsetHold = 0;
}

float PitchShifter::read (double delay) const
{
    // 4-point Hermite: flat enough up to the top of a guitar's range, cheap, no zipper on glides.
    const double pos = (double) (writePos - 1) - delay;
    const double base = std::floor (pos);
    const float t = (float) (pos - base);
    const auto i = (long long) base;
    const float y0 = ring[(size_t) ((i - 1) & mask)], y1 = ring[(size_t) (i & mask)];
    const float y2 = ring[(size_t) ((i + 1) & mask)], y3 = ring[(size_t) ((i + 2) & mask)];
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

double PitchShifter::findLag (double delay, int minLag, int maxLag, int direction, double& score)
{
    // The stretch the current head is about to crossfade over, plus what it played just before (a short
    // window alone matches any smooth low note at almost any lag), compared with the same stretch
    // minLag..maxLag samples later (direction +1, the delay shrinks) or earlier (-1, it grows).
    const long long p = writePos - (long long) std::ceil (delay) - 1 + fadeSamples - window;
    const long long start = direction > 0 ? p : p - maxLag;
    const int length = maxLag + window;
    for (int k = 0; k < length; ++k)
        scratch[(size_t) k] = ring[(size_t) ((start + k) & mask)];

    const float* ref = scratch.data() + (direction > 0 ? 0 : maxLag);
    float refEnergy = 0.0f;
    for (int k = 0; k < window; ++k)
        refEnergy += ref[k] * ref[k];

    auto correlation = [&] (int lag)
    {
        const float* c = direction > 0 ? ref + lag : ref - lag;
        float ab[8] {}, bb[8] {};
        for (int k = 0; k < window; k += 8)
            for (int j = 0; j < 8; ++j)
            {
                ab[j] += ref[k + j] * c[k + j];
                bb[j] += c[k + j] * c[k + j];
            }
        float sab = 0.0f, sbb = 0.0f;
        for (int j = 0; j < 8; ++j)
        {
            sab += ab[j];
            sbb += bb[j];
        }
        return (double) sab / std::sqrt ((double) refEnergy * sbb + 1.0e-20);
    };

    score = -2.0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        scores[(size_t) lag] = (float) correlation (lag);
        score = std::max (score, (double) scores[(size_t) lag]);
    }
    // The shortest jump that is a peak and nearly as good as the best: one period rather than two keeps
    // the delay (latency) down and splices the same.
    int best = -1, top = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        const float c = scores[(size_t) lag];
        if (c >= scores[(size_t) top])
            top = lag;
        const bool peak = lag > minLag && lag < maxLag && c >= scores[(size_t) lag - 1] && c >= scores[(size_t) lag + 1];
        if (best < 0 && peak && c >= score - 0.005)
            best = lag;
    }
    if (best < 0)
        best = top;
    score = scores[(size_t) best];
    if (best <= minLag || best >= maxLag)
        return best;

    // Sub-sample peak: an integer lag is up to half a sample off the period, which high harmonics hear.
    const double cm = correlation (best - 1), c0 = correlation (best), cp = correlation (best + 1);
    const double curve = cm - 2.0 * c0 + cp;
    return best + (curve < 0.0 ? std::clamp (0.5 * (cm - cp) / curve, -0.5, 0.5) : 0.0);
}

void PitchShifter::startSplice (double newDelay, double maxFade)
{
    delayB = newDelay;
    if (fadeShare > 0.0 && maxFade >= fadeSamples)
        maxFade = std::max (maxFade, fadeShare * std::abs (delayB - delayA));
    const double drift = std::abs (1.0 - ratio);
    // Both heads keep drifting during the fade: the new one must not reach the next jump point, and on
    // an upshift the old one must not run into the write head.
    double room = drift > 1.0e-9 ? 0.9 * std::abs (delayB - delayA) / drift : 1.0e9;
    if (ratio > 1.0)
        room = std::min (room, (std::min (delayA, delayB) - 3.0) / (ratio - 1.0));
    fadeStep = 1.0 / std::max (8.0, std::min (maxFade, room));
    fade = 0.0;
    fading = true;
}

void PitchShifter::process (float* data, int numSamples, float semitones, float mix, bool steps, float glideMs, float toneHz)
{
    if (toneHz != lastTone)
    {
        // Two gentle low-passes, like a bass amp's treble rolled off: 24 dB/octave without a resonant bump.
        toneOn = toneHz < 19900.0f;
        if (toneOn)
        {
            tone1.set (diesl::Biquad::Type::lowPass, rate, toneHz, 0.6);
            tone2.set (diesl::Biquad::Type::lowPass, rate, std::min (toneHz * 1.4, 0.45 * rate), 0.7);
        }
        if (lastTone < 0.0f || ! toneOn)
        {
            tone1.reset();
            tone2.reset();
        }
        lastTone = toneHz;
    }

    const float wanted = std::clamp (steps ? std::round (semitones) : semitones, -12.0f, 12.0f);
    if (fresh)
    {
        position = target = wanted;
        ratio = std::exp2 (position / 12.0);
        fresh = false;
    }
    if (wanted != target)
    {
        target = wanted;
        const float glideSamples = glideMs * (float) rate / 1000.0f;
        glideStep = glideSamples > 1.0f ? std::abs (target - position) / glideSamples : 1000.0f;
    }

    const double maxDelay = (double) (mask - 4);
    heldMin = 1.0e9;
    heldMax = 0.0;
    for (int i = 0; i < numSamples; ++i)
    {
        if (position != target)
        {
            position = target > position ? std::min (target, position + glideStep) : std::max (target, position - glideStep);
            ratio = std::exp2 (position / 12.0);
        }

        const float x = data[i];
        // Energy over 5 ms against 100 ms: a jump of 8 dB is a new pick attack, not a chord's beating.
        const float energy = x * x;
        fastEnv += fastCoef * (energy - fastEnv);
        slowEnv += slowCoef * (energy - slowEnv);
        const bool onset = onsetHold == 0 && fastEnv > 6.0f * slowEnv + 1.0e-6f;
        if (onset)
            onsetHold = onsetHoldSamples;
        else if (onsetHold > 0)
            --onsetHold;

        ring[(size_t) (writePos & mask)] = x;
        ++writePos;

        float y;
        const double drift = 1.0 - ratio;
        if (fading)
        {
            const float g = 0.5f - 0.5f * std::cos (std::numbers::pi_v<float> * (float) fade);
            y = read (delayA) + g * (read (delayB) - read (delayA));
            delayA = std::clamp (delayA + drift, 3.0, maxDelay);
            delayB = std::clamp (delayB + drift, 3.0, maxDelay);
            fade += fadeStep;
            if (fade >= 1.0)
            {
                fading = false;
                delayA = delayB;
            }
        }
        else
        {
            y = read (delayA);
            delayA = std::clamp (delayA + drift, 3.0, maxDelay);

            if (ratio > 1.0 && delayA <= minDelay)
            {
                double score;
                startSplice (delayA + findLag (delayA, minLagSamples, maxLagSamples, -1, score), fadeSamples);
            }
            else if (std::abs (delayA - std::max (minDelay, ratio * attackDelay())) > shortFade && (onset || slowEnv < 1.0e-8f))
            {
                // A pick attack is coming in (or nothing is playing): what the head is behind on is quiet, so
                // move it now. The head reads at the pitch ratio, so from a delay of ratio x the attack delay
                // it reaches the attack exactly the attack delay later, at every interval. The attack delay is
                // the shortest delay plus half a jump: an upshift has played enough of the attack by its first
                // jump back that the jump lands inside the note, not in the silence before it (a double attack).
                startSplice (std::max (minDelay, ratio * attackDelay()), shortFade);
            }
            else if (ratio < 1.0 && delayA >= minDelay + minLagSamples)
            {
                const bool forced = delayA >= minDelay + maxLagSamples;
                if (forced || --searchCountdown <= 0)
                {
                    searchCountdown = 64;
                    const int hi = (int) std::min<double> (maxLagSamples, delayA - minDelay);
                    double score;
                    const double lag = findLag (delayA, minLagSamples, hi, +1, score);
                    // Early only at a real correlation peak inside the range; at the limit take the best.
                    if (forced || (score >= acceptScore && lag > minLagSamples + 1 && lag < hi - 2))
                        startSplice (delayA - lag, fadeSamples);
                }
            }
        }

        heldMin = std::min (heldMin, delayA);
        heldMax = std::max (heldMax, delayA);

        if (toneOn)
            y = tone2.processSample (tone1.processSample (y));
        const long long w = writePos - 1;
        dryRing[(size_t) (w & dryMask)] = x;
        const float dry = dryRing[(size_t) ((w - dryDelay) & dryMask)];
        data[i] = dry + mix * (y - dry);
    }
}

} // namespace ampstack
