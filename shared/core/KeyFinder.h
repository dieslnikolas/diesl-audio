#pragma once

#include <array>
#include <cmath>

namespace diesl
{

// The key of a chromagram (how much of each pitch class was heard): the Krumhansl-Kessler major and minor
// profiles correlated with it at every rotation. Keys are 0-11 major (C..B), 12-23 minor (Cm..Bm).
struct KeyFinder
{
    struct Result
    {
        int key = -1, second = -1;   // best and runner-up, -1 = nothing heard yet
        float confidence = 0.0f;     // correlation of the best, 0..1
    };

    static Result find (const std::array<float, 12>& chroma)
    {
        static constexpr float major[12] { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.70f, 2.29f, 2.88f };
        static constexpr float minor[12] { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
        float total = 0.0f;
        for (float c : chroma)
            total += c;
        if (total <= 1.0e-9f)
            return {};

        auto corr = [&chroma] (const float* prof, int k) {
            float mx = 0.0f, my = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                mx += chroma[(size_t) ((i + k) % 12)];
                my += prof[i];
            }
            mx /= 12.0f;
            my /= 12.0f;
            float sxy = 0.0f, sxx = 0.0f, syy = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                const float x = chroma[(size_t) ((i + k) % 12)] - mx, y = prof[i] - my;
                sxy += x * y;
                sxx += x * x;
                syy += y * y;
            }
            return sxx > 0.0f ? sxy / std::sqrt (sxx * syy) : 0.0f;
        };
        std::array<float, 24> score {};
        for (int k = 0; k < 12; ++k)
        {
            score[(size_t) k] = corr (major, k);
            score[(size_t) k + 12] = corr (minor, k);
        }
        Result r;
        r.key = 0;
        for (int i = 1; i < 24; ++i)
            if (score[(size_t) i] > score[(size_t) r.key])
                r.key = i;
        r.second = r.key == 0 ? 1 : 0;
        for (int i = 0; i < 24; ++i)
            if (i != r.key && score[(size_t) i] > score[(size_t) r.second])
                r.second = i;
        r.confidence = std::max (0.0f, score[(size_t) r.key]);
        return r;
    }

    static const char* name (int key)
    {
        static const char* names[24] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B",
                                       "Cm", "C#m", "Dm", "Ebm", "Em", "Fm", "F#m", "Gm", "G#m", "Am", "Bbm", "Bm" };
        return key >= 0 && key < 24 ? names[key] : "-";
    }
};

} // namespace diesl
