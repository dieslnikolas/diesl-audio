#include "DrumEngine.h"

#include <cmath>

namespace diesl::drums
{

void Engine::prepare (double rate)
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
    reset();
}

void Engine::reset()
{
    for (auto& v : voices)
        v.active = false;
    lastPicks.fill (-1);
}

void Engine::setKit (const Kit* k, int generation)
{
    if (k == kit && generation == kitGeneration)
        return;
    kit = k;
    kitGeneration = generation;
    reset();
}

int Engine::activeVoices() const
{
    int n = 0;
    for (const auto& v : voices)
        n += v.active ? 1 : 0;
    return n;
}

void Engine::startFade (Voice& v, float seconds)
{
    if (v.fadeStep == 0.0f)
        v.fadeStep = 1.0f / std::max (1.0f, seconds * (float) sampleRate);
}

void Engine::noteOn (int note, float velocity, const MixSettings& mix)
{
    if (const int hit = hitForNote (note); hit >= 0)
    {
        // A kit without a clap (the acoustic one) plays the side stick for it, as before the clap had a pad.
        if ((Hit) hit == Hit::clap && kit != nullptr && ! kit->has (Hit::clap))
            return trigger (Hit::sideStick, velocity, mix);
        trigger ((Hit) hit, velocity, mix);
    }
}

void Engine::trigger (Hit hit, float velocity, const MixSettings& mix)
{
    if (kit == nullptr || ! kit->has (hit) || velocity <= 0.0f)
        return;
    const auto piece = pieceOf (hit);
    const auto& pad = mix.pads[(size_t) piece];
    if (! pad.on)
        return;

    // The choke group (a closed hat stops the open one), and no more than maxPerHit of one hit ringing.
    const int group = chokeGroup (hit);
    Voice* oldestSame = nullptr;
    int same = 0;
    for (auto& v : voices)
    {
        if (! v.active)
            continue;
        if (group != 0 && chokeGroup (v.hit) == group)
            startFade (v, 0.012f);
        if (v.hit == hit && v.fadeStep == 0.0f)
        {
            ++same;
            if (oldestSame == nullptr || v.age < oldestSame->age)
                oldestSame = &v;
        }
    }
    if (same >= maxPerHit && oldestSame != nullptr)
        startFade (*oldestSame, 0.03f);

    // A free voice, else the oldest (one already fading first).
    Voice* voice = nullptr;
    for (auto& v : voices)
        if (! v.active)
        {
            voice = &v;
            break;
        }
    if (voice == nullptr)
    {
        voice = &voices[0];
        for (auto& v : voices)
            if ((v.fadeStep > 0.0f) != (voice->fadeStep > 0.0f) ? v.fadeStep > 0.0f : v.age < voice->age)
                voice = &v;
    }

    const auto& articulation = kit->hits[(size_t) hit];
    float gain = 1.0f;
    const int pick = pickSample (articulation, velocity, lastPicks[(size_t) hit], random, gain);
    lastPicks[(size_t) hit] = pick;

    auto& v = *voice;
    v = Voice {};
    v.sample = &articulation.samples[(size_t) pick];
    v.hit = hit;
    v.hasClose = articulation.hasClose;
    v.step = kit->sampleRate / sampleRate * std::pow (2.0, (double) pad.tune / 12.0);
    v.gain = gain;
    // Decay: below 1 the hit fades after 10 ms, with a time constant from 20 ms up to about 1.5 s.
    if (pad.decay < 0.99f)
    {
        const double tau = 0.02 + 1.5 * (double) pad.decay * pad.decay;
        v.envCoef = (float) std::exp (-1.0 / (tau * sampleRate));
        v.hold = (int) (0.01 * sampleRate);
    }
    v.age = ++counter;
    v.active = true;
    hitCounts[(size_t) piece].fetch_add (1, std::memory_order_relaxed);
}

void Engine::render (float* left, float* right, int n, const MixSettings& mix)
{
    if (kit == nullptr)
        return;
    for (auto& v : voices)
    {
        if (! v.active)
            continue;
        const auto& pad = mix.pads[(size_t) pieceOf (v.hit)];
        const float base = v.sample->gain * v.gain * pad.gain * mix.master * kit->gain;
        // The close mic panned with constant power (unity in the middle); the stereo stems get a balance.
        const float angle = (pad.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float closeL = base * std::cos (angle) * juce::MathConstants<float>::sqrt2;
        const float closeR = base * std::sin (angle) * juce::MathConstants<float>::sqrt2;
        const float balL = pad.pan > 0.0f ? 1.0f - pad.pan : 1.0f, balR = pad.pan < 0.0f ? 1.0f + pad.pan : 1.0f;
        // Cymbals have no close mic: the overheads are their own sound, so the Overheads knob leaves them alone.
        const float oh = base * (v.hasClose ? mix.overheads : 1.0f), room = base * mix.room;
        const float ohL = oh * balL, ohR = oh * balR, roomL = room * balL, roomR = room * balR;

        const int16_t* data = v.sample->data.data();
        const int frames = v.sample->frames;
        auto frame = [data, frames] (int i, int stem) -> float {
            return i >= 0 && i < frames ? (float) data[(size_t) i * Sample::stems + (size_t) stem] : 0.0f;
        };
        for (int i = 0; i < n; ++i)
        {
            const int index = (int) v.position;
            if (index >= frames)
            {
                v.active = false;
                break;
            }
            const float t = (float) (v.position - index);
            // 4-point Hermite per stem.
            float s[Sample::stems];
            for (int stem = 0; stem < Sample::stems; ++stem)
            {
                const float xm = frame (index - 1, stem), x0 = frame (index, stem), x1 = frame (index + 1, stem), x2 = frame (index + 2, stem);
                const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
                s[stem] = ((c3 * t + c2) * t + c1) * t + x0;
            }
            const float g = v.env * v.fade;
            left[i] += g * (s[0] * closeL + s[1] * ohL + s[3] * roomL);
            right[i] += g * (s[0] * closeR + s[2] * ohR + s[4] * roomR);

            v.position += v.step;
            if (v.hold > 0)
                --v.hold;
            else
                v.env *= v.envCoef;
            if (v.fadeStep > 0.0f)
                v.fade -= v.fadeStep;
            if (v.fade <= 0.0f || v.env < 1.0e-4f)
            {
                v.active = false;
                break;
            }
        }
    }
}

} // namespace diesl::drums
