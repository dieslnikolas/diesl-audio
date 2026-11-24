#pragma once

#include "PitchDetector.h"

#include <cmath>
#include <vector>

namespace diesl
{

// Follows the pitch of a voice as it is sung, on the audio thread: the input is halved in rate (a voice's
// fundamental stays far under 6 kHz) and every hop of 5 ms the last 25 ms go through YIN (down to 80 Hz).
// Allocates only in prepare(). frequency() is the latest fundamental in Hz, 0 while nothing clear is sung
// (breath, S, silence). An estimate describes the middle of its window: lagSamples() behind the input.
class PitchTracker
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate * 0.5;
        window = (int) (0.025 * rate);
        hop = std::max (16, (int) (0.005 * rate));
        ring.assign ((size_t) window * 2, 0.0f);
        frame.assign ((size_t) window, 0.0f);
        detector.reserve (window);
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        write = 0;
        sinceHop = 0;
        half = false;
        pending = 0.0f;
        hz = 0.0;
    }

    // Feeds samples; returns true when a new estimate is ready (every hop).
    bool push (const float* x, int n)
    {
        bool updated = false;
        for (int i = 0; i < n; ++i)
        {
            // Average of two samples: a gentle low-pass and the rate halved.
            if (! half)
            {
                pending = x[i];
                half = true;
                continue;
            }
            half = false;
            const float y = 0.5f * (pending + x[i]);
            ring[(size_t) write] = y;
            ring[(size_t) (write + window)] = y; // mirrored, so the last window is always contiguous
            write = (write + 1) % window;
            if (++sinceHop >= hop)
            {
                sinceHop = 0;
                hz = detector.detect (ring.data() + write, window, rate);
                if (hz < 75.0 || hz > 1200.0)
                    hz = 0.0;
                updated = true;
            }
        }
        return updated;
    }

    double frequency() const { return hz; }
    // The fundamental as a MIDI note with fraction (69 = A4), or a negative value without one.
    double midi() const { return hz > 0.0 ? 69.0 + 12.0 * std::log2 (hz / 440.0) : -1.0; }
    int hopSamples() const { return hop * 2; } // at the input rate
    int lagSamples() const { return window + hop; } // middle of the window plus half a hop, at the input rate

private:
    PitchDetector detector;
    std::vector<float> ring, frame;
    double rate = 24000.0, hz = 0.0;
    int window = 960, hop = 240, write = 0, sinceHop = 0;
    bool half = false;
    float pending = 0.0f;
};

} // namespace diesl
