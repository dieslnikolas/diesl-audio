#pragma once

#include "shared/core/DspMath.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace diesl
{

// Feed-forward compressor, log-domain detector, soft knee, with a few characters (issue #27):
//
//   clean     peak detector, 6 dB knee, the times as set (the compressor before #27, unchanged)
//   opto      RMS detector, wide 12 dB knee, softer attack and a release that slows down the longer it has been
//             squeezing (like an optical cell): smooth leveling for vocals and bass
//   fet       peak detector, 2 dB knee, attack ten times faster, and a touch of saturation: punchy, for drums and
//             aggressive guitars
//   glue      RMS detector, 4 dB knee, program-dependent release: a VCA bus compressor that holds a mix together
//   limiter   peak detector, 1 dB knee, 20:1 whatever the ratio, attack ten times faster
//
// A sidechain (key) signal can drive the detector instead of the input (ducking).
class Compressor
{
public:
    enum class Type { clean, opto, fet, glue, limiter };

    struct Character
    {
        float kneeDb = 6.0f;
        bool rms = false;
        float attackScale = 1.0f;
        bool programRelease = false;
        float drive = 0.0f;      // > 0: tanh saturation after the gain, normalised so small signals pass at unity
        float fixedRatio = 0.0f; // > 0: this ratio instead of the knob
    };

    static Character characterFor (Type t)
    {
        switch (t)
        {
            case Type::opto: return { 12.0f, true, 2.0f, true, 0.0f, 0.0f };
            case Type::fet: return { 2.0f, false, 0.1f, false, 0.8f, 0.0f };
            case Type::glue: return { 4.0f, true, 1.0f, true, 0.0f, 0.0f };
            case Type::limiter: return { 1.0f, false, 0.1f, false, 0.0f, 20.0f };
            case Type::clean: break;
        }
        return {};
    }

    void prepare (double sr)
    {
        sampleRate = sr;
        rmsCoeff = 1.0f - timeCoeff (10.0f, sr);
        holdCharge = 1.0f - timeCoeff (400.0f, sr);
        holdDrain = 1.0f - timeCoeff (2500.0f, sr);
        reset();
    }

    void reset()
    {
        envDb = 0.0f;
        meanSquare = 0.0f;
        hold = 0.0f;
    }

    void setType (Type t) { character = characterFor (t); }
    const Character& getCharacter() const { return character; }

    void setParameters (float thresholdDb, float ratio, float attackMs, float releaseMs, float makeupDb)
    {
        threshold = thresholdDb;
        slope = slopeFor (character.fixedRatio > 0.0f ? character.fixedRatio : ratio);
        attack = timeCoeff (attackMs * character.attackScale, sampleRate);
        release = timeCoeff (releaseMs, sampleRate);
        slowRelease = timeCoeff (releaseMs * 5.0f, sampleRate);
        makeup = dbToGain (makeupDb);
    }

    void process (float* data, int numSamples)
    {
        float* channels[] { data };
        process (channels, 1, numSamples);
    }

    // Several channels, linked: the loudest channel drives the detector and all of them get the same gain.
    // key: an optional sidechain (keyChannels of them) that drives the detector instead.
    void process (float* const* channels, int numChannels, int numSamples, const float* const* key = nullptr, int keyChannels = 0)
    {
        const bool useKey = key != nullptr && keyChannels > 0;
        float maxReduction = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float level = 0.0f;
            if (useKey)
                for (int c = 0; c < keyChannels; ++c)
                    level = std::max (level, std::abs (key[c][i]));
            else
                for (int c = 0; c < numChannels; ++c)
                    level = std::max (level, std::abs (channels[c][i]));
            if (character.rms)
            {
                meanSquare += rmsCoeff * (level * level - meanSquare);
                level = std::sqrt (meanSquare);
            }
            const float inDb = gainToDb (level);
            const float reductionDb = reductionFor (inDb - threshold, slope, character.kneeDb);

            // envDb tracks the gain reduction: attack while it grows, release while it shrinks. A program-dependent
            // release slows down after a long stretch of compression (hold charges while squeezing, drains after).
            float rel = release;
            if (character.programRelease)
            {
                hold += (envDb > 1.0f ? holdCharge * (1.0f - hold) : -holdDrain * hold);
                rel = release + hold * (slowRelease - release);
            }
            envDb = reductionDb + (reductionDb > envDb ? attack : rel) * (envDb - reductionDb);
            if (character.drive > 0.0f)
            {
                const float g = dbToGain (-envDb);
                for (int c = 0; c < numChannels; ++c)
                    channels[c][i] = saturate (channels[c][i] * g) * makeup;
            }
            else
            {
                const float g = dbToGain (-envDb) * makeup;
                for (int c = 0; c < numChannels; ++c)
                    channels[c][i] *= g;
            }
            maxReduction = std::max (maxReduction, envDb);
        }
        reduction.store (-maxReduction, std::memory_order_relaxed);
    }

    // Soft-knee gain computer: reduction in dB for a level overDb above the threshold, slope = 1 - 1/ratio.
    static float reductionFor (float overDb, float slope, float knee = 6.0f)
    {
        if (overDb > knee * 0.5f)
            return overDb * slope;
        if (overDb > -knee * 0.5f)
            return slope * (overDb + knee * 0.5f) * (overDb + knee * 0.5f) / (2.0f * knee);
        return 0.0f;
    }
    static float slopeFor (float ratio) { return 1.0f - 1.0f / std::max (ratio, 1.0f); }

    // The saturation of the character (identity without drive), for the static curve too.
    float saturate (float x) const { return character.drive > 0.0f ? std::tanh (character.drive * x) / character.drive : x; }

    std::atomic<float> reduction { 0.0f };

private:
    Character character;
    double sampleRate = 48000.0;
    float threshold = -20.0f, slope = 0.75f, attack = 0.0f, release = 0.0f, slowRelease = 0.0f, makeup = 1.0f;
    float rmsCoeff = 0.0f, holdCharge = 0.0f, holdDrain = 0.0f;
    float envDb = 0.0f, meanSquare = 0.0f, hold = 0.0f;
};

} // namespace diesl
