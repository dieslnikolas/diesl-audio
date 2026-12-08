#include "TestFramework.h"

#include "PluginEditor.h"
#include "SoundKit.h"
#include "Storage.h"
#include "Tone3000.h"
#include "PluginEditor.h"
#include "ui/Tone3000Panel.h"
#include "shared/core/LibraryFolder.h"

#include <atomic>
#include <map>

using namespace ampstack;

namespace
{
// A tone as GET /tones/{id} returns it (field names from the API reference).
const char* toneJson = R"json({
  "id": 34593, "user_id": 7, "title": "Marshall 2203 (no cab)", "description": "JCM800 head, DI'd.",
  "user": { "id": 7, "username": "capturer", "display_name": "The Capturer", "is_verified": true, "avatar_url": null, "url": "u" },
  "gear": "amp", "format": "nam", "license": "t3k", "sizes": ["standard", "lite"],
  "images": ["https://example.invalid/a.png"], "makes": [{ "id": 1, "name": "Marshall JCM800" }], "tags": [{ "id": 2, "name": "crunch" }],
  "models_count": 3, "downloads_count": 1200, "favorites_count": 88, "is_favorite": true,
  "url": "https://www.tone3000.com/tones/marshall-2203-no-cab-34593"
})json";

// A tiny HTTP server on 127.0.0.1 for the download tests: each path answers as set up, and it counts the requests.
class TestServer : public juce::Thread
{
public:
    struct Route
    {
        juce::MemoryBlock body;
        juce::int64 claimedLength = -1; // > body size: the connection drops early
        int failFirst = 0;              // answer 503 this many times first
        int status = 200;
        std::atomic<int> hits { 0 }, heads { 0 }; // heads: the one-byte size requests
    };

    TestServer() : juce::Thread ("t3k test server")
    {
        listener.createListener (0, "127.0.0.1");
    }
    ~TestServer() override
    {
        signalThreadShouldExit();
        listener.close();
        stopThread (3000);
    }
    // Start once the routes are set up (the server thread only reads them).
    void start() { startThread(); }
    juce::String url (const juce::String& path) const { return "http://127.0.0.1:" + juce::String (listener.getBoundPort()) + path; }
    Route& route (const juce::String& path) { return *routes.emplace (path.toStdString(), std::make_unique<Route>()).first->second; }

    void run() override
    {
        while (! threadShouldExit())
        {
            std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());
            if (client == nullptr)
                continue;
            juce::String request;
            char c;
            while (! request.endsWith ("\r\n\r\n") && client->waitUntilReady (true, 2000) == 1 && client->read (&c, 1, true) == 1)
                request += c;
            const auto path = request.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
            const auto it = routes.find (path.toStdString());
            auto send = [&] (const juce::String& head, const void* data, size_t size) {
                client->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
                if (size > 0)
                    client->write (data, (int) size);
            };
            if (it == routes.end())
            {
                send ("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", nullptr, 0);
                continue;
            }
            auto& r = *it->second;
            if (request.containsIgnoreCase ("\r\nRange: bytes=0-0"))
            {
                ++r.heads;
                send ("HTTP/1.1 206 Partial Content\r\nContent-Length: 1\r\nContent-Range: bytes 0-0/" + juce::String ((juce::int64) r.body.getSize())
                          + "\r\nConnection: close\r\n\r\n",
                      r.body.getData(), 1);
                continue;
            }
            if (r.hits++ < r.failFirst || r.status != 200)
            {
                const auto code = r.status != 200 ? r.status : 503;
                send ("HTTP/1.1 " + juce::String (code) + " Nope\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", nullptr, 0);
                continue;
            }
            const auto length = r.claimedLength > 0 ? r.claimedLength : (juce::int64) r.body.getSize();
            send ("HTTP/1.1 200 OK\r\nContent-Length: " + juce::String (length) + "\r\nConnection: close\r\n\r\n", r.body.getData(), r.body.getSize());
        }
    }

private:
    juce::StreamingSocket listener;
    std::map<std::string, std::unique_ptr<Route>> routes;
};

juce::MemoryBlock namBody (int weights = 2000)
{
    juce::String json = "{\"version\": \"0.5.4\", \"architecture\": \"WaveNet\", \"config\": {}, \"weights\": [";
    for (int i = 0; i < weights; ++i)
        json << (i > 0 ? ", " : "") << "0.0123";
    json << "]}";
    return { json.toRawUTF8(), json.getNumBytesAsUTF8() };
}
} // namespace

TEST ("tone3000: API answers are read into tones, pages, models and a sign-in code")
{
    const auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    CHECK (tone.id == 34593);
    CHECK (tone.title == "Marshall 2203 (no cab)");
    CHECK (tone.creator == "The Capturer");
    CHECK (tone.gear == "amp" && tone.format == "nam" && tone.licence == "t3k");
    CHECK (tone.makes == juce::StringArray { "Marshall JCM800" });
    CHECK (tone.tags == juce::StringArray { "crunch" });
    CHECK (tone.sizes.size() == 2 && tone.images.size() == 1);
    CHECK (tone.models == 3 && tone.downloads == 1200 && tone.favourites == 88 && tone.favourite);

    const auto page = t3k::parsePage (juce::JSON::parse (juce::String ("{\"data\": [") + toneJson
                                                         + ", {\"id\": 0}], \"page\": 2, \"page_size\": 25, \"total\": 51, \"total_pages\": 3}"));
    CHECK (page.tones.size() == 1); // an entry without an id is dropped
    CHECK (page.page == 2 && page.totalPages == 3 && page.total == 51);
    // trending answers { data } without paging
    const auto trending = t3k::parsePage (juce::JSON::parse (juce::String ("{\"data\": [") + toneJson + "]}"));
    CHECK (trending.page == 1 && trending.totalPages == 1 && trending.total == 1);

    const auto models = t3k::parseModels (juce::JSON::parse (R"json({"data": [
        { "id": 1, "name": "Crunch 5", "model_url": "https://www.tone3000.com/api/v1/models/1/download", "size": "standard" },
        { "id": 2, "name": "No url" }], "page": 1, "total_pages": 1 })json"));
    CHECK (models.size() == 1);
    CHECK (models[0].name == "Crunch 5" && models[0].size == "standard");

    const auto code = t3k::parseDeviceCode (juce::JSON::parse (R"json({ "device_code": "dc", "user_code": "ABCD-EFGH",
        "verification_uri": "https://www.tone3000.com/activate", "verification_uri_complete": "https://www.tone3000.com/activate?code=ABCD-EFGH",
        "expires_in": 600, "interval": 5 })json"));
    CHECK (code.userCode == "ABCD-EFGH" && code.interval == 5 && code.expiresIn == 600);
    CHECK (code.verificationUriComplete.endsWith ("ABCD-EFGH"));

    using Poll = t3k::Client::Poll;
    CHECK (t3k::Client::pollResult ("authorization_pending") == Poll::pending);
    CHECK (t3k::Client::pollResult ("slow_down") == Poll::slowDown);
    CHECK (t3k::Client::pollResult ("access_denied") == Poll::denied);
    CHECK (t3k::Client::pollResult ("expired_token") == Poll::expired);
    CHECK (t3k::Client::pollResult ("invalid_client") == Poll::failed);
}

TEST ("tone3000: every Sound kit capture has a tone id, downloads land in the right library folder")
{
    for (const auto& item : soundKit())
        if (juce::String (item.url).contains ("tone3000.com"))
        {
            INFO (item.id);
            CHECK (t3k::toneIdFromUrl (item.url) > 0);
        }
    CHECK (t3k::toneIdFromUrl ("https://www.tone3000.com/tones/marshall-2203-no-cab-34593") == 34593);
    CHECK (t3k::toneIdFromUrl ("https://www.tone3000.com/tones/acoustic-guitar-26817/?x=1") == 26817);
    CHECK (t3k::toneIdFromUrl ("https://www.openair.hosted.york.ac.uk/?page_id=1") == 0);

    auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    CHECK (kindFor (tone) == Library::Kind::amp);
    CHECK (t3k::folderFor (tone) == Library::standardFolder (Library::Kind::amp).getChildFile ("Marshall 2203 (no cab) (34593)"));
    auto twin = tone; // another tone of the same title gets its own folder (and manifest)
    twin.id = 40000;
    CHECK (t3k::folderFor (twin) != t3k::folderFor (tone));
    tone.gear = "pedal";
    CHECK (kindFor (tone) == Library::Kind::pedal);
    tone.gear = "cab";
    tone.format = "ir";
    CHECK (kindFor (tone) == Library::Kind::cab);
    CHECK (t3k::folderFor (tone).getParentDirectory() == Library::standardFolder (Library::Kind::cab));
    tone.gear = "space";
    CHECK (t3k::folderFor (tone).getParentDirectory() == Library::dataDirectory().getChildFile ("Spaces"));
    tone.format = "aida-x";
    CHECK (! t3k::isPlayable (tone));

    CHECK (t3k::safeName ("AC/DC: \"Back\" in <Black>?") == "AC-DC Back in Black");
    CHECK (t3k::safeName ("   ") == "Untitled");
    CHECK (t3k::safeName (juce::String::repeatedString ("x", 200)).length() == 80);

    // Model files: the extension from the address, else by format; two models of one name stay apart.
    const juce::File dir ("/tmp/t3k");
    tone.format = "nam";
    t3k::Model m;
    m.name = "Crunch 5";
    m.url = "https://www.tone3000.com/api/v1/models/1/download";
    CHECK (t3k::fileFor (dir, tone, m).getFileName() == "Crunch 5.nam");
    m.url = "https://cdn.example.invalid/x/abc.wav?sig=1";
    CHECK (t3k::fileFor (dir, tone, m).getFileName() == "Crunch 5.wav");
    m.url = "https://www.tone3000.com/api/v1/models/1/download";
    CHECK (t3k::fileFor (dir, tone, m, { "Crunch 5.nam" }).getFileName() == "Crunch 5 (2).nam");
    tone.format = "ir";
    CHECK (t3k::fileFor (dir, tone, m).getFileName() == "Crunch 5.wav");

    CHECK (t3k::isTone3000Url ("https://www.tone3000.com/api/v1/models/1/download") && t3k::isTone3000Url ("https://tone3000.com/x"));
    CHECK (t3k::isTone3000Url ("https://cdn.tone3000.com:443/x") && ! t3k::isTone3000Url ("http://www.tone3000.com/x"));
    CHECK (! t3k::isTone3000Url ("https://cdn.example.invalid/x/abc.wav"));
    CHECK (! t3k::isTone3000Url ("https://evil-tone3000.com/x") && ! t3k::isTone3000Url ("https://tone3000.com.evil.net/x"));
    CHECK (! t3k::isTone3000Url ("https://www.tone3000.com@evil.net/x"));
}

TEST ("tone3000: the manifest keeps creator and licence next to the files")
{
    const auto folder = juce::File::createTempFile ("t3k-manifest");
    folder.createDirectory();
    const auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    t3k::writeManifest (folder, tone, { folder.getChildFile ("Crunch 5.nam") });
    const auto back = t3k::readManifest (folder);
    CHECK (back.id == tone.id);
    CHECK (back.title == tone.title && back.creator == "The Capturer" && back.licence == "t3k");
    CHECK (back.url == tone.url);
    const auto json = juce::JSON::parse (folder.getChildFile (t3k::manifestName));
    CHECK (json["files"].size() == 1);
    CHECK (t3k::readManifest (folder.getParentDirectory()).id == 0);
    folder.deleteRecursively();
}

TEST ("tone3000: no key or sign-in means no network call")
{
    t3k::Settings lib (juce::File::createTempFile ("t3k-settings"));
    t3k::Client client (lib);
    CHECK (! client.isSignedIn());
    t3k::DeviceCode code;
    const auto noKey = AMPSTACK_T3K_CLIENT_ID[0] == 0;
    if (noKey)
        CHECK (client.startSignIn (code).failed());
    t3k::Page page;
    CHECK (client.list (t3k::Source::favourites, {}, {}, 1, page).failed());

    client.setClientId ("pk_test");
    CHECK (client.getClientId() == "pk_test");
    lib.setText ("t3k_refresh", "r");
    CHECK (client.isSignedIn());
    client.setClientId ("pk_other"); // a new key drops the old sign-in
    CHECK (! client.isSignedIn());
    lib.setText ("t3k_access", "a");
    client.signOut();
    CHECK (! client.isSignedIn());
}

TEST ("tone3000: a stopped or failed download still writes the manifest for the files in the folder")
{
    t3k::Settings lib (juce::File::createTempFile ("t3k-settings"));
    t3k::Client client (lib);
    const auto folder = juce::File::createTempFile ("t3k-partial");
    folder.createDirectory();
    folder.getChildFile ("Old.nam").replaceWithText ("{}");
    const auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    const t3k::Model m { 1, "Crunch 5", "http://127.0.0.1:1/crunch.nam", {} }; // nothing listens there
    juce::Array<juce::File> written;
    client.retryDelayMs = 1;
    CHECK (client.download (tone, { m }, folder, [] (int, int) { return false; }, written).getErrorMessage() == "stopped");
    CHECK (t3k::readManifest (folder).licence == "t3k");
    folder.getChildFile (t3k::manifestName).deleteFile();
    CHECK (client.download (tone, { m }, folder, nullptr, written).failed());
    CHECK (t3k::readManifest (folder).creator == "The Capturer");
    CHECK (juce::JSON::parse (folder.getChildFile (t3k::manifestName))["files"].size() == 1);
    folder.deleteRecursively();
}

TEST ("tone3000: gear and licence read as words, Try picks the standard model")
{
    CHECK (t3k::gearLabel ("amp") == "Amp" && t3k::gearLabel ("full-rig") == "Full rig" && t3k::gearLabel ("pedal") == "Pedal");
    CHECK (t3k::gearLabel ("ir") == "Cabinet IR" && t3k::gearLabel ("cab") == "Cabinet IR" && t3k::gearLabel ("outboard") == "Outboard");
    CHECK (t3k::gearLabel ("some-new_gear") == "Some new gear" && t3k::gearLabel ({}).isEmpty());

    CHECK (t3k::licenceLabel ("t3k").contains ("do not pass the files on"));
    CHECK (t3k::licenceLabel ("T3K ") == t3k::licenceLabel ("t3k"));
    CHECK (t3k::licenceLabel ("cc0").startsWith ("CC0"));
    CHECK (t3k::licenceLabel ("cc-by").startsWith ("CC BY:") && t3k::licenceLabel ("cc-by").contains ("credit the creator"));
    CHECK (t3k::licenceLabel ("cc-by-nc-sa").startsWith ("CC BY-NC-SA") && t3k::licenceLabel ("cc-by-nc-sa").contains ("no commercial use"));
    CHECK (t3k::licenceLabel ("mit") == "MIT");
    CHECK (t3k::licenceLabel ({}) == "licence not given");

    juce::Array<t3k::Model> models;
    CHECK (t3k::pickModel (models) == -1);
    models.add ({ 1, "Lite", "https://www.tone3000.com/m/1", "lite" });
    CHECK (t3k::pickModel (models) == 0);
    models.add ({ 2, "Full", "https://www.tone3000.com/m/2", "Standard" });
    CHECK (t3k::pickModel (models) == 1);
}

TEST ("tone3000: the Sound kit's Download on a TONE3000 row asks for the sign-in first; the window still opens on a kit tone")
{
    AmpStackProcessor p;
    diesl::SoundKitPanel kit (kitItemsWithChecks(), kitOptions (p));
    // The JCM800 row: its Download button (the kit's rows come in order, each with one "Download" button).
    int jcm800 = 0;
    while (juce::String (soundKit()[(size_t) jcm800].id) != "jcm800")
        ++jcm800;
    const auto& item = soundKit()[(size_t) jcm800];
    const int toneId = t3k::toneIdFromUrl (item.url);
    CHECK (toneId == 1071);
    CHECK (juce::String (item.folder) == "Amps/Guitar/Marshall JCM800 2203");
    // The rows' buttons sit in the scrolled list inside the panel.
    auto press = [&] {
        int row = 0;
        std::function<void (juce::Component&)> visit = [&] (juce::Component& c) {
            for (auto* child : c.getChildren())
            {
                if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText().startsWith ("Download") && row++ == jcm800)
                    b->onClick();
                visit (*child);
            }
        };
        visit (kit);
    };
    // AmpStack: its TONE3000 window is the way to sign in, no download starts.
    int asked = 0;
    kit.onSignInNeeded = [&] { ++asked; };
    press();
    CHECK (asked == 1);
    CHECK (! kit.isDownloading());
    CHECK (kit.getStatus().contains ("sign-in"));
    // Without one (BassStack, the Diesl plugins), the panel shows its own connect steps.
    kit.onSignInNeeded = nullptr;
    press();
    CHECK (kit.isConnectShown());
    CHECK (! kit.isDownloading());
    const auto folder = Library::dataDirectory().getChildFile (item.folder);
    const int opened = toneId;

    // Not signed in: the window says how to get there and makes no network call.
    Tone3000Panel panel (p);
    CHECK (! panel.getClient().isSignedIn());
    panel.openTone (opened, folder);
    CHECK (panel.isOpen());
    CHECK (panel.getSelected().id == toneId);
    CHECK (panel.getStatus().containsIgnoreCase ("sign in"));
    CHECK (panel.targetFolder() == folder);
    // Another tone keeps its own library folder.
    auto twin = t3k::parseTone (juce::JSON::parse (toneJson));
    twin.id = 40000;
    panel.showTone (twin, {});
    CHECK (panel.targetFolder() == t3k::folderFor (twin));
    panel.showPage (t3k::parsePage (juce::JSON::parse (juce::String ("{\"data\": [") + toneJson + "]}")));
    CHECK (panel.getNumTones() == 1);
}

TEST ("tone3000: the window in the editor (screenshot)")
{
    AmpStackProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<AmpStackEditor*> (editor.get());
    CHECK (e != nullptr);
    if (e == nullptr)
        return;
    e->setKitOpen (false);
    auto& window = e->getTone3000();

    // A page of tones as the API gives it, then a signed-in look; nothing here reaches the network.
    auto second = juce::JSON::parse (toneJson).clone();
    second.getDynamicObject()->setProperty ("id", 6086);
    second.getDynamicObject()->setProperty ("title", "EVH 5150 III head only pack");
    second.getDynamicObject()->setProperty ("downloads_count", 15400);
    auto third = juce::JSON::parse (toneJson).clone();
    third.getDynamicObject()->setProperty ("id", 45022);
    third.getDynamicObject()->setProperty ("title", "Celestion Greenback 1960TV 4x12");
    third.getDynamicObject()->setProperty ("gear", "ir");
    third.getDynamicObject()->setProperty ("format", "ir");
    third.getDynamicObject()->setProperty ("license", "cc-by");
    auto fourth = juce::JSON::parse (toneJson).clone();
    fourth.getDynamicObject()->setProperty ("id", 777);
    fourth.getDynamicObject()->setProperty ("title", "Klon clone (AIDA-X)");
    fourth.getDynamicObject()->setProperty ("gear", "pedal");
    fourth.getDynamicObject()->setProperty ("format", "aida-x");
    juce::Array<juce::var> tones { juce::JSON::parse (toneJson), second, third, fourth };
    auto* pageJson = new juce::DynamicObject();
    pageJson->setProperty ("data", tones);
    pageJson->setProperty ("total", 4);
    // The second tone is downloaded already: its row gets the "in library" mark.
    const auto downloaded = t3k::folderFor (t3k::parseTone (second));
    CHECK (downloaded.createDirectory().wasOk());
    downloaded.getChildFile ("Head.nam").replaceWithText ("{\"weights\": []}");
    t3k::writeManifest (downloaded, t3k::parseTone (second), { downloaded.getChildFile ("Head.nam") });
    window.showPage (t3k::parsePage (juce::var (pageJson)));
    CHECK (! window.isInLibrary (0));
    CHECK (window.isInLibrary (1));
    auto& client = window.getClient();
    client.setClientId ("pk_test");
    t3k::Settings::shared().setText ("t3k_refresh", "r");
    t3k::Settings::shared().setText ("t3k_user", "Nikolas");
    window.setOpen (true);
    const auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    juce::Array<t3k::Model> models;
    models.add ({ 1, "Crunch 5", "https://www.tone3000.com/m/1", "standard" });
    models.add ({ 2, "Crunch 5 lite", "https://www.tone3000.com/m/2", "lite" });
    models.add ({ 3, "Lead 8", "https://www.tone3000.com/m/3", "standard" });
    window.showTone (tone, models);
    CHECK (window.getNumTones() == 4);
    CHECK (window.targetFolder() == t3k::folderFor (tone));

    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        const auto file = juce::File (shotDir).getChildFile ("ampstack-TONE3000.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
    }
    // Sign out: the button shows while signed in, and clears the session and the list.
    juce::TextButton* signOut = nullptr;
    for (auto* child : window.getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText() == "Sign out")
            signOut = b;
    CHECK (signOut != nullptr && signOut->isVisible());
    if (signOut != nullptr)
        signOut->onClick();
    CHECK (! client.isSignedIn());
    CHECK (window.getNumTones() == 0);
    CHECK (window.getStatus() == "Signed out.");
    window.setOpen (false);
    client.signOut();
    client.setClientId ({});
    downloaded.deleteRecursively();
}

TEST ("tone3000: the Storage tab sizes the downloads, keeps the loaded one and names what Remove unused deletes")
{
    AmpStackProcessor p;
    p.prepareToPlay (48000.0, 512);
    // Own roots under the test library: the default ones may be links to the real downloads.
    const auto base = diesl::libraryFolder().getChildFile ("StorageWindow");
    base.deleteRecursively();
    const auto amps = base.getChildFile ("Amps");
    auto pack = [&amps] (const juce::String& name, int id, int bytes) {
        const auto folder = amps.getChildFile (name + " (" + juce::String (id) + ")");
        folder.createDirectory();
        const auto file = folder.getChildFile ("Crunch.nam");
        if (bytes > 0)
        {
            juce::MemoryBlock data ((size_t) bytes, true);
            file.replaceWithData (data.getData(), data.getSize());
        }
        else
            juce::File (NAM_EXAMPLE_MODELS).getChildFile ("wavenet_a1_standard.nam").copyFileTo (file);
        t3k::Tone tone;
        tone.id = id;
        tone.title = name;
        tone.creator = "The Capturer";
        t3k::writeManifest (folder, tone, { file });
        return folder;
    };
    const auto loaded = pack ("Loaded amp", 1, 0);
    const auto big = pack ("Unused big", 2, 3000000);
    const auto small = pack ("Unused small", 3, 2000);

    // Only the processor's loaded file keeps "Loaded amp": no preset or favourite names it.
    p.loadModel (loaded.getChildFile ("Crunch.nam"));
    CHECK (p.waitForModel (10000));

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* e = dynamic_cast<AmpStackEditor*> (editor.get());
    CHECK (e != nullptr);
    if (e == nullptr)
        return;
    e->setKitOpen (false);
    auto& window = e->getTone3000();
    window.storageRoots = { amps };
    window.setOpen (true);
    window.showStorageTab();
    CHECK (window.isStorageShown());
    for (int i = 0; i < 200 && window.getPacks().size() != 3; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    const auto packs = window.getPacks();
    CHECK (packs.size() == 3);
    CHECK (packs.size() == 3 && packs[0].folder == big); // largest first
    auto inUse = [&packs] (const juce::File& f) {
        for (const auto& pk : packs)
            if (pk.folder == f)
                return pk.inUse;
        return false;
    };
    CHECK (inUse (loaded) && ! inUse (big) && ! inUse (small));

    // The question names every pack it deletes and leaves the loaded one out.
    const auto question = window.removeUnusedQuestion();
    CHECK (question.contains ("2 downloads"));
    CHECK (question.contains ("Unused big (Amps, 2.9 MB)") && question.contains ("Unused small (Amps, 2 KB)"));
    CHECK (! question.contains ("Loaded amp"));

    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        const auto file = juce::File (shotDir).getChildFile ("ampstack-TONE3000-storage.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f), stream);
    }

    CHECK (window.removeUnused() >= 3002000);
    CHECK (! big.exists() && ! small.exists());
    CHECK (loaded.getChildFile ("Crunch.nam").existsAsFile());
    CHECK (window.getPacks().size() == 1);
    CHECK (window.removeUnusedQuestion().isEmpty());
    CHECK (window.getStatus().contains ("Removed 2 downloads"));

    window.setOpen (false);
    editor.reset();
    p.clearNam (AmpStackProcessor::ampSlot);
    base.deleteRecursively();
}

TEST ("tone3000: a download is checked before it counts: cut-off files are retried, then reported, never kept")
{
    // Whole and broken files as the check sees them.
    const auto dir = juce::File::createTempFile ("t3k-complete");
    dir.createDirectory();
    const auto body = namBody (50);
    auto nam = dir.getChildFile ("a.nam");
    nam.replaceWithData (body.getData(), body.getSize());
    CHECK (t3k::looksComplete (nam));
    CHECK (t3k::looksComplete (nam, (juce::int64) body.getSize()));
    CHECK (! t3k::looksComplete (nam, (juce::int64) body.getSize() + 10));
    nam.replaceWithData (body.getData(), body.getSize() / 2); // cut off mid-way: no longer valid JSON
    CHECK (! t3k::looksComplete (nam));
    const auto part = dir.getChildFile (".a.nam.part");
    part.replaceWithData (body.getData(), body.getSize());
    CHECK (t3k::looksComplete (part, -1, ".nam"));
    juce::MemoryOutputStream wav;
    wav.write ("RIFF", 4);
    wav.writeInt (1000); // claims 1008 bytes
    wav.write ("WAVEfmt ", 8);
    auto ir = dir.getChildFile ("b.wav");
    ir.replaceWithData (wav.getData(), wav.getDataSize());
    CHECK (! t3k::looksComplete (ir));
    wav.writeRepeatedByte (0, 1000);
    ir.replaceWithData (wav.getData(), wav.getDataSize());
    CHECK (t3k::looksComplete (ir));
    CHECK (t3k::isTransient (0) && t3k::isTransient (429) && t3k::isTransient (503) && ! t3k::isTransient (404) && ! t3k::isTransient (401));

    // Four models against a local server: one fine, one that drops every time, one busy once, one missing.
    TestServer server;
    auto& ok = server.route ("/ok.nam");
    ok.body = namBody();
    auto& cut = server.route ("/cut.nam");
    cut.body = namBody();
    cut.body.setSize (cut.body.getSize() / 3);
    cut.claimedLength = (juce::int64) namBody().getSize();
    auto& busy = server.route ("/busy.nam");
    busy.body = namBody();
    busy.failFirst = 1;
    auto& gone = server.route ("/gone.nam");
    gone.status = 404;
    server.start();
    t3k::Settings lib (juce::File::createTempFile ("t3k-settings"));
    t3k::Client client (lib);
    client.retryDelayMs = 1;
    auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    tone.models = 4;
    juce::Array<t3k::Model> models;
    models.add ({ 11, "Clean", server.url ("/ok.nam"), "standard" });
    models.add ({ 12, "Cut", server.url ("/cut.nam"), "standard" });
    models.add ({ 13, "Busy", server.url ("/busy.nam"), "standard" });
    models.add ({ 14, "Gone", server.url ("/gone.nam"), "standard" });
    const auto folder = dir.getChildFile ("Tone (34593)");
    juce::Array<juce::File> written;
    const auto r = client.download (tone, models, folder, nullptr, written);
    INFO (r.getErrorMessage());
    CHECK (r.failed() && r.getErrorMessage().contains ("2 of 4") && r.getErrorMessage().contains ("Cut") && r.getErrorMessage().contains ("Gone"));
    CHECK (written.size() == 2);
    CHECK (t3k::looksComplete (folder.getChildFile ("Clean.nam")) && t3k::looksComplete (folder.getChildFile ("Busy.nam")));
    CHECK (! folder.getChildFile ("Cut.nam").exists() && ! folder.getChildFile ("Gone.nam").exists());
    INFO ("hits: cut " << cut.hits.load() << ", busy " << busy.hits.load() << ", ok " << ok.hits.load());
    CHECK (cut.hits == 3 && busy.hits == 2); // a dropped file gets three tries, a busy server a second one
    CHECK (folder.findChildFiles (juce::File::findFiles, false, "*.part").isEmpty());
    // The manifest knows two of the four models are in: the window shows "2 of 4 in", not "in library".
    auto st = t3k::readStored (folder);
    CHECK (st.models.size() == 2 && st.models.contains (11) && st.models.contains (13) && st.total == 4 && ! st.isComplete());

    // Again, once the server is fine: what is there is not fetched again, the rest arrives and it is complete.
    cut.claimedLength = -1;
    cut.body = namBody();
    gone.body = namBody();
    gone.status = 200;
    written.clear();
    folder.getChildFile (".Cut.nam.part").replaceWithText ("left by a run that crashed");
    int calls = 0;
    CHECK (client.download (tone, models, folder, [&] (int, int) { ++calls; return true; }, written).wasOk());
    CHECK (ok.hits == 1 && busy.hits == 2);
    CHECK (written.size() == 4 && calls > 0);
    CHECK (! folder.getChildFile (".Cut.nam.part").exists());
    CHECK (t3k::readStored (folder).isComplete());

    // The sizes come from a one-byte request, without downloading the file.
    juce::Array<t3k::Model> sized { models[0], models[1] };
    client.sizes (sized);
    CHECK (sized[0].bytes == (juce::int64) namBody().getSize() && ok.heads == 1 && ok.hits == 1);
    dir.deleteRecursively();
}

TEST ("tone3000: downloads are found by their manifest, also in a Sound kit folder two levels down")
{
    const auto root = juce::File::createTempFile ("t3k-roots");
    const auto amps = root.getChildFile ("Amps");
    const auto kitFolder = amps.getChildFile ("Bass").getChildFile ("Ampeg SVT-CL");
    kitFolder.createDirectory();
    kitFolder.getChildFile ("svt.nam").replaceWithText ("{\"weights\": []}");
    auto tone = t3k::parseTone (juce::JSON::parse (toneJson));
    t3k::writeManifest (kitFolder, tone, { kitFolder.getChildFile ("svt.nam") }, { 1 }, 3);
    const auto old = amps.getChildFile ("Old (5)"); // a manifest from before the model ids: complete
    old.createDirectory();
    old.getChildFile ("x.nam").replaceWithText ("{}");
    tone.id = 5;
    t3k::writeManifest (old, tone, { old.getChildFile ("x.nam") });
    const auto found = t3k::findStored ({ amps });
    CHECK (found.size() == 2);
    CHECK (found.at (34593).folder == kitFolder && found.at (34593).models.size() == 1 && ! found.at (34593).isComplete());
    CHECK (found.at (5).isComplete() && found.at (5).files == 1 && found.at (5).bytes > 0);

    // The window: the kit folder's tone shows as partly in, and a Download goes into that folder, not a new one.
    AmpStackProcessor p;
    Tone3000Panel panel (p);
    panel.storageRoots = { amps };
    panel.showPage (t3k::parsePage (juce::JSON::parse (juce::String ("{\"data\": [") + toneJson + "]}")));
    CHECK (! panel.isInLibrary (0));
    panel.showTone (t3k::parseTone (juce::JSON::parse (toneJson)), {});
    CHECK (panel.targetFolder() == kitFolder);
    t3k::writeManifest (kitFolder, t3k::parseTone (juce::JSON::parse (toneJson)), { kitFolder.getChildFile ("svt.nam") }, { 1, 2, 3 }, 3);
    panel.refreshStored();
    CHECK (panel.isInLibrary (0));
    root.deleteRecursively();
}

TEST ("tone3000: the connect guide shows without a key, and sign-in problems read as what to do")
{
    AmpStackProcessor p;
    Tone3000Panel panel (p);
    auto& client = panel.getClient();
    client.signOut();
    client.setClientId ({});
    const bool builtIn = client.getClientId().isNotEmpty();
    if (! builtIn)
    {
        CHECK (panel.isGuideShown());
        CHECK (panel.getConnectionText() == "No key yet");
    }
    client.setClientId ("pk_test");
    panel.showGuide (false);
    CHECK (! panel.isGuideShown());
    CHECK (panel.getConnectionText() == "Not signed in");
    panel.showGuide (true);
    CHECK (panel.isGuideShown());
    t3k::Settings::shared().setText ("t3k_refresh", "r");
    t3k::Settings::shared().setText ("t3k_user", "Nikolas");
    CHECK (panel.getConnectionText() == "Signed in as Nikolas");
    CHECK (Tone3000Panel::signInProblem ("invalid_client").contains ("Publishable key"));
    CHECK (Tone3000Panel::signInProblem ("no connection to tone3000.com").contains ("internet connection"));
    CHECK (Tone3000Panel::signInProblem ("expired").contains ("Sign in"));
    CHECK (Tone3000Panel::signInProblem ("declined").contains ("declined"));

    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        client.signOut();
        panel.setSize (1200, 760);
        panel.showGuide (true);
        panel.setVisible (true);
        const auto file = juce::File (shotDir).getChildFile ("ampstack-TONE3000-connect.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.0f), stream);
    }
    client.signOut();
    client.setClientId ({});
}

TEST ("tone3000: Download all in the Sound kit lists only the items that are missing or incomplete")
{
    AmpStackProcessor p;
    diesl::SoundKitPanel kit (kitItemsWithChecks(), kitOptions (p));
    const auto before = kit.itemsToDownload();
    CHECK (before.size() == (int) soundKit().size()); // nothing is there in the tests' library: every row, the spaces too
    // One item with its files from the browser (no manifest): done. Another downloaded in part: still listed.
    const KitItem* deluxe = nullptr;
    const KitItem* plexi = nullptr;
    for (const auto& item : kit.getItems()) // the panel's own rows (with AmpStack's checks)
        if (juce::String (item.id) == "deluxe") deluxe = &item;
        else if (juce::String (item.id) == "plexi") plexi = &item;
    const auto deluxeDir = Library::dataDirectory().getChildFile (deluxe->folder);
    const auto plexiDir = Library::dataDirectory().getChildFile (plexi->folder);
    deluxeDir.createDirectory();
    plexiDir.createDirectory();
    deluxeDir.getChildFile ("deluxe.nam").replaceWithText ("{}");
    plexiDir.getChildFile ("plexi.nam").replaceWithText ("{}");
    t3k::Tone tone;
    tone.id = t3k::toneIdFromUrl (plexi->url);
    t3k::writeManifest (plexiDir, tone, { plexiDir.getChildFile ("plexi.nam") }, { 1 }, 11);
    const auto after = kit.itemsToDownload();
    CHECK (! after.contains (deluxe));
    CHECK (after.contains (plexi));
    // Not signed in: it asks for the sign-in instead of starting.
    bool asked = false;
    kit.onSignInNeeded = [&] { asked = true; };
    kit.downloadAll();
    CHECK (asked && ! kit.isDownloading() && kit.getStatus().contains ("sign-in"));
    deluxeDir.deleteRecursively();
    plexiDir.deleteRecursively();
}
