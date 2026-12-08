#include "ReverbModule.h"

#include "Spaces.h"
#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo ReverbModule::info {
    "Reverb", "REVERB", "Diesl Reverb",
    "Room to hall, synthetic or a measured real space. Size sets how big it is, Decay how long it rings, Tone darkens the tail.",
    ids::on, 0xff8f8cff
};

ReverbModule::ReverbModule() { startTimerHz (5); }

ReverbModule::~ReverbModule()
{
    stopTimer();
    loader.removeAllJobs (true, 10000);
}

void ReverbModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    for (auto id : { ids::on, ids::size, ids::decay, ids::predelay, ids::tone, ids::lowCut, ids::highCut, ids::mix, ids::mode, ids::duck,
                     ids::duckRelease, ids::gate })
        addParameter (layout, id);
    if (returnAvailable)
        addParameter (layout, ids::wetOnly);
}

void ReverbModule::addParameter (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const juce::String& id)
{
    using namespace params;
    if (id == ids::on)
        addBool (layout, ids::on, "Reverb On", false);
    else if (id == ids::size)
        addFloat (layout, ids::size, "Reverb Size", Range (0.0f, 1.0f), 0.4f, formatPercent);
    else if (id == ids::decay)
        addFloat (layout, ids::decay, "Reverb Decay", skewed (0.2f, 10.0f, 1.5f), 1.5f,
                  [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; });
    else if (id == ids::predelay)
        addFloat (layout, ids::predelay, "Reverb Pre-delay", Range (0.0f, 150.0f, 0.1f), 15.0f, formatMs);
    else if (id == ids::tone)
        addFloat (layout, ids::tone, "Reverb Tone", skewed (1000.0f, 16000.0f, 5000.0f), 6000.0f, formatHz);
    else if (id == ids::lowCut)
        addFloat (layout, ids::lowCut, "Reverb Low Cut", skewed (20.0f, 1000.0f, 200.0f), 150.0f, formatHz);
    else if (id == ids::highCut)
        addFloat (layout, ids::highCut, "Reverb High Cut", skewed (1000.0f, 20000.0f, 6000.0f), 9000.0f, formatHz);
    else if (id == ids::mix)
        addFloat (layout, ids::mix, "Reverb Mix", Range (0.0f, 1.0f), 0.2f, formatPercent);
    else if (id == ids::mode)
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mode, 1 }, "Reverb Mode",
                                                                  juce::StringArray { "Algorithmic", "Real space" }, 0));
    else if (id == ids::duck)
        addFloat (layout, ids::duck, "Reverb Duck", Range (0.0f, 24.0f, 0.1f), 0.0f,
                  [] (float v, int) { return v < 0.05f ? juce::String ("Off") : "-" + juce::String (v, 1) + " dB"; });
    else if (id == ids::duckRelease)
        addFloat (layout, ids::duckRelease, "Reverb Duck Release", skewed (50.0f, 2000.0f, 400.0f), 400.0f, formatMs);
    else if (id == ids::gate)
        addFloat (layout, ids::gate, "Reverb Gate", Range (0.0f, 800.0f, 1.0f), 0.0f,
                  [] (float v, int) { return v < 1.0f ? juce::String ("Off") : formatMs (v, 0); });
    else if (id == ids::wetOnly)
        addBool (layout, ids::wetOnly, "Reverb Return", false);
    else
        jassertfalse;
}

juce::String ReverbModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::size, "Size of the space: small for a booth or room, large for a hall. Bigger also spreads the echoes further apart." },
        { ids::decay, "How long the reverb rings after you stop: under 1 s for a room, 2-4 s for a hall." },
        { ids::predelay, "Small gap before the reverb starts, keeps the attack clear." },
        { ids::tone, "Brightness of the reverb tail. Lower is darker and softer." },
        { ids::mix, "How much reverb you hear." },
        { ids::lowCut, "Removes low end from the reverb only, so the space does not muddy the guitar." },
        { ids::highCut, "Removes the top from the reverb only, for a darker, less splashy space." },
        { ids::duck, "Ducking: while you sing, the reverb tail is turned down by this much, and it blooms in the gaps. "
                     "Keeps a big space without washing out the words. 6-10 dB is typical on a vocal." },
        { ids::duckRelease, "How fast the tail comes back after a phrase. Short pumps with the words, long swells in slowly." },
        { ids::gate, "Gated reverb, the 80s snare: each hit opens a big tail that stops dead this many ms later instead of "
                     "fading. 200-400 ms on a snare or toms. Off: the tail rings out as usual." },
        { ids::wetOnly, "Return: only the reverb, no dry sound. For an FX return track that the other tracks send to." },
        { ids::mode, "Algorithmic: a smooth synthetic room you can shape freely. Real space: a measured room, hall or "
                     "cathedral from the OpenAIR library (download them in the Sound kit)." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void ReverbModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    size = param (s, ids::size);
    decay = param (s, ids::decay);
    predelay = param (s, ids::predelay);
    tone = param (s, ids::tone);
    mix = param (s, ids::mix);
    lowCut = param (s, ids::lowCut);
    highCut = param (s, ids::highCut);
    mode = param (s, ids::mode);
    duck = param (s, ids::duck);
    duckRelease = param (s, ids::duckRelease);
    wetOnly = s.getRawParameterValue (ids::wetOnly);
    gateMs = s.getRawParameterValue (ids::gate);
}

void ReverbModule::prepare (double sr, int maxBlock, int)
{
    sampleRate = sr;
    reverb.prepare (sr);
    space.prepare (sr, maxBlock);
    scratch.assign ((size_t) maxBlock, 0.0f);
    dryL.assign ((size_t) maxBlock, 0.0f);
    dryR.assign ((size_t) maxBlock, 0.0f);
    duckGains.assign ((size_t) maxBlock, 1.0f);
    ducker.prepare (sr);
    wetGate.prepare (sr);
    lastMode = -1;
}

void ReverbModule::reset()
{
    reverb.reset();
    space.reset();
    ducker.reset();
    wetGate.reset();
}

void ReverbModule::process (float* const* channels, int numChannels, int n)
{
    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : scratch.data();
    if (numChannels < 2)
        std::copy (left, left + n, right);

    // Return: keep the input and take the dry part off afterwards (every path mixes it in as 1 - mix / 2).
    const bool returnOnly = wetOnly != nullptr && wetOnly->load() > 0.5f;
    if (returnOnly)
    {
        std::copy (left, left + n, dryL.data());
        std::copy (right, right + n, dryR.data());
    }

    const int m = val (mode) > 0.5f ? 1 : 0;
    if (m != lastMode)
        reset();
    lastMode = m;
    // Ducking: the gains come from the dry sound before the reverb touches it.
    const float* gains = nullptr;
    if (const float d = val (duck); d > 0.05f)
    {
        ducker.compute (left, right, n, d, val (duckRelease), duckGains.data());
        gains = duckGains.data();
    }
    else
        ducker.current.store (0.0f, std::memory_order_relaxed);
    // Gate: the tail stops dead after each hit (on top of the ducking, if any).
    if (const float g = gateMs != nullptr ? gateMs->load() : 0.0f; g >= 1.0f)
    {
        if (gains == nullptr)
            std::fill (duckGains.begin(), duckGains.begin() + n, 1.0f);
        wetGate.apply (left, right, n, g, duckGains.data());
        gains = duckGains.data();
    }
    else
        wetGate.reset();
    if (m == 0)
    {
        reverb.setCuts (val (lowCut), val (highCut));
        reverb.process (left, right, n, val (size), val (decay), val (predelay), val (tone), val (mix), 1.0f, gains);
    }
    else if (spaceLoaded.load())
    {
        // Size, Decay and Tone are baked into the IR off this thread; pre-delay, cuts and mix work here.
        space.setCuts (val (lowCut), val (highCut));
        space.process (left, right, n, val (predelay), val (mix), gains);
    }
    else
    {
        // No space yet: the dry part only, so the level does not jump when one arrives.
        const float dry = 1.0f - 0.5f * val (mix);
        for (int i = 0; i < n; ++i)
        {
            left[i] *= dry;
            right[i] *= dry;
        }
    }

    if (returnOnly)
    {
        const float dry = 1.0f - 0.5f * val (mix);
        for (int i = 0; i < n; ++i)
        {
            left[i] -= dry * dryL[(size_t) i];
            right[i] -= dry * dryR[(size_t) i];
        }
    }

    if (numChannels < 2)
        for (int i = 0; i < n; ++i)
            left[i] = 0.5f * (left[i] + right[i]);
}

// --- The space ------------------------------------------------------------------------------------

void ReverbModule::setStatus (SpaceStatus s)
{
    {
        const juce::ScopedLock sl (spaceLock);
        spaceStatus = std::move (s);
    }
    ++spaceVersion;
    if (onSpaceChanged)
        onSpaceChanged();
}

ReverbModule::SpaceStatus ReverbModule::getSpaceStatus() const
{
    const juce::ScopedLock sl (spaceLock);
    return spaceStatus;
}

SpaceReverb::Shaped ReverbModule::getSpaceShape() const
{
    const juce::ScopedLock sl (spaceLock);
    SpaceReverb::Shaped s;
    s.envelopeDb = spaceShape.envelopeDb;
    s.seconds = spaceShape.seconds;
    s.naturalRt60 = spaceShape.naturalRt60;
    s.rt60 = spaceShape.rt60;
    return s;
}

ReverbModule::SpaceSettings ReverbModule::currentSpaceSettings() const
{
    return { val (size), val (decay), val (tone), sampleRate > 0.0 ? sampleRate : 48000.0 };
}

void ReverbModule::loadSpace (const juce::File& file)
{
    const int generation = ++spaceGeneration;
    {
        const juce::ScopedLock sl (spaceLock);
        spaceRef = spaceReference (file);
    }
    setStatus ({ file, file.existsAsFile() ? LoadState::loading : LoadState::failed, file.existsAsFile() ? "" : "File not found" });
    if (! file.existsAsFile())
        return;

    ++spaceJobs;
    loader.addJob ([this, file, generation] {
        juce::String error;
        auto ir = SpaceReverb::read (file, error);
        if (generation == spaceGeneration.load())
        {
            if (ir == nullptr)
                setStatus ({ file, LoadState::failed, error });
            else
            {
                {
                    const juce::ScopedLock sl (spaceLock);
                    spaceIr = std::move (ir);
                }
                shapeSpace (generation);
                setStatus ({ file, LoadState::ready, {} });
            }
        }
        --spaceJobs;
    });
}

// Loader thread: fits the space to the host rate and the knobs and hands it to the convolution.
void ReverbModule::shapeSpace (int generation)
{
    std::shared_ptr<const SpaceIr> ir;
    {
        const juce::ScopedLock sl (spaceLock);
        ir = spaceIr;
    }
    if (ir == nullptr || generation != spaceGeneration.load())
        return;
    const auto settings = currentSpaceSettings();
    auto shaped = SpaceReverb::shape (*ir, settings.rate, settings.size, settings.decay, settings.tone);
    space.load (std::move (shaped.buffer), settings.rate);
    spaceSwapAt = juce::Time::getMillisecondCounter();
    {
        const juce::ScopedLock sl (spaceLock);
        spaceShape = std::move (shaped);
        shapedFor = settings;
    }
    spaceLoaded = true;
    ++spaceVersion;
}

void ReverbModule::clearSpace()
{
    ++spaceGeneration;
    {
        const juce::ScopedLock sl (spaceLock);
        spaceIr.reset();
        spaceShape = {};
        shapedFor = {};
        spaceRef = {};
    }
    spaceLoaded = false;
    setStatus ({});
}

void ReverbModule::loadSpaceReference (const juce::String& ref)
{
    const auto file = resolveLibraryReference (ref);
    if (file == juce::File())
    {
        clearSpace();
        setStatus ({ {}, LoadState::failed, "Not in your library yet: " + ref.substring (1).upToFirstOccurrenceOf ("|", false, false)
                                                + ". Get it in the Sound kit." });
    }
    else if (file != getSpaceStatus().file || getSpaceStatus().state == LoadState::failed)
        loadSpace (file);
    // The reference stays as the preset wrote it, so it survives saving even before the download.
    const juce::ScopedLock sl (spaceLock);
    spaceRef = isLibraryReference (ref) ? ref : juce::String();
}

void ReverbModule::kitChanged()
{
    juce::String ref;
    {
        const juce::ScopedLock sl (spaceLock);
        ref = spaceRef;
    }
    if (ref.isNotEmpty() && ! isSpaceLoaded() && resolveLibraryReference (ref) != juce::File())
        loadSpaceReference (ref);
}

juce::String ReverbModule::getSpaceReference() const
{
    const auto file = getSpaceStatus().file;
    juce::String ref;
    {
        const juce::ScopedLock sl (spaceLock);
        ref = spaceRef;
    }
    if (ref.isNotEmpty() && (file == juce::File() || resolveLibraryReference (ref) == file))
        return ref;
    if (const auto r = spaceReference (file); r.isNotEmpty())
        return r;
    return file == juce::File() ? juce::String() : file.getFullPathName();
}

bool ReverbModule::waitForSpace (int timeoutMs)
{
    const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (spaceJobs.load() > 0 || getSpaceStatus().state == LoadState::loading)
    {
        if (juce::Time::getMillisecondCounter() > deadline)
            return false;
        juce::Thread::sleep (5);
    }
    // The convolution prepares the IR on its own thread; give it time before the next block picks it up.
    while (juce::Time::getMillisecondCounter() - spaceSwapAt.load() < 400)
        juce::Thread::sleep (5);
    return getSpaceStatus().state == LoadState::ready;
}

void ReverbModule::timerCallback()
{
    // Size, Decay or Tone moved in Real space mode (or the host rate changed): shape the space again.
    if (! spaceLoaded.load() || val (mode) < 0.5f || spaceJobs.load() > 0)
        return;
    bool changed;
    {
        const juce::ScopedLock sl (spaceLock);
        changed = ! (shapedFor == currentSpaceSettings());
    }
    if (changed)
    {
        ++spaceJobs;
        loader.addJob ([this, generation = spaceGeneration.load()] {
            shapeSpace (generation);
            --spaceJobs;
        });
    }
}

void ReverbModule::saveExtraState (juce::XmlElement& xml) const { xml.setAttribute ("space", getSpaceReference()); }

void ReverbModule::loadExtraState (const juce::XmlElement& xml)
{
    if (const auto ref = xml.getStringAttribute ("space"); ref.isNotEmpty())
        loadSpaceReference (ref);
    else if (xml.hasAttribute ("space"))
        clearSpace();
}

// --- Page -----------------------------------------------------------------------------------------

namespace
{
// What the reverb does to one pluck: the dry hit, the pre-delay gap, early reflections (denser and later
// for a bigger room) and the tail fading over the decay time, coloured by how bright it is. In Real space
// mode the tail is the envelope of the space's IR as it plays (after Size, Decay and Tone). Below, the
// band the reverb keeps between its low and high cut.
class ReverbPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    ReverbPicture (ReverbModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
    {
        setTooltip ("One pluck through the reverb: white = your note, then the pre-delay gap, the first reflections "
                    "(more and later in a bigger room) and the tail fading out over the Decay time. "
                    "With Duck up, the tail stays down while you sing (the bright bar at the bottom) and blooms after it; "
                    "the dashed line is the tail without ducking. "
                    "The yellow curve on top is the reverb's EQ: which frequencies ring (Low cut, High cut and Tone), 20 Hz - 20 kHz along the top.");
        startTimerHz (15);
    }

    void paint (juce::Graphics& g) override
    {
        auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
        const float size = v (ReverbModule::ids::size), decay = v (ReverbModule::ids::decay), pre = v (ReverbModule::ids::predelay) * 0.001f;
        const float tone = v (ReverbModule::ids::tone), lowCut = v (ReverbModule::ids::lowCut), highCut = v (ReverbModule::ids::highCut), mix = v (ReverbModule::ids::mix);
        const bool isOn = v (ReverbModule::ids::on) > 0.5f;
        const bool real = v (ReverbModule::ids::mode) > 0.5f;
        const auto space = real ? module.getSpaceShape() : SpaceReverb::Shaped {};
        const bool hasSpace = ! space.envelopeDb.empty();

        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (12.0f, 10.0f);

        const float span = real ? std::max (0.6f, pre + (hasSpace ? space.seconds : 2.0f)) : std::max (0.6f, pre + decay * 1.15f);
        auto xFor = [&] (float t) { return area.getX() + area.getWidth() * t / span; };
        auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, area.getBottom(), area.getY() + 14.0f); };

        g.setFont (DieslLookAndFeel::font (11.0f));
        for (float t = 0.0f; t <= span; t += span > 3.0f ? 1.0f : (span > 1.2f ? 0.5f : 0.1f))
        {
            g.setColour (palette::outline.withAlpha (0.45f));
            g.drawVerticalLine ((int) xFor (t), area.getY(), area.getBottom());
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.drawText (t < 1.0f ? juce::String (juce::roundToInt (t * 1000)) + " ms" : juce::String (t, 1) + " s",
                        juce::Rectangle<float> (xFor (t) + 3.0f, area.getBottom() - 13.0f, 50.0f, 12.0f), juce::Justification::left);
        }

        const auto tail = colour.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 0.6f, (std::min (tone, highCut) - 2000.0f) / 20000.0f));
        const float level = juce::Decibels::gainToDecibels (std::max (mix, 0.01f));

        // Ducking: the tail stays down by Duck while the voice sings (a phrase, drawn as a bar along the bottom),
        // then comes back over the release. duckAt (t) is how many dB the tail is down at t.
        const float duckDb = v (ReverbModule::ids::duck), duckRelease = v (ReverbModule::ids::duckRelease) * 0.001f;
        const bool ducking = duckDb > 0.05f;
        const float phrase = span * 0.3f;
        // Gate: the tail stops dead the gate time after the hit (drawn as a cliff).
        const auto* gateParam = state.getRawParameterValue (ReverbModule::ids::gate);
        const float gate = gateParam != nullptr ? gateParam->load() * 0.001f : 0.0f;
        auto duckAt = [=] (float t) {
            if (gate > 0.0005f && t > gate + 0.03f)
                return 120.0f;
            if (! ducking)
                return 0.0f;
            return t <= phrase ? duckDb : duckDb * std::exp (-4.6f * (t - phrase) / std::max (0.02f, duckRelease));
        };

        if (real)
            paintSpace (g, space, area, xFor, yFor, pre, level, tail, isOn, duckAt);
        else
            paintTail (g, area, xFor, yFor, span, pre, size, decay, level, tail, isOn, duckAt);

        if (ducking)
        {
            g.setColour (palette::text.withAlpha (0.55f));
            g.fillRoundedRectangle (juce::Rectangle<float> (xFor (0.0f), area.getBottom() - 4.0f, xFor (phrase) - xFor (0.0f), 3.0f), 1.5f);
            g.setFont (DieslLookAndFeel::font (10.5f, true));
            g.drawText ("SINGING: TAIL -" + juce::String (duckDb, 1) + " dB", juce::Rectangle<float> (xFor (phrase) - 200.0f, area.getBottom() - 18.0f, 196.0f, 12.0f),
                        juce::Justification::right);
        }

        // Dry hit and pre-delay.
        g.setColour (palette::text);
        g.drawLine (xFor (0.0f) + 1.0f, yFor (-60.0f), xFor (0.0f) + 1.0f, yFor (0.0f), 2.4f);
        if (pre > 0.002f)
        {
            g.setColour (palette::textDim.withAlpha (0.12f));
            g.fillRect (juce::Rectangle<float> (xFor (0.0f) + 3.0f, area.getY(), xFor (pre) - xFor (0.0f) - 3.0f, area.getHeight()));
        }
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        juce::String header = "PRE-DELAY " + juce::String (juce::roundToInt (pre * 1000.0f)) + " ms   ";
        if (! real)
            header << "DECAY " << juce::String (decay, 2) << " s";
        else if (hasSpace)
            header << "DECAY " << juce::String (space.rt60, 2) << " s"
                   << (space.rt60 < space.naturalRt60 - 0.01f ? " (the space: " + juce::String (space.naturalRt60, 2) + " s)" : juce::String (" (as measured)"));
        if (v (ReverbModule::ids::duck) > 0.05f)
            header << "   DUCK -" << juce::String (module.getDuckDb(), 1) << " dB";
        if (gate > 0.0005f)
            header << "   GATE " << juce::String (juce::roundToInt (gate * 1000.0f)) << " ms";
        g.drawText (header, area.withHeight (14.0f), juce::Justification::topRight);

        // The reverb's EQ over the same picture: which frequencies ring (frequency axis along the top).
        paintResponse (g, area, lowCut, highCut, tone, tail, isOn);
    }

private:
    // The reverb's EQ over 20 Hz - 20 kHz: its low and high cut (12 dB/oct each) and Tone, which darkens the tail
    // gently above it. Filled under the curve, the band that rings most is the brightest.
    static void paintResponse (juce::Graphics& g, juce::Rectangle<float> area, float lowCut, float highCut, float tone, juce::Colour tail, bool isOn)
    {
        // Drawn over the tail: its own frequency axis (20 Hz - 20 kHz, ticks along the top), 0 dB a third down.
        auto r = area.withTrimmedTop (20.0f);
        constexpr double rate = 48000.0;
        Biquad hp, lp, damp;
        hp.set (Biquad::Type::highPass, rate, lowCut, 0.707);
        lp.set (Biquad::Type::lowPass, rate, std::min (highCut, 20000.0f), 0.707);
        damp.set (Biquad::Type::lowPass, rate, std::min (tone * 1.5f, 20000.0f), 0.5);
        auto fx = [&] (float f) { return r.getX() + r.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); };
        auto yFor = [&] (double db) { return juce::jmap ((float) juce::jlimit (-36.0, 3.0, db), -36.0f, 3.0f, r.getBottom(), r.getY() + r.getHeight() * 0.25f); };

        const auto eqColour = juce::Colour (0xfffeca57);
        g.setFont (DieslLookAndFeel::font (10.0f));
        for (float f : { 100.0f, 1000.0f, 10000.0f })
        {
            g.setColour (eqColour.withAlpha (0.5f));
            g.drawVerticalLine ((int) fx (f), area.getY() + 16.0f, area.getY() + 22.0f);
            g.setColour (eqColour.withAlpha (0.7f));
            g.drawText (f < 1000.0f ? "100 Hz" : (f < 5000.0f ? "1 kHz" : "10 kHz"), juce::Rectangle<float> (fx (f) + 3.0f, area.getY() + 14.0f, 50.0f, 11.0f),
                        juce::Justification::left);
        }

        juce::Path curve, fill;
        fill.startNewSubPath (r.getX(), r.getBottom());
        for (int i = 0; i <= 160; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, (float) i / 160.0f);
            const double db = hp.magnitudeDb (f, rate) + lp.magnitudeDb (f, rate) + damp.magnitudeDb (f, rate);
            const float x = fx (f), y = yFor (db);
            i == 0 ? curve.startNewSubPath (x, y) : curve.lineTo (x, y);
            fill.lineTo (x, y);
        }
        fill.lineTo (r.getRight(), r.getBottom());
        fill.closeSubPath();
        g.setColour (eqColour.withAlpha (isOn ? 0.08f : 0.03f));
        g.fillPath (fill);
        g.setColour (eqColour.withAlpha (isOn ? 0.9f : 0.35f));
        g.strokePath (curve, juce::PathStrokeType (1.8f));
        juce::ignoreUnused (tail);

        g.setColour (eqColour);
        g.setFont (DieslLookAndFeel::font (10.5f, true));
        g.drawText ("EQ  " + juce::String (juce::roundToInt (lowCut)) + " Hz - " + juce::String (highCut / 1000.0f, 1) + " kHz,  TONE "
                        + juce::String (tone / 1000.0f, 1) + " kHz",
                    area.withHeight (14.0f), juce::Justification::topLeft);
    }

    template <typename XFor, typename YFor, typename DuckAt>
    void paintTail (juce::Graphics& g, juce::Rectangle<float> area, XFor xFor, YFor yFor, float span, float pre, float size, float decay, float level,
                    juce::Colour tail, bool isOn, DuckAt duckAt)
    {
        // Tail: from the end of the early reflections down by 60 dB over the decay time.
        const float tailStart = pre + 0.01f + 0.06f * size;
        juce::Path tailPath, undocked;
        tailPath.startNewSubPath (xFor (tailStart), yFor (-60.0f));
        bool ducked = false;
        for (int i = 0; i <= 80; ++i)
        {
            const float t = tailStart + (span - tailStart) * (float) i / 80.0f;
            const float db = level - 6.0f - 60.0f * (t - tailStart) / std::max (0.05f, decay);
            const float d = duckAt (t);
            ducked = ducked || d > 0.05f;
            tailPath.lineTo (xFor (t), yFor (db - d));
            if (i == 0)
                undocked.startNewSubPath (xFor (t), yFor (db));
            else
                undocked.lineTo (xFor (t), yFor (db));
        }
        tailPath.lineTo (xFor (span), yFor (-60.0f));
        tailPath.closeSubPath();
        g.setGradientFill (juce::ColourGradient (tail.withAlpha (isOn ? 0.55f : 0.15f), xFor (tailStart), area.getY(),
                                                 tail.withAlpha (0.0f), xFor (span), area.getBottom(), false));
        g.fillPath (tailPath);
        if (ducked)
            strokeDashed (g, undocked, tail.withAlpha (isOn ? 0.7f : 0.25f));

        // Early reflections.
        juce::Random rng (17);
        const int count = 6 + (int) (size * 18.0f);
        for (int k = 0; k < count; ++k)
        {
            const float t = pre + 0.004f + (0.01f + 0.06f * size) * rng.nextFloat();
            const float db = level - 4.0f - 14.0f * rng.nextFloat() - 10.0f * (t - pre) / 0.07f - duckAt (t);
            g.setColour (tail.withAlpha (isOn ? 0.9f : 0.3f));
            g.drawLine (xFor (t), yFor (-60.0f), xFor (t), yFor (db), 1.6f);
        }
    }

    // The space's real envelope from the pre-delay on: the direct sound, its reflections and the tail.
    template <typename XFor, typename YFor, typename DuckAt>
    void paintSpace (juce::Graphics& g, const SpaceReverb::Shaped& space, juce::Rectangle<float> area, XFor xFor, YFor yFor,
                     float pre, float level, juce::Colour tail, bool isOn, DuckAt duckAt)
    {
        if (space.envelopeDb.empty())
        {
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (13.0f));
            g.drawText ("No space loaded yet", area, juce::Justification::centred);
            return;
        }
        const int count = (int) space.envelopeDb.size();
        juce::Path env, undocked;
        env.startNewSubPath (xFor (pre), yFor (-60.0f));
        bool ducked = false;
        for (int k = 0; k < count; ++k)
        {
            const float t = pre + space.seconds * (float) k / (float) count;
            const float db = level - 4.0f + space.envelopeDb[(size_t) k], d = duckAt (t);
            ducked = ducked || d > 0.05f;
            env.lineTo (xFor (t), yFor (db - d));
            if (k == 0)
                undocked.startNewSubPath (xFor (t), yFor (db));
            else
                undocked.lineTo (xFor (t), yFor (db));
        }
        env.lineTo (xFor (pre + space.seconds), yFor (-60.0f));
        env.closeSubPath();
        if (ducked)
            strokeDashed (g, undocked, tail.withAlpha (isOn ? 0.6f : 0.2f));
        g.setGradientFill (juce::ColourGradient (tail.withAlpha (isOn ? 0.75f : 0.2f), xFor (pre), area.getY(),
                                                 tail.withAlpha (isOn ? 0.15f : 0.05f), xFor (pre + space.seconds), area.getBottom(), false));
        g.fillPath (env);
        g.setColour (tail.withAlpha (isOn ? 0.95f : 0.35f));
        g.strokePath (env, juce::PathStrokeType (1.2f));
    }

    static void strokeDashed (juce::Graphics& g, const juce::Path& p, juce::Colour c)
    {
        juce::Path dashed;
        const float dashes[] { 4.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (c);
        g.fillPath (dashed);
    }

    void timerCallback() override { repaint(); }
    ReverbModule& module;
    juce::AudioProcessorValueTreeState& state;
    juce::Colour colour;
};

// The spaces in the library's Spaces folder, the credit of the chosen one (OpenAIR's are CC BY: the authors are
// named wherever a space is picked) and, while the folder is empty, the way to the Sound kit.
class SpacePicker : public juce::Component, private juce::Timer
{
public:
    SpacePicker (ReverbModule& m, juce::Colour c) : module (m), colour (c)
    {
        box.setColour (juce::ComboBox::backgroundColourId, palette::panel);
        box.setColour (juce::ComboBox::outlineColourId, palette::outline);
        box.setColour (juce::ComboBox::textColourId, palette::text);
        box.setColour (juce::ComboBox::arrowColourId, palette::textDim);
        box.setTextWhenNothingSelected ("Pick a space");
        box.setTooltip ("Measured rooms and halls in Music/AmpStack/Spaces. Size, Decay and Tone reshape the space, "
                        "the other knobs work as in Algorithmic mode.");
        box.onChange = [this] {
            const int i = box.getSelectedItemIndex();
            if (i >= 0 && i < files.size() && files[i] != module.getSpaceStatus().file)
                module.loadSpace (files[i]);
        };
        kitButton.setTooltip ("Opens the Sound kit: four free spaces from the OpenAIR library, one click each");
        kitButton.onClick = [this] { openKit(); };
        addChildComponent (box);
        addAndMakeVisible (kitButton);
        refresh();
        startTimer (1500);
    }

    void refresh()
    {
        files = spaceFiles();
        box.clear (juce::dontSendNotification);
        juce::StringArray names;
        for (const auto& f : files)
            names.add (spaceName (f));
        for (int i = 0; i < files.size(); ++i)
        {
            // Several files of one space (positions in the room) get their file name too.
            const bool shared = names.indexOf (names[i]) != i || names.indexOf (names[i], false, i + 1) >= 0;
            box.addItem (shared ? names[i] + " / " + files[i].getFileNameWithoutExtension() : names[i], i + 1);
        }
        box.setSelectedItemIndex (files.indexOf (module.getSpaceStatus().file), juce::dontSendNotification);
        box.setVisible (! files.isEmpty());
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (r.removeFromLeft (4.0f).reduced (0.0f, 8.0f), 2.0f);

        auto text = getLocalBounds().reduced (16, 8).withTrimmedRight (130);
        const auto status = module.getSpaceStatus();
        if (files.isEmpty())
        {
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (15.0f, true));
            g.drawText (status.state == ReverbModule::LoadState::failed ? status.message : "No spaces in your library yet",
                        text.removeFromTop (text.getHeight() / 2), juce::Justification::bottomLeft);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.drawFittedText ("Get four free OpenAIR spaces in the Sound kit (a room, a stairwell chamber, a hall, York Minster), "
                              "or put any stereo IR .wav into Music/AmpStack/Spaces.", text, juce::Justification::topLeft, 2, 0.85f);
            return;
        }

        text.removeFromTop (32);
        g.setFont (DieslLookAndFeel::font (12.5f));
        juce::String line;
        if (status.state == ReverbModule::LoadState::failed)
            line = status.message;
        else if (status.state == ReverbModule::LoadState::loading)
            line = "Loading " + spaceName (status.file) + " ...";
        else if (status.file == juce::File())
            line = "No space chosen: the reverb plays only the dry sound";
        else if (const auto* item = openAirSpaceFor (status.file))
            line = spaceName (status.file) + "  |  " + item->credit;
        else
            line = "Your own IR: " + status.file.getFileName();
        g.setColour (status.state == ReverbModule::LoadState::failed ? palette::off : palette::textDim);
        g.drawFittedText (line, text, juce::Justification::centredLeft, 1, 0.8f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 8);
        kitButton.setBounds (r.removeFromRight (116).withSizeKeepingCentre (116, 30));
        box.setBounds (r.removeFromTop (30).removeFromLeft (std::min (380, r.getWidth() - 10)));
    }

private:
    void timerCallback() override
    {
        // A download landed (or a file went away), or the space changed: list again.
        if (spaceFiles() != files || module.getSpaceVersion() != shownVersion)
        {
            shownVersion = module.getSpaceVersion();
            refresh();
        }
    }

    // Every host with a Reverb has a Sound kit with its spaces; without one (a bare host in the tests), the folder.
    void openKit()
    {
        if (module.onOpenKit)
            return module.onOpenKit();
        spacesFolder().createDirectory();
        spacesFolder().startAsProcess();
    }

    ReverbModule& module;
    juce::Colour colour;
    int shownVersion = -1;
    juce::ComboBox box;
    juce::TextButton kitButton { "Sound kit" };
    juce::Array<juce::File> files;
};


    // Mode buttons, the space picker (Real space only), the picture and the knobs.
    class ReverbPage : public juce::Component, private juce::Timer
    {
    public:
        ReverbPage (juce::AudioProcessorValueTreeState& s, ReverbModule& m)
            : state (s), module (m), colour (ReverbModule::info.colour), picker (m, colour), picture (m, s, colour)
        {
            static const std::pair<const char*, const char*> modes[] {
                { "Algorithmic", "A smooth synthetic room: Size and Decay shape it freely, from a booth to an endless wash." },
                { "Real space", "A measured room, chamber, hall or cathedral (an impulse response). Size stretches it, Decay shortens it." },
            };
            auto* param = state.getParameter (ReverbModule::ids::mode);
            for (int i = 0; i < 2; ++i)
            {
                auto* b = modeButtons.add (new juce::TextButton (modes[i].first));
                b->setClickingTogglesState (false);
                b->setColour (juce::TextButton::buttonOnColourId, colour);
                b->setTooltip (modes[i].second);
                b->onClick = [param, i] { param->setValueNotifyingHost (param->convertTo0to1 ((float) i)); };
                addAndMakeVisible (b);
            }
            if (state.getParameter (ReverbModule::ids::wetOnly) != nullptr)
            {
                returnSwitch = std::make_unique<OnOffButton> ("Return");
                returnSwitch->setTooltip (ReverbModule::help (ReverbModule::ids::wetOnly));
                returnAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, ReverbModule::ids::wetOnly, *returnSwitch);
                addAndMakeVisible (*returnSwitch);
            }
            addChildComponent (picker);
            addAndMakeVisible (picture);
            const std::pair<const char*, const char*> knobIds[] {
                { ReverbModule::ids::size, "Size" }, { ReverbModule::ids::decay, "Decay" }, { ReverbModule::ids::predelay, "Pre-delay" },
                { ReverbModule::ids::tone, "Tone" }, { ReverbModule::ids::lowCut, "Low cut" }, { ReverbModule::ids::highCut, "High cut" },
                { ReverbModule::ids::mix, "Mix" }, { ReverbModule::ids::duck, "Duck" }, { ReverbModule::ids::duckRelease, "Release" },
                { ReverbModule::ids::gate, "Gate" },
            };
            for (auto [id, label] : knobIds)
                addAndMakeVisible (knobs.add (new Knob (state, id, label, colour, ReverbModule::help (id))));
            timerCallback();
            startTimerHz (10);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto row = r.removeFromTop (34);
            for (auto* b : modeButtons)
            {
                b->setBounds (row.removeFromLeft (170));
                row.removeFromLeft (8);
            }
            if (returnSwitch != nullptr)
                returnSwitch->setBounds (row.removeFromRight (150));
            r.removeFromTop (12);
            if (picker.isVisible())
            {
                picker.setBounds (r.removeFromTop (66));
                r.removeFromTop (12);
            }
            // The picture takes everything above a compact row of knobs.
            Knob::layoutRow (knobs, r.removeFromBottom (Knob::rowHeight));
            r.removeFromBottom (12);
            picture.setBounds (r);
        }

    private:
        void timerCallback() override
        {
            const bool real = state.getRawParameterValue (ReverbModule::ids::mode)->load() > 0.5f;
            for (int i = 0; i < modeButtons.size(); ++i)
                modeButtons[i]->setToggleState ((i == 1) == real, juce::dontSendNotification);
            if (picker.isVisible() != real)
            {
                picker.setVisible (real);
                resized();
            }
        }

        juce::AudioProcessorValueTreeState& state;
        ReverbModule& module;
        juce::Colour colour;
        juce::OwnedArray<juce::TextButton> modeButtons;
        std::unique_ptr<OnOffButton> returnSwitch;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> returnAttachment;
        SpacePicker picker;
        ReverbPicture picture;
        juce::OwnedArray<Knob> knobs;
    };
} // namespace

std::unique_ptr<juce::Component> ReverbModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    return std::make_unique<ReverbPage> (state, *this);
}

std::vector<FactoryBlockPreset> ReverbModule::factoryPresets()
{
    return {
        // FX returns of the Nikous Mix template: 100 % wet with Return on (Diesl Reverb only).
        { "Plate return", { { ids::size, 0.45f }, { ids::decay, 1.8f }, { ids::predelay, 25 }, { ids::tone, 8000 }, { ids::lowCut, 200 },
                            { ids::highCut, 9000 }, { ids::mix, 1.0f }, { ids::wetOnly, 1.0f } }, "Bus", "vocal plate return, 1.8 s" },
        { "Room return", { { ids::size, 0.15f }, { ids::decay, 0.8f }, { ids::predelay, 4 }, { ids::tone, 7000 }, { ids::lowCut, 100 },
                           { ids::highCut, 10000 }, { ids::mix, 1.0f }, { ids::wetOnly, 1.0f } }, "Bus", "drum room return, 0.8 s" },
        { "Hall return", { { ids::size, 0.75f }, { ids::decay, 3.0f }, { ids::predelay, 30 }, { ids::tone, 6000 }, { ids::lowCut, 150 },
                           { ids::highCut, 8000 }, { ids::mix, 1.0f }, { ids::wetOnly, 1.0f } }, "Bus", "choir / pad hall return, 3 s" },
        { "Ambient return", { { ids::size, 1.0f }, { ids::decay, 8.0f }, { ids::predelay, 60 }, { ids::tone, 4000 }, { ids::lowCut, 200 },
                              { ids::highCut, 6000 }, { ids::mix, 1.0f }, { ids::wetOnly, 1.0f } }, "Bus", "8 s dark wash return" },
        { "PA concrete", { { ids::size, 0.2f }, { ids::decay, 1.2f }, { ids::predelay, 10 }, { ids::tone, 5000 }, { ids::lowCut, 300 },
                           { ids::highCut, 5000 }, { ids::mix, 0.3f } }, "Game", "loudspeaker in a hall" },

        { "Small room", { { ids::size, 0.2f }, { ids::decay, 0.6f }, { ids::predelay, 5 }, { ids::tone, 7000 }, { ids::mix, 0.18f } }, "Guitar", "rhythm, natural space" },
        { "Plate", { { ids::size, 0.45f }, { ids::decay, 1.8f }, { ids::predelay, 20 }, { ids::tone, 9000 },
                     { ids::lowCut, 250 }, { ids::highCut, 12000 }, { ids::mix, 0.22f } }, "Guitar", "cleans, leads" },
        { "Hall", { { ids::size, 0.8f }, { ids::decay, 3.0f }, { ids::predelay, 30 }, { ids::tone, 5500 }, { ids::mix, 0.25f } }, "Guitar", "ballads, big leads" },
        { "Ambient wash", { { ids::size, 1.0f }, { ids::decay, 7.0f }, { ids::predelay, 60 }, { ids::tone, 4000 },
                            { ids::lowCut, 300 }, { ids::highCut, 7000 }, { ids::mix, 0.4f } }, "Guitar", "ambient, swells" },
        { "Vocal plate", { { ids::size, 0.4f }, { ids::decay, 1.6f }, { ids::predelay, 40 }, { ids::tone, 8000 },
                           { ids::lowCut, 300 }, { ids::highCut, 10000 }, { ids::mix, 0.15f } }, "Vox", "most lead vocals" },
        { "Vocal room", { { ids::size, 0.25f }, { ids::decay, 0.7f }, { ids::predelay, 10 }, { ids::tone, 7000 },
                          { ids::lowCut, 250 }, { ids::mix, 0.12f } }, "Vox", "dry, close, punk" },
        { "Vocal plate ducked", { { ids::size, 0.5f }, { ids::decay, 2.2f }, { ids::predelay, 40 }, { ids::tone, 8000 },
                                  { ids::lowCut, 300 }, { ids::highCut, 10000 }, { ids::mix, 0.25f }, { ids::duck, 8 }, { ids::duckRelease, 400 } },
          "Vox", "big tail in the gaps, clear words" },
        // Gated (the 80s snare): a big bright room that stops dead.
        { "Gated snare", { { ids::size, 0.7f }, { ids::decay, 2.5f }, { ids::predelay, 5 }, { ids::tone, 9000 }, { ids::lowCut, 200 },
                           { ids::highCut, 12000 }, { ids::mix, 0.35f }, { ids::gate, 280 } }, "Drums", "the 80s snare: big, then cut" },
        { "Gated toms", { { ids::size, 0.8f }, { ids::decay, 3.0f }, { ids::predelay, 5 }, { ids::tone, 7000 }, { ids::lowCut, 120 },
                          { ids::highCut, 10000 }, { ids::mix, 0.3f }, { ids::gate, 400 } }, "Drums", "huge toms for the fill" },
        { "Gated return", { { ids::size, 0.75f }, { ids::decay, 2.5f }, { ids::predelay, 5 }, { ids::tone, 8000 }, { ids::lowCut, 200 },
                            { ids::highCut, 11000 }, { ids::mix, 1.0f }, { ids::wetOnly, 1.0f }, { ids::gate, 300 } },
          "Bus", "gated room as an FX return for the snare send" },
        // Real space (#7): the OpenAIR spaces of the sound kit, as measured (Size 50 %, Decay at the top).
        { "Real room", { { ids::mode, 1 }, { ids::size, 0.5f }, { ids::decay, 10 }, { ids::predelay, 0 },
                         { ids::tone, 8000 }, { ids::lowCut, 150 }, { ids::highCut, 12000 }, { ids::mix, 0.15f } },
          "Guitar", "rhythm, a natural room", "@Spaces/Terrys Typing Room|terrys_typing_ortf" },
        { "Real chamber", { { ids::mode, 1 }, { ids::size, 0.5f }, { ids::decay, 10 }, { ids::predelay, 10 },
                            { ids::tone, 7000 }, { ids::lowCut, 250 }, { ids::highCut, 10000 }, { ids::mix, 0.18f } },
          "Guitar", "cleans, vintage leads", "@Spaces/Stairway York|stairwell_ortf" },
        { "Real hall", { { ids::mode, 1 }, { ids::size, 0.5f }, { ids::decay, 10 }, { ids::predelay, 20 },
                         { ids::tone, 6000 }, { ids::lowCut, 200 }, { ids::highCut, 10000 }, { ids::mix, 0.22f } },
          "Guitar", "ballads, big chords", "@Spaces/Spokane Womans Club|spokane_womans_club_ir" },
        { "Cathedral", { { ids::mode, 1 }, { ids::size, 0.5f }, { ids::decay, 10 }, { ids::predelay, 30 },
                         { ids::tone, 4500 }, { ids::lowCut, 300 }, { ids::highCut, 8000 }, { ids::mix, 0.3f } },
          "Guitar", "ambient, swells", "@Spaces/York Minster|minster1_000_ortf_48k" },
        { "Vocal real hall", { { ids::mode, 1 }, { ids::size, 0.5f }, { ids::decay, 2.5f }, { ids::predelay, 50 },
                               { ids::tone, 7000 }, { ids::lowCut, 300 }, { ids::highCut, 10000 }, { ids::mix, 0.12f } },
          "Vox", "ballads, long notes", "@Spaces/Spokane Womans Club|spokane_womans_club_ir" },
    };
}

} // namespace diesl
