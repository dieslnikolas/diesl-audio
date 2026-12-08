#pragma once

#include "Library.h"
#include "shared/kit/Tone3000.h"

// The TONE3000 client lives in shared/kit (every Diesl plugin's Sound kit downloads with it); AmpStack keeps calling
// it t3k:: and adds the library kind a tone belongs to.
namespace ampstack
{
namespace t3k = diesl::t3k;

inline Library::Kind kindFor (const t3k::Tone& tone)
{
    const auto category = t3k::categoryFor (tone);
    return category == "Pedals" ? Library::Kind::pedal : (category == "Amps" ? Library::Kind::amp : Library::Kind::cab);
}
} // namespace ampstack
