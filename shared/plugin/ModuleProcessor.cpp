#include "ModuleProcessor.h"

namespace diesl
{

namespace
{
    juce::AudioProcessorValueTreeState::ParameterLayout layoutFor (const EffectModule& m)
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        m.addParameters (layout);
        return layout;
    }

    juce::Identifier stateType (const EffectModule& m)
    {
        return juce::String (m.getInfo().pluginName).removeCharacters (" ");
    }

    float peakOf (const juce::AudioBuffer<float>& b, int channels, int start, int n)
    {
        float m = 0.0f;
        for (int c = 0; c < channels; ++c)
            m = std::max (m, b.getMagnitude (c, start, n));
        return m;
    }

    void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
} // namespace

// Main stereo in / out; a module that ducks gets a sidechain input too, off until the host routes it.
juce::AudioProcessor::BusesProperties ModuleProcessor::busesFor (const EffectModule& m)
{
    auto buses = BusesProperties()
                     .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    if (m.wantsSidechain())
        buses = buses.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false);
    return buses;
}

ModuleProcessor::ModuleProcessor (std::unique_ptr<EffectModule> m)
    : juce::AudioProcessor (busesFor (*m)),
      module (std::move (m)),
      state (*this, nullptr, stateType (*module), layoutFor (*module))
{
    module->attach (state);
}

bool ModuleProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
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

void ModuleProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = std::max (samplesPerBlock, 32);
    module->prepare (sampleRate, maxBlock, std::max (1, getTotalNumOutputChannels()));
    module->reset();
    wasOn = module->isOn();
    setLatencySamples (module->getLatencySamples());
}

void ModuleProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto bpm = pos->getBpm(); bpm.hasValue())
                module->setTempo (*bpm);
    const int numIn = getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
    // A mono input feeds both outputs.
    for (int c = numIn; c < numOut; ++c)
        if (numIn > 0)
            buffer.copyFrom (c, 0, buffer, 0, 0, buffer.getNumSamples());
        else
            buffer.clear (c, 0, buffer.getNumSamples());

    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += maxBlock)
        processChunk (buffer, start, std::min (maxBlock, total - start));
}

void ModuleProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n)
{
    const int channels = std::min (buffer.getNumChannels(), std::max (1, getMainBusNumOutputChannels()));
    storeMax (inputPeak, peakOf (buffer, channels, start, n));

    // A module that was off has stale state (filters, envelopes); clear it when it comes back.
    const bool isOn = module->isOn();
    if (isOn && ! wasOn)
        module->reset();
    wasOn = isOn;

    if (isOn)
    {
        float* ptrs[2] {};
        for (int c = 0; c < std::min (channels, 2); ++c)
            ptrs[c] = buffer.getWritePointer (c, start);
        // The sidechain bus, when the host feeds it, sits after the main input in the buffer.
        const float* key[2] {};
        int keyChannels = 0;
        if (getBusCount (true) > 1)
            if (auto* side = getBus (true, 1); side != nullptr && side->isEnabled())
                for (int c = 0; c < std::min (2, side->getNumberOfChannels()); ++c)
                    if (const int index = getChannelIndexInProcessBlockBuffer (true, 1, c); index < buffer.getNumChannels())
                        key[keyChannels++] = buffer.getReadPointer (index, start);
        module->setSidechain (keyChannels > 0 ? key : nullptr, keyChannels);
        module->process (ptrs, std::min (channels, 2), n);
        module->setSidechain (nullptr, 0);
    }
    else
        module->processBypassed();

    storeMax (outputPeak, peakOf (buffer, channels, start, n));
}

void ModuleProcessor::setLowLatency (bool on)
{
    lowLatency = on;
    module->setLowLatency (on);
    setLatencySamples (module->getLatencySamples());
}

void ModuleProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
    {
        module->saveExtraState (*xml);
        if (module->supportsLowLatency())
            xml->setAttribute ("lowLatency", lowLatency);
        copyXmlToBinary (*xml, destData);
    }
}

void ModuleProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (state.state.getType()))
    {
        // A state from before a parameter existed: that parameter takes the module's legacy value, else
        // its default (replaceState alone would keep whatever value it had).
        auto tree = juce::ValueTree::fromXml (*xml);
        for (auto* param : getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                if (! tree.getChildWithProperty ("id", ranged->paramID).isValid())
                {
                    float value = ranged->convertFrom0to1 (ranged->getDefaultValue());
                    for (const auto& [id, v] : module->getLegacyValues())
                        if (ranged->paramID == id)
                            value = v;
                    juce::ValueTree child ("PARAM");
                    child.setProperty ("id", ranged->paramID, nullptr);
                    child.setProperty ("value", value, nullptr);
                    tree.appendChild (child, nullptr);
                }
        state.replaceState (tree);
        module->loadExtraState (*xml);
        if (module->supportsLowLatency())
            setLowLatency (xml->getBoolAttribute ("lowLatency", false));
        setLatencySamples (module->getLatencySamples());
    }
}

juce::AudioProcessorEditor* ModuleProcessor::createEditor() { return new ModuleEditor (*this); }

// --- Editor -------------------------------------------------------------------------------------

ModuleEditor::ModuleEditor (ModuleProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      power (p.getState(), p.getModule().getInfo().enableId, juce::Colour (p.getModule().getInfo().colour)),
      presetBar (p.getState(), BlockPresetSpec::forModule (p.getModule()), juce::Colour (p.getModule().getInfo().colour))
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (power);
    if (p.getModule().supportsLowLatency())
    {
        lowLatencyButton.onColour = palette::on;
        lowLatencyButton.setTooltip ("Low latency mode, for singing and playing live through it. " + p.getModule().lowLatencyHelp());
        lowLatencyButton.setToggleState (p.isLowLatency(), juce::dontSendNotification);
        lowLatencyButton.onClick = [this] {
            processor.setLowLatency (! processor.isLowLatency());
            lowLatencyButton.setToggleState (processor.isLowLatency(), juce::dontSendNotification);
        };
        addAndMakeVisible (lowLatencyButton);
    }
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    addAndMakeVisible (presetBar);
    page = p.getModule().createPage (p.getState());
    addAndMakeVisible (*page);

    setResizable (true, true);
    setResizeLimits (720, 480, baseWidth * 2, baseHeight * 2);
    setSize (baseWidth, baseHeight);
    startTimerHz (30);
}

ModuleEditor::~ModuleEditor()
{
    page.reset();
    setLookAndFeel (nullptr);
}

void ModuleEditor::paint (juce::Graphics& g)
{
    const auto& info = processor.getModule().getInfo();
    const auto colour = juce::Colour (info.colour);
    g.fillAll (palette::background);

    // Top bar: maker and plugin name, meters.
    auto bar = getLocalBounds().removeFromTop (52).reduced (20, 0);
    g.setFont (DieslLookAndFeel::font (13.0f, true));
    g.setColour (palette::accent);
    g.drawText ("DIESL", bar.removeFromLeft (52), juce::Justification::centredLeft);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (19.0f, true));
    g.drawText (juce::String (info.pluginName).fromFirstOccurrenceOf (" ", false, false).toUpperCase(), bar.removeFromLeft (300),
                juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (11.5f, true));
    g.drawText ("IN", meterLabels.withWidth (24), juce::Justification::centredLeft);
    g.drawText ("OUT", meterLabels.withTrimmedLeft (meterLabels.getWidth() / 2).withWidth (30), juce::Justification::centredLeft);

    // Panel, the same as a block's page in AmpStack: colour tab, name, description.
    auto r = panelArea.toFloat();
    g.setColour (palette::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    auto header = panelArea.reduced (24, 18).removeFromTop (56);
    g.setColour (colour);
    g.fillRoundedRectangle (header.removeFromLeft (6).toFloat().reduced (0.0f, 4.0f), 3.0f);
    header.removeFromLeft (14);
    header.removeFromRight (50);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText (info.name, header.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (14.0f));
    g.drawFittedText (info.description, header, juce::Justification::topLeft, 1, 0.85f);
}

void ModuleEditor::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (52).reduced (20, 0);
    auto meters = bar.removeFromRight (2 * 150 + 20).withSizeKeepingCentre (2 * 150 + 20, 10);
    meterLabels = meters.withY (meters.getY() - 16).withHeight (14);
    lowLatencyButton.setBounds (bar.removeFromRight (40).withSizeKeepingCentre (38, 36));
    inMeter.setBounds (meters.removeFromLeft (150));
    meters.removeFromLeft (20);
    outMeter.setBounds (meters.removeFromLeft (150));

    panelArea = r.reduced (16, 0).withTrimmedBottom (16);
    auto inner = panelArea.reduced (24, 18);
    auto header = inner.removeFromTop (56);
    power.setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    header.removeFromRight (10);
    presetBar.setBounds (header.removeFromTop (30).removeFromRight (BlockPresetBar::preferredWidth));
    inner.removeFromTop (16);
    page->setBounds (inner);
}

void ModuleEditor::timerCallback()
{
    // A setting that changes the latency (Pitch's Low latency switch): tell the host.
    if (const int latency = processor.getModule().getLatencySamples(); latency != processor.getLatencySamples())
        processor.setLatencySamples (latency);
    inMeter.setLevel (processor.inputPeak.exchange (0.0f));
    outMeter.setLevel (processor.outputPeak.exchange (0.0f));
}

} // namespace diesl
