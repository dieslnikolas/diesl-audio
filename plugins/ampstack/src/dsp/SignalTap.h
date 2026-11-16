#pragma once

#include <atomic>
#include <vector>

namespace ampstack
{

// Lets the UI look at a signal from the audio thread: the audio thread pushes blocks into a ring, the
// UI copies out the most recent samples. No locks; a read racing a write can see a few samples from two
// blocks, which is fine for meters and spectra.
class SignalTap
{
public:
    explicit SignalTap (int size = 8192) : ring ((size_t) size, 0.0f), mask (size - 1) {}

    std::atomic<bool> active { false }; // the UI sets this while it is watching; pushes are skipped otherwise

    void push (const float* data, int n)
    {
        int w = write.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) w] = data[i];
            w = (w + 1) & mask;
        }
        write.store (w, std::memory_order_release);
    }

    // Copies the latest n samples (n <= size). UI thread only.
    void read (float* dest, int n) const
    {
        const int end = write.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            dest[i] = ring[(size_t) ((end - n + i) & mask)];
    }

private:
    std::vector<float> ring;
    int mask;
    std::atomic<int> write { 0 };
};

} // namespace ampstack
