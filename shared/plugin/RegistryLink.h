#pragma once

#include "shared/core/BandMeter.h"
#include "shared/core/DspMath.h"
#include "shared/core/InstanceRegistry.h"

#include <juce_events/juce_events.h>

namespace diesl
{

// A plugin's row in the InstanceRegistry: claims a slot, shows the track name and the group the user picked, the
// output's level and compact spectrum. The audio thread hands its output to process(), which applies the posted gain
// and publishes the level and band levels; no locks, no allocation. A message-thread timer takes the commands other
// instances post (Diesl Mix: a gain, a bypass).
//
// The posted gain and bypass are not saved with the project: whoever posts them (Diesl Mix) posts them again.
class RegistryLink : private juce::Timer
{
public:
    static constexpr int ticksPerSecond = 10;

    RegistryLink (const juce::String& plugin, int group = InstanceRegistry::none,
                  InstanceRegistry& registry = InstanceRegistry::shared())
        : pluginName (plugin),
          handle (registry.claim (plugin, plugin, group)),
          groupTag (group),
          shownGroup (group)
    {
        startTimerHz (ticksPerSecond);
    }

    ~RegistryLink() override { stopTimer(); }

    // The group tags in the order of InstanceRegistry::Group, for a picker.
    static juce::StringArray groupNames() { return { "No group", "Drums", "Bass", "Guitars", "Vox" }; }

    void prepare (double sampleRate)
    {
        rate.store (sampleRate);
        bandMeter.prepare (sampleRate);
        meanSquare = 0.0;
        gain.reset (sampleRate, 0.05);
        gain.setCurrentAndTargetValue (dbToGain (gainDb.load()));
    }

    // Audio thread, after the plugin's own processing: applies the gain another instance posted and keeps the
    // output (summed to mono) for the level and spectrum.
    void process (float* const* channels, int numChannels, int n)
    {
        gain.setTargetValue (dbToGain (gainDb.load (std::memory_order_relaxed)));
        if (gain.isSmoothing())
            for (int i = 0; i < n; ++i)
            {
                const float g = gain.getNextValue();
                for (int c = 0; c < numChannels; ++c)
                    channels[c][i] *= g;
            }
        else if (gain.getTargetValue() != 1.0f)
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (channels[c], gain.getTargetValue(), n);

        // Published from here, block by block: Diesl Space ducks against these band levels as they happen.
        if (n <= 0 || numChannels <= 0)
            return;
        bandMeter.process (channels, numChannels, n);
        double sum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double x = numChannels > 1 ? 0.5 * (channels[0][i] + channels[1][i]) : channels[0][i];
            sum += x * x;
        }
        // The level: RMS over about the last 0.1 s.
        if (const double sr = rate.load (std::memory_order_relaxed); sr > 0.0)
        {
            const double keep = std::exp (-(double) n / (0.05 * sr));
            meanSquare = keep * meanSquare + (1.0 - keep) * (sum / n);
        }
        if (handle != nullptr)
        {
            float bands[BandMeter::bands];
            bandMeter.read (bands);
            handle->publish (juce::jmax (-100.0f, gainToDb ((float) std::sqrt (meanSquare))), bands);
        }
        fresh.store (true, std::memory_order_relaxed);
    }

    // Another instance bypassed this one (any thread).
    bool isBypassed() const { return bypassed.load (std::memory_order_relaxed); }
    float getPostedGainDb() const { return gainDb.load (std::memory_order_relaxed); }

    // Message thread (the host's updateTrackProperties): the name the others see; empty shows the plugin's name.
    void setTrackName (const juce::String& name)
    {
        trackName = name;
        if (handle != nullptr)
            handle->setName (name.isEmpty() ? pluginName : name);
    }
    const juce::String& getTrackName() const { return trackName; }

    // Any thread (a state may be loaded off the message thread); the timer shows it.
    void setGroup (int group) { groupTag.store (juce::jlimit ((int) InstanceRegistry::none, InstanceRegistry::groupCount - 1, group)); }
    int getGroup() const { return groupTag.load(); }

    int getSlot() const { return handle != nullptr ? handle->getSlot() : -1; }

    // What the timer does, public for the tests: beat (or claim a new slot after a takeover), show the group, take
    // the posted command, publish silence when process() got nothing since the last tick.
    void tick()
    {
        if (handle == nullptr)
            return;
        handle->keepAlive();
        if (const int g = groupTag.load(); g != shownGroup)
        {
            handle->setGroup (g);
            shownGroup = g;
        }
        InstanceRegistry::Posted command;
        if (handle->takeCommand (command))
        {
            if (command.type == InstanceRegistry::Command::gainDb)
                gainDb.store (juce::jlimit (-100.0f, 24.0f, command.value));
            else if (command.type == InstanceRegistry::Command::bypass)
                bypassed.store (command.value > 0.5f);
        }

        // No audio since the last tick (the host stopped calling): show silence.
        if (! fresh.exchange (false))
        {
            std::array<float, InstanceRegistry::bands> silent;
            silent.fill (-110.0f);
            handle->publish (-100.0f, silent.data());
        }
    }

private:
    void timerCallback() override { tick(); }

    juce::String pluginName, trackName;
    std::unique_ptr<InstanceRegistry::Handle> handle;
    std::atomic<int> groupTag;
    int shownGroup;
    std::atomic<float> gainDb { 0.0f };
    std::atomic<bool> bypassed { false };
    std::atomic<double> rate { 0.0 };
    std::atomic<bool> fresh { false };
    juce::SmoothedValue<float> gain { 1.0f };
    BandMeter bandMeter;
    double meanSquare = 0.0; // audio thread
};

} // namespace diesl
