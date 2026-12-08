#pragma once

#include "DrumKit.h"

namespace diesl::drums
{

// The kits Diesl Drums can play: the downloaded acoustic DRSKit, and three electronic kits the plugin makes itself
// (nothing to download, no licence: every hit is synthesised when the kit is picked).
enum class KitChoice { acoustic, house, synthwave, ambient, lofi, count };
inline constexpr int numKitChoices = (int) KitChoice::count;

const char* kitChoiceName (KitChoice);
// One line on what the kit is for.
const char* kitChoiceDescription (KitChoice);

// Makes an electronic kit, the same shape as a loaded one: every hit in a few velocity layers with round-robin
// twins, each with a dry close stem, a stereo "overhead" layer (the width) and a stereo room (the kit's own space).
//   House: a 909-style kit: punchy sine kick with a click, noisy snare, a clap on the rim pad, metallic hats.
//   Synthwave: an 80s drum machine: tight kick, a snare in a big gated room, clap, Simmons-style toms, long crash.
//   Ambient: soft and deep for slow, airy songs (Low Roar): a round kick, a brushed snare, a woody rim, soft
//   hats and swelling cymbals in a long, dark room.
// Runs in a fraction of a second; shouldStop is polled between hits. nullptr for KitChoice::acoustic.
std::unique_ptr<Kit> makeSynthKit (KitChoice, double sampleRate = 48000.0, const std::function<bool()>& shouldStop = {});

} // namespace diesl::drums
