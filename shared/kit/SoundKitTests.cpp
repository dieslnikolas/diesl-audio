#include "TestFramework.h"
#include "shared/kit/SoundKitPanel.h"
#include "shared/modules/drums/DrumsModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/reverb/ReverbModule.h"
#include "shared/plugin/ModuleProcessor.h"
#include "BassStackSpec.h"
#include "VoxStackSpec.h"
#include "shared/chain/ChainEditor.h"

using namespace diesl;

namespace
{
juce::StringArray idsOf (const KitItems& items)
{
    juce::StringArray ids;
    for (const auto& i : items)
        ids.add (i.id);
    return ids;
}

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}
} // namespace

TEST ("sound kit: every plugin brings its own rows, and only its own")
{
    // A module plugin with downloads gets the Sound kit (button and panel), one without does not.
    {
        ModuleProcessor reverb (std::make_unique<ReverbModule>());
        std::unique_ptr<juce::AudioProcessorEditor> editor (reverb.createEditor());
        auto* e = dynamic_cast<ModuleEditor*> (editor.get());
        CHECK (e != nullptr && e->getKitPanel() != nullptr);
        if (e != nullptr && e->getKitPanel() != nullptr)
        {
            CHECK (idsOf (e->getKitPanel()->getItems()) == juce::StringArray ({ "typing", "stairway", "spokane", "minster" }));
            // The page's Sound kit button opens the same panel.
            CHECK (reverb.getModule().onOpenKit != nullptr);
            reverb.getModule().onOpenKit();
            CHECK (e->getKitPanel()->isOpen());
        }
        editor.reset();
        CHECK (reverb.getModule().onOpenKit == nullptr); // the module outlives the editor
    }
    {
        ModuleProcessor drums (std::make_unique<DrumsModule>());
        std::unique_ptr<juce::AudioProcessorEditor> editor (drums.createEditor());
        auto* e = dynamic_cast<ModuleEditor*> (editor.get());
        CHECK (e != nullptr && e->getKitPanel() != nullptr);
        if (e != nullptr && e->getKitPanel() != nullptr)
        {
            const auto& items = e->getKitPanel()->getItems();
            CHECK (idsOf (items) == juce::StringArray ({ "drskit", "pop80", "drumhardware" }));
            CHECK (items[2].optional && items[2].bytes > 200000000);
            CHECK (items[1].optional && items[1].bytes > 50000000);
            CHECK (items[0].type == KitItem::Type::archive && items[0].bytes > 1000000000 && ! items[0].optional);
            CHECK (items[0].install != nullptr && items[0].isInstalled != nullptr);
        }
    }
    {
        ModuleProcessor eq (std::make_unique<EqModule>());
        std::unique_ptr<juce::AudioProcessorEditor> editor (eq.createEditor());
        auto* e = dynamic_cast<ModuleEditor*> (editor.get());
        CHECK (e != nullptr && e->getKitPanel() == nullptr);
    }
    // The chains: BassStack its bass amps and cab (required: its presets use them), VoxStack the Reverb's spaces.
    {
        ChainProcessor bass (bassstack::bassStackSpec());
        std::unique_ptr<juce::AudioProcessorEditor> editor (bass.createEditor());
        auto* e = dynamic_cast<ChainEditor*> (editor.get());
        CHECK (e != nullptr && e->getKitPanel() != nullptr);
        if (e != nullptr && e->getKitPanel() != nullptr)
        {
            CHECK (idsOf (e->getKitPanel()->getItems()) == juce::StringArray ({ "svt", "sansamp", "bass810" }));
            for (const auto& item : e->getKitPanel()->getItems())
                CHECK (item.isTone3000() && ! item.optional);
            CHECK (! e->getKitPanel()->isComplete());
        }
    }
    {
        ChainProcessor vox (voxstack::voxStackSpec());
        std::unique_ptr<juce::AudioProcessorEditor> editor (vox.createEditor());
        auto* e = dynamic_cast<ChainEditor*> (editor.get());
        CHECK (e != nullptr && e->getKitPanel() != nullptr);
        if (e != nullptr && e->getKitPanel() != nullptr)
        {
            CHECK (idsOf (e->getKitPanel()->getItems()) == juce::StringArray ({ "typing", "stairway", "spokane", "minster" }));
            CHECK (e->getKitPanel()->isComplete()); // the spaces are optional
            e->setKitOpen (true);
            CHECK (e->getKitPanel()->isOpen());
        }
    }
}

TEST ("sound kit: Download runs an item's install in the background, then marks it and tells the host")
{
    const auto folder = libraryFolder().getChildFile ("Drums").getChildFile ("Test Kit");
    folder.deleteRecursively();
    KitItem item;
    item.id = "testkit";
    item.type = KitItem::Type::archive;
    item.folder = "Drums/Test Kit";
    item.title = "Test kit";
    item.bytes = 1234;
    std::atomic<int> installs { 0 };
    item.install = [&] (const kit::Progress& p, juce::String&) {
        ++installs;
        if (p.progress)
            p.progress (0.5f);
        folder.createDirectory();
        return folder.getChildFile ("kit.xml").replaceWithText ("<kit/>");
    };
    item.isInstalled = [folder] { return folder.getChildFile ("kit.xml").existsAsFile(); };

    SoundKitPanel panel ({ item }, {});
    panel.setSize (1000, 600);
    int changed = 0;
    panel.onChanged = [&] { ++changed; };
    CHECK (! panel.isComplete());
    CHECK (panel.itemsToDownload().size() == 1);
    panel.download (0);
    CHECK (panel.isDownloading());
    for (int i = 0; i < 200 && panel.isDownloading(); ++i)
        pump (10);
    CHECK (! panel.isDownloading());
    CHECK (installs.load() == 1);
    CHECK (panel.isComplete());
    CHECK (panel.itemsToDownload().isEmpty());
    CHECK (changed >= 1);
    CHECK (panel.getStatus().startsWith ("Done"));
    // Download all with nothing missing does nothing.
    panel.downloadAll();
    CHECK (! panel.isDownloading() && installs.load() == 1);
    folder.deleteRecursively();
}

TEST ("sound kit: rows know their files, dropped files find their row, a wrong kind is refused")
{
    KitItems items;
    KitItem amp;
    amp.id = "amp";
    amp.folder = "Amps/Test Amp";
    amp.title = "Test amp";
    amp.keywords = { "testamp" };
    KitItem rig = amp;
    rig.id = "rig";
    rig.folder = "Amps/Test Amp (full rig)";
    rig.keywords = { "testamp full rig" };
    KitItem cab;
    cab.id = "cab";
    cab.type = KitItem::Type::ir;
    cab.folder = "Cabs/Test Cab";
    cab.title = "Test cab";
    cab.keywords = { "testcab", "testamp" };
    items = { amp, rig, cab };
    addKitItems (items, { amp }); // already there: not twice
    CHECK (items.size() == 3);

    auto byName = [&] (const char* name) {
        const auto* i = kitItemForFile (items, juce::File::getCurrentWorkingDirectory().getChildFile (name));
        return i != nullptr ? i->id : juce::String ("none");
    };
    CHECK (byName ("TestAmp crunch.nam") == "amp");
    CHECK (byName ("TestAmp Full Rig.nam") == "rig");   // the full rig wins over the head
    CHECK (byName ("TestAmp 4x12.wav") == "cab");       // an IR is never the amp
    CHECK (byName ("TestCab.zip") == "cab");
    CHECK (byName ("Something else.nam") == "none");

    SoundKitPanel panel (items, {});
    const auto src = juce::File::createTempFile ("kitdrop");
    src.createDirectory();
    const auto capture = src.getChildFile ("TestAmp crunch.nam");
    capture.replaceWithText ("{\"weights\": [1, 2]}");
    const auto ir = src.getChildFile ("TestCab.wav");
    ir.replaceWithText ("not audio");
    CHECK (panel.addFiles ({ capture.getFullPathName() }, -1).startsWith ("Added 1 file"));
    CHECK (amp.directory().getChildFile (capture.getFileName()).existsAsFile());
    CHECK (panel.addFiles ({ capture.getFullPathName() }, 2).contains ("wrong kind")); // row 2 is the cab
    CHECK (kitFiles (items[0]).size() == 1);
    const auto ok = checkKitItem (items[0]);
    CHECK (ok.problems.isEmpty());
    CHECK (ok.summary.startsWith ("OK: 1 captures load"));
    // A broken IR fails Check, with its name.
    panel.addFiles ({ ir.getFullPathName() }, 2);
    const auto bad = checkKitItem (items[2]);
    CHECK (bad.problems.size() == 1 && bad.summary.contains ("TestCab.wav"));
    // Readiness counts what is not optional.
    const auto r = kitReadiness (items);
    CHECK (r.required == 3 && r.ready == 2);
    for (const auto& i : items)
        i.directory().deleteRecursively();
    src.deleteRecursively();
}

TEST ("sound kit: the TONE3000 sign-in is shared by every plugin and taken over from AmpStack's settings")
{
    const auto dir = juce::File::createTempFile ("t3k-shared");
    dir.createDirectory();
    // AmpStack kept it in its own settings before.
    {
        juce::PropertiesFile::Options o;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        juce::PropertiesFile old (dir.getChildFile ("AmpStack.settings"), o);
        old.setValue ("text_t3k_client_id", "pk_old");
        old.setValue ("text_t3k_refresh", "r1");
        old.setValue ("setting_kit_at_start", true);
        old.saveIfNeeded();
    }
    t3k::Settings first (dir.getChildFile ("Tone3000.settings"));
    CHECK (first.getText ("t3k_client_id") == "pk_old");
    CHECK (first.getText ("t3k_refresh") == "r1");
    t3k::Client client (first);
    CHECK (client.isSignedIn());
    // Another plugin (its own copy of the settings) sees a sign-out and a new key.
    t3k::Settings second (dir.getChildFile ("Tone3000.settings"));
    juce::Thread::sleep (20);
    client.signOut();
    CHECK (second.getText ("t3k_refresh").isEmpty());
    juce::Thread::sleep (20);
    second.setText ("t3k_client_id", "pk_new");
    CHECK (client.getClientId() == "pk_new");
    dir.deleteRecursively();
}
