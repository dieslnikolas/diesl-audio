#include "TestFramework.h"

#include "Storage.h"
#include "Tone3000.h"
#include "shared/core/LibraryFolder.h"

using namespace ampstack;

namespace
{
// A downloaded pack: models of the given size plus the manifest.
juce::File makePack (const juce::File& root, const juce::String& name, int id, int models, int bytesEach)
{
    const auto folder = root.getChildFile (name);
    folder.createDirectory();
    juce::Array<juce::File> files;
    for (int i = 1; i <= models; ++i)
    {
        const auto f = folder.getChildFile ("Crunch " + juce::String (i) + ".nam");
        juce::MemoryBlock data ((size_t) bytesEach, true);
        f.replaceWithData (data.getData(), data.getSize());
        files.add (f);
    }
    t3k::Tone tone;
    tone.id = id;
    tone.title = name.upToLastOccurrenceOf (" (", false, false);
    tone.creator = "The Capturer";
    t3k::writeManifest (folder, tone, files);
    return folder;
}
} // namespace

TEST ("storage: packs are sized, the used ones kept and the unused ones removed")
{
    // Own roots under the test library: the default ones may be links to the real downloads (AMPSTACK_KIT_FROM).
    const auto base = diesl::libraryFolder().getChildFile ("StorageTest");
    base.deleteRecursively();
    const auto amps = base.getChildFile ("Amps"), cabs = base.getChildFile ("Cabs");
    const juce::Array<juce::File> roots { amps, cabs };

    const auto big = makePack (amps, "Marshall 2203 (1)", 1, 3, 200000);
    const auto byRef = makePack (amps, "Vox AC30 (2)", 2, 2, 50000);
    const auto unused = makePack (amps, "Fender Twin (3)", 3, 1, 100000);
    const auto cab = makePack (cabs, "Greenback 4x12 (4)", 4, 1, 3000);
    // The user's own captures (no manifest) are never listed or removed.
    const auto own = amps.getChildFile ("My captures");
    own.getChildFile ("Mine.nam").create();

    // A preset names the Vox pack by reference, the Marshall is loaded now and the cab is a plain path in a preset.
    const auto presets = base.getChildFile ("Presets");
    juce::XmlElement preset ("PARAMETERS");
    preset.setAttribute ("model", "@StorageTest/Amps/Vox AC30 (2)|crunch 2");
    preset.setAttribute ("impulse", cab.getChildFile ("Crunch 1.nam").getFullPathName());
    preset.setAttribute ("pedalSlot", 1); // not a file
    presets.getChildFile ("User").createDirectory();
    CHECK (preset.writeTo (presets.getChildFile ("User/Test.ampstack")));
    const auto refs = storage::presetReferences (presets);
    CHECK (refs.size() == 2);

    auto all = refs;
    all.add (big.getChildFile ("Crunch 2.nam").getFullPathName());
    const auto packs = storage::scan (all, roots);
    CHECK (packs.size() == 4);
    CHECK (packs[0].folder == big); // largest first
    CHECK (packs[0].title == "Marshall 2203" && packs[0].creator == "The Capturer" && packs[0].toneId == 1);
    CHECK (packs[0].files == 3 && packs[0].bytes >= 600000);
    CHECK (storage::totalBytes (packs) >= 600000 + 100000 + 100000 + 3000);

    auto find = [&packs] (const juce::File& f) {
        for (const auto& p : packs)
            if (p.folder == f)
                return p;
        return storage::Pack();
    };
    CHECK (find (big).inUse);
    CHECK (find (byRef).inUse);
    CHECK (find (cab).inUse);
    CHECK (! find (unused).inUse);
    CHECK (find (own).folder == juce::File());

    // A reference keeps its pack even when its keyword matches no file there any more.
    CHECK (storage::isUsed (byRef, { "@StorageTest/Amps/Vox AC30 (2)|renamed" }));
    CHECK (! storage::isUsed (unused, { "@StorageTest/Amps/Vox AC30 (2)|crunch", "" }));

    // A pack in use, or a folder that is not a download, is refused.
    CHECK (storage::remove (find (big), roots).failed());
    storage::Pack notDownload;
    notDownload.folder = own;
    CHECK (storage::remove (notDownload, roots).failed());
    CHECK (own.getChildFile ("Mine.nam").existsAsFile());
    auto outside = find (unused);
    CHECK (storage::remove (outside, { cabs }).failed()); // not under the given roots
    CHECK (unused.isDirectory());

    const auto freed = storage::removeUnused (packs, roots);
    CHECK (freed == find (unused).bytes);
    CHECK (! unused.exists());
    CHECK (big.isDirectory() && byRef.isDirectory() && cab.isDirectory() && own.isDirectory());
    CHECK (storage::scan (all, roots).size() == 3);

    CHECK (storage::sizeText (0) == "0 KB");
    CHECK (storage::sizeText (100) == "1 KB");
    CHECK (storage::sizeText (820 * 1024) == "820 KB");
    CHECK (storage::sizeText (13002342) == "12.4 MB");
    CHECK (storage::sizeText (1288490189) == "1.2 GB");

    base.deleteRecursively();
}

TEST ("storage: favourites and loaded files count as references")
{
    const auto base = diesl::libraryFolder().getChildFile ("StorageRefs");
    base.deleteRecursively();
    Library library (base.getChildFile ("AmpStack.settings"));
    // An extra watched folder, not the standard one (that may be a link to the real downloads).
    const auto fav = base.getChildFile ("Pedals/Storage Fav (9)");
    fav.getChildFile ("Drive.nam").create();
    library.addFolder (Library::Kind::pedal, base.getChildFile ("Pedals"));
    library.setFavourite (fav.getChildFile ("Drive.nam"), true);

    const auto refs = storage::references (library, base.getChildFile ("Presets"), { "/somewhere/loaded.nam" });
    CHECK (refs.contains (fav.getChildFile ("Drive.nam").getFullPathName()));
    CHECK (refs.contains ("/somewhere/loaded.nam"));
    CHECK (storage::isUsed (fav, refs));

    library.removeFolder (Library::Kind::pedal, base.getChildFile ("Pedals").getFullPathName());
    base.deleteRecursively();
}
