#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/DspMath.h"
#include "shared/core/Limiter.h"
#include "shared/core/SignalTap.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace diesl
{

// What Diesl Mix listens to, as lanes: lane 0 is the main input (1/2, everything not routed as a group), lanes
// 1-4 are the group buses on its group input, in channel order 3/4, 5/6, 7/8, 9/10.
struct MixLanes
{
    static constexpr int groups = 4;
    static constexpr int count = groups + 1;

    static const char* name (int lane)
    {
        static constexpr const char* names[count] { "Rest", "Drums", "Bass", "Guitars", "Vox" };
        return names[std::clamp (lane, 0, count - 1)];
    }
};

// The tone moves of Diesl Mix, stereo: a gentle tilt around 1 kHz (half the amount up on one side, half down on the
// other, so +6 dB is about +3 dB at the top and -3 dB at the bottom) and one dip, a bell cut where two groups clash.
// Flat (no tilt, no dip) it is skipped and passes the signal untouched. Real-time safe after prepare().
class MixTone
{
public:
    static constexpr double pivotHz = 1000.0, tiltQ = 0.5, dipQ = 1.4;

    void prepare (double sr)
    {
        sampleRate = sr;
        reset();
    }

    void reset()
    {
        for (auto* f : { &low, &high, &dip })
            for (auto& b : *f)
                b.reset();
        tiltDb = dipDb = 0.0f;
        tilting = dipping = false;
    }

    // The curve; the filters are recalculated only when it changed. dipDb <= 0 (0: no dip).
    void set (float tilt, float hz, float depthDb)
    {
        tilt = std::abs (tilt) < 0.01f ? 0.0f : tilt;
        depthDb = depthDb > -0.01f ? 0.0f : depthDb;
        if (tilt != tiltDb)
        {
            if (tilt == 0.0f)
                for (auto* f : { &low, &high })
                    for (auto& b : *f)
                        b.reset();
            tiltDb = tilt;
            tilting = tilt != 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                low[(size_t) c].set (Biquad::Type::lowShelf, sampleRate, pivotHz, tiltQ, -0.5 * tilt);
                high[(size_t) c].set (Biquad::Type::highShelf, sampleRate, pivotHz, tiltQ, 0.5 * tilt);
            }
        }
        if (depthDb != dipDb || (dipping && hz != dipHz))
        {
            if (depthDb == 0.0f)
                for (auto& b : dip)
                    b.reset();
            dipDb = depthDb;
            dipHz = hz;
            dipping = depthDb != 0.0f;
            for (auto& b : dip)
                b.set (Biquad::Type::peak, sampleRate, hz, dipQ, depthDb);
        }
    }

    bool isFlat() const { return ! tilting && ! dipping; }

    // right may be nullptr (mono).
    void process (float* left, float* right, int n)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* d = c == 0 ? left : right;
            if (d == nullptr)
                continue;
            if (tilting)
            {
                low[(size_t) c].process (d, n);
                high[(size_t) c].process (d, n);
            }
            if (dipping)
                dip[(size_t) c].process (d, n);
        }
    }

    // What the curve does at a frequency, dB (for the tests and the page).
    double magnitudeDb (double hz) const
    {
        double db = 0.0;
        if (tilting)
            db += low[0].magnitudeDb (hz, sampleRate) + high[0].magnitudeDb (hz, sampleRate);
        if (dipping)
            db += dip[0].magnitudeDb (hz, sampleRate);
        return db;
    }

private:
    double sampleRate = 48000.0;
    std::array<Biquad, 2> low, high, dip;
    float tiltDb = 0.0f, dipHz = 1000.0f, dipDb = 0.0f;
    bool tilting = false, dipping = false;
};

// The master end of Diesl Mix: the group buses summed into the main input with a gain and a tone (tilt, and the dip on
// one of them) each, then the tilt of the whole mix and the lookahead master limiter.
// Meters and spectrum taps per lane for the page. Real-time safe after prepare().
class MixBus
{
public:
    struct Settings
    {
        std::array<float, MixLanes::groups> groupDb {};
        std::array<float, MixLanes::groups> groupTiltDb {};
        float tiltDb = 0.0f;       // the whole mix, after the sum
        int dipGroup = 2;          // which group the dip cuts (0-3)
        float dipHz = 1000.0f;
        float dipDb = 0.0f;        // <= 0, 0: no dip
        float inputDb = 0.0f;      // into the limiter
        float ceilingDb = -1.0f;
        float releaseMs = 60.0f;
    };

    void prepare (double sr, int maxBlock)
    {
        scratch.assign ((size_t) std::max (maxBlock, 1), 0.0f);
        groupLeft.assign (scratch.size(), 0.0f);
        groupRight.assign (scratch.size(), 0.0f);
        for (auto& t : tones)
            t.prepare (sr);
        masterTone.prepare (sr);
        limiter.prepare (sr);
        gainCoeff = timeCoeff (20.0f, sr);
        meterCoeff = timeCoeff (300.0f, sr);
        reset();
    }

    void reset()
    {
        limiter.reset();
        for (auto& t : tones)
            t.reset();
        masterTone.reset();
        gains.fill (-1.0f); // jumps to the target at the next block
        inputGain = -1.0f;
        meanSquare.fill (0.0f);
        outMeanSquare = 0.0f;
        clearMeters();
    }

    void clearMeters()
    {
        for (int l = 0; l < MixLanes::count; ++l)
        {
            levelDb[(size_t) l].store (-100.0f, std::memory_order_relaxed);
            peak[(size_t) l].store (0.0f, std::memory_order_relaxed);
        }
        outLevelDb.store (-100.0f, std::memory_order_relaxed);
        outPeak.store (0.0f, std::memory_order_relaxed);
        limiter.reduction.store (0.0f, std::memory_order_relaxed);
        groupChannelsSeen.store (0, std::memory_order_relaxed);
    }

    int getLatencySamples() const { return limiter.getLatencySamples(); }
    float getReduction() const { return limiter.reduction.load (std::memory_order_relaxed); }

    // left / right: the main input, replaced by the output (right may be nullptr, mono). groups: the group input's
    // channels, two per group (a lone last channel is a mono group); nullptr / 0 when nothing is routed.
    void process (float* left, float* right, int n, const float* const* groups, int groupChannels, const Settings& s)
    {
        n = std::min (n, (int) scratch.size());
        groupChannelsSeen.store (groupChannels, std::memory_order_relaxed);
        measure (0, left, right, n, 1.0f, 1.0f);

        for (int g = 0; g < MixLanes::groups; ++g)
        {
            const int c = 2 * g;
            const float* gl = c < groupChannels ? groups[c] : nullptr;
            const float* gr = c + 1 < groupChannels ? groups[c + 1] : gl;
            auto& tone = tones[(size_t) g];
            tone.set (s.groupTiltDb[(size_t) g], s.dipHz, g == s.dipGroup ? s.dipDb : 0.0f);
            const float target = dbToGain (s.groupDb[(size_t) g]);
            float& gain = gains[(size_t) g];
            if (gain < 0.0f)
                gain = target;
            if (gl == nullptr)
            {
                gain = target;
                measureSilence (g + 1, n);
                continue;
            }
            if (! tone.isFlat())
            {
                std::copy (gl, gl + n, groupLeft.begin());
                std::copy (gr, gr + n, groupRight.begin());
                tone.process (groupLeft.data(), groupRight.data(), n);
                gl = groupLeft.data();
                gr = groupRight.data();
            }
            const float start = gain;
            for (int i = 0; i < n; ++i)
                gain = target + gainCoeff * (gain - target);
            measure (g + 1, gl, gr, n, start, gain);
            // The same ramp again while summing (measure() above applied it to the meters only).
            float k = start;
            for (int i = 0; i < n; ++i)
            {
                k = target + gainCoeff * (k - target);
                left[i] += k * (right != nullptr ? gl[i] : 0.5f * (gl[i] + gr[i]));
                if (right != nullptr)
                    right[i] += k * gr[i];
            }
        }

        masterTone.set (s.tiltDb, s.dipHz, 0.0f);
        if (! masterTone.isFlat())
            masterTone.process (left, right, n);

        const float inTarget = dbToGain (s.inputDb);
        if (inputGain < 0.0f)
            inputGain = inTarget;
        if (std::abs (inputGain - inTarget) > 1.0e-6f || std::abs (inTarget - 1.0f) > 1.0e-6f)
            for (int i = 0; i < n; ++i)
            {
                inputGain = inTarget + gainCoeff * (inputGain - inTarget);
                left[i] *= inputGain;
                if (right != nullptr)
                    right[i] *= inputGain;
            }
        limiter.setRelease (s.releaseMs);
        limiter.process (left, right, n, s.ceilingDb);

        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i], r = right != nullptr ? right[i] : l;
            outMeanSquare = 0.5f * (l * l + r * r) + meterCoeff * (outMeanSquare - 0.5f * (l * l + r * r));
            pk = std::max (pk, std::max (std::abs (l), std::abs (r)));
        }
        outLevelDb.store (gainToDb (std::sqrt (outMeanSquare)), std::memory_order_relaxed);
        storeMax (outPeak, pk);
    }

    // Per lane, for the page: level (RMS over ~300 ms, dB) and the peak since the page last took it (exchange).
    std::array<std::atomic<float>, MixLanes::count> levelDb {}, peak {};
    std::atomic<float> outLevelDb { -100.0f }, outPeak { 0.0f };
    // How many group channels the host fed in the last block (0: nothing routed to 3-10).
    std::atomic<int> groupChannelsSeen { 0 };
    // Each lane in mono, after its gain and tone, for the page's spectra (pushed only while the page watches).
    std::array<SignalTap, MixLanes::count> taps;

private:
    static void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }

    // Meters and tap of one lane, with its gain ramping from g0 to g1 over the block.
    void measure (int lane, const float* l, const float* r, int n, float g0, float g1)
    {
        if (r == nullptr)
            r = l;
        float ms = meanSquare[(size_t) lane], pk = 0.0f;
        const float step = n > 1 ? (g1 - g0) / (float) (n - 1) : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float g = g0 + step * (float) i;
            const float a = g * l[i], b = g * r[i];
            const float sq = 0.5f * (a * a + b * b);
            ms = sq + meterCoeff * (ms - sq);
            pk = std::max (pk, std::max (std::abs (a), std::abs (b)));
            scratch[(size_t) i] = 0.5f * (a + b);
        }
        meanSquare[(size_t) lane] = ms;
        levelDb[(size_t) lane].store (gainToDb (std::sqrt (ms)), std::memory_order_relaxed);
        storeMax (peak[(size_t) lane], pk);
        if (taps[(size_t) lane].active.load (std::memory_order_relaxed))
            taps[(size_t) lane].push (scratch.data(), n);
    }

    void measureSilence (int lane, int n)
    {
        meanSquare[(size_t) lane] *= std::pow (meterCoeff, (float) n);
        levelDb[(size_t) lane].store (gainToDb (std::sqrt (meanSquare[(size_t) lane])), std::memory_order_relaxed);
    }

    std::vector<float> scratch, groupLeft, groupRight;
    std::array<MixTone, MixLanes::groups> tones;
    MixTone masterTone;
    LookaheadLimiter limiter;
    float gainCoeff = 0.0f, meterCoeff = 0.0f, inputGain = -1.0f, outMeanSquare = 0.0f;
    std::array<float, MixLanes::groups> gains {};
    std::array<float, MixLanes::count> meanSquare {};
};

// Where the lanes fight for the same frequencies. Per band: the two loudest lanes, and how close they are (1 = equally
// loud, 0 = closeDb or more apart, or the quieter one more than rangeDb under the loudest point of the whole picture, so
// a quiet tail never counts). worstBand: the band to fix first (the closest, the louder on a tie), -1 when none
// clashes by at least 0.5.
template <int Bands>
struct MixClashes
{
    std::array<float, Bands> amount {};
    std::array<int, Bands> first {}, second {};
    int worstBand = -1;

    // The group (0-3) that should give way in a band: the quieter of the two, unless that is the Rest (which has no dip),
    // then the louder. -1 when the band does not clash.
    int groupToDip (int band) const
    {
        if (band < 0 || band >= Bands || second[(size_t) band] < 0)
            return -1;
        const int lane = second[(size_t) band] > 0 ? second[(size_t) band] : first[(size_t) band];
        return lane - 1;
    }

    static MixClashes find (const std::array<std::array<float, Bands>, MixLanes::count>& db, const std::array<bool, MixLanes::count>& present,
                            float closeDb = 12.0f, float rangeDb = 30.0f)
    {
        MixClashes c;
        float top = -1.0e9f;
        for (int l = 0; l < MixLanes::count; ++l)
            if (present[(size_t) l])
                for (float v : db[(size_t) l])
                    top = std::max (top, v);
        float worst = 0.5f, worstLevel = -1.0e9f;
        for (int b = 0; b < Bands; ++b)
        {
            int a = -1, s = -1;
            for (int l = 0; l < MixLanes::count; ++l)
            {
                if (! present[(size_t) l])
                    continue;
                const float v = db[(size_t) l][(size_t) b];
                if (a < 0 || v > db[(size_t) a][(size_t) b])
                {
                    s = a;
                    a = l;
                }
                else if (s < 0 || v > db[(size_t) s][(size_t) b])
                    s = l;
            }
            c.first[(size_t) b] = a;
            c.second[(size_t) b] = s;
            if (s < 0)
                continue;
            const float la = db[(size_t) a][(size_t) b], ls = db[(size_t) s][(size_t) b];
            if (ls < top - rangeDb)
                continue;
            const float amount = std::clamp (1.0f - (la - ls) / closeDb, 0.0f, 1.0f);
            c.amount[(size_t) b] = amount;
            if (amount > worst + 1.0e-4f || (amount >= worst - 1.0e-4f && amount >= 0.5f && la > worstLevel))
            {
                worst = amount;
                worstLevel = la;
                c.worstBand = b;
            }
        }
        return c;
    }
};

} // namespace diesl
