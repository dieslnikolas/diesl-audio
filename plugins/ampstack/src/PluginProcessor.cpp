#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "SoundKit.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <map>

namespace ampstack
{

struct AmpStackProcessor::Params
{
    explicit Params (juce::AudioProcessorValueTreeState& s)
    {
        auto get = [&s] (const char* id) { return s.getRawParameterValue (id); };
        inGain = get (ids::inGain); outGain = get (ids::outGain); limOn = get (ids::limOn); limCeiling = get (ids::limCeiling);
        pitchOn = get (ids::pitchOn); shiftSemitones = get (ids::shiftSemitones); shiftMix = get (ids::shiftMix);
        shiftGlide = get (ids::shiftGlide); pitchTone = get (ids::pitchTone);
        pedalOn = get (ids::pedalOn); pedalInput = get (ids::pedalInput); pedalOutput = get (ids::pedalOutput);
        dlyOn = get (ids::dlyOn); dlyTime = get (ids::dlyTime); dlySync = get (ids::dlySync); dlyDivision = get (ids::dlyDivision);
        dlyFeedback = get (ids::dlyFeedback); dlyMix = get (ids::dlyMix); dlyTone = get (ids::dlyTone); dlyPingPong = get (ids::dlyPingPong);
        revOn = get (ids::revOn); revSize = get (ids::revSize); revDecay = get (ids::revDecay); revPredelay = get (ids::revPredelay); revTone = get (ids::revTone);
        revMix = get (ids::revMix); revLowCut = get (ids::revLowCut); revHighCut = get (ids::revHighCut); revMode = get (ids::revMode);
        ampOn = get (ids::ampOn); ampInput = get (ids::ampInput); ampOutput = get (ids::ampOutput); ampNormalise = get (ids::ampNormalise);
        cabOn = get (ids::cabOn); cabLevel = get (ids::cabLevel);
        cabMic = get (ids::cabMic); cabDistance = get (ids::cabDistance); cabResonance = get (ids::cabResonance);
        dblOn = get (ids::dblOn); dblMix = get (ids::dblMix); dblWidth = get (ids::dblWidth);
        dblSpread = get (ids::dblSpread); dblHumanize = get (ids::dblHumanize);
    }

    std::atomic<float>* inGain, *outGain, *limOn, *limCeiling;
    std::atomic<float>* pitchOn, *shiftSemitones, *shiftMix, *shiftGlide, *pitchTone;
    std::atomic<float>* pedalOn, *pedalInput, *pedalOutput;
    std::atomic<float>* dlyOn, *dlyTime, *dlySync, *dlyDivision, *dlyFeedback, *dlyMix, *dlyTone, *dlyPingPong;
    std::atomic<float>* revOn, *revSize, *revDecay, *revPredelay, *revTone, *revMix, *revLowCut, *revHighCut, *revMode;
    std::atomic<float>* ampOn, *ampInput, *ampOutput, *ampNormalise;
    std::atomic<float>* cabOn, *cabLevel, *cabMic, *cabDistance, *cabResonance;
    std::atomic<float>* dblOn, *dblMix, *dblWidth, *dblSpread, *dblHumanize;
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
    for (auto* m : { (EffectModule*) &gate, (EffectModule*) &comp, (EffectModule*) &eq })
        m->attach (apvts);
    presets.ensureFactoryPresets();
    lowLatency = library->getSetting ("low_latency", false);
    // Program 0 is "no preset", so a fresh instance does not look as if the first preset were loaded.
    programNames = presets.getPresetNames();
    programNames.insert (0, noPresetName);
    tunerMute = library->getSetting ("tuner_mute", true);
    presetSnapshot = snapshotValues();
    apvts.addParameterListener (ids::ampStep, this);
    startTimerHz (5);
}

AmpStackProcessor::~AmpStackProcessor()
{
    stopTimer();
    apvts.removeParameterListener (ids::ampStep, this);
    cancelPendingUpdate();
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
    for (int slot = 0; slot < (int) slots.size(); ++slot)
    {
        const auto status = getNamStatus (slot);
        if (rateChanged && status.state == LoadState::loading)
            loadNam (slot, status.file); // the pending load uses the old rate; supersede it
        else if (rateChanged && status.state == LoadState::ready)
        {
            auto& s = slots[(size_t) slot];
            ++s.generation;
            std::string error;
            auto fresh = NamAmp::load (status.file.getFullPathName().toStdString(), sampleRate, maxBlock, error, ! lowLatency.load());
            const bool ok = fresh != nullptr;
            std::unique_ptr<NamAmp> fading; // status.file is the newest; a crossfade towards it is dropped
            {
                const juce::SpinLock::ScopedLockType lock (s.lock);
                std::swap (s.model, fresh);
                std::swap (s.incoming, fading);
                s.hasIncoming = false;
                s.fadeDone = false;
            }
            if (! ok)
                setNamStatus (slot, { status.file, LoadState::failed, error });
        }
    }

    setLatencySamples (computeLatency());
}

void AmpStackProcessor::prepareDsp()
{
    // Everything up to the doubler runs in mono.
    gate.prepare (sampleRate, maxBlock, 1);
    comp.prepare (sampleRate, maxBlock, 1);
    shifter.prepare (sampleRate, maxBlock);
    shifter.setFast (lowLatency.load());
    eq.prepare (sampleRate, maxBlock, 1);
    doubler.prepare (sampleRate);
    cab.prepare ({ sampleRate, (juce::uint32) maxBlock, 1 });
    cabVoicing.prepare (sampleRate);
    voicingRunning = false;
    delay.prepare (sampleRate);
    reverb.prepare (sampleRate);
    space.prepare (sampleRate, maxBlock);
    lastReverbMode = -1;
    limiter.prepare (sampleRate);

    for (auto* buf : { &rightBuf, &fadeBuf })
        buf->assign ((size_t) maxBlock, 0.0f);
    fadeSamples = std::max (1, juce::roundToInt (sampleRate * ampFadeSeconds));

    for (auto* g : { &inGain, &outGain, &pedalIn, &pedalOut, &ampIn, &ampOut, &ampNorm, &cabGain })
        g->reset (sampleRate, 0.03);
    ampNorm.setCurrentAndTargetValue (1.0f);
    inGain.setCurrentAndTargetValue (dbToGain (val (p->inGain)));
    outGain.setCurrentAndTargetValue (dbToGain (val (p->outGain)));
    pedalIn.setCurrentAndTargetValue (dbToGain (val (p->pedalInput)));
    pedalOut.setCurrentAndTargetValue (dbToGain (val (p->pedalOutput)));
    ampIn.setCurrentAndTargetValue (dbToGain (val (p->ampInput)));
    ampOut.setCurrentAndTargetValue (dbToGain (val (p->ampOutput)));
    cabGain.setCurrentAndTargetValue (dbToGain (val (p->cabLevel)));
    wasOn.fill (false);
}

void AmpStackProcessor::setLowLatency (bool on)
{
    if (lowLatency.exchange (on) == on)
        return;
    library->setSetting ("low_latency", on);
    // Captures are built with or without their resampler: load them again.
    for (int slot = 0; slot < (int) slots.size(); ++slot)
        if (const auto st = getNamStatus (slot); st.file != juce::File() && st.state != LoadState::failed)
            loadNam (slot, st.file);
}

juce::StringArray AmpStackProcessor::describeLatency() const
{
    juce::StringArray lines;
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    auto ms = [rate] (double samples) { return juce::String (samples * 1000.0 / rate, 1) + " ms"; };
    const char* names[] { "Amp", "Pedal" };
    for (int slot = 0; slot < (int) slots.size(); ++slot)
    {
        auto& s = const_cast<NamSlot&> (slots[(size_t) slot]);
        const juce::SpinLock::ScopedLockType lock (s.lock);
        const auto* model = playingModel (s);
        if (model == nullptr)
            continue;
        const auto trained = juce::String (model->getTrainedSampleRate() / 1000.0, 1) + " kHz";
        if (model->getLatency() > 0)
            lines.add (juce::String (names[slot]) + ": resampled from " + trained + ", " + ms (model->getLatency()));
        else if (std::abs (model->getModelSampleRate() - model->getTrainedSampleRate()) > 0.5)
            lines.add (juce::String (names[slot]) + ": trained at " + trained + ", runs at the host rate (tone shifts a little)");
    }
    if (on (p->pitchOn))
        lines.add ("Pitch: " + ms (shifter.latencySamples())
                   + (shifter.isFast() ? juce::String (" (pick attacks; a held note floats up to one period of it above, about 2-15 ms)")
                                       : juce::String (" (pick attacks; a held note floats between about 4 and 30 ms, which keeps the shifted "
                                                       "sound clean; Low latency mode makes it about 3 ms)")));
    lines.add ("Host buffer: " + juce::String (maxBlock) + " samples, " + ms (maxBlock) + " (set in the host's audio settings)");
    return lines;
}

int AmpStackProcessor::computeLatency() const
{
    int latency = 0;
    for (auto& s : const_cast<std::array<NamSlot, 2>&> (slots))
    {
        const juce::SpinLock::ScopedLockType lock (s.lock);
        if (const auto* model = playingModel (s))
            latency += model->getLatency();
    }
    if (on (p->pitchOn))
        latency += shifter.latencySamples();
    return latency;
}

void AmpStackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, buffer.getNumSamples());

    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto hostBpm = pos->getBpm(); hostBpm.hasValue() && *hostBpm > 20.0)
                bpm = *hostBpm;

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

    float* mono[] { x };
    if (const bool isOn = gate.isOn(); enabled (Module::gate, isOn) || isOn)
        gate.process (mono, 1, n);
    else
        gate.processBypassed();

    if (const bool isOn = comp.isOn(); enabled (Module::comp, isOn) || isOn)
        comp.process (mono, 1, n);
    else
        comp.processBypassed();

    if (on (p->pitchOn))
    {
        shifter.setFast (lowLatency.load()); // Low latency mode: the fast shifter (#28); starts over when it changes
        if (enabled (Module::pitch, true))
            shifter.reset();
        shifter.process (x, n, val (p->shiftSemitones), val (p->shiftMix), true, val (p->shiftGlide), val (p->pitchTone));
    }
    else
        wasOn[(size_t) Module::pitch] = false;

    if (on (p->pedalOn))
    {
        auto& slot = slots[pedalSlot];
        const juce::SpinLock::ScopedTryLockType lock (slot.lock);
        if (lock.isLocked() && slot.model != nullptr)
        {
            pedalIn.setTargetValue (dbToGain (val (p->pedalInput)));
            applyGain (x, n, pedalIn);
            slot.model->process (x, n);
            pedalOut.setTargetValue (dbToGain (val (p->pedalOutput)));
            applyGain (x, n, pedalOut);
        }
    }

    processAmp (x, n);

    if (const bool isOn = on (p->cabOn) && impulseLoaded.load(); isOn)
    {
        if (enabled (Module::cab, true))
            cab.reset();
        float* channels[] = { x };
        juce::dsp::AudioBlock<float> block (channels, 1, (size_t) n);
        cab.process (juce::dsp::ProcessContextReplacing<float> (block));
        // The mic position: nothing runs at the neutral settings (#29).
        if (const auto voicing = getCabVoicing(); ! voicing.neutral())
        {
            if (! voicingRunning)
                cabVoicing.reset();
            voicingRunning = true;
            cabVoicing.process (x, n, voicing);
        }
        else
            voicingRunning = false;
        cabGain.setTargetValue (dbToGain (val (p->cabLevel)));
        applyGain (x, n, cabGain);
    }
    else
        wasOn[(size_t) Module::cab] = false;

    if (eq.isOn())
    {
        if (enabled (Module::eq, true))
            eq.reset();
        eq.process (mono, 1, n);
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

    // Delay and reverb work in stereo; with a mono output they run on a scratch pair and fold down.
    const bool dlyOn = on (p->dlyOn), revOn = on (p->revOn);
    if (dlyOn || revOn)
    {
        if (numOut < 2)
            std::copy (left, left + n, right);

        if (dlyOn)
        {
            if (enabled (Module::delay, true))
                delay.reset();
            const int division = juce::jlimit (0, (int) std::size (delayDivisions) - 1, (int) val (p->dlyDivision));
            const float timeMs = on (p->dlySync) ? (float) (60000.0 / bpm) * delayDivisions[division] : val (p->dlyTime);
            delay.process (left, right, n, timeMs, val (p->dlyFeedback), val (p->dlyMix), val (p->dlyTone), on (p->dlyPingPong));
        }
        else
            wasOn[(size_t) Module::delay] = false;

        if (revOn)
        {
            const int mode = val (p->revMode) > 0.5f ? 1 : 0;
            if (enabled (Module::reverb, true) || mode != lastReverbMode)
            {
                reverb.reset();
                space.reset();
            }
            lastReverbMode = mode;
            if (mode == 0)
            {
                reverb.setCuts (val (p->revLowCut), val (p->revHighCut));
                reverb.process (left, right, n, val (p->revSize), val (p->revDecay), val (p->revPredelay), val (p->revTone), val (p->revMix));
            }
            else if (spaceLoaded.load())
            {
                // Size, Decay and Tone are baked into the IR off this thread; pre-delay, cuts and mix work here.
                space.setCuts (val (p->revLowCut), val (p->revHighCut));
                space.process (left, right, n, val (p->revPredelay), val (p->revMix));
            }
            else
            {
                // No space yet: the dry part only, so the level does not jump when one arrives.
                const float dry = 1.0f - 0.5f * val (p->revMix);
                for (int i = 0; i < n; ++i)
                {
                    left[i] *= dry;
                    right[i] *= dry;
                }
            }
        }
        else
            wasOn[(size_t) Module::reverb] = false;

        if (numOut < 2)
            for (int i = 0; i < n; ++i)
                left[i] = 0.5f * (left[i] + right[i]);
    }
    else
    {
        wasOn[(size_t) Module::delay] = false;
        wasOn[(size_t) Module::reverb] = false;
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

    if (on (p->limOn))
        limiter.process (left, numOut > 1 ? right : nullptr, n, val (p->limCeiling));
    else
        limiter.reduction.store (0.0f);

    storeMax (outputPeak, std::max (peakOf (left, n), numOut > 1 ? peakOf (right, n) : 0.0f));
}

void AmpStackProcessor::processAmp (float* x, int n)
{
    auto& slot = slots[ampSlot];
    if (! on (p->ampOn))
    {
        // Nothing to fade while the amp is off: the next block it plays comes from the new model.
        if (slot.hasIncoming.load())
            slot.fadeDone = true;
        return;
    }

    const juce::SpinLock::ScopedTryLockType lock (slot.lock);
    if (! lock.isLocked() || slot.model == nullptr)
        return;

    ampPlayedAt = juce::Time::getMillisecondCounter();
    ampIn.setTargetValue (dbToGain (val (p->ampInput)));
    applyGain (x, n, ampIn);
    storeMax (ampInputPeak, peakOf (x, n));

    const bool normalise = on (p->ampNormalise);
    auto normOf = [normalise] (const NamAmp& m) { return normalise ? m.getNormalisationGain() : 1.0f; };
    if (slot.incoming != nullptr && ! slot.fadeDone.load())
    {
        // A new step: both captures run on the same input while the old one fades out (raised cosine), each
        // with its own normalisation, so neither the tone nor the level jumps.
        std::copy (x, x + n, fadeBuf.begin());
        slot.model->process (x, n);
        slot.incoming->process (fadeBuf.data(), n);
        ampNorm.setTargetValue (normOf (*slot.model));
        const float newNorm = normOf (*slot.incoming);
        for (int i = 0; i < n; ++i)
        {
            const float t = std::min (1.0f, (float) (slot.fadePos + i) / (float) fadeSamples);
            const float g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            x[i] = (1.0f - g) * x[i] * ampNorm.getNextValue() + g * fadeBuf[(size_t) i] * newNorm;
        }
        slot.fadePos += n;
        if (slot.fadePos >= fadeSamples)
        {
            slot.fadeDone = true;
            ampNorm.setCurrentAndTargetValue (newNorm);
        }
    }
    else
    {
        auto* model = playingModel (slot);
        model->process (x, n);
        ampNorm.setTargetValue (normOf (*model));
        applyGain (x, n, ampNorm);
    }

    ampOut.setTargetValue (dbToGain (val (p->ampOutput)));
    applyGain (x, n, ampOut);
}

EffectModule* AmpStackProcessor::getEffectModule (Module m)
{
    switch (m)
    {
        case Module::gate: return &gate;
        case Module::comp: return &comp;
        case Module::eq: return &eq;
        default: return nullptr;
    }
}

size_t AmpStackProcessor::getMemoryEstimate() const
{
    // NAM weights take about a third of the .nam text size as floats; an IR is held by the convolution
    // in a few FFT-sized partitions (about 4x the samples); delay and reverb lines are fixed.
    size_t bytes = 0;
    for (int slot = 0; slot < (int) slots.size(); ++slot)
        if (const auto f = getNamStatus (slot).file; f.existsAsFile())
            bytes += (size_t) f.getSize() / 3;
    {
        const juce::ScopedLock sl (preloadLock);
        for (const auto& step : preloaded)
            bytes += (size_t) step.file.getSize() / 3;
    }
    if (const auto f = getImpulseStatus().file; f.existsAsFile())
        bytes += (size_t) f.getSize() / 3 * 4 * 4;
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    bytes += (size_t) (rate * StereoDelay::maxSeconds * 2 * sizeof (float)); // delay lines
    bytes += (size_t) (rate * 0.4 * 12 * sizeof (float));                    // reverb lines, pre-delay
    if (spaceLoaded.load())
        bytes += (size_t) (getSpaceShape().seconds * rate * 2 * 4 * sizeof (float)); // space IR, partitioned
    bytes += (size_t) (rate * 0.08 * 2 * sizeof (float));                    // doubler
    bytes += (size_t) (tunerRingSize + 2 * 8192) * sizeof (float);           // tuner and EQ taps
    return bytes;
}

void AmpStackProcessor::readTunerInput (float* dest, int n) const
{
    const int end = tunerWrite.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        dest[i] = tunerRing[(size_t) ((end - n + i) & (tunerRingSize - 1))];
}

// --- Model and IR loading ---------------------------------------------------------------------

void AmpStackProcessor::setNamStatus (int slot, const FileStatus& s)
{
    {
        const juce::ScopedLock sl (statusLock);
        slots[(size_t) slot].status = s;
    }
    fileStatusChanged.sendChangeMessage();
}

AmpStackProcessor::FileStatus AmpStackProcessor::getNamStatus (int slot) const
{
    const juce::ScopedLock sl (statusLock);
    return slots[(size_t) slot].status;
}

AmpStackProcessor::FileStatus AmpStackProcessor::getImpulseStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return impulseStatus;
}

void AmpStackProcessor::clearNam (int slot)
{
    auto& s = slots[(size_t) slot];
    ++s.generation;
    std::unique_ptr<NamAmp> old, fading;
    {
        const juce::SpinLock::ScopedLockType lock (s.lock);
        std::swap (s.model, old);
        std::swap (s.incoming, fading);
        s.hasIncoming = false;
        s.fadeDone = false;
    }
    if (slot == ampSlot)
    {
        const juce::ScopedLock sl (packLock);
        ampPack = {};
    }
    setNamStatus (slot, {});
}

void AmpStackProcessor::finishCrossfade (NamSlot& s, bool force)
{
    std::unique_ptr<NamAmp> old;
    {
        const juce::SpinLock::ScopedLockType lock (s.lock);
        if (s.incoming == nullptr || (! force && ! s.fadeDone.load()))
            return;
        old = std::move (s.model);
        s.model = std::move (s.incoming);
        s.hasIncoming = false;
        s.fadeDone = false;
    }
    // old is freed here, outside the lock and off the audio thread.
}

void AmpStackProcessor::loadNam (int slot, const juce::File& file)
{
    const int generation = ++slots[(size_t) slot].generation;
    setNamStatus (slot, { file, LoadState::loading, {} });

    // Before prepareToPlay the host rate is unknown; load for 48 kHz and rebuild in prepareToPlay.
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int block = maxBlock > 0 ? maxBlock : 1024;

    // A capture in a pack keeps the steps next to it loaded ahead, so turning Gain only has to crossfade.
    juce::Array<juce::File> neighbours;
    if (slot == ampSlot)
    {
        syncAmpStep (file);
        const auto pack = getAmpPack();
        for (int d : { 1, -1 })
            if (pack.isPack() && juce::isPositiveAndBelow (pack.index + d, pack.files.size()))
                neighbours.add (pack.files[pack.index + d]);
    }

    const bool resample = ! lowLatency.load();
    loader.addJob ([this, slot, file, generation, rate, block, resample, neighbours] {
        auto& s = slots[(size_t) slot];
        if (generation != s.generation.load())
            return; // superseded before it started (a Gain knob turned through several steps)

        std::string error;
        auto fresh = slot == ampSlot ? takePreloaded (file, rate, block, resample) : nullptr;
        if (fresh == nullptr)
            fresh = NamAmp::load (file.getFullPathName().toStdString(), rate, block, error, resample);
        if (generation != s.generation.load())
            return; // a newer request superseded this one

        if (fresh == nullptr)
        {
            setNamStatus (slot, { file, LoadState::failed, error });
            return;
        }

        if (slot == ampSlot)
        {
            // One crossfade at a time: the audio thread ends a running one within ampFadeSeconds. When the amp
            // has not played lately (no audio, transport stopped in some hosts), the switch happens without one.
            auto playing = [this] { return juce::Time::getMillisecondCounter() - ampPlayedAt.load() < 250; };
            for (int waited = 0; waited < 300 && playing() && s.hasIncoming.load() && ! s.fadeDone.load(); waited += 2)
            {
                juce::Thread::sleep (2);
                if (generation != s.generation.load())
                    return;
            }
            finishCrossfade (s, true);
            const juce::SpinLock::ScopedLockType lock (s.lock);
            if (s.model == nullptr || ! playing())
                std::swap (s.model, fresh);
            else
            {
                s.incoming = std::move (fresh);
                s.fadePos = 0;
                s.fadeDone = false;
                s.hasIncoming = true;
            }
        }
        else
        {
            const juce::SpinLock::ScopedLockType lock (s.lock);
            std::swap (s.model, fresh);
        }
        setNamStatus (slot, { file, LoadState::ready, {} });
        // fresh now holds the previous pedal model (if any) and is freed here, off the audio thread.

        if (slot == ampSlot)
            preloadSteps (neighbours, rate, block, resample, generation);
    });
}

std::unique_ptr<NamAmp> AmpStackProcessor::takePreloaded (const juce::File& file, double rate, int block, bool resample)
{
    const juce::ScopedLock sl (preloadLock);
    for (auto it = preloaded.begin(); it != preloaded.end(); ++it)
        if (it->file == file && it->rate == rate && it->block == block && it->resample == resample)
        {
            auto model = std::move (it->model);
            preloaded.erase (it);
            return model;
        }
    return nullptr;
}

void AmpStackProcessor::preloadSteps (const juce::Array<juce::File>& files, double rate, int block, bool resample, int generation)
{
    // Keep only the steps next to the current one (at most two), load the missing ones on this thread.
    std::vector<Preloaded> dropped;
    {
        const juce::ScopedLock sl (preloadLock);
        for (auto it = preloaded.begin(); it != preloaded.end();)
        {
            const bool keep = files.contains (it->file) && it->rate == rate && it->block == block && it->resample == resample;
            if (keep)
                ++it;
            else
            {
                dropped.push_back (std::move (*it));
                it = preloaded.erase (it);
            }
        }
    }
    dropped.clear();

    for (const auto& f : files)
    {
        if (generation != slots[ampSlot].generation.load())
            return; // a new step is waiting for the loader
        {
            const juce::ScopedLock sl (preloadLock);
            if (std::any_of (preloaded.begin(), preloaded.end(), [&f] (const Preloaded& p) { return p.file == f; }))
                continue;
        }
        std::string error;
        if (auto model = NamAmp::load (f.getFullPathName().toStdString(), rate, block, error, resample))
        {
            const juce::ScopedLock sl (preloadLock);
            preloaded.push_back ({ f, rate, block, resample, std::move (model) });
        }
    }
}

int AmpStackProcessor::getPreloadedCount() const
{
    const juce::ScopedLock sl (preloadLock);
    return (int) preloaded.size();
}

Library::Pack AmpStackProcessor::getAmpPack() const
{
    const juce::ScopedLock sl (packLock);
    return ampPack;
}

juce::File AmpStackProcessor::getPlayingModelFile() const
{
    auto& s = const_cast<NamSlot&> (slots[ampSlot]);
    const juce::SpinLock::ScopedLockType lock (s.lock);
    const auto* model = playingModel (s);
    return model != nullptr ? juce::File (model->getPath()) : juce::File();
}

bool AmpStackProcessor::isAmpCrossfading() const
{
    return slots[ampSlot].hasIncoming.load() && ! slots[ampSlot].fadeDone.load();
}

void AmpStackProcessor::syncAmpStep (const juce::File& file)
{
    Library::Pack pack;
    {
        const juce::ScopedLock sl (packLock);
        if (ampPack.files.contains (file))
        {
            pack = ampPack;
            pack.index = pack.files.indexOf (file);
        }
    }
    if (pack.index < 0)
        pack = Library::findPack (file);
    if (pack.files.size() > maxPackSteps)
    {
        pack.files.removeRange (maxPackSteps, pack.files.size());
        if (pack.index >= maxPackSteps)
            pack = {};
    }
    {
        const juce::ScopedLock sl (packLock);
        ampPack = pack;
    }
    if (pack.isPack())
        library->rememberStep (file);

    // The file wins: the step parameter follows whatever capture is loaded (by hand, a preset, a project).
    if (pack.isPack())
    {
        auto* param = apvts.getParameter (ids::ampStep);
        const float value = param->convertTo0to1 ((float) (pack.index + 1));
        if (param->getValue() != value)
        {
            syncingStep = true;
            param->setValueNotifyingHost (value);
            syncingStep = false;
        }
    }
}

void AmpStackProcessor::parameterChanged (const juce::String&, float)
{
    if (syncingStep.load() || applyingState.load())
        return;
    // Host automation may arrive on the audio thread; loading starts from the message thread.
    if (juce::MessageManager::existsAndIsCurrentThread())
        applyAmpStep();
    else
        triggerAsyncUpdate();
}

void AmpStackProcessor::applyAmpStep()
{
    if (applyingState.load())
        return;
    const auto pack = getAmpPack();
    if (! pack.isPack())
        return;
    const int step = juce::jlimit (1, pack.files.size(), juce::roundToInt (val (apvts.getRawParameterValue (ids::ampStep))));
    const auto file = pack.files[step - 1];
    if (file == getModelStatus().file)
        return;

    {
        // A preset that named the pack by reference keeps doing so, now pointing at this step.
        const juce::ScopedLock sl (refLock);
        if (Library::isReference (modelRef))
            modelRef = modelRef.upToFirstOccurrenceOf ("|", false, false) + "|" + file.getFileNameWithoutExtension();
    }
    loadModel (file);
}

bool AmpStackProcessor::waitForModel (int timeoutMs)
{
    const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (getModelStatus().state == LoadState::loading || getPedalStatus().state == LoadState::loading)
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
        impulseInfo = {};
        impulseLoaded = false;
    }
    else
    {
        // Convolution loads and resamples on its own background thread and swaps in when ready.
        cab.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no,
                                 0, juce::dsp::Convolution::Normalise::yes);
        const juce::ScopedLock sl (statusLock);
        impulseStatus = { file, LoadState::ready, {} };
        impulseInfo = {};
        impulseLoaded = true;
    }
    fileStatusChanged.sendChangeMessage();

    // The Cab page's curve: measured off the message thread, kept only if the IR is still the loaded one.
    if (file.existsAsFile())
        loader.addJob ([this, file] {
            auto info = ImpulseInfo::analyse (file);
            {
                const juce::ScopedLock sl (statusLock);
                if (impulseStatus.file != file)
                    return;
                impulseInfo = std::move (info);
            }
            fileStatusChanged.sendChangeMessage();
        });
}

ImpulseInfo AmpStackProcessor::getImpulseInfo() const
{
    const juce::ScopedLock sl (statusLock);
    return impulseInfo;
}

ImpulseInfo ImpulseInfo::analyse (const juce::File& file)
{
    ImpulseInfo info;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return info;
    info.sampleRate = reader->sampleRate;
    info.length = (int) reader->lengthInSamples;
    info.channels = (int) reader->numChannels;

    // Long enough for the lowest band (a 20 Hz sixth of an octave spans about 2 Hz): at least 2^15 points.
    constexpr int maxOrder = 18;
    int order = 15;
    while (order < maxOrder && (1 << order) < info.length)
        ++order;
    const int size = 1 << order;
    std::vector<float> data ((size_t) size * 2, 0.0f);
    juce::AudioBuffer<float> buffer (1, std::min (info.length, size));
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, false);
    std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + buffer.getNumSamples(), data.begin());
    juce::dsp::FFT (order).performFrequencyOnlyForwardTransform (data.data(), true);

    const double binHz = info.sampleRate / size;
    const double nyquist = info.sampleRate * 0.5;
    info.responseDb.resize (responsePoints);
    float top = -1000.0f;
    for (int i = 0; i < responsePoints; ++i)
    {
        const double f = frequencyAt (i);
        const double lo = f * std::pow (2.0, -1.0 / 12.0), hi = std::min (nyquist, f * std::pow (2.0, 1.0 / 12.0));
        const int a = std::max (1, (int) std::floor (lo / binHz)), b = std::max (a, std::min (size / 2, (int) std::ceil (hi / binHz)));
        double power = 0.0;
        for (int k = a; k <= b; ++k)
            power += (double) data[(size_t) k] * data[(size_t) k];
        const float db = f >= nyquist ? -1000.0f : (float) (10.0 * std::log10 (power / (b - a + 1) + 1e-20));
        info.responseDb[(size_t) i] = db;
        top = std::max (top, db);
    }
    for (auto& v : info.responseDb)
        v = std::max (-60.0f, v - top);
    return info;
}

AmpStackProcessor::CaptureInfo AmpStackProcessor::getAmpInfo() const
{
    CaptureInfo info;
    auto& s = const_cast<NamSlot&> (slots[ampSlot]);
    const juce::SpinLock::ScopedLockType lock (s.lock);
    if (const auto* model = playingModel (s))
    {
        info.loaded = true;
        info.trainedRate = model->getTrainedSampleRate();
        info.runRate = model->getModelSampleRate();
        info.loudnessDb = model->getLoudness();
        info.inputLevelDbu = model->getInputLevelDbu();
        info.normalisationDb = juce::Decibels::gainToDecibels (model->getNormalisationGain());
    }
    return info;
}

void AmpStackProcessor::clearImpulse()
{
    {
        const juce::ScopedLock sl (statusLock);
        impulseStatus = {};
        impulseInfo = {};
        impulseLoaded = false;
    }
    fileStatusChanged.sendChangeMessage();
}

// --- Reverb spaces ----------------------------------------------------------------------------

AmpStackProcessor::FileStatus AmpStackProcessor::getSpaceStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return spaceStatus;
}

SpaceReverb::Shaped AmpStackProcessor::getSpaceShape() const
{
    const juce::ScopedLock sl (spaceLock);
    SpaceReverb::Shaped s;
    s.envelopeDb = spaceShape.envelopeDb;
    s.seconds = spaceShape.seconds;
    s.naturalRt60 = spaceShape.naturalRt60;
    s.rt60 = spaceShape.rt60;
    return s;
}

AmpStackProcessor::SpaceSettings AmpStackProcessor::currentSpaceSettings() const
{
    return { val (p->revSize), val (p->revDecay), val (p->revTone), sampleRate > 0.0 ? sampleRate : 48000.0 };
}

void AmpStackProcessor::loadSpace (const juce::File& file)
{
    const int generation = ++spaceGeneration;
    {
        const juce::ScopedLock sl (refLock);
        spaceRef = spaceReference (file);
    }
    {
        const juce::ScopedLock sl (statusLock);
        spaceStatus = { file, file.existsAsFile() ? LoadState::loading : LoadState::failed, file.existsAsFile() ? "" : "File not found" };
    }
    fileStatusChanged.sendChangeMessage();
    if (! file.existsAsFile())
        return;

    ++spaceJobs;
    loader.addJob ([this, file, generation] {
        juce::String error;
        auto ir = SpaceReverb::read (file, error);
        if (generation == spaceGeneration.load())
        {
            if (ir == nullptr)
            {
                {
                    const juce::ScopedLock sl (statusLock);
                    spaceStatus = { file, LoadState::failed, error };
                }
                fileStatusChanged.sendChangeMessage();
            }
            else
            {
                {
                    const juce::ScopedLock sl (spaceLock);
                    spaceIr = std::move (ir);
                }
                shapeSpace (generation);
                {
                    const juce::ScopedLock sl (statusLock);
                    spaceStatus = { file, LoadState::ready, {} };
                }
                fileStatusChanged.sendChangeMessage();
            }
        }
        --spaceJobs;
    });
}

// Loader thread: fits the space to the host rate and the knobs and hands it to the convolution.
void AmpStackProcessor::shapeSpace (int generation)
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
}

void AmpStackProcessor::clearSpace()
{
    ++spaceGeneration;
    {
        const juce::ScopedLock sl (spaceLock);
        spaceIr.reset();
        spaceShape = {};
        shapedFor = {};
    }
    {
        const juce::ScopedLock sl (refLock);
        spaceRef = {};
    }
    {
        const juce::ScopedLock sl (statusLock);
        spaceStatus = {};
    }
    spaceLoaded = false;
    fileStatusChanged.sendChangeMessage();
}

bool AmpStackProcessor::waitForSpace (int timeoutMs)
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

// --- State ------------------------------------------------------------------------------------

std::unique_ptr<juce::XmlElement> AmpStackProcessor::createStateXml (bool includeFiles) const
{
    auto state = const_cast<juce::AudioProcessorValueTreeState&> (apvts).copyState();
    auto xml = state.createXml();
    if (includeFiles)
    {
        // A file that came from a library reference is saved as that reference: the project then works on
        // other machines, and a sound-kit download that arrives later is picked up.
        auto fileOrRef = [] (const juce::File& f, const juce::String& ref) {
            return ref.isNotEmpty() && (f == juce::File() || Library::resolve (ref) == f) ? ref : f.getFullPathName();
        };
        const juce::ScopedLock sl (refLock);
        xml->setAttribute ("model", fileOrRef (getModelStatus().file, modelRef));
        xml->setAttribute ("pedal", fileOrRef (getPedalStatus().file, pedalRef));
        xml->setAttribute ("impulse", fileOrRef (getImpulseStatus().file, impulseRef));
        xml->setAttribute ("space", fileOrRef (getSpaceStatus().file, spaceRef));
    }
    return xml;
}

CabVoicing::Settings AmpStackProcessor::getCabVoicing() const
{
    return { val (p->cabMic), val (p->cabDistance), val (p->cabResonance) };
}

bool AmpStackProcessor::isRigParameter (const juce::String& id)
{
    return id.startsWith ("amp_") || id.startsWith ("pedal_") || id.startsWith ("cab_") || id == ids::inGain || id == ids::outGain;
}

void AmpStackProcessor::applyStateXml (const juce::XmlElement& xml, bool fromPreset)
{
    if (! xml.hasTagName (apvts.state.getType()))
        return;

    // The step parameter does not pick a capture while a state comes in: the model file does, and the step
    // follows it at the end.
    applyingState = true;
    auto tree = juce::ValueTree::fromXml (xml);
    for (auto attr : { "model", "pedal", "impulse", "space", "preset", "module" })
        tree.removeProperty (attr, nullptr);

    // Parameters missing from older presets go back to their defaults instead of keeping whatever
    // the previous preset left behind, or to the value the modules give for states older than them.
    std::map<juce::String, float> legacy;
    for (auto* m : { (EffectModule*) &gate, (EffectModule*) &comp, (EffectModule*) &eq })
        for (const auto& [id, value] : m->getLegacyValues())
            legacy[id] = value;
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (! tree.getChildWithProperty ("id", ranged->paramID).isValid())
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", ranged->paramID, nullptr);
                const auto it = legacy.find (ranged->paramID);
                child.setProperty ("value", it != legacy.end() ? it->second : ranged->convertFrom0to1 (ranged->getDefaultValue()), nullptr);
                tree.appendChild (child, nullptr);
            }
    // A chain-only preset (the General ones) leaves the rig as it is: amp, pedal, cab and the levels.
    if (xml.getBoolAttribute ("chain", false))
        for (auto* param : getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param); ranged != nullptr && isRigParameter (ranged->paramID))
                tree.getChildWithProperty ("id", ranged->paramID).setProperty ("value", ranged->convertFrom0to1 (ranged->getValue()), nullptr);

    // The Bass Sim block became Pitch > Bass: an old preset or project with only the bass on moves over.
    auto prop = [&tree] (const char* id) { return tree.getChildWithProperty ("id", id); };
    if ((float) prop (ids::bassOn).getProperty ("value") >= 0.5f && (float) prop (ids::pitchOn).getProperty ("value") < 0.5f)
    {
        prop (ids::pitchOn).setProperty ("value", 1.0f, nullptr);
        prop (ids::pitchMode).setProperty ("value", 3.0f, nullptr);
        prop (ids::bassOn).setProperty ("value", 0.0f, nullptr);
    }
    // Pitch has one mode since issue #17. Octaver, Sub and Bass land on Interval, Dry / Wet and Tone; the
    // bass level against the guitar level (both dB) becomes the mix, the bass tone the Tone.
    {
        const auto num = [&prop] (const char* id) { return (float) prop (id).getProperty ("value"); };
        const auto set = [&prop] (const char* id, float v) { prop (id).setProperty ("value", v, nullptr); };
        const auto share = [] (float wet, float dry) { return wet + dry > 1.0e-6f ? wet / (wet + dry) : 1.0f; };
        if (const int mode = juce::roundToInt (num (ids::pitchMode)); mode != 1)
        {
            if (num (ids::pitchOn) >= 0.5f)
            {
                if (mode == 3)
                {
                    const float guitar = num (ids::guitarLevel) <= -59.9f ? 0.0f : dbToGain (num (ids::guitarLevel));
                    set (ids::shiftSemitones, -12.0f);
                    set (ids::shiftMix, share (dbToGain (num (ids::bassLevel)), guitar));
                    set (ids::pitchTone, num (ids::bassTone));
                }
                else if (mode == 2)
                {
                    // The clean sub was round, close to a sine.
                    set (ids::shiftSemitones, -12.0f);
                    set (ids::shiftMix, share (num (ids::octDown), num (ids::octDry)));
                    set (ids::pitchTone, 400.0f);
                }
                else
                {
                    // The Octaver could add both octaves; the louder one stays.
                    const float down = num (ids::octDown), up = num (ids::octUp);
                    set (ids::shiftSemitones, down >= up ? -12.0f : 12.0f);
                    set (ids::shiftMix, share (std::max (down, up), num (ids::octDry)));
                    set (ids::pitchTone, 20000.0f);
                }
            }
            set (ids::pitchMode, 1.0f);
        }
        // The guitar level only ever set the guitar against the bass voice.
        set (ids::guitarLevel, 0.0f);
    }
    apvts.replaceState (tree);

    // replaceState skips a parameter whose stored value already maps to the same plain value (a bool
    // at 0.74 reads as "on"), leaving the odd raw value behind. Push every value through explicitly.
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (auto child = tree.getChildWithProperty ("id", ranged->paramID); child.isValid())
            {
                const float normalised = ranged->convertTo0to1 ((float) child.getProperty ("value"));
                if (normalised != ranged->getValue())
                    ranged->setValueNotifyingHost (normalised);
            }

    // Files come as absolute paths (host state, own presets) or as library references ("@Amps/...|keyword",
    // factory presets). A reference whose download is not in the library yet leaves a clear message.
    auto missing = [] (const juce::String& ref) {
        return "Not in your library yet: " + ref.substring (1).upToFirstOccurrenceOf ("|", false, false)
               + ". Menu > Sound kit shows where to get it.";
    };

    {
        const juce::ScopedLock sl (refLock);
        modelRef = Library::isReference (xml.getStringAttribute ("model")) ? xml.getStringAttribute ("model") : juce::String();
        pedalRef = Library::isReference (xml.getStringAttribute ("pedal")) ? xml.getStringAttribute ("pedal") : juce::String();
        impulseRef = Library::isReference (xml.getStringAttribute ("impulse")) ? xml.getStringAttribute ("impulse") : juce::String();
    }

    const auto model = xml.getStringAttribute ("model");
    if (model.isNotEmpty())
    {
        const auto file = Library::resolve (model);
        if (file == juce::File())
        {
            clearNam (ampSlot);
            setNamStatus (ampSlot, { {}, LoadState::failed, missing (model) });
        }
        else if (file != getModelStatus().file)
            loadModel (file);
    }

    const auto pedal = xml.getStringAttribute ("pedal");
    if (pedal.isNotEmpty())
    {
        const auto file = Library::resolve (pedal);
        if (file == juce::File())
        {
            clearNam (pedalSlot);
            setNamStatus (pedalSlot, { {}, LoadState::failed, missing (pedal) });
        }
        else if (file != getPedalStatus().file)
            loadPedal (file);
    }
    else if (! fromPreset && xml.hasAttribute ("pedal"))
        clearNam (pedalSlot);

    const auto impulse = xml.getStringAttribute ("impulse");
    if (impulse.isNotEmpty())
    {
        const auto file = Library::resolve (impulse);
        if (file == juce::File())
        {
            {
                const juce::ScopedLock sl (statusLock);
                impulseStatus = { {}, LoadState::failed, missing (impulse) };
                impulseLoaded = false;
            }
            fileStatusChanged.sendChangeMessage();
        }
        else if (file != getImpulseStatus().file)
            loadImpulse (file);
    }
    else if (fromPreset && xml.hasAttribute ("impulse") && xml.getBoolAttribute ("clearImpulse", false))
        clearImpulse();
    else if (! fromPreset && xml.hasAttribute ("impulse"))
        clearImpulse();

    // The reverb space: like the IR, a preset without one keeps the current space.
    const auto spaceAttr = xml.getStringAttribute ("space");
    if (spaceAttr.isNotEmpty())
        loadSpaceReference (spaceAttr);
    else if (! fromPreset && xml.hasAttribute ("space"))
        clearSpace();

    if (const auto file = getModelStatus().file; file != juce::File())
        syncAmpStep (file);
    applyingState = false;
    markPresetClean();
}

void AmpStackProcessor::loadSpaceReference (const juce::String& ref)
{
    const auto file = Library::resolve (ref);
    if (file == juce::File())
    {
        clearSpace();
        {
            const juce::ScopedLock sl (statusLock);
            spaceStatus = { {}, LoadState::failed, "Not in your library yet: " + ref.substring (1).upToFirstOccurrenceOf ("|", false, false)
                                                       + ". Menu > Sound kit shows where to get it." };
        }
        fileStatusChanged.sendChangeMessage();
    }
    else if (file != getSpaceStatus().file || getSpaceStatus().state == LoadState::failed)
        loadSpace (file);
    // The reference stays as the preset wrote it, so it survives saving even before the download.
    const juce::ScopedLock sl (refLock);
    spaceRef = Library::isReference (ref) ? ref : juce::String();
}

juce::String AmpStackProcessor::getSpaceReference() const
{
    const auto file = getSpaceStatus().file;
    const juce::ScopedLock sl (refLock);
    if (spaceRef.isNotEmpty() && (file == juce::File() || Library::resolve (spaceRef) == file))
        return spaceRef;
    if (const auto ref = spaceReference (file); ref.isNotEmpty())
        return ref;
    return file == juce::File() ? juce::String() : file.getFullPathName();
}

void AmpStackProcessor::setCurrentProgram (int index)
{
    if (index > 0 && index < programNames.size())
        presets.load (programNames[index]);
}

void AmpStackProcessor::markPresetClean() { presetSnapshot = snapshotValues(); }

juce::String AmpStackProcessor::describeUnsavedChanges() const
{
    // Block of a parameter by its id prefix; the level controls around the chain count as "Levels".
    static const std::pair<const char*, const char*> prefixes[] {
        { "gate_", "Gate" }, { "comp_", "Comp" }, { "pitch_", "Pitch" }, { "oct_", "Pitch" }, { "shift_", "Pitch" },
        { "pedal_", "Pedal" }, { "amp_", "Amp" }, { "cab_", "Cab" }, { "eq_", "EQ" }, { "dbl_", "Doubler" },
        { "dly_", "Delay" }, { "rev_", "Reverb" }, { "bass_", "Pitch" }, { "guitar_", "Pitch" },
    };
    const auto now = snapshotValues();
    if (now.size() != presetSnapshot.size())
        return {};

    juce::StringArray blocks;
    std::map<juce::String, int> counts;
    auto add = [&] (const juce::String& block) {
        blocks.addIfNotAlreadyThere (block);
        ++counts[block];
    };
    const auto& params = getParameters();
    for (int i = 0; i < params.size(); ++i)
    {
        if (now[(size_t) i] == presetSnapshot[(size_t) i])
            continue;
        juce::String block = "Levels";
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[i]);
        if (withId != nullptr && withId->paramID == ids::ampStep)
            continue; // a Gain step is a new capture file, counted below
        if (withId != nullptr)
            for (auto [prefix, name] : prefixes)
                if (withId->paramID.startsWith (prefix))
                    block = name;
        add (block);
    }
    const auto files = (size_t) params.size();
    const char* fileBlocks[] { "Amp", "Pedal", "Cab" };
    for (size_t k = 0; k < 3; ++k)
        if (now[files + k] != presetSnapshot[files + k])
            add (fileBlocks[k]);

    int total = 0;
    juce::StringArray parts;
    for (const auto& b : blocks)
    {
        total += counts[b];
        parts.add (counts[b] > 1 ? b + " (" + juce::String (counts[b]) + ")" : b);
    }
    if (total == 0)
        return {};
    return juce::String (total) + (total == 1 ? " change: " : " changes: ") + parts.joinIntoString (", ");
}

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
    v.push_back ((float) getPedalStatus().file.getFullPathName().hashCode());
    v.push_back ((float) getImpulseStatus().file.getFullPathName().hashCode());
    v.push_back ((float) getSpaceStatus().file.getFullPathName().hashCode());
    return v;
}

void AmpStackProcessor::timerCallback()
{
    finishCrossfade (slots[ampSlot], false);

    // Size, Decay or Tone moved in Real space mode (or the host rate changed): shape the space again.
    if (spaceLoaded.load() && val (p->revMode) > 0.5f && spaceJobs.load() == 0)
    {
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
