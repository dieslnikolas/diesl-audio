#pragma once

#include "shared/core/DspMath.h"
#include "shared/core/InstanceRegistry.h"
#include "shared/core/SignalTap.h"
#include "shared/core/Spectrum.h"

#include <juce_events/juce_events.h>

namespace diesl
{

// A plugin's row in the InstanceRegistry: claims a slot, shows the track name and the group the user picked, and
// from a message-thread timer publishes the output's level and compact spectrum and takes the commands other
// instances post (Diesl Mix: a gain, a bypass). The audio thread only hands its output to process(), which applies
// the posted gain and keeps the signal for the timer; no locks, no allocation.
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

        float mono[256];
        for (int done = 0; done < n; done += (int) std::size (mono))
        {
            const int m = std::min ((int) std::size (mono), n - done);
            for (int i = 0; i < m; ++i)
                mono[i] = numChannels > 1 ? 0.5f * (channels[0][done + i] + channels[1][done + i]) : channels[0][done + i];
            tap.push (mono, m);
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
    // the posted command, publish the level and spectrum of what process() got since the last tick.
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

        float levelDb = -100.0f;
        spectrum.fill (SpectrumAnalyser<InstanceRegistry::bands>::floorDb);
        if (const double sr = rate.load(); fresh.exchange (false) && sr > 0.0)
        {
            tap.read (samples.data(), (int) samples.size());
            // The level over the last ~0.1 s (one tick), the spectrum over the analyser's window.
            const int recent = std::min ((int) samples.size(), (int) (sr / ticksPerSecond));
            double sum = 0.0;
            for (int i = (int) samples.size() - recent; i < (int) samples.size(); ++i)
                sum += (double) samples[(size_t) i] * samples[(size_t) i];
            levelDb = juce::jmax (-100.0f, gainToDb ((float) std::sqrt (sum / recent)));
            analyser.analyse (samples.data(), sr, spectrum);
        }
        handle->publish (levelDb, spectrum.data());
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
    SignalTap tap { 8192 };
    SpectrumAnalyser<InstanceRegistry::bands> analyser;
    std::array<float, SpectrumAnalyser<InstanceRegistry::bands>::size> samples {};
    std::array<float, InstanceRegistry::bands> spectrum {};
};

} // namespace diesl
