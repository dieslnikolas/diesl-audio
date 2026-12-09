#include "ModuleProcessor.h"
#include "shared/core/ReplaceState.h"
#include "../core/LibraryFolder.h"

namespace diesl
{

namespace
{
    juce::AudioProcessorValueTreeState::ParameterLayout layoutFor (const EffectModule& m)
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        m.addParameters (layout);
        // The header's IN / OUT gain, after the module's own parameters (older states keep their order).
        auto gain = [&layout] (const char* id, const char* name) {
            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                                     juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                                     juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                                                                         [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; })));
        };
        if (! m.isInstrument())
            gain (ModuleProcessor::inGainId, "Input Gain");
        gain (ModuleProcessor::outGainId, "Output Gain");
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

    // The header's IN / OUT gain over a stretch of the buffer, smoothed so a turn does not click.
    void applyGain (juce::AudioBuffer<float>& b, int channels, int start, int n, std::atomic<float>* db, juce::SmoothedValue<float>& smooth)
    {
        if (db == nullptr)
            return;
        smooth.setTargetValue (juce::Decibels::decibelsToGain (db->load (std::memory_order_relaxed)));
        if (! smooth.isSmoothing() && std::abs (smooth.getCurrentValue() - 1.0f) < 1.0e-6f)
            return;
        for (int i = 0; i < n; ++i)
        {
            const float g = smooth.getNextValue();
            for (int c = 0; c < channels; ++c)
                b.getWritePointer (c)[start + i] *= g;
        }
    }

    void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
} // namespace

// Main stereo in / out; a module that ducks gets a sidechain input too, off until the host routes it (Diesl Mix: one
// input with the group buses, up to 8 channels). An instrument has a stereo output only. The 8 channels are declared
// as 7.1: VST3 has no discrete layout, so a host would only see a stereo input.
juce::AudioProcessor::BusesProperties ModuleProcessor::busesFor (const EffectModule& m)
{
    if (m.isInstrument())
        return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    auto buses = BusesProperties()
                     .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    if (const int n = m.getSidechainChannels(); m.wantsSidechain())
        buses = buses.withInput (n > 2 ? "Groups" : "Sidechain", n > 2 ? juce::AudioChannelSet::create7point1() : juce::AudioChannelSet::stereo(), false);
    return buses;
}

ModuleProcessor::ModuleProcessor (std::unique_ptr<EffectModule> m, InstanceRegistry& r)
    : juce::AudioProcessor (busesFor (*m)),
      module (std::move (m)),
      state (*this, nullptr, stateType (*module), layoutFor (*module)),
      table (r),
      registry (module->getInfo().pluginName, InstanceRegistry::none, r)
{
    module->attach (state);
    inGain = state.getRawParameterValue (inGainId);
    outGain = state.getRawParameterValue (outGainId);
    publishedSlot = registry.getSlot();
    module->setInstanceRegistry (table, publishedSlot);
    startTimer (1000);
}

ModuleProcessor::~ModuleProcessor()
{
    stopTimer();
}

void ModuleProcessor::timerCallback()
{
    // A slot lost to another instance (after a long stall) is claimed again by the link; the module must know.
    if (registry.getSlot() != publishedSlot)
    {
        publishedSlot = registry.getSlot();
        module->setInstanceRegistry (table, publishedSlot);
    }
}

BlockPresets& ModuleProcessor::hostPresets()
{
    if (programs == nullptr)
        programs = std::make_unique<BlockPresets> (state, BlockPresetSpec::forModule (*module));
    return *programs;
}

int ModuleProcessor::getCurrentProgram()
{
    const auto match = hostPresets().findMatch();
    return match.isEmpty() ? 0 : 1 + hostPresets().getAllNames().indexOf (match);
}

void ModuleProcessor::setCurrentProgram (int index)
{
    if (index > 0)
        hostPresets().load (hostPresets().getAllNames()[index - 1]);
}

const juce::String ModuleProcessor::getProgramName (int index)
{
    return index <= 0 ? juce::String ("- no preset -") : hostPresets().getAllNames()[index - 1];
}

bool ModuleProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    if (module->isInstrument())
        return outOk && in.isDisabled();
    bool sideOk = true;
    if (layouts.inputBuses.size() > 1)
    {
        const auto side = layouts.getChannelSet (true, 1);
        // A module with more than a stereo sidechain refuses mono / stereo there: Reaper proposes stereo first, and
        // accepting it would hide the other channels.
        const int most = module->getSidechainChannels();
        sideOk = side.isDisabled() || (most <= 2 && (side == juce::AudioChannelSet::mono() || side == juce::AudioChannelSet::stereo()))
                 || (side.size() > 2 && side.size() <= most);
    }
    return inOk && outOk && sideOk && in.size() <= out.size();
}

void ModuleProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = std::max (samplesPerBlock, 32);
    loadMeasurer.reset (sampleRate, samplesPerBlock);
    inSmooth.reset (sampleRate, 0.03);
    outSmooth.reset (sampleRate, 0.03);
    inSmooth.setCurrentAndTargetValue (inGain != nullptr ? juce::Decibels::decibelsToGain (inGain->load()) : 1.0f);
    outSmooth.setCurrentAndTargetValue (outGain != nullptr ? juce::Decibels::decibelsToGain (outGain->load()) : 1.0f);
    module->prepare (sampleRate, maxBlock, std::max (1, getTotalNumOutputChannels()));
    module->reset();
    wasOn = module->isOn();
    registry.prepare (sampleRate);
    setLatencySamples (module->getLatencySamples());
}

void ModuleProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::AudioProcessLoadMeasurer::ScopedTimer cpu (loadMeasurer, buffer.getNumSamples());
    double ppq = -1.0;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto bpm = pos->getBpm(); bpm.hasValue())
                module->setTempo (*bpm);
            if (auto at = pos->getPpqPosition(); at.hasValue())
                ppq = std::max (0.0, *at);
        }
    module->setPlayPosition (ppq);
    const int numIn = module->isInstrument() ? 0 : getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
    // A mono input feeds both outputs.
    for (int c = numIn; c < numOut; ++c)
        if (numIn > 0)
            buffer.copyFrom (c, 0, buffer, 0, 0, buffer.getNumSamples());
        else
            buffer.clear (c, 0, buffer.getNumSamples());

    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += maxBlock)
        processChunk (buffer, midi, start, std::min (maxBlock, total - start));
}

void ModuleProcessor::processChunk (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, int start, int n)
{
    const int channels = std::min (buffer.getNumChannels(), std::max (1, getMainBusNumOutputChannels()));
    // A module that was off has stale state (filters, envelopes); clear it when it comes back. Another instance
    // (Diesl Mix) can bypass it through the registry. Off is a clean pass-through: the IN / OUT gain is skipped too.
    const bool isOn = module->isOn() && ! registry.isBypassed();
    if (isOn)
        applyGain (buffer, channels, start, n, inGain, inSmooth);
    storeMax (inputPeak, peakOf (buffer, channels, start, n));
    if (isOn && ! wasOn)
        module->reset();
    wasOn = isOn;

    if (isOn)
    {
        float* ptrs[2] {};
        for (int c = 0; c < std::min (channels, 2); ++c)
            ptrs[c] = buffer.getWritePointer (c, start);
        // The sidechain bus, when the host feeds it, sits after the main input in the buffer.
        const float* key[EffectModule::maxSidechainChannels] {};
        int keyChannels = 0;
        if (getBusCount (true) > 1)
            if (auto* side = getBus (true, 1); side != nullptr && side->isEnabled())
                for (int c = 0; c < std::min ({ module->getSidechainChannels(), EffectModule::maxSidechainChannels, side->getNumberOfChannels() }); ++c)
                    if (const int index = getChannelIndexInProcessBlockBuffer (true, 1, c); index < buffer.getNumChannels())
                        key[keyChannels++] = buffer.getReadPointer (index, start);
        module->setSidechain (keyChannels > 0 ? key : nullptr, keyChannels);
        if (module->isInstrument())
        {
            // Split at the MIDI events, so every note starts and stops on its own sample.
            int done = 0;
            auto run = [&] (int until) {
                if (until <= done)
                    return;
                float* part[2] { ptrs[0] + done, ptrs[1] != nullptr ? ptrs[1] + done : nullptr };
                module->process (part, std::min (channels, 2), until - done);
                done = until;
            };
            for (const auto event : midi)
            {
                const int at = event.samplePosition - start;
                if (at < 0 || at >= n)
                    continue;
                run (at);
                module->handleMidi (event.getMessage());
            }
            run (n);
        }
        else
            module->process (ptrs, std::min (channels, 2), n);
        module->setSidechain (nullptr, 0);
    }
    else
        module->processBypassed();

    float* out[2] {};
    for (int c = 0; c < std::min (channels, 2); ++c)
        out[c] = buffer.getWritePointer (c, start);
    if (isOn)
        applyGain (buffer, channels, start, n, outGain, outSmooth);
    registry.process (out, std::min (channels, 2), n);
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
        xml->setAttribute ("group", registry.getGroup());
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
        module->upgradeState (tree);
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
        tree.removeProperty ("group", nullptr);
        replaceStateFully (state, tree);
        module->loadExtraState (*xml);
        registry.setGroup (xml->getIntAttribute ("group", InstanceRegistry::none));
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
      presetBar (p.getState(), BlockPresetSpec::forModule (p.getModule()), juce::Colour (p.getModule().getInfo().colour)),
      footer (*this, p.getModule().getInfo().pluginName)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (power);
    menuButton.onClick = [this] { showMainMenu(); };
    addAndMakeVisible (menuButton);
    usage.setTooltip ("CPU: how much of each audio buffer this plugin needs. RAM: roughly what it holds (delay lines, rooms, "
                      "kits). LAT: the delay it adds, which the host makes up for.");
    addAndMakeVisible (usage);
    addAndMakeVisible (footer);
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
    groupBox.addItemList (RegistryLink::groupNames(), 1);
    groupBox.setSelectedItemIndex (p.getRegistryLink().getGroup(), juce::dontSendNotification);
    groupBox.setTooltip ("Group: which lane of Diesl Mix this track belongs to (Drums, Bass, Guitars, Vox). Saved with the project.");
    groupBox.setColour (juce::ComboBox::backgroundColourId, palette::panelRaised);
    groupBox.setColour (juce::ComboBox::outlineColourId, palette::outline);
    groupBox.setColour (juce::ComboBox::textColourId, palette::text);
    groupBox.setColour (juce::ComboBox::arrowColourId, palette::textDim);
    groupBox.onChange = [this] { processor.getRegistryLink().setGroup (groupBox.getSelectedItemIndex()); };
    addAndMakeVisible (groupBox);
    if (! p.getModule().isInstrument())
    {
        inGain = std::make_unique<GainControl> (p.getState(), ModuleProcessor::inGainId, "IN");
        addAndMakeVisible (*inGain);
    }
    outGain = std::make_unique<GainControl> (p.getState(), ModuleProcessor::outGainId, "OUT");
    addAndMakeVisible (*outGain);
    addAndMakeVisible (presetBar);
    // The Sound kit, when the module plays downloads: a button in the top bar, the panel over the page.
    if (auto items = p.getModule().getKitItems(); ! items.empty())
    {
        const juce::String name (p.getModule().getInfo().pluginName);
        kitButton = std::make_unique<SoundKitButton> (items);
        // Not shown: the main menu holds the Sound kit, the button keeps its status (and the menu's red dot).
        kitButton->onClick = [this] { setKitOpen (! kitPanel->isOpen()); };
        SoundKitPanel::Options options;
        options.intro = "The free downloads " + name + " plays";
        options.allSet = "All set: everything " + name + " plays is in place. Download fetches a row again, Check tries its files.";
        kitPanel = std::make_unique<SoundKitPanel> (std::move (items), std::move (options));
        kitPanel->onClose = [this] { setKitOpen (false); };
        kitPanel->onChanged = [this] {
            processor.getModule().kitChanged();
            kitButton->update();
        };
        addChildComponent (*kitPanel);
        p.getModule().onOpenKit = [this] { setKitOpen (true); };
    }

    // Created after the Sound kit, so the page sees onOpenKit set.
    page = p.getModule().createPage (p.getState());
    addAndMakeVisible (*page);
    if (kitPanel != nullptr)
        kitPanel->toFront (false);

    setResizable (true, true);
    const auto size = p.getModule().getEditorSize();
    // The header grew IN / OUT gain and the footer its help line: the page keeps the room it had.
    const int width = std::max (size.x, minWidth), height = size.y + FooterBar::height;
    setResizeLimits (minWidth, 480 + FooterBar::height, width * 2, height * 2);
    setSize (width, height);
    startTimerHz (30);
}

ModuleEditor::~ModuleEditor()
{
    processor.getModule().onOpenKit = nullptr; // the module outlives its editor
    kitPanel.reset();
    page.reset();
    setLookAndFeel (nullptr);
}

void ModuleEditor::paint (juce::Graphics& g)
{
    const auto& info = processor.getModule().getInfo();
    const auto colour = juce::Colour (info.colour);
    g.fillAll (palette::background);

    // Header (docs/UI.md): the brand mark with the plugin's name, actions, CPU / RAM / LAT, IN, OUT and the menu.
    paintBrand (g, brandArea, juce::String (info.pluginName).fromFirstOccurrenceOf (" ", false, false), colour);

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
    footer.setBounds (r.removeFromBottom (FooterBar::height));
    auto bar = r.removeFromTop (headerHeight).reduced (20, 0);
    menuButton.setBounds (bar.removeFromRight (40).withSizeKeepingCentre (36, 36));
    bar.removeFromRight (12);
    outGain->setBounds (bar.removeFromRight (gainWidth).reduced (0, 4));
    if (inGain != nullptr)
    {
        bar.removeFromRight (12);
        inGain->setBounds (bar.removeFromRight (gainWidth).reduced (0, 4));
    }
    bar.removeFromRight (12);
    usage.setBounds (bar.removeFromRight (UsageReadout::width).reduced (0, 6));
    bar.removeFromRight (12);
    if (processor.getModule().supportsLowLatency())
    {
        lowLatencyButton.setBounds (bar.removeFromRight (40).withSizeKeepingCentre (38, 36));
        bar.removeFromRight (8);
    }
    groupBox.setBounds (bar.removeFromRight (116).withSizeKeepingCentre (116, 28));
    brandArea = bar.withTrimmedRight (10).withWidth (std::min (260, std::max (0, bar.getWidth() - 10)));

    panelArea = r.reduced (16, 0).withTrimmedBottom (12);
    auto inner = panelArea.reduced (24, 18);
    auto header = inner.removeFromTop (56);
    power.setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    header.removeFromRight (10);
    presetBar.setBounds (header.removeFromTop (30).removeFromRight (BlockPresetBar::preferredWidth));
    inner.removeFromTop (16);
    page->setBounds (inner);
    if (kitPanel != nullptr)
        kitPanel->setBounds (panelArea);
}

void ModuleEditor::setKitOpen (bool open)
{
    if (kitPanel == nullptr)
        return;
    kitPanel->setOpen (open);
    if (open)
        kitPanel->toFront (true);
}

void ModuleEditor::timerCallback()
{
    // A setting that changes the latency (Pitch's Low latency switch): tell the host.
    if (const int latency = processor.getModule().getLatencySamples(); latency != processor.getLatencySamples())
        processor.setLatencySamples (latency);
    const float in = processor.inputPeak.exchange (0.0f), out = processor.outputPeak.exchange (0.0f);
    if (inGain != nullptr)
        inGain->setLevel (in);
    outGain->setLevel (out);
    const double now = processor.getSampleRateNow(), rate = now > 0.0 ? now : 48000.0;
    usage.set (processor.getCpuLoad(), processor.getModule().getMemoryEstimate (rate), processor.getLatencySamples() * 1000.0 / rate,
               processor.isLowLatency());
    footer.setSampleRate (now);
    if (const bool missing = kitButton != nullptr && kitButton->isWarning(); missing != kitMissing)
    {
        kitMissing = missing;
        repaint (menuButton.getBounds().expanded (4));
    }
}

void ModuleEditor::paintOverChildren (juce::Graphics& g)
{
    if (kitMissing)
        chrome::paintMenuBadge (g, menuButton.getBounds());
}

void ModuleEditor::showMainMenu()
{
    auto& module = processor.getModule();
    const juce::String name (module.getInfo().pluginName);
    juce::PopupMenu menu;
    if (kitPanel != nullptr)
        menu.addItem (1, chrome::kitMenuLabel (kitButton->isWarning(), kitButton->getButtonText()));
    menu.addItem (2, "Open your preset folder");
    juce::PopupMenu groupMenu;
    const auto groups = RegistryLink::groupNames();
    for (int g = 0; g < groups.size(); ++g)
        groupMenu.addItem (40 + g, groups[g], true, processor.getRegistryLink().getGroup() == g);
    menu.addSubMenu ("Group in Diesl Mix", groupMenu);
    if (module.supportsLowLatency())
        menu.addItem (3, "Low latency mode", true, processor.isLowLatency());
    menu.addSeparator();
    chrome::addCommonItems (menu, name);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton),
                        [safe = juce::Component::SafePointer<ModuleEditor> (this), name] (int result) {
                            if (safe == nullptr || result == 0)
                                return;
                            auto& self = *safe;
                            if (chrome::handleCommon (result, name, self.processor.getModule().getInfo().description, &self,
                                                      libraryFolder()))
                                return;
                            if (result == 1)
                                self.setKitOpen (true);
                            else if (result == 2)
                            {
                                const auto dir = self.presetBar.getPresets().getUserDirectory();
                                dir.createDirectory();
                                dir.startAsProcess();
                            }
                            else if (result == 3)
                            {
                                self.processor.setLowLatency (! self.processor.isLowLatency());
                                self.lowLatencyButton.setToggleState (self.processor.isLowLatency(), juce::dontSendNotification);
                            }
                            else if (result >= 40)
                            {
                                self.processor.getRegistryLink().setGroup (result - 40);
                                self.groupBox.setSelectedItemIndex (result - 40, juce::dontSendNotification);
                            }
                        });
}

} // namespace diesl
