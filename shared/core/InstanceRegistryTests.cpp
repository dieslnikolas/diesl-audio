#include "TestFramework.h"
#include "shared/core/InstanceRegistry.h"
#include "shared/tests/AllocationCounter.h"

using namespace diesl;
using namespace test;

namespace
{
std::atomic<std::uint32_t> fakeNow { 1000 };
std::uint32_t fakeClock() { return fakeNow.load(); }

// A fresh table file, mapped by `a` and `b` as two plugin binaries in one host would.
struct TwoBinaries
{
    juce::File file = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("registry", ".bin", false);
    InstanceRegistry a { file }, b { file };

    TwoBinaries()
    {
        fakeNow = 1000;
        a.setClock (fakeClock);
        b.setClock (fakeClock);
    }
};
} // namespace

TEST ("registry: an instance claimed in one binary is seen by another")
{
    TwoBinaries t;
    CHECK (t.a.isShared() && t.b.isShared());

    auto amp = t.a.claim ("AmpStack", "Lead guitar", InstanceRegistry::guitars);
    CHECK (amp->isValid());
    std::array<float, InstanceRegistry::bands> spectrum {};
    for (int i = 0; i < InstanceRegistry::bands; ++i)
        spectrum[(size_t) i] = -20.0f - (float) i;
    CHECK (amp->publish (-12.5f, spectrum.data()));

    const auto seen = t.b.list();
    CHECK (seen.size() == 1);
    if (seen.size() == 1)
    {
        CHECK (seen[0].slot == amp->getSlot());
        CHECK (seen[0].plugin == "AmpStack");
        CHECK (seen[0].name == "Lead guitar");
        CHECK (seen[0].group == InstanceRegistry::guitars);
        CHECK_NEAR (seen[0].levelDb, -12.5, 1.0e-6);
        CHECK (seen[0].spectrumDb == spectrum);
    }
    CHECK (t.a.list (amp->getSlot()).empty()); // not itself

    amp->setName ("A very long track name that does not fit the slot");
    amp->setGroup (InstanceRegistry::vox);
    const auto renamed = t.b.list();
    CHECK (renamed.size() == 1 && renamed[0].name == "A very long track name that doe" && renamed[0].group == InstanceRegistry::vox);

    amp->release();
    CHECK (! amp->publish (-6.0f));
    CHECK (t.b.list().empty());
    t.file.deleteFile();
}

TEST ("registry: each host sees only its own instances")
{
    TwoBinaries t;
    t.b.setHost (t.a.getHost() + 1); // `b` acts as a plugin in a second DAW on the same machine
    auto here = t.a.claim ("Diesl EQ", "Kick", InstanceRegistry::drums);
    auto there = t.b.claim ("Diesl EQ", "Snare", InstanceRegistry::drums);
    CHECK (here->publish (-10.0f) && there->publish (-10.0f));

    const auto seenA = t.a.list(), seenB = t.b.list();
    CHECK (seenA.size() == 1 && seenA[0].name == "Kick" && seenA[0].host == InstanceRegistry::currentProcessId());
    CHECK (seenB.size() == 1 && seenB[0].name == "Snare");
    CHECK (t.a.list (-1, true).size() == 2);
    t.file.deleteFile();
}

TEST ("registry: commands reach the owner once, the newest wins")
{
    TwoBinaries t;
    auto vox = t.a.claim ("VoxStack", "Vox", InstanceRegistry::vox);
    InstanceRegistry::Posted c;
    CHECK (! vox->takeCommand (c));

    t.b.post (vox->getSlot(), InstanceRegistry::Command::gainDb, -3.0f);
    CHECK (vox->takeCommand (c));
    CHECK (c.type == InstanceRegistry::Command::gainDb);
    CHECK_NEAR (c.value, -3.0, 1.0e-6);
    CHECK (! vox->takeCommand (c));

    t.b.post (vox->getSlot(), InstanceRegistry::Command::gainDb, -1.0f);
    t.b.post (vox->getSlot(), InstanceRegistry::Command::bypass, 1.0f);
    CHECK (vox->takeCommand (c));
    CHECK (c.type == InstanceRegistry::Command::bypass && c.value == 1.0f);
    CHECK (! vox->takeCommand (c));

    // A command left for the slot's last owner does not reach the next one.
    t.b.post (vox->getSlot(), InstanceRegistry::Command::gainDb, 6.0f);
    const int slot = vox->getSlot();
    vox->release();
    auto next = t.a.claim ("DieslEQ");
    CHECK (next->getSlot() == slot);
    CHECK (! next->takeCommand (c));
    t.file.deleteFile();
}

TEST ("registry: silent instances drop out, stale slots are taken over")
{
    TwoBinaries t;
    auto first = t.a.claim ("AmpStack", "Gtr");
    first->publish (-10.0f);
    CHECK (t.b.isAlive (first->getSlot()));

    fakeNow += InstanceRegistry::aliveMs + 1; // the host stopped calling processBlock
    CHECK (! t.b.isAlive (first->getSlot()));
    CHECK (t.b.list().empty());
    first->keepAlive(); // its timer still beats
    CHECK (t.b.list().size() == 1);

    // Fill the table, then let one owner die (no beat for staleMs): the next claim takes its slot over.
    std::vector<std::unique_ptr<InstanceRegistry::Handle>> rest;
    for (int i = 1; i < InstanceRegistry::slots; ++i)
        rest.push_back (t.a.claim ("DieslEQ"));
    CHECK (rest.back()->isValid());
    CHECK (! t.b.claim ("DieslEQ")->isValid()); // full

    fakeNow += InstanceRegistry::staleMs + 1;
    for (auto& h : rest)
        h->keepAlive(); // everyone but `first`
    auto late = t.b.claim ("Diesl Mix");
    CHECK (late->isValid() && late->getSlot() == first->getSlot());
    CHECK (! first->publish (-10.0f)); // lost its slot ...
    rest.pop_back();                   // ... and gets the next free one back
    first->keepAlive();
    CHECK (first->isValid() && first->getSlot() != late->getSlot());
    CHECK (first->publish (-10.0f));
    const auto all = t.b.list();
    CHECK (std::count_if (all.begin(), all.end(), [] (auto& i) { return i.name == "Gtr"; }) == 1);
    t.file.deleteFile();
}

TEST ("registry: publish, post and takeCommand do not allocate")
{
    TwoBinaries t;
    auto h = t.a.claim ("AmpStack");
    std::array<float, InstanceRegistry::bands> spectrum {};
    InstanceRegistry::Posted c;
    allocations = 0;
    countAllocations = true;
    for (int i = 0; i < 100; ++i)
    {
        h->publish (-20.0f, spectrum.data());
        t.b.post (h->getSlot(), InstanceRegistry::Command::gainDb, (float) i);
        h->takeCommand (c);
        t.b.isAlive (h->getSlot());
    }
    countAllocations = false;
    CHECK (allocations.load() == 0);
    t.file.deleteFile();
}

TEST ("registry: without a file it still works inside one binary")
{
    InstanceRegistry r { juce::File() };
    CHECK (! r.isShared());
    auto h = r.claim ("Diesl Space", "Verb");
    CHECK (h->publish (-30.0f));
    CHECK (r.list().size() == 1);

    // The real one, in the (per-run) temp folder.
    CHECK (InstanceRegistry::shared().isShared());
}

TEST ("registry: the shared folder does not depend on the plugin binary")
{
    // JUCE's tempDirectory on macOS is a per-binary cache folder; the registry must not land there.
    const auto folder = InstanceRegistry::sharedFolder();
    CHECK (folder.isDirectory());
    const auto binary = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    CHECK (! folder.getFullPathName().containsIgnoreCase (binary.getFileNameWithoutExtension()));
}
