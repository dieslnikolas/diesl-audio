#include "ChainProcessor.h"

#include "ChainEditor.h"

namespace diesl
{

namespace
{
    juce::AudioProcessorValueTreeState::ParameterLayout layoutFor (const std::vector<std::unique_ptr<EffectModule>>& modules)
    {
        using namespace params;
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        addFloat (layout, ChainProcessor::ids::inGain, "Input", Range (-24.0f, 24.0f, 0.1f), 0.0f, formatDb);
        addFloat (layout, ChainProcessor::ids::outGain, "Output", Range (-36.0f, 12.0f, 0.1f), 0.0f, formatDb);
        addBool (layout, ChainProcessor::ids::limOn, "Limiter", true);
        addFloat (layout, ChainProcessor::ids::limCeiling, "Limiter Ceiling", Range (-12.0f, 0.0f, 0.1f), -1.0f, formatDb);
        for (const auto& m : modules)
            m->addParameters (layout);
        return layout;
    }

    void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }

    void applyGain (float* const* ch, int numChannels, int n, juce::SmoothedValue<float>& g)
    {
        if (! g.isSmoothing())
        {
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (ch[c], g.getTargetValue(), n);
            return;
        }
        for (int i = 0; i < n; ++i)
        {
            const float v = g.getNextValue();
            for (int c = 0; c < numChannels; ++c)
                ch[c][i] *= v;
        }
    }
} // namespace

ChainProcessor::ChainProcessor (ChainSpec s)
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      spec (std::move (s)),
      modules (spec.makeModules()),
      state (*this, nullptr, juce::Identifier (spec.name.removeCharacters (" ")), layoutFor (modules))
{
    for (auto& m : modules)
        m->attach (state);
    wasOn.assign (modules.size(), false);
    inGainParam = state.getRawParameterValue (ids::inGain);
    outGainParam = state.getRawParameterValue (ids::outGain);
    limOnParam = state.getRawParameterValue (ids::limOn);
    limCeilingParam = state.getRawParameterValue (ids::limCeiling);
    programs = std::make_unique<BlockPresets> (state, chainPresetSpec());
    programNames = programs->getAllNames();
    programNames.insert (0, "- no preset -");
    startTimerHz (5);
}

int ChainProcessor::getNumPrograms() { return programNames.size(); }

const juce::String ChainProcessor::getProgramName (int index) { return programNames[index]; }

void ChainProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, programNames.size()))
        return;
    currentProgram = index;
    if (index > 0)
    {
        programs->refresh(); // your own presets saved since
        programs->load (programNames[index]);
    }
}

ChainProcessor::~ChainProcessor() { stopTimer(); }

bool ChainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk && in.size() <= out.size();
}

void ChainProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = std::max (samplesPerBlock, 32);
    for (auto& m : modules)
    {
        m->prepare (sr, maxBlock, 2);
        m->reset();
    }
    std::fill (wasOn.begin(), wasOn.end(), false);
    limiter.prepare (sr);
    spare.assign ((size_t) maxBlock, 0.0f);
    for (auto* g : { &inGain, &outGain })
        g->reset (sr, 0.03);
    inGain.setCurrentAndTargetValue (dbToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (dbToGain (outGainParam->load()));
    setLatencySamples (computeLatency());
}

void ChainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto bpm = pos->getBpm(); bpm.hasValue())
                for (auto& m : modules)
                    m->setTempo (*bpm);

    const int numIn = getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        if (numIn > 0)
            buffer.copyFrom (c, 0, buffer, 0, 0, buffer.getNumSamples());
        else
            buffer.clear (c, 0, buffer.getNumSamples());

    const int channels = std::min (buffer.getNumChannels(), std::max (1, numOut));
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlock)
        processChunk (buffer, start, std::min (maxBlock, buffer.getNumSamples() - start), channels);
}

void ChainProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n, int channels)
{
    // Always a stereo pair inside: with a mono output the second side is scratch and folds back at the end.
    float* pair[2] { buffer.getWritePointer (0, start), channels > 1 ? buffer.getWritePointer (1, start) : spare.data() };
    if (channels < 2)
        std::copy (pair[0], pair[0] + n, pair[1]);

    storeMax (inputPeak, std::max (juce::FloatVectorOperations::findMaximum (pair[0], n), -juce::FloatVectorOperations::findMinimum (pair[0], n)));
    inGain.setTargetValue (dbToGain (inGainParam->load()));
    applyGain (pair, 2, n, inGain);

    for (size_t i = 0; i < modules.size(); ++i)
    {
        auto& m = *modules[i];
        const bool on = m.isOn();
        if (on && ! wasOn[i])
            m.reset();
        wasOn[i] = on;
        if (on)
            m.process (pair, 2, n);
        else
            m.processBypassed();
    }

    outGain.setTargetValue (dbToGain (outGainParam->load()));
    applyGain (pair, 2, n, outGain);
    if (limOnParam->load() > 0.5f)
        limiter.process (pair[0], pair[1], n, limCeilingParam->load());
    else
        limiter.reduction.store (0.0f);

    if (channels < 2)
        for (int i = 0; i < n; ++i)
            pair[0][i] = 0.5f * (pair[0][i] + pair[1][i]);
    for (int c = 0; c < std::min (channels, 2); ++c)
        storeMax (outputPeak, buffer.getMagnitude (c, start, n));
}

int ChainProcessor::computeLatency() const
{
    int latency = 0;
    for (const auto& m : modules)
        if (m->isOn())
            latency += m->getLatencySamples();
    return latency;
}

double ChainProcessor::getTailLengthSeconds() const
{
    double tail = 0.0;
    for (const auto& m : modules)
        tail = std::max (tail, m->getTailSeconds());
    return tail;
}

void ChainProcessor::timerCallback()
{
    // A block with latency turned on or off (Pitch), or its low latency switch: tell the host.
    if (sampleRate > 0.0)
        if (const int latency = computeLatency(); latency != getLatencySamples())
            setLatencySamples (latency);
}

BlockPresetSpec ChainProcessor::chainPresetSpec()
{
    BlockPresetSpec s { spec.name, "", "", spec.presets };
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->paramID != ids::inGain)
            s.paramIds.add (ranged->paramID);
    for (auto& m : modules)
        if (m->usesFile())
        {
            auto* module = m.get();
            s.currentFile = [module] { return module->getFileReference(); };
            s.loadFile = [module] (const juce::String& ref) { module->loadFileReference (ref); };
        }
    return s;
}

void ChainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto xml = state.copyState().createXml();
    xml->setAttribute ("block", selectedBlock);
    for (auto& m : modules)
    {
        auto* extra = xml->createNewChildElement ("EXTRA");
        extra->setAttribute ("module", m->getInfo().shortName);
        m->saveExtraState (*extra);
    }
    copyXmlToBinary (*xml, destData);
}

void ChainProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    selectedBlock = juce::jlimit (0, (int) modules.size(), xml->getIntAttribute ("block", 0));
    for (auto& m : modules)
        if (auto* extra = xml->getChildByAttribute ("module", m->getInfo().shortName))
            m->loadExtraState (*extra);
    while (auto* extra = xml->getChildByName ("EXTRA"))
        xml->removeChildElement (extra, true);
    xml->removeAttribute ("block");

    // Parameters a state does not know take the module's legacy value, else their default.
    auto tree = juce::ValueTree::fromXml (*xml);
    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (! tree.getChildWithProperty ("id", ranged->paramID).isValid())
            {
                float value = ranged->convertFrom0to1 (ranged->getDefaultValue());
                for (auto& m : modules)
                    for (const auto& [id, v] : m->getLegacyValues())
                        if (ranged->paramID == id)
                            value = v;
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", ranged->paramID, nullptr);
                child.setProperty ("value", value, nullptr);
                tree.appendChild (child, nullptr);
            }
    state.replaceState (tree);
    if (sampleRate > 0.0)
        setLatencySamples (computeLatency());
}

juce::AudioProcessorEditor* ChainProcessor::createEditor() { return new ChainEditor (*this); }

} // namespace diesl
