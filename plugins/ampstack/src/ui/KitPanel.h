#pragma once

#include "../PluginProcessor.h"
#include "../SoundKit.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// Guided setup for the free sound kit: one row per amp / cabinet the factory presets use, with a tick
// once its files are in place, a button to the download page and one to the folder they belong in.
// Watches the folders while open (zips are unpacked), and reloads the current preset once all is there.
class KitPanel : public juce::Component, private juce::Timer
{
public:
    explicit KitPanel (AmpStackProcessor& p);

    void setOpen (bool open);
    bool isOpen() const { return isVisible(); }
    bool isComplete() const;
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row
    {
        const KitItem* item;
        juce::TextButton download { "Download page" }, folder { "Open folder" }, check { "Check" };
        int files = 0;
        enum class State { missing, unchecked, ok, problem } state = State::missing;
        juce::String result; // what the last check found
    };

    void timerCallback() override;
    void refresh();
    // Really tries the files: every capture must load, every IR must read, and every preset that uses this
    // folder must find its file by keyword.
    void check (Row& row);

    AmpStackProcessor& processor;
    juce::OwnedArray<Row> rows;
    juce::TextButton closeButton { "Done" }, recheckAll { "Recheck all" };
    OnOffButton showAtStart { "Show at start while something is missing" };
    bool wasComplete = false;
};

} // namespace ampstack
