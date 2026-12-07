#include "TestFramework.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/drumbus/DrumBusModule.h"
#include "shared/modules/drums/DrumsModule.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/modules/gate/GateModule.h"
#include "shared/modules/space/SpaceModule.h"
#include "shared/presets/BlockPresetBar.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
juce::File freshRoot()
{
    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("diesl-block-presets-test");
    root.deleteRecursively();
    return root;
}

float plain (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }
} // namespace

TEST ("block presets: factory files, load, save, refuse factory names, delete")
{
    const auto root = freshRoot();
    ModuleProcessor p (std::make_unique<EqModule>());
    auto& s = p.getState();
    BlockPresets presets (s, BlockPresetSpec::forModule (p.getModule()), root);

    // Factory presets land in Presets/EQ/Factory as plain files.
    CHECK (presets.getSpec().folder == "EQ" && presets.getSpec().idPrefix == "eq_");
    CHECK (presets.getFactoryNames().contains ("Scoop"));
    CHECK (root.getChildFile ("EQ/Factory/Scoop.blockpreset").existsAsFile());
    CHECK (! presets.getParameterIds().contains (EqModule::ids::on));

    // Loading sets the listed values, puts the rest back to defaults and switches the block on.
    setParam (s, EqModule::ids::on, 0.0f);
    setParam (s, EqModule::ids::highCut, 5000.0f);
    CHECK (presets.load ("Scoop"));
    CHECK_NEAR (plain (s, EqModule::ids::mid1), -5.0, 0.01);
    CHECK_NEAR (plain (s, EqModule::ids::mid1Freq), 500.0, 1.0);
    CHECK_NEAR (plain (s, EqModule::ids::highCut), 12000.0, 1.0);
    CHECK (plain (s, EqModule::ids::on) > 0.5f);
    CHECK (presets.findMatch() == "Scoop");
    CHECK (! presets.load ("No such preset"));

    // An edit leaves every preset; saving makes a user preset that matches again.
    setParam (s, EqModule::ids::low, 4.0f);
    CHECK (presets.findMatch().isEmpty());
    CHECK (! presets.save ("Scoop")); // never over a factory preset
    CHECK (! presets.save ("  "));
    CHECK (presets.suggestUserName ("Scoop") == "Scoop (my)");
    CHECK (presets.save ("Scoop (my)"));
    CHECK (presets.getUserNames().contains ("Scoop (my)") && ! presets.isFactory ("Scoop (my)"));
    CHECK (presets.findMatch() == "Scoop (my)");
    CHECK (presets.suggestUserName ("Scoop") == "Scoop (my 2)");

    // A second instance (the other plugin) sees the same file and gets the same values.
    ModuleProcessor q (std::make_unique<EqModule>());
    BlockPresets other (q.getState(), BlockPresetSpec::forModule (q.getModule()), root);
    CHECK (other.load ("Scoop (my)"));
    for (const auto& id : presets.getParameterIds())
        CHECK_NEAR (plain (q.getState(), id), plain (s, id), 1.0e-3);

    // Prev / next walk factory then user presets and wrap.
    const auto all = presets.getAllNames();
    CHECK (all[all.size() - 1] == "Scoop (my)");
    CHECK (presets.neighbour ("Scoop (my)", 1) == all[0]);
    CHECK (presets.neighbour ({}, -1) == "Scoop (my)");

    // Factory presets cannot be deleted, user ones can; a deleted factory file comes back.
    CHECK (! presets.remove ("Scoop"));
    CHECK (presets.remove ("Scoop (my)"));
    CHECK (! presets.getUserNames().contains ("Scoop (my)"));
    root.getChildFile ("EQ/Factory/Flat.blockpreset").deleteFile();
    presets.refresh();
    CHECK (root.getChildFile ("EQ/Factory/Flat.blockpreset").existsAsFile());
    root.deleteRecursively();
}

TEST ("block presets: every shipped module preset is in range and matches once loaded")
{
    const auto root = freshRoot();
    for (auto make : { +[]() -> std::unique_ptr<EffectModule> { return std::make_unique<GateModule>(); },
                       +[]() -> std::unique_ptr<EffectModule> { return std::make_unique<CompModule>(); },
                       +[]() -> std::unique_ptr<EffectModule> { return std::make_unique<EqModule>(); },
                       +[]() -> std::unique_ptr<EffectModule> { return std::make_unique<DrumBusModule>(); },
                       +[]() -> std::unique_ptr<EffectModule> { return std::make_unique<SpaceModule>(); },
                       +[]() -> std::unique_ptr<EffectModule> { return std::make_unique<DrumsModule>(); } })
    {
        ModuleProcessor p (make());
        auto& s = p.getState();
        const auto spec = BlockPresetSpec::forModule (p.getModule());
        INFO (spec.folder);
        CHECK (spec.factory.size() >= 3);
        BlockPresets presets (s, spec, root);
        for (const auto& preset : spec.factory)
        {
            for (const auto& [id, value] : preset.values)
            {
                auto* param = s.getParameter (id);
                CHECK (param != nullptr && presets.getParameterIds().contains (id));
                if (param != nullptr) // not clamped by the range, so the preset really sets what it says
                    CHECK_NEAR (param->convertFrom0to1 (param->convertTo0to1 (value)), value, 0.051);
            }
            CHECK (presets.load (preset.name));
            CHECK (presets.findMatch (preset.name) == juce::String (preset.name));
        }
    }
    root.deleteRecursively();
}

TEST ("block presets: the bar names the matching preset and marks an edit")
{
    const auto root = freshRoot();
    ModuleProcessor p (std::make_unique<CompModule>());
    auto& s = p.getState();
    BlockPresetBar bar (s, BlockPresetSpec::forModule (p.getModule()), juce::Colours::orange, root);
    bar.setSize (BlockPresetBar::preferredWidth, BlockPresetBar::preferredHeight);
    CHECK (bar.getShownText() == "- Comp presets -");

    bar.getPresets().load ("Funk clean");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    CHECK (bar.getShownText() == "Funk clean");

    setParam (s, CompModule::ids::ratio, 10.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    CHECK (bar.getShownText() == "Funk clean  *");

    setParam (s, CompModule::ids::ratio, 4.0f); // back where the preset has it
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    CHECK (bar.getShownText() == "Funk clean");
    root.deleteRecursively();
}

TEST ("block presets: a block without categories keeps its flat menu, a header per source")
{
    const auto root = freshRoot();
    ModuleProcessor p (std::make_unique<CompModule>());
    BlockPresetBar bar (p.getState(), BlockPresetSpec::forModule (p.getModule()), juce::Colours::orange, root);
    auto menu = bar.createMenu();
    CHECK (bar.getPresets().getCategories ("Guitar").isEmpty());
    CHECK (bar.getMenuFactoryNames() == bar.getPresets().getAllNames()); // in menu order, nothing saved yet
    juce::StringArray headers;
    int presets = 0;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
    {
        const auto& item = it.getItem();
        CHECK (item.subMenu == nullptr);
        if (item.isSectionHeader)
            headers.add (item.text);
        else if (item.itemID >= 1 && item.itemID < 1000)
        {
            CHECK (bar.getMenuFactoryNames()[item.itemID - 1] == item.text);
            ++presets;
        }
    }
    CHECK (presets == bar.getPresets().getFactoryNames().size());
    CHECK (headers[0] == "Guitar");
    CHECK (headers.contains ("Vox") && headers.contains ("Your presets"));
    root.deleteRecursively();
}

TEST ("block presets: grouped by source (Guitar, Vox), each factory preset has a hint")
{
    const auto root = freshRoot();
    for (int m = 0; m < 3; ++m)
    {
        ModuleProcessor p (m == 0 ? std::unique_ptr<EffectModule> (std::make_unique<EqModule>())
                           : m == 1 ? std::unique_ptr<EffectModule> (std::make_unique<CompModule>())
                                    : std::unique_ptr<EffectModule> (std::make_unique<GateModule>()));
        BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), root);
        INFO (presets.getSpec().folder.toStdString());
        CHECK (presets.getSources()[0] == "Guitar");
        CHECK (presets.getSources().contains ("Vox"));
        CHECK (! presets.getFactoryNames ("Vox").isEmpty());
        for (const auto& name : presets.getFactoryNames())
        {
            INFO (name.toStdString());
            CHECK (presets.hintOf (name).isNotEmpty());
            CHECK (presets.hintOf (name).length() <= 32); // shown next to the name in the menu
        }
        // The menu and the arrows: all Guitar presets first, then Vox.
        const auto all = presets.getAllNames();
        CHECK (all.indexOf (presets.getFactoryNames ("Vox")[0]) > all.indexOf (presets.getFactoryNames ("Guitar").strings.getLast()));

        CHECK (presets.save ("Mine"));
        CHECK (presets.sourceOf ("Mine").isEmpty());
        CHECK (presets.getAllNames().strings.getLast() == "Mine");
    }
    root.deleteRecursively();
}

TEST ("block presets: an update to a shipped preset reaches its file; your own presets stay")
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("diesl-block-update-test");
    root.deleteRecursively();
    ModuleProcessor p (std::make_unique<CompModule>());
    auto spec = BlockPresetSpec::forModule (p.getModule());
    {
        BlockPresets presets (p.getState(), spec, root);
        CHECK (presets.save ("Mine"));
    }
    // An older version wrote the first factory preset with other values.
    const auto factoryFile = root.getChildFile ("Comp/Factory").getChildFile (juce::String (spec.factory[0].name) + BlockPresets::extension);
    const auto shipped = factoryFile.loadFileAsString();
    factoryFile.replaceWithText (shipped.replace ("comp_ratio", "comp_ratio_old"));
    const auto mine = root.getChildFile ("Comp/User/Mine" + juce::String (BlockPresets::extension)).loadFileAsString();

    BlockPresets again (p.getState(), spec, root);
    CHECK (factoryFile.loadFileAsString() == shipped);
    CHECK (root.getChildFile ("Comp/User/Mine" + juce::String (BlockPresets::extension)).loadFileAsString() == mine);
    root.deleteRecursively();
}

TEST ("block presets: a chain preset's version of a block is a preset under its name; hosts pick presets by name")
{
    const auto root = freshRoot();
    ModuleProcessor p (std::make_unique<CompModule>());
    auto& s = p.getState();
    auto spec = BlockPresetSpec::forModule (p.getModule());
    // As VoxStack passes "Pop lead": values of several blocks, only the compressor's are used.
    spec.derived.push_back ({ "Pop lead", "VoxStack presets",
                              { { CompModule::ids::threshold, -26.0f }, { CompModule::ids::ratio, 2.5f }, { "eq_low", 3.0f } }, {} });
    BlockPresets presets (s, spec, root);
    CHECK (presets.getSources().contains ("VoxStack presets"));
    CHECK (presets.isFactory ("Pop lead"));
    CHECK (! presets.save ("Pop lead")); // a chain preset's name is not free for your own
    CHECK (presets.load ("Pop lead"));
    CHECK (presets.findMatch() == "Pop lead");
    CHECK_NEAR (s.getRawParameterValue (CompModule::ids::threshold)->load(), -26.0f, 0.01f);
    CHECK (root.getChildFile ("Comp/Factory/Pop lead.blockpreset").existsAsFile() == false); // never written

    // The Diesl plugin's programs are its presets: a host picks "Kick punch" and the plugin shows it.
    ModuleProcessor host (std::make_unique<CompModule>());
    int kick = -1;
    for (int i = 0; i < host.getNumPrograms(); ++i)
        if (host.getProgramName (i) == "Kick punch")
            kick = i;
    CHECK (kick > 0);
    host.setCurrentProgram (kick);
    CHECK (host.getCurrentProgram() == kick);
    CHECK_NEAR (host.getState().getRawParameterValue (CompModule::ids::threshold)->load(), -15.0f, 0.01f);
    root.deleteRecursively();
}
