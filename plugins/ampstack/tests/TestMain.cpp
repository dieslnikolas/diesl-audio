// Minimal test runner: each test registers itself, main runs them all and reports failures.
#include "TestFramework.h"

#include <juce_events/juce_events.h>

#include <cstdlib>
#include <iostream>

namespace test
{
std::vector<Case>& registry()
{
    static std::vector<Case> cases;
    return cases;
}

int failures = 0;

void fail (const char* file, int line, const std::string& message)
{
    ++failures;
    std::cout << "    FAIL " << file << ":" << line << "  " << message << "\n";
}
} // namespace test

int main (int argc, char** argv)
{
    // Keep presets, settings and temp files out of the user's real ones and out of other runs going in parallel.
    // A random name, not getNonexistentChildFile: runs started at the same moment all found the same free name.
    static const auto home = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ampstack-tests-" + juce::Uuid().toString());
    home.createDirectory();
    // Registered first, so it runs last: after the settings singletons that still save on the way out.
    std::atexit ([] { home.deleteRecursively(); });
   #if JUCE_WINDOWS
    _putenv_s ("AMPSTACK_HOME", home.getFullPathName().toRawUTF8());
    _putenv_s ("TMP", home.getFullPathName().toRawUTF8());
   #else
    setenv ("AMPSTACK_HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv ("TMPDIR", home.getFullPathName().toRawUTF8(), 1);
   #endif

    // AMPSTACK_KIT_FROM=<library> links its Amps / Pedals / Cabs / Spaces into the test home (read-only use), so the
    // level pass and the sound-kit checks run on the real downloads without touching the real presets.
    if (const auto kit = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_KIT_FROM", {}); kit.isNotEmpty())
        for (auto sub : { "Amps", "Pedals", "Cabs", "Spaces" })
            if (juce::File (kit).getChildFile (sub).isDirectory())
                juce::File (kit).getChildFile (sub).createSymbolicLink (home.getChildFile (sub), true);

    juce::ScopedJuceInitialiser_GUI juce;
    const std::string filter = argc > 1 ? argv[1] : "";

    int run = 0;
    for (auto& c : test::registry())
    {
        if (! filter.empty() && std::string (c.name).find (filter) == std::string::npos)
            continue;
        const int before = test::failures;
        std::cout << "  " << c.name << "\n";
        try
        {
            c.fn();
        }
        catch (const std::exception& e)
        {
            test::fail (__FILE__, __LINE__, std::string ("exception: ") + e.what());
        }
        std::cout << (test::failures == before ? "    ok\n" : "");
        ++run;
    }

    std::cout << "\n" << run << " tests, " << test::failures << " failures\n";
    return test::failures == 0 ? 0 : 1;
}
