#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace test
{
struct Case
{
    const char* name;
    std::function<void()> fn;
};

std::vector<Case>& registry();
void fail (const char* file, int line, const std::string& message);

struct Registrar
{
    Registrar (const char* name, std::function<void()> fn) { registry().push_back ({ name, std::move (fn) }); }
};

// --- signal helpers ---------------------------------------------------------------------------

inline void processInBlocks (std::vector<float>& v, int block, const std::function<void (float*, int)>& fn)
{
    for (int i = 0; i < (int) v.size(); i += block)
        fn (v.data() + i, std::min (block, (int) v.size() - i));
}

inline std::vector<float> sine (double freq, double sr, int n, float amp = 0.5f)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
        v[(size_t) i] = amp * (float) std::sin (2.0 * std::numbers::pi * freq * i / sr);
    return v;
}

inline float rms (const float* d, int n)
{
    double s = 0;
    for (int i = 0; i < n; ++i)
        s += (double) d[i] * d[i];
    return (float) std::sqrt (s / std::max (n, 1));
}

inline float rms (const std::vector<float>& v, int from = 0) { return rms (v.data() + from, (int) v.size() - from); }

// Amplitude of one frequency component (Goertzel), normalised so a sine of amplitude A gives A.
inline float tone (const float* d, int n, double freq, double sr)
{
    const double w = 2.0 * std::numbers::pi * freq / sr;
    double re = 0, im = 0;
    for (int i = 0; i < n; ++i)
    {
        // Hann window keeps leakage from neighbouring partials out of the measurement.
        const double win = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / (n - 1));
        re += d[i] * win * std::cos (w * i);
        im -= d[i] * win * std::sin (w * i);
    }
    return (float) (2.0 * std::sqrt (re * re + im * im) / (n * 0.5));
}

inline float tone (const std::vector<float>& v, double freq, double sr, int from = 0)
{
    return tone (v.data() + from, (int) v.size() - from, freq, sr);
}

inline float db (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

inline bool finite (const float* d, int n)
{
    for (int i = 0; i < n; ++i)
        if (! std::isfinite (d[i]))
            return false;
    return true;
}
} // namespace test

#define TEST_CAT2(a, b) a##b
#define TEST_CAT(a, b) TEST_CAT2 (a, b)
#define TEST(name) \
    static void TEST_CAT (test_fn_, __LINE__)(); \
    static test::Registrar TEST_CAT (test_reg_, __LINE__) (name, TEST_CAT (test_fn_, __LINE__)); \
    static void TEST_CAT (test_fn_, __LINE__)()

#define CHECK(cond) \
    do { if (! (cond)) test::fail (__FILE__, __LINE__, #cond); } while (0)

#define CHECK_NEAR(a, b, tol) \
    do { \
        const double va_ = (a), vb_ = (b); \
        if (std::abs (va_ - vb_) > (tol)) \
        { \
            std::ostringstream os_; \
            os_ << #a << " = " << va_ << ", expected " << vb_ << " +- " << (tol); \
            test::fail (__FILE__, __LINE__, os_.str()); \
        } \
    } while (0)

#define CHECK_GT(a, b) \
    do { \
        const double va_ = (a), vb_ = (b); \
        if (! (va_ > vb_)) \
        { \
            std::ostringstream os_; \
            os_ << #a << " = " << va_ << " is not > " << #b << " = " << vb_; \
            test::fail (__FILE__, __LINE__, os_.str()); \
        } \
    } while (0)

#define CHECK_LT(a, b) CHECK_GT (b, a)

#define INFO(x) do { std::cout << "    " << x << "\n"; } while (0)
