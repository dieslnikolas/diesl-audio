#pragma once

#include "shared/core/LibraryFolder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace diesl::drums
{

// The pieces of the kit, one pad each on the page.
// Clap and Perc came later: at the end, so the older pads keep their parameters.
enum class Piece { kick, snare, rim, hihat, tom1, tom2, tom3, crash1, crash2, ride, clap, perc, count };
inline constexpr int numPieces = (int) Piece::count;

// What can be played: a piece can have more than one (the hi-hat closed, pedal and open; the ride and its bell).
enum class Hit { kick, snare, sideStick, hatClosed, hatPedal, hatOpen, tom1, tom2, tom3, crash1, crash2, ride, rideBell, clap, perc, count };
inline constexpr int numHits = (int) Hit::count;

Piece pieceOf (Hit);
const char* pieceName (Piece);
const char* hitName (Hit);
// The hit a MIDI note plays, General MIDI drum map (plus the EZdrummer hi-hat edge notes 22 and 26): side stick 37 on
// the rim pad, hand clap 39 on the clap pad, tambourine, cowbell and shakers on the perc pad; -1 for none.
int hitForNote (int note);
// A note as the pads show it: "C2" for 36 (middle C = C4, Reaper's default naming).
juce::String noteName (int note);
// The note a click on a pad plays (the piece's main hit).
int noteForPiece (Piece);
// Hits in the same choke group cut each other off (the hi-hat: a closed hat or the pedal stops an open one).
int chokeGroup (Hit);

// One recorded hit, mixed down from the kit's microphones to three stems: the piece's own close mic (mono), the
// overheads and the room (stereo each). Stored as 16-bit, normalised to its own peak, with the gain that undoes that.
struct Sample
{
    static constexpr int stems = 5; // close, overhead L / R, room L / R, interleaved
    std::vector<int16_t> data;
    int frames = 0;
    float gain = 1.0f;
    float strength = 0.0f; // the square root of the kit's power value: a measure of amplitude, for picking by velocity
};

// Every hit of one kind, softest first.
struct Articulation
{
    std::vector<Sample> samples;
    bool hasClose = false; // whether the close stem holds anything (cymbals have no close mic of their own)
};

struct Kit
{
    juce::String name;
    double sampleRate = 44100.0;
    float gain = 1.0f; // the kit's level trim, so every kit plays a groove at about the same loudness
    std::array<Articulation, numHits> hits;
    size_t bytes() const;
    bool has (Hit h) const { return ! hits[(size_t) h].samples.empty(); }
};

// The sample velocity (0..1] asks for: the hit nearest in strength, a random one of its neighbours so repeated notes
// do not machine-gun (never the one played last, when there is a choice). Sets gain to what brings the pick to the
// strength asked for (within 0.5..2), so velocity stays smooth between the recorded hits.
int pickSample (const Articulation&, float velocity, int lastPick, juce::Random&, float& gain);

// --- The free kit ------------------------------------------------------------------------------

// Where a hit comes from in a DrumGizmo kit: an instrument folder, and the close mic channel (empty: none).
struct HitSource
{
    Hit hit;
    const char* instrument;
    const char* closeMic;
};

// A downloadable DrumGizmo kit (drumgizmo.org: an XML file per instrument, each hit one multi-channel WAV).
struct KitSpec
{
    const char* id;
    const char* title;
    const char* folder; // relative to the library; the zip unpacks its top folder into folder's parent
    const char* url;
    juce::int64 zipBytes;
    const char* licence;
    const char* credit;
    std::array<HitSource, numHits> sources;
    const char* overheads[2];
    const char* room[2];
};

// DRSKit 2.1 by the DrumGizmo team (CC BY 4.0): a handmade DRS kit with Paiste cymbals, recorded with 13 mics.
const KitSpec& drsKit();

inline juce::File drumsFolder() { return libraryFolder().getChildFile ("Drums"); }
inline juce::File kitFolder (const KitSpec& spec) { return libraryFolder().getChildFile (spec.folder); }
// Whether every instrument file the kit needs is there.
bool isKitInstalled (const KitSpec&, const juce::File& folder);

// Reads a DrumGizmo kit from its folder (on a loader thread: this reads about 2 GB). At most maxPerHit hits of each
// kind are kept (spread over the whole range, softest to hardest) and tails longer than maxSeconds fade out.
// shouldStop is polled between files; null and an error message when it fails or stops.
struct LoadOptions
{
    int maxPerHit = 20;
    double maxSeconds = 6.0;
    std::function<bool()> shouldStop;
    std::function<void (float)> progress; // 0..1
};
std::unique_ptr<Kit> loadDrumGizmoKit (const KitSpec&, const juce::File& folder, const LoadOptions&, juce::String& error);

// The zip entries the kit needs (its instrument folders and the README), relative to the zip's root.
bool isNeededEntry (const KitSpec&, const juce::String& path);

} // namespace diesl::drums
