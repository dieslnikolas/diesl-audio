#include "ChainProcessor.h"
#include "shared/core/ReplaceState.h"

#include "ChainEditor.h"
#include "shared/core/Settings.h"
#include "shared/modules/limiter/LimiterModule.h"

#include <map>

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

juce::AudioProcessor::BusesProperties ChainProcessor::busesFor (const ChainSpec& s)
{
    auto buses = BusesProperties()
                     .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    if (s.sidechain)
        buses = buses.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false);
    return buses;
}

ChainProcessor::ChainProcessor (ChainSpec s)
    : juce::AudioProcessor (busesFor (s)),
      spec (std::move (s)),
      modules (spec.makeModules()),
      state (*this, nullptr, juce::Identifier (spec.name.removeCharacters (" ")), layoutFor (modules))
{
    for (auto& m : modules)
        m->attach (state);
    wasOn.assign (modules.size(), false);
    inGainParam = state.getRawParameterValue (ids::inGain);
    outGainParam = state.getRawParameterValue (ids::outGain);
    programs = std::make_unique<BlockPresets> (state, chainPresetSpec());
    programNames = programs->getAllNames();
    programNames.insert (0, "- no preset -");
    lowLatency = settings().getBoolValue ("low_latency", false);
    for (auto& m : modules)
        m->setLowLatency (lowLatency);
    tunerMute = settings().getBoolValue ("tuner_mute", true);
    startTimerHz (5);
}

juce::PropertiesFile& ChainProcessor::settings() { return pluginSettings (spec.name); }

void ChainProcessor::setLowLatency (bool on)
{
    lowLatency = on;
    settings().setValue ("low_latency", on);
    for (auto& m : modules)
        m->setLowLatency (on);
    if (sampleRate > 0.0)
        setLatencySamples (computeLatency());
}

float ChainProcessor::getLimiterReduction() const
{
    for (const auto& m : modules)
        if (auto* lim = dynamic_cast<const LimiterModule*> (m.get()); lim != nullptr && lim->isOn())
            return lim->getReduction();
    return 0.0f;
}

void ChainProcessor::loadPreset (const juce::String& name)
{
    programs->refresh();
    if (programs->load (name))
    {
        currentPreset = name;
        currentProgram = std::max (0, programNames.indexOf (name));
    }
}

bool ChainProcessor::isDirty() const
{
    return currentPreset.isNotEmpty() && programs->findMatch (currentPreset) != currentPreset;
}

juce::String ChainProcessor::describeUnsavedChanges() const
{
    // A parameter belongs to the module whose on/off id shares its prefix, or that lists it for its presets.
    std::map<juce::String, int> counts;
    juce::StringArray order;
    for (const auto& id : programs->differences (currentPreset))
    {
        juce::String block = "Levels";
        for (const auto& m : modules)
        {
            const juce::String prefix = juce::String (m->getInfo().enableId).upToFirstOccurrenceOf ("_", true, false);
            if (id.startsWith (prefix) || m->getPresetParameterIds().contains (id))
            {
                block = m->getInfo().name;
                break;
            }
        }
        order.addIfNotAlreadyThere (block);
        ++counts[block];
    }
    juce::StringArray lines;
    for (const auto& b : order)
        lines.add (b + ": " + juce::String (counts[b]) + (counts[b] == 1 ? " change" : " changes"));
    return lines.joinIntoString ("\n");
}

size_t ChainProcessor::getMemoryEstimate() const
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    size_t bytes = (size_t) 8192 * sizeof (float) * 2; // tuner tap and scratch
    for (const auto& m : modules)
        bytes += m->getMemoryEstimate (rate);
    return bytes;
}

juce::StringArray ChainProcessor::describeLatency() const
{
    juce::StringArray lines;
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    auto ms = [rate] (double samples) { return juce::String (samples * 1000.0 / rate, 1) + " ms"; };
    for (const auto& m : modules)
        if (m->isOn() && m->getLatencySamples() > 0)
            lines.add (juce::String (m->getInfo().name) + ": " + ms (m->getLatencySamples()));
    lines.add ("Host buffer: " + juce::String (maxBlock) + " samples, " + ms (maxBlock) + " (set in the host's audio settings)");
    return lines;
}

int ChainProcessor::getNumPrograms() { return programNames.size(); }

const juce::String ChainProcessor::getProgramName (int index) { return programNames[index]; }

void ChainProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, programNames.size()))
        return;
    currentProgram = index;
    if (index > 0)
        loadPreset (programNames[index]);
}

ChainProcessor::~ChainProcessor() { stopTimer(); }

bool ChainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    bool sideOk = true;
    if (layouts.inputBuses.size() > 1)
    {
        const auto side = layouts.getChannelSet (true, 1);
        sideOk = side.isDisabled() || side == juce::AudioChannelSet::mono() || side == juce::AudioChannelSet::stereo();
    }
    return inOk && outOk && sideOk && in.size() <= out.size();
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
    spare.assign ((size_t) maxBlock, 0.0f);
    tunerMono.assign ((size_t) maxBlock, 0.0f);
    loadMeasurer.reset (sr, samplesPerBlock);
    for (auto* g : { &inGain, &outGain })
        g->reset (sr, 0.03);
    inGain.setCurrentAndTargetValue (dbToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (dbToGain (outGainParam->load()));
    registry.prepare (sampleRate);
    setLatencySamples (computeLatency());
}

void ChainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, buffer.getNumSamples());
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
    if (tunerActive.load())
    {
        for (int i = 0; i < n; ++i)
            tunerMono[(size_t) i] = 0.5f * (pair[0][i] + pair[1][i]);
        tunerInput.push (tunerMono.data(), n);
        if (tunerMute.load())
        {
            for (auto* ch : pair)
                std::fill (ch, ch + n, 0.0f);
            if (channels < 2)
                std::fill (pair[0], pair[0] + n, 0.0f);
            return;
        }
    }
    // Bypassed by another instance (Diesl Mix): the gains go to 0 dB and every block passes the signal through.
    const bool bypassed = registry.isBypassed();
    inGain.setTargetValue (bypassed ? 1.0f : dbToGain (inGainParam->load()));
    applyGain (pair, 2, n, inGain);

    // The sidechain bus, when the host feeds it, sits after the main input in the buffer.
    const float* key[2] {};
    int keyChannels = 0;
    if (getBusCount (true) > 1)
        if (auto* side = getBus (true, 1); side != nullptr && side->isEnabled())
            for (int c = 0; c < std::min (2, side->getNumberOfChannels()); ++c)
                if (const int index = getChannelIndexInProcessBlockBuffer (true, 1, c); index < buffer.getNumChannels())
                    key[keyChannels++] = buffer.getReadPointer (index, start);

    auto run = [&] (size_t i) {
        auto& m = *modules[i];
        const bool on = m.isOn() && ! bypassed;
        if (on && ! wasOn[i])
            m.reset();
        wasOn[i] = on;
        if (on)
        {
            const bool side = keyChannels > 0 && m.wantsSidechain();
            if (side)
                m.setSidechain (key, keyChannels);
            m.process (pair, 2, n);
            if (side)
                m.setSidechain (nullptr, 0);
        }
        else
            m.processBypassed();
    };
    const size_t beforeOutput = modules.size() - (size_t) juce::jlimit (0, (int) modules.size(), spec.afterOutput);
    for (size_t i = 0; i < beforeOutput; ++i)
        run (i);
    outGain.setTargetValue (bypassed ? 1.0f : dbToGain (outGainParam->load()));
    applyGain (pair, 2, n, outGain);
    for (size_t i = beforeOutput; i < modules.size(); ++i)
        run (i);

    if (channels < 2)
        for (int i = 0; i < n; ++i)
            pair[0][i] = 0.5f * (pair[0][i] + pair[1][i]);
    registry.process (pair, channels < 2 ? 1 : 2, n);
    for (int c = 0; c < std::min (channels, 2); ++c)
        storeMax (outputPeak, buffer.getMagnitude (c, start, n));
}

int ChainProcessor::computeLatency() const
{
    int latency = 0;
    for (const auto& m : modules)
        if (m->isOn() && ! registry.isBypassed())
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
    xml->setAttribute ("preset", currentPreset);
    xml->setAttribute ("group", registry.getGroup());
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
    selectedBlock = juce::jlimit (0, (int) modules.size() - 1, xml->getIntAttribute ("block", 0));
    currentPreset = xml->getStringAttribute ("preset");
    xml->removeAttribute ("preset");
    registry.setGroup (xml->getIntAttribute ("group", spec.group));
    xml->removeAttribute ("group");
    for (auto& m : modules)
        if (auto* extra = xml->getChildByAttribute ("module", m->getInfo().shortName))
            m->loadExtraState (*extra);
    while (auto* extra = xml->getChildByName ("EXTRA"))
        xml->removeChildElement (extra, true);
    xml->removeAttribute ("block");

    // Parameters a state does not know take the module's legacy value, else their default.
    auto tree = juce::ValueTree::fromXml (*xml);
    for (auto& m : modules)
        m->upgradeState (tree);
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
    replaceStateFully (state, tree);
    if (sampleRate > 0.0)
        setLatencySamples (computeLatency());
}

juce::AudioProcessorEditor* ChainProcessor::createEditor() { return new ChainEditor (*this); }

} // namespace diesl
