#pragma once

#include "DrumKit.h"

namespace diesl::drums
{

// The kits Diesl Drums can play: the downloaded acoustic DRSKit, the electronic kits the plugin makes itself
// (nothing to download, no licence: every hit is synthesised when the kit is picked).
// After them, kits played from the free 80s Pop Drums download (SampleRadar; SampleKits.h). New kits go at the end,
// so saved projects keep their kit.
enum class KitChoice { acoustic, house, synthwave, ambient, lofi, pop80a, pop80b, pop80c, pop80d, gated80, ambientSpace,
                       tr8, airbase, count };
inline constexpr int numKitChoices = (int) KitChoice::count;

const char* kitChoiceName (KitChoice);
// The kits the plugin makes itself (House, Synthwave, Ambient earthy and space, Lo-fi); the sample kits are in SampleKits.h.
inline bool isSynthKitChoice (KitChoice k) { return (k >= KitChoice::house && k <= KitChoice::lofi) || k == KitChoice::ambientSpace; }
// One line on what the kit is for.
const char* kitChoiceDescription (KitChoice);

// Makes an electronic kit, the same shape as a loaded one: every hit in a few velocity layers with round-robin
// twins, each with a dry close stem, a stereo "overhead" layer (the width) and a stereo room (the kit's own space).
//   House: a 909-style kit: punchy sine kick with a click, noisy snare, a clap on the rim pad, metallic hats.
//   Synthwave: an 80s drum machine: tight kick, a snare in a big gated room, clap, Simmons-style toms, long crash.
//   Ambient: soft and deep for slow, airy songs (Low Roar): a round kick, a brushed snare, a woody rim, soft
//   hats and swelling cymbals in a long, dark room.
// Runs in a fraction of a second; shouldStop is polled between hits. nullptr for KitChoice::acoustic.
// The kits' own room, for the sample kits too: a small Freeverb-style reverb of a dry pair into outL / outR (sized
// like the dry signal plus the tail), peaking at level times the dry peak; gate > 0 cuts it after that many seconds.
void renderKitRoom (const std::vector<float>& dryL, const std::vector<float>& dryR, std::vector<float>& outL, std::vector<float>& outR,
                    double seconds, double damping, double gate, double sampleRate, float level);

std::unique_ptr<Kit> makeSynthKit (KitChoice, double sampleRate = 48000.0, const std::function<bool()>& shouldStop = {});

} // namespace diesl::drums
