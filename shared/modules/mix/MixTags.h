#pragma once

#include "MixDsp.h"
#include "shared/core/InstanceRegistry.h"

#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace diesl
{

// Diesl Mix's other way to its groups: instead of the group buses on channels 3-10, the Diesl instances tagged with
// a group in the shared InstanceRegistry (the group picked in each plugin's top bar). update() lists them per group,
// sums each group's level and compact spectrum, and posts the group's gain to every instance in it (the instance
// applies it after its own processing). A gain is posted again when it changes, when an instance joins the group,
// and every resendTicks updates (a new instance may have taken over a slot). An instance that leaves the group, and
// every one at release() or when steering stops, gets 0 dB back.
//
// Message thread only (update() makes Strings); the tags never touch the audio.
class MixTags
{
public:
    static constexpr int bands = InstanceRegistry::bands;
    static constexpr int resendTicks = 10;
    static constexpr auto mixPlugin = "Diesl Mix"; // other Mix instances never count as a track

    struct Track
    {
        int slot = -1;
        juce::String name, plugin;
        float levelDb = -100.0f;
    };

    struct Lane
    {
        std::vector<Track> tracks;
        float levelDb = -100.0f; // the tracks' levels summed as power
        std::array<float, bands> spectrumDb {};
    };

    explicit MixTags (InstanceRegistry& r) : registry (r) { posted.fill (none()); }
    ~MixTags() { release(); }

    // gainDb: each group's gain (Drums, Bass, Guitars, Vox). steering false: list only, and put back what was posted.
    void update (const std::array<float, MixLanes::groups>& gainDb, bool steering)
    {
        for (auto& lane : lanes)
            lane = {};
        std::array<bool, InstanceRegistry::slots> tagged {};
        const bool resend = ++ticks >= resendTicks;
        if (resend)
            ticks = 0;

        for (auto& info : registry.list())
        {
            if (info.group <= InstanceRegistry::none || info.group > MixLanes::groups || info.plugin == mixPlugin)
                continue;
            const int g = info.group - 1;
            lanes[(size_t) g].tracks.push_back ({ info.slot, info.name, info.plugin, info.levelDb });
            addPower (lanes[(size_t) g], info);
            tagged[(size_t) info.slot] = true;
            if (steering)
            {
                const float db = gainDb[(size_t) g];
                if (resend || posted[(size_t) info.slot] != db)
                    post (info.slot, db);
            }
        }
        for (auto& lane : lanes)
            finish (lane);

        // Instances that left a group (or all of them when not steering) get 0 dB back; a gone one needs nothing.
        for (int s = 0; s < InstanceRegistry::slots; ++s)
            if (! std::isnan (posted[(size_t) s]) && (! steering || ! tagged[(size_t) s]))
            {
                if (registry.isAlive (s) && posted[(size_t) s] != 0.0f)
                    registry.post (s, InstanceRegistry::Command::gainDb, 0.0f);
                posted[(size_t) s] = none();
            }
    }

    // Every instance this steered back to 0 dB.
    void release()
    {
        for (int s = 0; s < InstanceRegistry::slots; ++s)
            if (! std::isnan (posted[(size_t) s]))
            {
                if (registry.isAlive (s) && posted[(size_t) s] != 0.0f)
                    registry.post (s, InstanceRegistry::Command::gainDb, 0.0f);
                posted[(size_t) s] = none();
            }
    }

    // group: 0-3 (Drums, Bass, Guitars, Vox).
    const Lane& lane (int group) const { return lanes[(size_t) std::clamp (group, 0, MixLanes::groups - 1)]; }

    int trackCount() const
    {
        int n = 0;
        for (auto& lane : lanes)
            n += (int) lane.tracks.size();
        return n;
    }

    // The registry's bands spread over `Points` log-spaced points (the same 20 Hz - 20 kHz), for the page's spectrum.
    template <size_t Points>
    static void resample (const std::array<float, bands>& in, std::array<float, Points>& out)
    {
        for (int p = 0; p < (int) Points; ++p)
        {
            const float x = std::clamp (((float) p + 0.5f) * (float) bands / (float) Points - 0.5f, 0.0f, (float) (bands - 1));
            const int i = std::min ((int) x, bands - 2);
            const float t = x - (float) i;
            out[(size_t) p] = in[(size_t) i] + t * (in[(size_t) i + 1] - in[(size_t) i]);
        }
    }

private:
    static float none() { return std::numeric_limits<float>::quiet_NaN(); }

    void post (int slot, float db)
    {
        registry.post (slot, InstanceRegistry::Command::gainDb, db);
        posted[(size_t) slot] = db;
    }

    // Power sums while listing, turned into dB by finish().
    void addPower (Lane& lane, const InstanceRegistry::Info& info)
    {
        auto& p = power[(size_t) (&lane - lanes.data())];
        if (lane.tracks.size() == 1)
            p = {};
        p.level += std::pow (10.0, info.levelDb / 10.0);
        for (int b = 0; b < bands; ++b)
            p.spectrum[(size_t) b] += std::pow (10.0, info.spectrumDb[(size_t) b] / 10.0);
    }

    void finish (Lane& lane)
    {
        const auto& p = power[(size_t) (&lane - lanes.data())];
        if (lane.tracks.empty())
        {
            lane.spectrumDb.fill (-110.0f);
            return;
        }
        lane.levelDb = std::max (-100.0f, (float) (10.0 * std::log10 (std::max (p.level, 1.0e-10))));
        for (int b = 0; b < bands; ++b)
            lane.spectrumDb[(size_t) b] = std::max (-110.0f, (float) (10.0 * std::log10 (std::max (p.spectrum[(size_t) b], 1.0e-11))));
    }

    struct Power
    {
        double level = 0.0;
        std::array<double, bands> spectrum {};
    };

    InstanceRegistry& registry;
    std::array<Lane, MixLanes::groups> lanes;
    std::array<Power, MixLanes::groups> power;
    std::array<float, InstanceRegistry::slots> posted; // the gain posted to each slot, NaN: none
    int ticks = 0;
};

} // namespace diesl
