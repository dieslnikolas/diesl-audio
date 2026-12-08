#include "BassAmpModule.h"

#include "shared/core/DspMath.h"
#include "shared/core/LibraryFolder.h"
#include "shared/ui/ModulePage.h"

#include <map>

namespace bassstack
{

namespace
{
    constexpr int ringSize = 1 << 14; // the DI delay: far more than any resampler's latency

    juce::String nameOf (const juce::File& f) { return f.getFileNameWithoutExtension(); }
} // namespace

const ModuleInfo BassAmpModule::info {
    "Bass Amp", "AMP", "Diesl Bass Amp",
    "A bass amp capture and cab, with the clean DI blended in parallel for a tight low end.",
    ids::on, 0xfff5a524
};

BassAmpModule::~BassAmpModule() { loader.removeAllJobs (true, 10000); }

void BassAmpModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Bass Amp On", true);
    addFloat (layout, ids::input, "Bass Amp Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::blend, "Bass Amp DI Blend", Range (0.0f, 1.0f), 0.3f, formatPercent);
    addFloat (layout, ids::lowCut, "Bass Amp Low Cut", skewed (20.0f, 400.0f, 100.0f), 20.0f,
              [] (float v, int) { return v <= 20.5f ? juce::String ("Off") : params::formatHz (v, 0); });
    addFloat (layout, ids::highCut, "Bass Amp High Cut", skewed (1000.0f, 20000.0f, 5000.0f), 20000.0f,
              [] (float v, int) { return v >= 19900.0f ? juce::String ("Open") : params::formatHz (v, 0); });
    addBool (layout, ids::cab, "Bass Amp Cab", true);
    addFloat (layout, ids::output, "Bass Amp Output", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
}

juce::String BassAmpModule::getHelp (const juce::String& id) const
{
    static const std::map<juce::String, juce::String> texts {
        { ids::input, "Level into the amp capture: more is more breakup on a driven capture." },
        { ids::blend, "How much of the clean DI is mixed with the amp: 0 % amp only, 100 % DI only. 20-50 % is the usual "
                      "studio blend - the DI holds the low end tight, the amp brings the tone." },
        { ids::lowCut, "Takes the lows out of the amp side only, so the low end comes from the clean DI (tight, no flub). "
                       "80-150 Hz with some DI blend." },
        { ids::highCut, "Takes the fizz off the amp side only (the cab already rolls off a lot); the DI keeps its click." },
        { ids::cab, "The cab IR on the amp side. Off for a capture with the cab inside, or a DI-and-preamp sound." },
        { ids::output, "Level after the amp and the blend." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

juce::String BassAmpModule::getSummary (juce::AudioProcessorValueTreeState& s) const
{
    const auto file = getAmpFile();
    return (file == juce::File() ? juce::String ("DI only") : nameOf (file)) + "  DI " + paramText (s, ids::blend);
}

void BassAmpModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    input = param (s, ids::input);
    blend = param (s, ids::blend);
    lowCut = param (s, ids::lowCut);
    highCut = param (s, ids::highCut);
    cabOn = param (s, ids::cab);
    output = param (s, ids::output);
}

void BassAmpModule::prepare (double rate, int block, int)
{
    const bool changed = rate != sampleRate || block > maxBlock;
    sampleRate = rate;
    maxBlock = std::max (maxBlock, block);
    amp.assign ((size_t) maxBlock, 0.0f);
    di.assign ((size_t) maxBlock, 0.0f);
    diRing.assign ((size_t) ringSize, 0.0f);
    cab.prepare ({ rate, (juce::uint32) maxBlock, 1 });
    for (auto* g : { &inGain, &outGain, &norm, &blendValue })
        g->reset (rate, 0.03);
    lastLowCut = lastHighCut = -1.0f;
    reset();
    // A capture runs at the rate and block size it was loaded for.
    if (changed)
        requestAmp();
}

void BassAmpModule::reset()
{
    std::fill (diRing.begin(), diRing.end(), 0.0f);
    diWrite = 0;
    lowCutFilter.reset();
    highCutFilter.reset();
    cab.reset();
    inGain.setCurrentAndTargetValue (dbToGain (val (input)));
    outGain.setCurrentAndTargetValue (dbToGain (val (output)));
    blendValue.setCurrentAndTargetValue (val (blend));
}

void BassAmpModule::process (float* const* channels, int numChannels, int n)
{
    if ((int) amp.size() < n || numChannels < 1)
        return;
    const float share = 1.0f / (float) numChannels;
    for (int i = 0; i < n; ++i)
    {
        float sum = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            sum += channels[c][i];
        amp[(size_t) i] = sum * share;
    }
    // The DI: from before the Drive when it is on, else what comes in here (the same sound then).
    if (diTap != nullptr && diTap->fresh)
        std::copy (diTap->mono.begin(), diTap->mono.begin() + n, di.begin());
    else
        std::copy (amp.begin(), amp.begin() + n, di.begin());
    if (diTap != nullptr)
        diTap->fresh = false;

    inGain.setTargetValue (dbToGain (val (input)));
    for (int i = 0; i < n; ++i)
        amp[(size_t) i] *= inGain.getNextValue();
    {
        const juce::SpinLock::ScopedTryLockType lock (modelLock);
        if (lock.isLocked() && model != nullptr)
        {
            model->process (amp.data(), n);
            norm.setTargetValue (model->getNormalisationGain());
            for (int i = 0; i < n; ++i)
                amp[(size_t) i] *= norm.getNextValue();
        }
    }

    if (const float lc = val (lowCut); lc != lastLowCut)
    {
        lowCutFilter.set (Biquad::Type::highPass, sampleRate, lc, 0.707);
        lastLowCut = lc;
    }
    if (const float hc = val (highCut); hc != lastHighCut)
    {
        highCutFilter.set (Biquad::Type::lowPass, sampleRate, std::min (hc, (float) sampleRate * 0.45f), 0.707);
        lastHighCut = hc;
    }
    for (int i = 0; i < n; ++i)
    {
        float x = amp[(size_t) i];
        if (lastLowCut > 20.5f)
            x = lowCutFilter.processSample (x);
        if (lastHighCut < 19900.0f)
            x = highCutFilter.processSample (x);
        amp[(size_t) i] = x;
    }
    if (val (cabOn) > 0.5f && isCabLoaded())
    {
        float* one[] { amp.data() };
        juce::dsp::AudioBlock<float> block (one, 1, (size_t) n);
        cab.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    // The DI waits as long as the amp side takes (the capture's resampler, the convolution's own latency).
    const int lag = juce::jlimit (0, ringSize - 1, latency.load());
    blendValue.setTargetValue (val (blend));
    outGain.setTargetValue (dbToGain (val (output)));
    for (int i = 0; i < n; ++i)
    {
        diRing[(size_t) diWrite] = di[(size_t) i];
        const float d = diRing[(size_t) ((diWrite - lag) & (ringSize - 1))];
        diWrite = (diWrite + 1) & (ringSize - 1);
        const float b = blendValue.getNextValue();
        amp[(size_t) i] = ((1.0f - b) * amp[(size_t) i] + b * d) * outGain.getNextValue();
    }
    for (int c = 0; c < numChannels; ++c)
        std::copy (amp.begin(), amp.begin() + n, channels[c]);
}

void BassAmpModule::setLowLatency (bool on)
{
    if (lowLatency.exchange (on) != on)
        requestAmp();
}

// --- Files -------------------------------------------------------------------------------------------------------

juce::String BassAmpModule::getFileReference() const
{
    const juce::ScopedLock sl (fileLock);
    const auto ref = [] (const juce::String& r, const juce::File& f) { return r.isNotEmpty() ? r : f == juce::File() ? juce::String() : f.getFullPathName(); };
    const auto a = ref (ampRef, ampFile), c = ref (cabRef, cabFile);
    return a.isEmpty() && c.isEmpty() ? juce::String() : a + "\n" + c;
}

void BassAmpModule::loadFileReference (const juce::String& ref)
{
    const auto a = ref.upToFirstOccurrenceOf ("\n", false, false).trim();
    const auto c = ref.fromFirstOccurrenceOf ("\n", false, false).trim();
    loadAmp (resolveLibraryReference (a, true), a);
    loadCab (resolveLibraryReference (c, true), c);
}

void BassAmpModule::loadAmp (const juce::File& file, const juce::String& reference)
{
    {
        const juce::ScopedLock sl (fileLock);
        ampFile = file;
        ampRef = reference.isNotEmpty() ? reference : libraryReferenceFor (file);
    }
    requestAmp();
}

KitItems BassAmpModule::kitItems()
{
    auto item = [] (const char* id, KitItem::Type type, const char* folder, const char* title, const char* usedFor, const char* url,
                    juce::StringArray keywords) {
        KitItem k;
        k.id = id;
        k.type = type;
        k.folder = folder;
        k.title = title;
        k.usedFor = usedFor;
        k.url = url;
        k.keywords = std::move (keywords);
        return k;
    };
    // The bass amp captures (no cab inside) and the bass cab IRs the presets use, free on TONE3000.
    return {
        item ("svt", KitItem::Type::capture, "Amps/Bass/Ampeg SVT-CL", "Ampeg SVT-CL bass head (no cab)", "clean to warm bass amp",
              "https://www.tone3000.com/tones/ampeg-svt-cl-bass-head-45809", { "svt-cl", "svt cl" }),
        item ("sansamp", KitItem::Type::capture, "Amps/Bass/SansAmp Bass Driver", "Tech 21 SansAmp Bass Driver V2 (no cab)",
              "punk grit, the classic DI", "https://www.tone3000.com/tones/tech-21-sansamp-driver-v2-34206", { "sansamp" }),
        item ("bass810", KitItem::Type::ir, "Cabs/Bass/Ampeg 8x10", "Ampeg 8x10 bass cab IRs", "the bass cabinet",
              "https://www.tone3000.com/tones/ampeg-8x10-irs-2106", { "8x10", "810" }),
    };
}

void BassAmpModule::kitChanged()
{
    // A capture or cab a preset asked for arrived: load it (what plays already stays as it is).
    bool missing = false;
    {
        const juce::ScopedLock sl (fileLock);
        missing = (ampRef.isNotEmpty() && ! ampFile.existsAsFile()) || (cabRef.isNotEmpty() && ! cabFile.existsAsFile());
    }
    if (missing)
        loadFileReference (getFileReference());
}

void BassAmpModule::loadCab (const juce::File& file, const juce::String& reference)
{
    const juce::ScopedLock sl (fileLock);
    cabFile = file;
    cabRef = reference.isNotEmpty() ? reference : libraryReferenceFor (file);
    if (file.existsAsFile())
    {
        // The convolution reads, resamples and swaps the IR in on its own thread.
        cab.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0,
                                 juce::dsp::Convolution::Normalise::yes);
        cabStatus = "Cab: " + nameOf (file);
        cabActive = true;
    }
    else
    {
        cabActive = false; // the last IR stays in the convolution, unused
        cabStatus = cabRef.isEmpty() ? "No cab" : "Cab missing - get it in the Sound kit, top bar (" + cabRef.fromFirstOccurrenceOf ("@", false, false).upToFirstOccurrenceOf ("|", false, false) + ")";
    }
}

void BassAmpModule::requestAmp()
{
    juce::File file;
    {
        const juce::ScopedLock sl (fileLock);
        file = ampFile;
    }
    const int generation = ++ampGeneration;
    ampReady = false;
    if (! file.existsAsFile())
    {
        {
            const juce::SpinLock::ScopedLockType sl (modelLock);
            std::unique_ptr<ampstack::NamAmp> gone;
            std::swap (gone, model);
            latency = 0;
        }
        juce::String ref;
        {
            const juce::ScopedLock sl (fileLock);
            ref = ampRef;
        }
        setAmpStatus (ref.isEmpty() ? "No amp capture: DI only"
                                    : "Capture missing - get it in the Sound kit, top bar (" + ref.fromFirstOccurrenceOf ("@", false, false).upToFirstOccurrenceOf ("|", false, false) + ")");
        return;
    }
    if (sampleRate <= 0.0)
    {
        setAmpStatus ("Amp: " + nameOf (file) + " (loads when audio starts)");
        return;
    }
    setAmpStatus ("Loading " + nameOf (file) + "...");
    ++ampJobs;
    const double rate = sampleRate;
    const int block = maxBlock;
    const bool resample = ! lowLatency.load();
    loader.addJob ([this, file, rate, block, resample, generation] {
        std::string error;
        auto fresh = ampstack::NamAmp::load (file.getFullPathName().toStdString(), rate, block, error, resample);
        if (generation == ampGeneration.load())
        {
            if (fresh != nullptr)
            {
                const int lag = fresh->getLatency();
                {
                    const juce::SpinLock::ScopedLockType sl (modelLock);
                    std::swap (fresh, model);
                    latency = lag;
                }
                ampReady = true;
                setAmpStatus ("Amp: " + nameOf (file));
            }
            else
                setAmpStatus ("Could not load " + nameOf (file) + ": " + juce::String (error));
        }
        fresh.reset(); // the old capture (or a stale one) is freed here, never on the audio thread
        --ampJobs;
    });
}

void BassAmpModule::setAmpStatus (const juce::String& s)
{
    const juce::ScopedLock sl (fileLock);
    ampStatus = s;
}

bool BassAmpModule::waitForAmp (int timeoutMs)
{
    for (int waited = 0; waited < timeoutMs && ampJobs.load() > 0; waited += 5)
        juce::Thread::sleep (5);
    return ampJobs.load() == 0 && ampReady.load();
}

juce::File BassAmpModule::getAmpFile() const
{
    const juce::ScopedLock sl (fileLock);
    return ampFile;
}

juce::File BassAmpModule::getCabFile() const
{
    const juce::ScopedLock sl (fileLock);
    return cabFile;
}

juce::String BassAmpModule::getAmpStatus() const
{
    const juce::ScopedLock sl (fileLock);
    return ampStatus;
}

juce::String BassAmpModule::getCabStatus() const
{
    const juce::ScopedLock sl (fileLock);
    return cabStatus.isEmpty() ? juce::String ("No cab") : cabStatus;
}

// --- Page --------------------------------------------------------------------------------------------------------

namespace
{
    // The capture and the cab, picked from the library's bass folders, and what is playing.
    class FilePicker : public juce::Component, private juce::Timer
    {
    public:
        FilePicker (BassAmpModule& m, juce::AudioProcessorValueTreeState& s) : module (m), state (s)
        {
            for (auto* box : { &ampBox, &cabBox })
            {
                box->setColour (juce::ComboBox::backgroundColourId, palette::panelRaised);
                box->setColour (juce::ComboBox::outlineColourId, palette::outline);
                box->setColour (juce::ComboBox::textColourId, palette::text);
                addAndMakeVisible (*box);
            }
            ampBox.setTooltip ("The bass amp capture (.nam) from Music/AmpStack/Amps/Bass. The Sound kit (menu) downloads free ones from TONE3000.");
            cabBox.setTooltip ("The bass cab IR (.wav) from Music/AmpStack/Cabs/Bass.");
            ampBox.onChange = [this] { pick (ampBox, ampFiles, true); };
            cabBox.onChange = [this] { pick (cabBox, cabFiles, false); };
            refresh();
            startTimerHz (2);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.setColour (palette::textDim);
            g.drawText ("AMP", labelArea (0), juce::Justification::centredLeft);
            g.drawText ("CAB", labelArea (1), juce::Justification::centredLeft);
            g.setFont (DieslLookAndFeel::font (12.0f));
            g.drawText (module.getAmpStatus(), statusArea (0), juce::Justification::centredLeft);
            g.drawText (module.getCabStatus(), statusArea (1), juce::Justification::centredLeft);
            paintFlow (g, r.withTrimmedTop (104.0f).reduced (16.0f, 12.0f));
        }

        // The two paths: the clean DI over the amp side (capture, cuts, cab), meeting in the blend.
        void paintFlow (juce::Graphics& g, juce::Rectangle<float> area)
        {
            if (area.getHeight() < 60.0f)
                return;
            const float blend = state.getRawParameterValue (BassAmpModule::ids::blend)->load();
            const float h = std::min (40.0f, area.getHeight() * 0.3f), mixW = 120.0f;
            const auto mix = juce::Rectangle<float> (area.getRight() - mixW, area.getCentreY() - h * 0.5f, mixW, h);
            const auto lanes = area.withRight (mix.getX() - 40.0f);
            auto box = [&] (juce::Rectangle<float> b, const juce::String& text, float strength) {
                g.setColour (palette::accent.withAlpha (0.15f + 0.6f * strength));
                g.fillRoundedRectangle (b, 6.0f);
                g.setColour (palette::text);
                g.drawText (text, b, juce::Justification::centred);
                g.setColour (palette::accent);
                g.drawLine (b.getRight(), b.getCentreY(), mix.getX(), mix.getCentreY(), 1.5f);
            };
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            const float top = area.getCentreY() - h * 1.5f, bottom = area.getCentreY() + h * 0.5f;
            box ({ lanes.getX(), top, lanes.getWidth(), h }, "DI  (clean, from before the Drive)  " + juce::String (juce::roundToInt (blend * 100.0f)) + " %", blend);
            const float w = (lanes.getWidth() - 24.0f) / 3.0f;
            const char* steps[] { "AMP CAPTURE", "LOW / HIGH CUT", "CAB" };
            for (int i = 0; i < 3; ++i)
            {
                const auto b = juce::Rectangle<float> (lanes.getX() + (float) i * (w + 12.0f), bottom, w, h);
                g.setColour (palette::accent.withAlpha (0.15f + 0.6f * (1.0f - blend)));
                g.fillRoundedRectangle (b, 6.0f);
                g.setColour (palette::text);
                g.drawText (steps[i], b, juce::Justification::centred);
                if (i == 2)
                {
                    g.setColour (palette::accent);
                    g.drawLine (b.getRight(), b.getCentreY(), mix.getX(), mix.getCentreY(), 1.5f);
                }
            }
            g.setColour (palette::panelRaised);
            g.fillRoundedRectangle (mix, 6.0f);
            g.setColour (palette::accent);
            g.drawRoundedRectangle (mix, 6.0f, 1.5f);
            g.drawText ("BLEND > OUT", mix, juce::Justification::centred);
        }

        void resized() override
        {
            ampBox.setBounds (boxArea (0));
            cabBox.setBounds (boxArea (1));
        }

    private:
        juce::Rectangle<float> labelArea (int row) const { return { 16.0f, 14.0f + 40.0f * (float) row, 50.0f, 28.0f }; }
        juce::Rectangle<int> boxArea (int row) const { return { 66, 14 + 40 * row, std::min (360, getWidth() / 2), 28 }; }
        juce::Rectangle<float> statusArea (int row) const
        {
            const auto b = boxArea (row).toFloat();
            return { b.getRight() + 14.0f, b.getY(), (float) getWidth() - b.getRight() - 28.0f, b.getHeight() };
        }

        static juce::Array<juce::File> list (const char* folder, const char* pattern)
        {
            juce::Array<juce::File> files;
            for (const auto& e : juce::RangedDirectoryIterator (libraryFolder().getChildFile (folder), true, pattern, juce::File::findFiles))
                files.add (e.getFile());
            files.sort();
            return files;
        }

        void fill (juce::ComboBox& box, const juce::Array<juce::File>& files, const juce::File& current, const char* none)
        {
            box.clear (juce::dontSendNotification);
            box.addItem (none, 1);
            for (int i = 0; i < files.size(); ++i)
                box.addItem (files[i].getFileNameWithoutExtension(), i + 2);
            box.setSelectedId (files.indexOf (current) + 2, juce::dontSendNotification);
        }

        void refresh()
        {
            auto a = list (BassAmpModule::ampFolder, captureExtensions), c = list (BassAmpModule::cabFolder, irExtensions);
            if (a != ampFiles || ampBox.getNumItems() == 0 || shownAmp != module.getAmpFile())
                fill (ampBox, ampFiles = a, shownAmp = module.getAmpFile(), "No capture (DI only)");
            if (c != cabFiles || cabBox.getNumItems() == 0 || shownCab != module.getCabFile())
                fill (cabBox, cabFiles = c, shownCab = module.getCabFile(), "No cab");
        }

        void pick (juce::ComboBox& box, const juce::Array<juce::File>& files, bool isAmp)
        {
            const auto file = files[box.getSelectedId() - 2];
            isAmp ? module.loadAmp (file) : module.loadCab (file);
            (isAmp ? shownAmp : shownCab) = file;
            repaint();
        }

        void timerCallback() override
        {
            refresh();
            repaint();
        }

        BassAmpModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::ComboBox ampBox, cabBox;
        juce::Array<juce::File> ampFiles, cabFiles;
        juce::File shownAmp, shownCab;
    };
} // namespace

std::unique_ptr<juce::Component> BassAmpModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<FilePicker> (*this, state), 130);
    page->addSwitch (ids::cab, "Cab", "The cab IR on the amp side; off for a capture with the cab inside.");
    page->addKnob (ids::input, "Input");
    page->addKnob (ids::blend, "DI Blend");
    page->addKnob (ids::lowCut, "Amp Low Cut");
    page->addKnob (ids::highCut, "Amp High Cut");
    page->addKnob (ids::output, "Output");
    return page;
}

} // namespace bassstack
