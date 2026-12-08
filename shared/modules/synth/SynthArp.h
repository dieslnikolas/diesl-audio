#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace diesl::synth
{

// Diesl Synth's arpeggiator: plays the held keys one after another in tempo. It knows nothing about the voices;
// process() tells the caller how many samples it may render before the next note starts or stops, and next() hands
// out those notes. Real-time safe: fixed arrays, no allocation.
class Arp
{
public:
    enum class Mode { up, down, upDown, random, played };
    static constexpr int maxKeys = 16;
    // The step pattern: each step plays the next note, plays it accented, or rests (the note order waits).
    enum Step : uint8_t { rest = 0, note = 1, accent = 2 };
    static constexpr int maxSteps = 16;
    static constexpr float accentBoost = 0.35f; // added to the key's velocity

    struct Event
    {
        int note = -1;          // MIDI note
        float velocity = 0.0f;  // 0 = note off
    };

    // Divisions in beats, in the order of the Arp Division choice.
    static constexpr float divisionBeats[] = { 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f };

    void prepare (double rate) { sampleRate = rate; reset(); }
    void reset()
    {
        numKeys = 0;
        numLatched = 0;
        sounding = -1;
        step = 0;
        toNext = 0.0;
        toOff = 0.0;
        offPending = false;
        running = false;
        anyDown = false;
        pos = 0;
        shown = -1;
    }

    // The pattern, steps 1..16; all Note (the default) plays every step, as an arp without a pattern.
    void setPattern (const uint8_t* steps, int count)
    {
        numSteps = count < 1 ? 1 : (count > maxSteps ? maxSteps : count);
        for (int i = 0; i < maxSteps; ++i)
            pattern[(std::size_t) i] = steps[i] > accent ? note : steps[i];
        if (pos >= numSteps)
            pos = 0;
    }
    // The step that plays now (0-based), -1 when the arp is not running: for the step lights on the page.
    int currentStep() const { return running ? shown : -1; }

    void setSettings (Mode m, int div, int oct, float g, bool h)
    {
        mode = m;
        division = div < 0 ? 0 : (div > 5 ? 5 : div);
        octaves = oct < 1 ? 1 : (oct > 4 ? 4 : oct);
        gate = g < 0.05f ? 0.05f : (g > 1.0f ? 1.0f : g);
        if (hold && ! h)
            dropLatched();
        hold = h;
    }

    // A key goes down or up. With Hold on, the notes stay after the keys are let go, until a new key goes down
    // with no key held: that starts a new set.
    void keyDown (int note, float velocity)
    {
        if (hold && ! anyKeyHeld())
            numLatched = 0;
        insert (keys, numKeys, note, velocity, order++);
        if (hold)
            insert (latched, numLatched, note, velocity, order);
        anyDown = true;
    }
    void keyUp (int note)
    {
        remove (keys, numKeys, note);
        anyDown = numKeys > 0;
    }

    // The notes the arp plays now.
    int playing() const { return hold ? numLatched : numKeys; }
    bool anyKeyHeld() const { return numKeys > 0; }

    // Samples until the arp has something to say, at most n; the caller renders that many, then calls next().
    int samplesUntilEvent (int n) const
    {
        double until = n;
        if (playing() > 0 && ! running)
            return 0;
        if (running)
            until = std::min (until, toNext);
        if (offPending)
            until = std::min (until, toOff);
        if (playing() == 0 && sounding >= 0)
            return 0;
        const int s = (int) std::ceil (until);
        return s < 0 ? 0 : (s > n ? n : s);
    }

    // Move time on by the samples just rendered.
    void advance (int samples, double bpm)
    {
        stepSamples = sampleRate * 60.0 / (bpm > 20.0 ? bpm : 120.0) * divisionBeats[division];
        if (running)
            toNext -= samples;
        if (offPending)
            toOff -= samples;
    }

    // The events due now (up to two: the old note's off and the new note's on). Returns how many were written.
    // With the gate full open the new note starts before the old one stops, so Legato slides between them.
    int next (Event* out)
    {
        int count = 0;
        if (playing() == 0)
        {
            running = false;
            offPending = false;
            if (sounding >= 0)
                out[count++] = { sounding, 0.0f };
            sounding = -1;
            step = 0;
            pos = 0;
            return count;
        }
        if (offPending && toOff < 0.5 && ! (running && toNext < 0.5))
        {
            if (sounding >= 0)
                out[count++] = { sounding, 0.0f };
            sounding = -1;
            offPending = false;
            return count;
        }
        if (! running || toNext < 0.5)
        {
            const double len = stepSamples > 1.0 ? stepSamples : 1.0;
            const auto kind = pattern[(std::size_t) pos];
            shown = pos;
            pos = (pos + 1) % numSteps;
            if (kind == rest)
            {
                // A rest: the old note stops (even with the gate full open), the note order waits.
                if (sounding >= 0)
                    out[count++] = { sounding, 0.0f };
                sounding = -1;
                offPending = false;
                toNext = (running ? toNext : 0.0) + len;
                running = true;
                return count;
            }
            Event e = pick();
            if (kind == accent)
                e.velocity = std::min (1.0f, e.velocity + accentBoost);
            const bool legato = gate >= 0.999f;
            if (sounding >= 0 && ! legato)
                out[count++] = { sounding, 0.0f };
            out[count++] = e;
            if (sounding >= 0 && legato && sounding != e.note)
                out[count++] = { sounding, 0.0f };
            sounding = e.note;
            toNext = (running ? toNext : 0.0) + len;
            offPending = ! legato;
            toOff = std::max (1.0, len * gate);
            running = true;
        }
        return count;
    }

    // The note that sounds now, -1 for none (for turning the arp off).
    int soundingNote() const { return sounding; }
    void forgetSounding() { sounding = -1; offPending = false; running = false; step = 0; pos = 0; }

    // The notes held on the keys, for playing them straight when the arp is turned off.
    int numHeld() const { return numKeys; }
    Event held (int i) const { return { keys[(std::size_t) i].note, keys[(std::size_t) i].velocity }; }

private:
    struct Key
    {
        int note = 0;
        float velocity = 0.0f;
        uint32_t order = 0;
    };
    using Keys = std::array<Key, maxKeys>;

    static void insert (Keys& k, int& n, int note, float velocity, uint32_t ord)
    {
        for (int i = 0; i < n; ++i)
            if (k[(std::size_t) i].note == note)
            {
                k[(std::size_t) i].velocity = velocity;
                return;
            }
        if (n >= maxKeys)
            return;
        int at = n;
        while (at > 0 && k[(std::size_t) at - 1].note > note)
        {
            k[(std::size_t) at] = k[(std::size_t) at - 1];
            --at;
        }
        k[(std::size_t) at] = { note, velocity, ord };
        ++n;
    }
    static void remove (Keys& k, int& n, int note)
    {
        for (int i = 0; i < n; ++i)
            if (k[(std::size_t) i].note == note)
            {
                for (int j = i; j + 1 < n; ++j)
                    k[(std::size_t) j] = k[(std::size_t) j + 1];
                --n;
                return;
            }
    }
    void dropLatched() { numLatched = 0; }

    Event pick()
    {
        const Keys& k = hold ? latched : keys;
        const int n = playing();
        const int total = n * octaves;
        int index = 0;
        switch (mode)
        {
            case Mode::up: index = step % total; break;
            case Mode::down: index = total - 1 - step % total; break;
            case Mode::upDown:
            {
                const int cycle = total > 1 ? 2 * total - 2 : 1;
                const int s = step % cycle;
                index = s < total ? s : cycle - s;
                break;
            }
            case Mode::random:
                rng = rng * 1664525u + 1013904223u;
                index = (int) ((rng >> 8) % (uint32_t) total);
                break;
            case Mode::played:
            {
                // The keys in the order they went down, octave by octave.
                const int s = step % total, octave = s / n, nth = s % n;
                std::array<int, maxKeys> byOrder {};
                for (int i = 0; i < n; ++i)
                    byOrder[(std::size_t) i] = i;
                for (int i = 1; i < n; ++i)
                    for (int j = i; j > 0 && k[(std::size_t) byOrder[(std::size_t) j]].order < k[(std::size_t) byOrder[(std::size_t) j - 1]].order; --j)
                        std::swap (byOrder[(std::size_t) j], byOrder[(std::size_t) j - 1]);
                ++step;
                const auto& key = k[(std::size_t) byOrder[(std::size_t) nth]];
                return { std::min (127, key.note + 12 * octave), key.velocity };
            }
        }
        ++step;
        const int octave = index / n, nth = index % n;
        const auto& key = k[(std::size_t) nth];
        return { std::min (127, key.note + 12 * octave), key.velocity };
    }

    double sampleRate = 48000.0, stepSamples = 12000.0, toNext = 0.0, toOff = 0.0;
    Mode mode = Mode::up;
    int division = 3, octaves = 1;
    float gate = 0.5f;
    bool hold = false, running = false, anyDown = false, offPending = false;
    Keys keys {}, latched {};
    int numKeys = 0, numLatched = 0, sounding = -1, step = 0, pos = 0, shown = -1, numSteps = maxSteps;
    std::array<uint8_t, maxSteps> pattern { note, note, note, note, note, note, note, note,
                                            note, note, note, note, note, note, note, note };
    uint32_t order = 0, rng = 22222u;
};

} // namespace diesl::synth
