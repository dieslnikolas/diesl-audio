#pragma once

#include "PluginProcessor.h"
#include "ui/ChainStrip.h"
#include "ui/HeaderBar.h"
#include "ui/LibraryPanel.h"
#include "ui/LookAndFeel.h"
#include "ui/ModulePanel.h"
#include "ui/TunerPanel.h"

namespace ampstack
{

class AmpStackEditor : public juce::AudioProcessorEditor
{
public:
    explicit AmpStackEditor (AmpStackProcessor& p);
    ~AmpStackEditor() override;

    void selectModule (Module m);
    void setTunerOpen (bool open);
    void setLibraryOpen (bool open, bool animate);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int baseWidth = 1180, baseHeight = 720;

private:
    AmpStackProcessor& processor;
    AmpLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    HeaderBar header;
    ChainStrip chain;
    ModulePanel modulePanel;
    LibraryPanel libraryPanel;
    TunerPanel tuner;
    // Only shown while the library is hidden: a small tab on the panel corner that brings it back.
    IconButton libraryToggle { "Show the library: amps, pedals, cabs (L)", icons::chevron (false) };
    bool libraryOpen = true;
    void layoutPanels (bool animate);
};

} // namespace ampstack
