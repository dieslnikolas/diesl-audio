#pragma once

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace ampstack
{

// Spectral pitch shift with Signalsmith Stretch (MIT): a phase vocoder that keeps the phases of
// neighbouring bins and of the previous frame consistent, so chords stay clean at any interval. Input and
// output run at the same rate (no time stretch), the latency is fixed: inputLatency + outputLatency.
class StretchShifter
{
public:
    // blockMs is the analysis window (longer = cleaner low notes, more latency), intervalMs the hop.
    void prepare (double sampleRate, int maxBlock, double blockMs = 120.0, double intervalMs = 30.0)
    {
        rate = sampleRate;
        stretch.configure (1, (int) std::lround (sampleRate * blockMs / 1000.0), (int) std::lround (sampleRate * intervalMs / 1000.0));
        out.assign ((size_t) std::max (1, maxBlock), 0.0f);
        lastSemitones = 1000.0f;
        reset();
    }

    void reset()
    {
        stretch.reset();
        lastSemitones = 1000.0f;
    }

    int latencySamples() const { return stretch.inputLatency() + stretch.outputLatency(); }

    void process (float* data, int numSamples, float semitones)
    {
        if (semitones != lastSemitones)
        {
            stretch.setTransposeSemitones (semitones);
            lastSemitones = semitones;
        }
        for (int done = 0; done < numSamples;)
        {
            const int n = std::min (numSamples - done, (int) out.size());
            const float* ins[] = { data + done };
            float* outs[] = { out.data() };
            stretch.process (ins, n, outs, n);
            std::copy (out.begin(), out.begin() + n, data + done);
            done += n;
        }
    }

private:
    signalsmith::stretch::SignalsmithStretch<float> stretch { 1 };
    std::vector<float> out;
    double rate = 48000.0;
    float lastSemitones = 1000.0f;
};

} // namespace ampstack
