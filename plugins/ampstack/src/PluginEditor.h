#pragma once

#include "PluginProcessor.h"
#include "ui/ChainStrip.h"
#include "ui/HeaderBar.h"
#include "ui/LibraryPanel.h"
#include "shared/ui/LookAndFeel.h"
#include "ui/ModulePanel.h"
#include "ui/KitPanel.h"
#include "ui/Tone3000Panel.h"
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
    void setKitOpen (bool open) { kit.setOpen (open); }
    KitPanel& getKit() { return kit; }
    Tone3000Panel& getTone3000() { return tone3000; }
    void setLibraryOpen (bool open, bool animate);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int baseWidth = 1180, baseHeight = 720;

private:
    AmpStackProcessor& processor;
    DieslLookAndFeel lookAndFeel;
    DelayedTooltipWindow tooltips { this };
    HeaderBar header;
    ChainStrip chain;
    ModulePanel modulePanel;
    LibraryPanel libraryPanel;
    TunerPanel tuner;
    KitPanel kit;
    Tone3000Panel tone3000;
    // Only shown while the library is hidden: a small tab on the panel corner that brings it back.
    IconButton libraryToggle { "Show the library: amps, pedals, cabs (L)", icons::chevron (false) };
    bool libraryOpen = true;
    void layoutPanels (bool animate);
};

} // namespace ampstack
