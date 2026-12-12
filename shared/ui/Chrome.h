#pragma once

#include "LookAndFeel.h"
#include "Widgets.h"

// The frame every Diesl window shares (docs/UI.md): the header's main menu (with the same Links and About in every
// plugin), the CPU / RAM / LAT readout and the footer with the hover help. AmpStack, the chain stacks and every
// module plugin use these, so the plugins look and behave the same.

namespace diesl
{

// The release, the same for every plugin of the suite (CMakeLists.txt project VERSION; a test checks they agree).
inline constexpr const char* dieslVersion = "0.2.0";

namespace chrome
{
    inline const juce::String website = "https://diesl.cz";
    inline const juce::String github = "https://github.com/dieslnikolas/diesl-audio";

    // The plugin's page on diesl.cz: "Diesl Drum Bus" -> /en/music/plugins/drum-bus/, "AmpStack" -> .../ampstack/.
    inline juce::String pluginPage (const juce::String& pluginName)
    {
        auto slug = pluginName.startsWith ("Diesl ") ? pluginName.fromFirstOccurrenceOf ("Diesl ", false, false) : pluginName;
        slug = slug.toLowerCase().replaceCharacter (' ', '-');
        return website + "/en/music/plugins/" + slug + "/";
    }

    // Menu ids the shared part uses; a plugin's own items stay below 9000.
    enum MenuId
    {
        linkPluginPage = 9001,
        linkAllPlugins,
        linkGithub,
        linkReport,
        linkChangelog,
        openLibrary,
        about,
    };

    // The Links submenu, the same in every plugin.
    inline juce::PopupMenu linksMenu (const juce::String& pluginName)
    {
        juce::PopupMenu links;
        links.addItem (linkPluginPage, pluginName + " on diesl.cz (manual and sounds)");
        links.addItem (linkAllPlugins, "All Diesl Audio plugins");
        links.addItem (linkChangelog, "What's new (changelog)");
        links.addSeparator();
        links.addItem (linkGithub, "Diesl Audio on GitHub");
        links.addItem (linkReport, "Report a problem or an idea");
        return links;
    }

    // Adds the shared tail of the main menu: Links, the library folder, About.
    inline void addCommonItems (juce::PopupMenu& menu, const juce::String& pluginName)
    {
        menu.addSubMenu ("Links", linksMenu (pluginName));
        menu.addItem (openLibrary, "Open the Diesl Audio library folder");
        menu.addSeparator();
        menu.addItem (about, "About " + pluginName + " " + dieslVersion);
    }

    // The Sound kit's item in the main menu: says how much is missing, if anything ("SOUND KIT 3/10" on the kit's status).
    inline juce::String kitMenuLabel (bool missing, const juce::String& status)
    {
        if (! missing)
            return "Sound kit: downloads and checks";
        return "Sound kit: " + status.fromLastOccurrenceOf (" ", false, false) + " downloaded, get the rest...";
    }

    // A red dot on the main menu button while the Sound kit misses something the presets need.
    inline void paintMenuBadge (juce::Graphics& g, juce::Rectangle<int> menuButton)
    {
        const auto dot = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ (float) menuButton.getRight() - 6.0f, (float) menuButton.getY() + 7.0f });
        g.setColour (palette::background);
        g.fillEllipse (dot.expanded (2.0f));
        g.setColour (palette::danger);
        g.fillEllipse (dot);
    }

    inline void showAbout (const juce::String& pluginName, const juce::String& description, juce::Component* over)
    {
        juce::String text;
        text << pluginName << " " << dieslVersion << "\n\n" << description << "\n\n"
             << "Diesl Audio - plugins for songs, made by Nikolas Diesl.\n" << website << "\n\n"
             << "Free software under the GNU AGPLv3. Source: " << github << "\n\n"
             << "Hover over any control: the line at the bottom of the window says what it does.";
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("About " + pluginName)
                                          .withMessage (text)
                                          .withButton ("OK")
                                          .withAssociatedComponent (over),
                                      nullptr);
    }

    // Handles a result of the shared items; false when the id is the plugin's own.
    inline bool handleCommon (int result, const juce::String& pluginName, const juce::String& description, juce::Component* over,
                              const juce::File& library)
    {
        switch (result)
        {
            case linkPluginPage: juce::URL (pluginPage (pluginName)).launchInDefaultBrowser(); return true;
            case linkAllPlugins: juce::URL (website + "/en/music/plugins/").launchInDefaultBrowser(); return true;
            case linkGithub: juce::URL (github).launchInDefaultBrowser(); return true;
            case linkReport: juce::URL (github + "/issues/new").launchInDefaultBrowser(); return true;
            case linkChangelog: juce::URL (github + "/blob/main/CHANGELOG.md").launchInDefaultBrowser(); return true;
            case openLibrary:
                library.createDirectory();
                library.startAsProcess();
                return true;
            case about: showAbout (pluginName, description, over); return true;
            default: return false;
        }
    }
} // namespace chrome

// CPU, RAM and latency as three short lines, right-aligned, in the header next to IN / OUT.
class UsageReadout : public juce::Component, public juce::SettableTooltipClient
{
public:
    void set (double cpuLoad, size_t ramBytes, double latencyMs, bool lowLatency)
    {
        const auto cpu = "CPU " + juce::String (juce::roundToInt (cpuLoad * 100.0)) + " %";
        const auto ram = "RAM " + juce::String (juce::jmax (1, (int) (ramBytes / (1024 * 1024)))) + " MB";
        const auto lat = juce::String (lowLatency ? "LOW LAT " : "LAT ") + juce::String (latencyMs, 1) + " ms";
        if (cpu != lines[0] || ram != lines[1] || lat != lines[2])
        {
            lines[0] = cpu;
            lines[1] = ram;
            lines[2] = lat;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (0, 6);
        const int line = r.getHeight() / 3;
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.0f, true));
        for (const auto& text : lines)
            g.drawText (text, r.removeFromTop (line), juce::Justification::centredRight);
    }

    static constexpr int width = 84;

private:
    juce::String lines[3];
};

// The window's footer: the help for whatever is under the mouse (the control's tooltip, at once and in full), and on
// the right the plugin, its version, the sample rate and the website.
class FooterBar : public juce::Component, private juce::Timer
{
public:
    static constexpr int height = 26;

    FooterBar (juce::Component& windowToWatch, const juce::String& pluginName) : window (windowToWatch), name (pluginName)
    {
        startTimerHz (12);
    }

    void setSampleRate (double rate) { sampleRate = rate; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        g.setColour (palette::panel);
        g.fillRect (r);
        g.setColour (palette::outline);
        g.drawHorizontalLine (0, 0.0f, (float) getWidth());
        r = r.reduced (16, 0);
        auto right = r.removeFromRight (rightWidth());
        g.setFont (DieslLookAndFeel::font (11.5f));
        g.setColour (palette::textDim);
        g.drawText (rightText(), right, juce::Justification::centredRight);
        g.setColour (help.isEmpty() ? palette::textDim.withAlpha (0.6f) : palette::text);
        g.drawFittedText (help.isEmpty() ? juce::String ("Hover over a control to see what it does.") : help, r.withTrimmedRight (16),
                          juce::Justification::centredLeft, 1, 0.9f);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.x > getWidth() - 16 - rightWidth())
            juce::URL (chrome::pluginPage (name)).launchInDefaultBrowser();
    }

    juce::String getHelp() const { return help; }

private:
    juce::String rightText() const
    {
        juce::String t;
        if (sampleRate > 0.0)
            t << juce::String (sampleRate / 1000.0, sampleRate == std::round (sampleRate / 1000.0) * 1000.0 ? 0 : 1) << " kHz   ";
        t << name << " " << dieslVersion << "   diesl.cz";
        return t;
    }
    int rightWidth() const { return 300; }

    void timerCallback() override
    {
        juce::String text;
        auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
        if (under != nullptr && (under == &window || window.isParentOf (under)))
            for (auto* c = under; c != nullptr && c != &window; c = c->getParentComponent())
                if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
                    if (text = client->getTooltip(); text.isNotEmpty())
                        break;
        text = text.replaceCharacters ("\n", " ");
        if (text != help)
        {
            help = text;
            repaint();
        }
    }

    juce::Component& window;
    juce::String name, help;
    double sampleRate = 0.0;
};

} // namespace diesl
