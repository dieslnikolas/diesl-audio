#pragma once

#include <vector>

namespace diesl
{

// Delay line with linear-interpolated fractional reads.
class DelayLine
{
public:
    void resize (int maxSamples)
    {
        buffer.assign ((size_t) maxSamples + 2, 0.0f);
        write = 0;
    }
    void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void push (float x)
    {
        buffer[(size_t) write] = x;
        if (++write == (int) buffer.size())
            write = 0;
    }
    // Sample written `delay` samples ago (delay >= 1).
    float read (float delay) const
    {
        float pos = (float) write - delay;
        const auto size = (float) buffer.size();
        if (pos < 0.0f)
            pos += size;
        if (pos >= size) // a hair below zero plus size can round up to size: that is sample 0
            pos -= size;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        const int i1 = i0 + 1 == (int) buffer.size() ? 0 : i0 + 1;
        return buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);
    }
    int capacity() const { return (int) buffer.size() - 2; }

private:
    std::vector<float> buffer;
    int write = 0;
};

} // namespace diesl
