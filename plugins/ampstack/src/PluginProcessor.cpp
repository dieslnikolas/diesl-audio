#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace ampstack
{

struct AmpStackProcessor::Params
{
    explicit Params (juce::AudioProcessorValueTreeState& s)
    {
        auto get = [&s] (const char* id) { return s.getRawParameterValue (id); };
        inGain = get (ids::inGain); outGain = get (ids::outGain);
        gateOn = get (ids::gateOn); gateThreshold = get (ids::gateThreshold); gateRelease = get (ids::gateRelease);
        compOn = get (ids::compOn); compThreshold = get (ids::compThreshold); compRatio = get (ids::compRatio);
        compAttack = get (ids::compAttack); compRelease = get (ids::compRelease); compMakeup = get (ids::compMakeup);
        pitchOn = get (ids::pitchOn); pitchMode = get (ids::pitchMode);
        octDown = get (ids::octDown); octUp = get (ids::octUp); octDry = get (ids::octDry);
        shiftSemitones = get (ids::shiftSemitones); shiftMix = get (ids::shiftMix);
        ampOn = get (ids::ampOn); ampInput = get (ids::ampInput); ampOutput = get (ids::ampOutput); ampNormalise = get (ids::ampNormalise);
        cabOn = get (ids::cabOn); cabLevel = get (ids::cabLevel);
        eqOn = get (ids::eqOn); eqLowCut = get (ids::eqLowCut); eqLow = get (ids::eqLow);
        eqMid1 = get (ids::eqMid1); eqMid1Freq = get (ids::eqMid1Freq); eqMid2 = get (ids::eqMid2); eqMid2Freq = get (ids::eqMid2Freq);
        eqHigh = get (ids::eqHigh); eqHighCut = get (ids::eqHighCut);
        dblOn = get (ids::dblOn); dblMix = get (ids::dblMix); dblWidth = get (ids::dblWidth);
        dblSpread = get (ids::dblSpread); dblHumanize = get (ids::dblHumanize);
        bassOn = get (ids::bassOn); bassLevel = get (ids::bassLevel); bassTone = get (ids::bassTone); bassDrive = get (ids::bassDrive);
        guitarLevel = get (ids::guitarLevel);
    }

    std::atomic<float>* inGain, *outGain;
    std::atomic<float>* gateOn, *gateThreshold, *gateRelease;
    std::atomic<float>* compOn, *compThreshold, *compRatio, *compAttack, *compRelease, *compMakeup;
    std::atomic<float>* pitchOn, *pitchMode, *octDown, *octUp, *octDry, *shiftSemitones, *shiftMix;
    std::atomic<float>* ampOn, *ampInput, *ampOutput, *ampNormalise;
    std::atomic<float>* cabOn, *cabLevel;
    std::atomic<float>* eqOn, *eqLowCut, *eqLow, *eqMid1, *eqMid1Freq, *eqMid2, *eqMid2Freq, *eqHigh, *eqHighCut;
    std::atomic<float>* dblOn, *dblMix, *dblWidth, *dblSpread, *dblHumanize;
    std::atomic<float>* bassOn, *bassLevel, *bassTone, *bassDrive, *guitarLevel;
};

namespace
{
    bool on (const std::atomic<float>* v) { return v->load() > 0.5f; }
    float val (const std::atomic<float>* v) { return v->load(); }

    float peakOf (const float* d, int n)
    {
        float m = 0.0f;
        for (int i = 0; i < n; ++i)
            m = std::max (m, std::abs (d[i]));
        return m;
    }

    void applyGain (float* d, int n, juce::SmoothedValue<float>& g)
    {
        if (! g.isSmoothing())
        {
            juce::FloatVectorOperations::multiply (d, g.getTargetValue(), n);
            return;
        }
        for (int i = 0; i < n; ++i)
            d[i] *= g.getNextValue();
    }

    void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
} // namespace

AmpStackProcessor::AmpStackProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AmpStack", createParameterLayout()),
      presets (*this),
      p (std::make_unique<Params> (apvts))
{
    presets.ensureFactoryPresets();
    presetSnapshot = snapshotValues();
    startTimerHz (5);
}

AmpStackProcessor::~AmpStackProcessor()
{
    stopTimer();
    loader.removeAllJobs (true, 10000);
}

bool AmpStackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk;
}

void AmpStackProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    const bool rateChanged = sr != sampleRate || samplesPerBlock > maxBlock;
    sampleRate = sr;
    maxBlock = std::max (samplesPerBlock, 32);
    prepareDsp();

    // A model is prepared for one sample rate and block size; rebuild it if those changed.
    const auto status = getModelStatus();
    if (rateChanged && status.state == LoadState::loading)
        loadModel (status.file); // the pending load uses the old rate; supersede it
    else if (rateChanged && status.state == LoadState::ready)
    {
        ++loadGeneration;
        std::string error;
        auto fresh = NamAmp::load (status.file.getFullPathName().toStdString(), sampleRate, maxBlock, error);
        {
            const juce::SpinLock::ScopedLockType lock (ampLock);
            std::swap (amp, fresh);
        }
        if (amp == nullptr)
            setModelStatus ({ status.file, LoadState::failed, error });
    }

    setLatencySamples (computeLatency());
}

void AmpStackProcessor::prepareDsp()
{
    gate.prepare (sampleRate);
    comp.prepare (sampleRate);
    octaver.prepare (sampleRate, 2);
    octaver.setRatio (0, 0.5f);
    octaver.setRatio (1, 2.0f);
    shifter.prepare (sampleRate, maxBlock);
    eq.prepare (sampleRate);
    doubler.prepare (sampleRate);
    bass.prepare (sampleRate);
    cab.prepare ({ sampleRate, (juce::uint32) maxBlock, 1 });

    for (auto* buf : { &octDownBuf, &octUpBuf, &bassBuf, &rightBuf })
        buf->assign ((size_t) maxBlock, 0.0f);

    for (auto* g : { &inGain, &outGain, &ampIn, &ampOut, &cabGain, &guitarGain, &bassGain })
        g->reset (sampleRate, 0.03);
    inGain.setCurrentAndTargetValue (dbToGain (val (p->inGain)));
    outGain.setCurrentAndTargetValue (dbToGain (val (p->outGain)));
    ampIn.setCurrentAndTargetValue (dbToGain (val (p->ampInput)));
    ampOut.setCurrentAndTargetValue (dbToGain (val (p->ampOutput)));
    cabGain.setCurrentAndTargetValue (dbToGain (val (p->cabLevel)));
    guitarGain.setCurrentAndTargetValue (dbToGain (val (p->guitarLevel)));
    bassGain.setCurrentAndTargetValue (dbToGain (val (p->bassLevel)));
    wasOn.fill (false);
}

int AmpStackProcessor::computeLatency() const
{
    int latency = 0;
    {
        const juce::SpinLock::ScopedLockType lock (const_cast<juce::SpinLock&> (ampLock));
        if (amp != nullptr)
            latency += amp->getLatency();
    }
    return latency;
}

void AmpStackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, buffer.getNumSamples());

    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += maxBlock)
        processChunk (buffer, start, std::min (maxBlock, total - start));
}

void AmpStackProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n)
{
    float* x = buffer.getWritePointer (0, start);
    const int numOut = getTotalNumOutputChannels();

    // A module that was off has stale state (delay lines, envelopes); clear it when it comes back.
    auto enabled = [this] (Module m, bool isOn) {
        const bool rising = isOn && ! wasOn[(size_t) m];
        wasOn[(size_t) m] = isOn;
        return rising;
    };

    inGain.setTargetValue (dbToGain (val (p->inGain)));
    applyGain (x, n, inGain);
    storeMax (inputPeak, peakOf (x, n));

    if (tunerActive.load())
    {
        int w = tunerWrite.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            tunerRing[(size_t) w] = x[i];
            w = (w + 1) & (tunerRingSize - 1);
        }
        tunerWrite.store (w, std::memory_order_release);

        if (tunerMute.load())
        {
            for (int c = 0; c < getTotalNumOutputChannels(); ++c)
                buffer.clear (c, start, n);
            outputPeak.store (0.0f);
            return;
        }
    }

    if (const bool isOn = on (p->gateOn); enabled (Module::gate, isOn) || isOn)
    {
        gate.setParameters (val (p->gateThreshold), val (p->gateRelease));
        gate.process (x, n);
    }
    else
        gate.reduction.store (0.0f);

    if (const bool isOn = on (p->compOn); enabled (Module::comp, isOn) || isOn)
    {
        comp.setParameters (val (p->compThreshold), val (p->compRatio), val (p->compAttack), val (p->compRelease), val (p->compMakeup));
        comp.process (x, n);
    }
    else
        comp.reduction.store (0.0f);

    // The octaver feeds both the pitch block and the bass voice; run it once if either needs it.
    const bool pitchOn = on (p->pitchOn);
    const bool octaveMode = pitchOn && val (p->pitchMode) < 0.5f;
    const bool shiftMode = pitchOn && ! octaveMode;
    const bool bassOn = on (p->bassOn);
    const bool needOctaver = octaveMode || bassOn;
    const bool needUp = octaveMode && val (p->octUp) > 0.0f;

    if (needOctaver)
    {
        if (! wasOn[(size_t) Module::pitch] && ! wasOn[(size_t) Module::bass])
            octaver.reset();
        float* outs[] = { octDownBuf.data(), needUp ? octUpBuf.data() : nullptr };
        octaver.process (x, outs, n);
    }

    if (bassOn)
    {
        if (enabled (Module::bass, true))
            bass.reset();
        std::copy (octDownBuf.begin(), octDownBuf.begin() + n, bassBuf.begin());
        bass.process (bassBuf.data(), n, val (p->bassTone), val (p->bassDrive));
    }
    else
        wasOn[(size_t) Module::bass] = false;

    if (pitchOn)
    {
        const bool rising = enabled (Module::pitch, true);
        if (octaveMode)
        {
            const float dry = val (p->octDry), down = val (p->octDown), up = needUp ? val (p->octUp) : 0.0f;
            for (int i = 0; i < n; ++i)
                x[i] = dry * x[i] + down * octDownBuf[(size_t) i] + (needUp ? up * octUpBuf[(size_t) i] : 0.0f);
        }
        else if (shiftMode)
        {
            if (rising)
                shifter.reset();
            shifter.process (x, n, val (p->shiftSemitones), val (p->shiftMix));
        }
    }
    else
        wasOn[(size_t) Module::pitch] = false;

    if (on (p->ampOn))
    {
        const juce::SpinLock::ScopedTryLockType lock (ampLock);
        if (lock.isLocked() && amp != nullptr)
        {
            ampIn.setTargetValue (dbToGain (val (p->ampInput)));
            applyGain (x, n, ampIn);
            amp->process (x, n);
            const float norm = on (p->ampNormalise) ? amp->getNormalisationGain() : 1.0f;
            ampOut.setTargetValue (dbToGain (val (p->ampOutput)) * norm);
            applyGain (x, n, ampOut);
        }
    }

    if (const bool isOn = on (p->cabOn) && impulseLoaded.load(); isOn)
    {
        if (enabled (Module::cab, true))
            cab.reset();
        float* channels[] = { x };
        juce::dsp::AudioBlock<float> block (channels, 1, (size_t) n);
        cab.process (juce::dsp::ProcessContextReplacing<float> (block));
        cabGain.setTargetValue (dbToGain (val (p->cabLevel)));
        applyGain (x, n, cabGain);
    }
    else
        wasOn[(size_t) Module::cab] = false;

    if (const bool isOn = on (p->eqOn); isOn)
    {
        if (enabled (Module::eq, true))
            eq.reset();
        eq.setSettings ({ val (p->eqLowCut), val (p->eqLow), val (p->eqMid1Freq), val (p->eqMid1),
                          val (p->eqMid2Freq), val (p->eqMid2), val (p->eqHigh), val (p->eqHighCut) });
        eq.process (x, n);
    }
    else
        wasOn[(size_t) Module::eq] = false;

    // From here on the signal is stereo.
    float* left = x;
    float* right = numOut > 1 ? buffer.getWritePointer (1, start) : rightBuf.data();

    if (on (p->dblOn) && numOut > 1)
    {
        if (enabled (Module::doubler, true))
            doubler.reset();
        // The doubler reads the mono signal from left while writing left; keep a copy.
        std::copy (x, x + n, rightBuf.data());
        doubler.process (rightBuf.data(), left, right, n, val (p->dblMix), val (p->dblWidth), val (p->dblSpread), val (p->dblHumanize));
    }
    else
    {
        wasOn[(size_t) Module::doubler] = false;
        if (numOut > 1)
            std::copy (x, x + n, right);
    }

    guitarGain.setTargetValue (dbToGain (val (p->guitarLevel)));
    if (guitarGain.isSmoothing())
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = guitarGain.getNextValue();
            left[i] *= g;
            if (numOut > 1)
                right[i] *= g;
        }
    }
    else if (guitarGain.getTargetValue() != 1.0f)
    {
        juce::FloatVectorOperations::multiply (left, guitarGain.getTargetValue(), n);
        if (numOut > 1)
            juce::FloatVectorOperations::multiply (right, guitarGain.getTargetValue(), n);
    }

    if (bassOn)
    {
        bassGain.setTargetValue (dbToGain (val (p->bassLevel)));
        applyGain (bassBuf.data(), n, bassGain);
        juce::FloatVectorOperations::add (left, bassBuf.data(), n);
        if (numOut > 1)
            juce::FloatVectorOperations::add (right, bassBuf.data(), n);
    }

    outGain.setTargetValue (dbToGain (val (p->outGain)));
    if (outGain.isSmoothing())
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.getNextValue();
            left[i] *= g;
            if (numOut > 1)
                right[i] *= g;
        }
    }
    else
    {
        juce::FloatVectorOperations::multiply (left, outGain.getTargetValue(), n);
        if (numOut > 1)
            juce::FloatVectorOperations::multiply (right, outGain.getTargetValue(), n);
    }

    storeMax (outputPeak, std::max (peakOf (left, n), numOut > 1 ? peakOf (right, n) : 0.0f));
}

void AmpStackProcessor::readTunerInput (float* dest, int n) const
{
    const int end = tunerWrite.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        dest[i] = tunerRing[(size_t) ((end - n + i) & (tunerRingSize - 1))];
}

// --- Model and IR loading ---------------------------------------------------------------------

void AmpStackProcessor::setModelStatus (const FileStatus& s)
{
    {
        const juce::ScopedLock sl (statusLock);
        modelStatus = s;
    }
    fileStatusChanged.sendChangeMessage();
}

AmpStackProcessor::FileStatus AmpStackProcessor::getModelStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return modelStatus;
}

AmpStackProcessor::FileStatus AmpStackProcessor::getImpulseStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return impulseStatus;
}

void AmpStackProcessor::loadModel (const juce::File& file)
{
    const int generation = ++loadGeneration;
    setModelStatus ({ file, LoadState::loading, {} });

    // Before prepareToPlay the host rate is unknown; load for 48 kHz and rebuild in prepareToPlay.
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int block = maxBlock > 0 ? maxBlock : 1024;

    loader.addJob ([this, file, generation, rate, block] {
        std::string error;
        auto fresh = NamAmp::load (file.getFullPathName().toStdString(), rate, block, error);
        if (generation != loadGeneration.load())
            return; // a newer request superseded this one

        if (fresh == nullptr)
        {
            setModelStatus ({ file, LoadState::failed, error });
            return;
        }

        {
            const juce::SpinLock::ScopedLockType lock (ampLock);
            std::swap (amp, fresh);
        }
        setModelStatus ({ file, LoadState::ready, {} });
        // fresh now holds the previous model and is freed here, off the audio thread.
    });
}

bool AmpStackProcessor::waitForModel (int timeoutMs)
{
    const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (getModelStatus().state == LoadState::loading)
    {
        if (juce::Time::getMillisecondCounter() > deadline)
            return false;
        juce::Thread::sleep (5);
    }
    return true;
}

void AmpStackProcessor::loadImpulse (const juce::File& file)
{
    if (! file.existsAsFile())
    {
        const juce::ScopedLock sl (statusLock);
        impulseStatus = { file, LoadState::failed, "File not found" };
        impulseLoaded = false;
    }
    else
    {
        // Convolution loads and resamples on its own background thread and swaps in when ready.
        cab.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes,
                                 (size_t) (0.5 * 192000), juce::dsp::Convolution::Normalise::yes);
        const juce::ScopedLock sl (statusLock);
        impulseStatus = { file, LoadState::ready, {} };
        impulseLoaded = true;
    }
    fileStatusChanged.sendChangeMessage();
}

void AmpStackProcessor::clearImpulse()
{
    {
        const juce::ScopedLock sl (statusLock);
        impulseStatus = {};
        impulseLoaded = false;
    }
    fileStatusChanged.sendChangeMessage();
}

// --- State ------------------------------------------------------------------------------------

std::unique_ptr<juce::XmlElement> AmpStackProcessor::createStateXml (bool includeFiles) const
{
    auto state = const_cast<juce::AudioProcessorValueTreeState&> (apvts).copyState();
    auto xml = state.createXml();
    if (includeFiles)
    {
        xml->setAttribute ("model", getModelStatus().file.getFullPathName());
        xml->setAttribute ("impulse", getImpulseStatus().file.getFullPathName());
    }
    return xml;
}

void AmpStackProcessor::applyStateXml (const juce::XmlElement& xml, bool fromPreset)
{
    if (! xml.hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (xml);
    for (auto attr : { "model", "impulse", "preset", "module" })
        tree.removeProperty (attr, nullptr);
    apvts.replaceState (tree);

    const auto model = xml.getStringAttribute ("model");
    if (model.isNotEmpty() && juce::File (model) != getModelStatus().file)
        loadModel (juce::File (model));

    const auto impulse = xml.getStringAttribute ("impulse");
    if (impulse.isNotEmpty())
    {
        if (juce::File (impulse) != getImpulseStatus().file)
            loadImpulse (juce::File (impulse));
    }
    else if (! fromPreset && xml.hasAttribute ("impulse"))
        clearImpulse();

    markPresetClean();
}

void AmpStackProcessor::markPresetClean() { presetSnapshot = snapshotValues(); }

void AmpStackProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto xml = createStateXml (true);
    xml->setAttribute ("preset", presets.getCurrentName());
    xml->setAttribute ("module", selectedModule);
    copyXmlToBinary (*xml, destData);
}

void AmpStackProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        applyStateXml (*xml, false);
        presets.restoreName (xml->getStringAttribute ("preset"));
        selectedModule = juce::jlimit (0, numModules - 1, xml->getIntAttribute ("module", (int) Module::amp));
    }
}

std::vector<float> AmpStackProcessor::snapshotValues() const
{
    std::vector<float> v;
    for (auto* param : getParameters())
        v.push_back (param->getValue());
    v.push_back ((float) getModelStatus().file.getFullPathName().hashCode());
    v.push_back ((float) getImpulseStatus().file.getFullPathName().hashCode());
    return v;
}

void AmpStackProcessor::timerCallback()
{
    // Latency changes (pitch shift on/off, a resampled model) are reported from the message thread.
    if (sampleRate > 0.0)
        if (const int latency = computeLatency(); latency != getLatencySamples())
            setLatencySamples (latency);

    if (presets.getCurrentName().isNotEmpty())
        presets.setDirty (snapshotValues() != presetSnapshot);
}

juce::AudioProcessorEditor* AmpStackProcessor::createEditor() { return new AmpStackEditor (*this); }

} // namespace ampstack

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ampstack::AmpStackProcessor(); }
