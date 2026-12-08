#pragma once

#include "PluginProcessor.h"
#include "ui/ChainStrip.h"
#include "ui/HeaderBar.h"
#include "ui/LibraryPanel.h"
#include "shared/ui/LookAndFeel.h"
#include "ui/ModulePanel.h"
#include "SoundKit.h"
#include "shared/kit/SoundKitPanel.h"
#include "shared/ui/Chrome.h"
#include "ui/Tone3000Panel.h"
#include "ui/TunerPanel.h"

namespace ampstack
{

// AmpStack's Sound kit rows (soundKit()) with what AmpStack checks on top: every factory preset that uses an item's
// folder must find its file there.
KitItems kitItemsWithChecks();
// The panel's options for AmpStack: its texts, NAM loading for Check, the "show at start" switch in the library settings.
diesl::SoundKitPanel::Options kitOptions (AmpStackProcessor&);

class AmpStackEditor : public juce::AudioProcessorEditor
{
public:
    explicit AmpStackEditor (AmpStackProcessor& p);
    ~AmpStackEditor() override;

    void selectModule (Module m);
    void setTunerOpen (bool open);
    void setKitOpen (bool open) { kit.setOpen (open); }
    diesl::SoundKitPanel& getKit() { return kit; }
    Tone3000Panel& getTone3000() { return tone3000; }
    void setLibraryOpen (bool open, bool animate);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // 720 for the rig, plus the footer every Diesl window has (docs/UI.md).
    static constexpr int baseWidth = 1180, baseHeight = 720 + diesl::FooterBar::height;

private:
    AmpStackProcessor& processor;
    DieslLookAndFeel lookAndFeel;
    DelayedTooltipWindow tooltips { this };
    HeaderBar header;
    ChainStrip chain;
    ModulePanel modulePanel;
    LibraryPanel libraryPanel;
    TunerPanel tuner;
    diesl::SoundKitPanel kit;
    bool kitWasComplete = false;
    Tone3000Panel tone3000;
    // Only shown while the library is hidden: a small tab on the panel corner that brings it back.
    IconButton libraryToggle { "Show the library: amps, pedals, cabs (L)", icons::chevron (false) };
    bool libraryOpen = true;
    diesl::FooterBar footer { *this, "AmpStack" };
    void layoutPanels (bool animate);
};

} // namespace ampstack
