#include "Tone3000.h"

#include <filesystem>

#include "shared/core/Settings.h"

#ifndef AMPSTACK_T3K_CLIENT_ID
 #define AMPSTACK_T3K_CLIENT_ID ""
#endif

namespace diesl::t3k
{

namespace
{
    constexpr int timeoutMs = 20000;

    juce::String str (const juce::var& v) { return v.isVoid() || v.isUndefined() ? juce::String() : v.toString(); }

    juce::StringArray strings (const juce::var& list, const char* field = nullptr)
    {
        juce::StringArray out;
        if (auto* a = list.getArray())
            for (const auto& item : *a)
                if (const auto s = str (field != nullptr ? item[field] : item); s.isNotEmpty())
                    out.add (s);
        return out;
    }

    const juce::Array<juce::var>* dataArray (const juce::var& json)
    {
        if (auto* a = json["data"].getArray())
            return a;
        return json.getArray();
    }
} // namespace

Tone parseTone (const juce::var& json)
{
    Tone t;
    t.id = (int) json["id"];
    t.title = str (json["title"]).trim();
    t.description = str (json["description"]).trim();
    const auto user = json["user"];
    t.creator = str (user["display_name"]).isNotEmpty() ? str (user["display_name"]) : str (user["username"]);
    t.gear = str (json["gear"]);
    t.format = str (json["format"]);
    t.licence = str (json["license"]);
    t.url = str (json["url"]);
    if (t.url.isEmpty() && t.id > 0)
        t.url = juce::String (site) + "/tones/" + juce::String (t.id);
    t.images = strings (json["images"]);
    t.makes = strings (json["makes"], "name");
    t.tags = strings (json["tags"], "name");
    t.sizes = strings (json["sizes"]);
    t.models = (int) json["models_count"];
    t.downloads = (int) json["downloads_count"];
    t.favourites = (int) json["favorites_count"];
    t.favourite = (bool) json["is_favorite"];
    return t;
}

Page parsePage (const juce::var& json)
{
    Page p;
    if (auto* a = dataArray (json))
        for (const auto& item : *a)
            if (auto t = parseTone (item); t.id > 0)
                p.tones.add (t);
    p.page = json.hasProperty ("page") ? (int) json["page"] : 1;
    p.totalPages = json.hasProperty ("total_pages") ? (int) json["total_pages"] : 1;
    p.total = json.hasProperty ("total") ? (int) json["total"] : p.tones.size();
    return p;
}

juce::Array<Model> parseModels (const juce::var& json)
{
    juce::Array<Model> out;
    if (auto* a = dataArray (json))
        for (const auto& item : *a)
        {
            Model m;
            m.id = (int) item["id"];
            m.name = str (item["name"]).trim();
            m.url = str (item["model_url"]);
            m.size = str (item["size"]);
            if (m.url.isNotEmpty())
                out.add (m);
        }
    return out;
}

DeviceCode parseDeviceCode (const juce::var& json)
{
    DeviceCode c;
    c.deviceCode = str (json["device_code"]);
    c.userCode = str (json["user_code"]);
    c.verificationUri = str (json["verification_uri"]);
    c.verificationUriComplete = str (json["verification_uri_complete"]);
    c.interval = json.hasProperty ("interval") ? juce::jmax (1, (int) json["interval"]) : c.interval;
    c.expiresIn = json.hasProperty ("expires_in") ? (int) json["expires_in"] : c.expiresIn;
    return c;
}

int toneIdFromUrl (const juce::String& url)
{
    const auto path = url.upToFirstOccurrenceOf ("?", false, false).upToFirstOccurrenceOf ("#", false, false).trimCharactersAtEnd ("/");
    if (! path.contains ("tone3000.com/tones/"))
        return 0;
    const auto tail = path.fromLastOccurrenceOf ("-", false, false).fromLastOccurrenceOf ("/", false, false);
    return tail.containsOnly ("0123456789") && tail.isNotEmpty() ? tail.getIntValue() : 0;
}

bool isPlayable (const Tone& tone)
{
    return tone.format == "nam" || tone.format == "ir";
}

juce::String categoryFor (const Tone& tone)
{
    if (tone.gear == "space")
        return "Spaces";
    if (tone.gear == "cab" || tone.format == "ir")
        return "Cabs";
    return tone.gear == "pedal" ? "Pedals" : "Amps";
}

juce::File folderFor (const Tone& tone)
{
    // The id keeps two tones of one title apart (each folder has one manifest).
    const auto name = safeName (tone.title.isNotEmpty() ? tone.title : "Tone") + " (" + juce::String (tone.id) + ")";
    // Amps and cabs from the browser are for guitar (BassStack's come from its Sound kit, into Amps/Bass, Cabs/Bass).
    const auto category = categoryFor (tone);
    return libraryFolder().getChildFile (category == "Amps" || category == "Cabs" ? category + "/Guitar" : category).getChildFile (name);
}

bool isTone3000Url (const juce::String& url)
{
    const juce::URL u (url);
    const auto host = u.getDomain().toLowerCase();
    return u.getScheme() == "https" && ! host.containsChar ('@') && (host == "tone3000.com" || host.endsWith (".tone3000.com"));
}

juce::String gearLabel (const juce::String& gear)
{
    const auto g = gear.trim().toLowerCase();
    if (g == "amp") return "Amp";
    if (g == "full-rig") return "Full rig";
    if (g == "pedal") return "Pedal";
    if (g == "outboard") return "Outboard";
    if (g == "ir" || g == "cab") return "Cabinet IR";
    if (g == "space") return "Space";
    const auto words = g.replaceCharacters ("-_", "  ").trim();
    return words.substring (0, 1).toUpperCase() + words.substring (1);
}

juce::String licenceLabel (const juce::String& licence)
{
    const auto l = licence.trim().toLowerCase();
    if (l.isEmpty())
        return "licence not given";
    if (l == "t3k")
        return "T3K licence: play it, do not pass the files on";
    if (l == "cc0")
        return "CC0 (public domain)";
    if (l.startsWith ("cc-"))
        return "CC " + l.substring (3).toUpperCase() + ": credit " + juce::String (l.contains ("nc") ? "the creator, no commercial use"
                                                                                                    : "the creator");
    return l.toUpperCase();
}

int pickModel (const juce::Array<Model>& models)
{
    for (int i = 0; i < models.size(); ++i)
        if (models.getReference (i).size.equalsIgnoreCase ("standard"))
            return i;
    return models.isEmpty() ? -1 : 0;
}

juce::String safeName (const juce::String& name)
{
    auto s = juce::File::createLegalFileName (name.replaceCharacters ("/\\", "--")).trim();
    s = s.substring (0, 80).trimCharactersAtEnd (". ").trim();
    return s.isEmpty() ? juce::String ("Untitled") : s;
}

juce::File fileFor (const juce::File& folder, const Tone& tone, const Model& model, const juce::StringArray& taken)
{
    auto ext = juce::URL (model.url).getFileName().fromLastOccurrenceOf (".", true, false).toLowerCase();
    if (! juce::StringArray { ".nam", ".wav", ".aif", ".aiff", ".flac" }.contains (ext))
        ext = tone.format == "ir" ? ".wav" : ".nam";
    const auto base = safeName (model.name.isNotEmpty() ? model.name : "Model " + juce::String (model.id));
    auto file = folder.getChildFile (base + ext);
    for (int n = 2; taken.contains (file.getFileName(), true); ++n)
        file = folder.getChildFile (base + " (" + juce::String (n) + ")" + ext);
    return file;
}

void writeManifest (const juce::File& folder, const Tone& tone, const juce::Array<juce::File>& files,
                    const juce::Array<int>& models, int total)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", tone.id);
    o->setProperty ("title", tone.title);
    o->setProperty ("creator", tone.creator);
    o->setProperty ("license", tone.licence);
    o->setProperty ("gear", tone.gear);
    o->setProperty ("format", tone.format);
    o->setProperty ("url", tone.url);
    o->setProperty ("downloaded", juce::Time::getCurrentTime().toISO8601 (true));
    juce::Array<juce::var> names;
    for (const auto& f : files)
        names.add (f.getFileName());
    o->setProperty ("files", names);
    if (! models.isEmpty() || total > 0)
    {
        juce::Array<juce::var> ids;
        for (auto id : models)
            ids.add (id);
        o->setProperty ("models", ids);
        o->setProperty ("total", total);
    }
    o->setProperty ("note", "Downloaded from TONE3000 for your own use. The licence above applies: do not pass these files on.");
    folder.getChildFile (manifestName).replaceWithText (juce::JSON::toString (juce::var (o)));
}

Tone readManifest (const juce::File& folder)
{
    const auto json = juce::JSON::parse (folder.getChildFile (manifestName)); // void when there is none
    Tone t;
    t.id = (int) json["id"];
    t.title = str (json["title"]);
    t.creator = str (json["creator"]);
    t.licence = str (json["license"]);
    t.gear = str (json["gear"]);
    t.format = str (json["format"]);
    t.url = str (json["url"]);
    return t;
}

Stored readStored (const juce::File& folder)
{
    Stored s;
    s.folder = folder;
    const auto json = juce::JSON::parse (folder.getChildFile (manifestName));
    if (auto* ids = json["models"].getArray())
        for (const auto& id : *ids)
            s.models.addIfNotAlreadyThere ((int) id);
    s.total = (int) json["total"];
    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
        if (entry.getFile().getFileName() != manifestName && ! entry.getFile().hasFileExtension ("part"))
        {
            ++s.files;
            s.bytes += entry.getFileSize();
        }
    return s;
}

std::map<int, Stored> findStored (const juce::Array<juce::File>& roots)
{
    std::map<int, Stored> out;
    auto look = [&out] (const juce::File& folder) {
        if (const auto id = readManifest (folder).id; id > 0 && out.count (id) == 0)
            out[id] = readStored (folder);
    };
    for (const auto& root : roots)
        for (const auto& child : root.findChildFiles (juce::File::findDirectories, false))
        {
            look (child);
            for (const auto& grandchild : child.findChildFiles (juce::File::findDirectories, false))
                look (grandchild);
        }
    return out;
}

bool looksComplete (const juce::File& file, juce::int64 expectedBytes, const juce::String& asType)
{
    const auto size = file.getSize();
    if (size <= 0 || (expectedBytes > 0 && size != expectedBytes))
        return false;
    const auto ext = (asType.isNotEmpty() ? asType : file.getFileExtension()).toLowerCase();
    if (ext == ".nam")
    {
        // NAM captures are JSON; a cut-off one does not parse.
        const auto json = juce::JSON::parse (file);
        return json.isObject() && json.hasProperty ("weights");
    }
    juce::FileInputStream in (file);
    char head[12] {};
    if (! in.openedOk() || in.read (head, 12) != 12)
        return false;
    const juce::String magic (head, 4), type (head + 8, 4);
    if (ext == ".wav")
    {
        // RIFF size + 8 is the file's length; a shorter file was cut off.
        const auto riff = (juce::int64) juce::ByteOrder::littleEndianInt (head + 4) + 8;
        return (magic == "RIFF" || magic == "RF64") && type == "WAVE" && (magic == "RF64" || size >= riff);
    }
    if (ext == ".aif" || ext == ".aiff")
        return magic == "FORM";
    if (ext == ".flac")
        return magic == "fLaC";
    return true;
}

bool isTransient (int status)
{
    return status == 0 || status == 408 || status == 429 || status >= 500;
}

// --- Client ---------------------------------------------------------------------------------------

// --- Settings -------------------------------------------------------------------------------------

namespace
{
    juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options o;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = 0;
        return o;
    }
} // namespace

Settings::Settings (const juce::File& f) : file (f)
{
    file.getParentDirectory().createDirectory();
    // Before the key and sign-in were shared they lived in AmpStack's settings ("text_t3k_..."): take them over once.
    if (! file.existsAsFile())
    {
        const auto old = file.getSiblingFile ("AmpStack.settings");
        if (old.existsAsFile())
        {
            juce::PropertiesFile ampstack (old, settingsOptions());
            juce::PropertiesFile fresh (file, settingsOptions());
            for (auto k : { "t3k_client_id", "t3k_access", "t3k_refresh", "t3k_expires", "t3k_user" })
                if (const auto v = ampstack.getValue (juce::String ("text_") + k); v.isNotEmpty())
                    fresh.setValue (k, v);
            fresh.saveIfNeeded();
        }
    }
}

Settings& Settings::shared()
{
    static juce::CriticalSection lock;
    static std::map<juce::String, std::unique_ptr<Settings>> all;
    const juce::ScopedLock sl (lock);
    const auto f = settingsFolder().getChildFile ("Tone3000.settings");
    auto& s = all[f.getFullPathName()];
    if (s == nullptr)
        s = std::make_unique<Settings> (f);
    return *s;
}

// JUCE's file times are whole seconds on Linux; two plugins writing within one second need finer ones.
static std::int64_t modifiedNs (const juce::File& f)
{
    std::error_code ec;
    const auto t = std::filesystem::last_write_time (std::filesystem::path (f.getFullPathName().toStdString()), ec);
    return ec ? 0 : (std::int64_t) t.time_since_epoch().count();
}

void Settings::reloadIfChanged() const
{
    const auto modified = modifiedNs (file);
    if (props == nullptr || modified != loadedAt)
    {
        props = std::make_unique<juce::PropertiesFile> (file, settingsOptions());
        loadedAt = modified;
    }
}

juce::String Settings::getText (const juce::String& name) const
{
    const juce::ScopedLock sl (lock);
    reloadIfChanged();
    return props->getValue (name);
}

void Settings::setText (const juce::String& name, const juce::String& value)
{
    const juce::ScopedLock sl (lock);
    reloadIfChanged(); // what another plugin wrote stays
    props->setValue (name, value);
    props->saveIfNeeded();
    loadedAt = modifiedNs (file);
}

// --- Client ---------------------------------------------------------------------------------------

Client::Client (Settings& s) : library (s) {}

juce::String Client::getClientId() const
{
    const auto own = library.getText ("t3k_client_id").trim();
    return own.isNotEmpty() ? own : juce::String (AMPSTACK_T3K_CLIENT_ID);
}

void Client::setClientId (const juce::String& id)
{
    if (id.trim() != getClientId())
        signOut(); // a session belongs to the key it was made with
    library.setText ("t3k_client_id", id.trim());
}

bool Client::isSignedIn() const
{
    return library.getText ("t3k_refresh").isNotEmpty() || library.getText ("t3k_access").isNotEmpty();
}

juce::String Client::getUserName() const { return library.getText ("t3k_user"); }

void Client::signOut()
{
    const juce::ScopedLock sl (sessionLock);
    for (auto k : { "t3k_access", "t3k_refresh", "t3k_expires", "t3k_user" })
        library.setText (k, {});
}

Client::Poll Client::pollResult (const juce::String& error)
{
    if (error == "authorization_pending") return Poll::pending;
    if (error == "slow_down") return Poll::slowDown;
    if (error == "access_denied") return Poll::denied;
    if (error == "expired_token") return Poll::expired;
    return error.isEmpty() ? Poll::done : Poll::failed;
}

juce::String Client::errorText (const juce::var& json, int status)
{
    for (auto field : { "error_description", "message", "error" })
        if (const auto s = str (json[field]); s.isNotEmpty())
            return s;
    if (status == 0)
        return "no connection to tone3000.com";
    if (status == 429)
        return "TONE3000 asks to slow down (too many requests), try again in a minute";
    if (status == 401 || status == 403)
        return "not allowed (" + juce::String (status) + "): sign in again";
    return "TONE3000 answered " + juce::String (status);
}

juce::var Client::postForm (const juce::String& path, const juce::StringPairArray& form, int& status)
{
    juce::URL url (juce::String (apiBase) + path);
    for (const auto& k : form.getAllKeys())
        url = url.withParameter (k, form[k]);
    status = 0;
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                                             .withExtraHeaders ("Accept: application/json")
                                             .withConnectionTimeoutMs (timeoutMs)
                                             .withStatusCode (&status));
    return stream != nullptr ? juce::JSON::parse (stream->readEntireStreamAsString()) : juce::var();
}

void Client::storeSession (const juce::var& json)
{
    library.setText ("t3k_access", str (json["access_token"]));
    if (const auto refresh = str (json["refresh_token"]); refresh.isNotEmpty())
        library.setText ("t3k_refresh", refresh);
    const auto expiresIn = json.hasProperty ("expires_in") ? (int) json["expires_in"] : 3600;
    library.setText ("t3k_expires", juce::String (juce::Time::currentTimeMillis() + (juce::int64) expiresIn * 1000));
}

bool Client::refreshSession()
{
    const juce::ScopedLock sl (sessionLock);
    const auto refresh = library.getText ("t3k_refresh");
    if (refresh.isEmpty())
        return false;
    juce::StringPairArray form;
    form.set ("grant_type", "refresh_token");
    form.set ("refresh_token", refresh);
    form.set ("client_id", getClientId());
    int status = 0;
    const auto json = postForm ("/oauth/token", form, status);
    if (status == 200 && str (json["access_token"]).isNotEmpty())
    {
        storeSession (json);
        return true;
    }
    if (status == 400 || status == 401)
        signOut(); // invalid_grant: the sign-in is gone, start again
    return false;
}

juce::Result Client::startSignIn (DeviceCode& code)
{
    if (getClientId().isEmpty())
        return juce::Result::fail ("no TONE3000 key yet");
    juce::StringPairArray form;
    form.set ("client_id", getClientId());
    form.set ("scope", "read");
    int status = 0;
    const auto json = postForm ("/oauth/device_authorization", form, status);
    code = parseDeviceCode (json);
    if (status != 200 || code.deviceCode.isEmpty())
        return juce::Result::fail (errorText (json, status));
    return juce::Result::ok();
}

Client::Poll Client::pollSignIn (const DeviceCode& code, juce::String& error)
{
    juce::StringPairArray form;
    form.set ("grant_type", "urn:ietf:params:oauth:grant-type:device_code");
    form.set ("device_code", code.deviceCode);
    form.set ("client_id", getClientId());
    int status = 0;
    const auto json = postForm ("/oauth/token", form, status);
    if (status == 200 && str (json["access_token"]).isNotEmpty())
    {
        storeSession (json);
        int s = 0;
        const auto user = call ("GET", "/user", {}, s);
        library.setText ("t3k_user", str (user["display_name"]).isNotEmpty() ? str (user["display_name"]) : str (user["username"]));
        return Poll::done;
    }
    const auto result = pollResult (str (json["error"]));
    if (result == Poll::done || result == Poll::failed)
    {
        error = errorText (json, status);
        return Poll::failed;
    }
    return result;
}

juce::var Client::call (const juce::String& method, const juce::String& path, const juce::StringPairArray& params,
                        int& status, bool retried)
{
    status = 0;
    if (! isSignedIn())
    {
        status = 401;
        return {};
    }
    const auto expires = library.getText ("t3k_expires").getLargeIntValue();
    if (expires > 0 && juce::Time::currentTimeMillis() > expires - 30000 && ! retried)
        refreshSession();

    juce::URL url (juce::String (apiBase) + path);
    for (const auto& k : params.getAllKeys())
        url = url.withParameter (k, params[k]);
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                             .withExtraHeaders ("Authorization: Bearer " + library.getText ("t3k_access")
                                                                + "\r\nAccept: application/json")
                                             .withHttpRequestCmd (method)
                                             .withConnectionTimeoutMs (timeoutMs)
                                             .withStatusCode (&status));
    if (stream == nullptr)
        return {};
    const auto json = juce::JSON::parse (stream->readEntireStreamAsString());
    if (status == 401 && ! retried && refreshSession())
        return call (method, path, params, status, true);
    return json;
}

juce::Result Client::list (Source source, const juce::String& query, const juce::String& gear, int page, Page& out)
{
    juce::StringPairArray params;
    juce::String path;
    switch (source)
    {
        case Source::favourites: path = "/tones/favorited"; break;
        case Source::downloaded: path = "/tones/downloaded"; break;
        case Source::trending: path = "/tones/trending"; break;
        case Source::search: path = "/tones/search"; break;
    }
    if (source == Source::search)
    {
        params.set ("query", query);
        params.set ("page", juce::String (page));
        params.set ("page_size", "25");
        if (gear.isNotEmpty())
            params.set ("gears", gear);
    }
    else if (source == Source::trending)
    {
        if (gear.isNotEmpty())
            params.set ("gear", gear);
    }
    else
    {
        params.set ("page", juce::String (page));
        params.set ("page_size", "50");
        if (gear.isNotEmpty())
            params.set ("gear", gear);
        if (query.isNotEmpty())
            params.set ("query", query);
    }
    int status = 0;
    const auto json = call ("GET", path, params, status);
    if (status != 200)
        return juce::Result::fail (errorText (json, status));
    out = parsePage (json);
    return juce::Result::ok();
}

juce::Result Client::tone (int id, Tone& out)
{
    int status = 0;
    const auto json = call ("GET", "/tones/" + juce::String (id), {}, status);
    if (status != 200)
        return juce::Result::fail (errorText (json, status));
    out = parseTone (json);
    return juce::Result::ok();
}

juce::Result Client::models (int toneId, juce::Array<Model>& out)
{
    juce::StringPairArray params;
    params.set ("tone_id", juce::String (toneId));
    params.set ("page_size", "300");
    int status = 0;
    const auto json = call ("GET", "/models", params, status);
    if (status != 200)
        return juce::Result::fail (errorText (json, status));
    out = parseModels (json);
    return juce::Result::ok();
}

juce::Result Client::setFavourite (int toneId, bool favourite)
{
    int status = 0;
    const auto json = call (favourite ? "PUT" : "DELETE", "/tones/" + juce::String (toneId) + "/favorite", {}, status);
    return status == 200 || status == 204 ? juce::Result::ok() : juce::Result::fail (errorText (json, status));
}

juce::Result Client::download (const Tone& tone, const juce::Array<Model>& models, const juce::File& folder,
                               std::function<bool (int, int)> progress, juce::Array<juce::File>& written)
{
    if (! isPlayable (tone))
        return juce::Result::fail ("AmpStack plays NAM captures and IRs, this tone is " + tone.format);
    if (! folder.createDirectory())
        return juce::Result::fail ("cannot create " + folder.getFullPathName());

    // Half-written files a run cut short left behind.
    for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*.part", juce::File::findFiles, juce::File::FollowSymlinks::no))
        entry.getFile().deleteFile();
    auto stored = readStored (folder);
    juce::StringArray failed;
    bool stopped = false;
    auto keepGoing = [&] (int done) {
        if (progress && ! progress (done, models.size()))
            stopped = true;
        return ! stopped;
    };
    // Waits before the next try in short steps, so Stop is not held up.
    auto pause = [&] (int ms, int done) {
        for (int waited = 0; waited < ms; waited += 100)
        {
            if (! keepGoing (done))
                return false;
            juce::Thread::sleep (juce::jmin (100, ms - waited));
        }
        return true;
    };

    // One model into target: ok, or the reason it failed (and whether trying again could help).
    auto fetch = [&] (const Model& m, const juce::File& target, bool& retry) -> juce::String {
        retry = false;
        // The sign-in goes only to tone3000.com (the address 302s to files.tone3000.com, which ignores it).
        const auto token = isTone3000Url (m.url);
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            int status = 0;
            auto stream = juce::URL (m.url).createInputStream (
                juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders (token ? "Authorization: Bearer " + library.getText ("t3k_access") : juce::String())
                    .withConnectionTimeoutMs (timeoutMs)
                    .withStatusCode (&status));
            if (status == 401 && token && attempt == 0 && refreshSession())
                continue;
            if (stream == nullptr && status == 200)
            {
                // The connection broke before the stream was handed over (curl does this when a short file
                // arrives in one go): the same as a cut-off download.
                retry = true;
                return "the connection dropped";
            }
            if (stream == nullptr || status != 200)
            {
                retry = isTransient (status);
                return errorText ({}, status);
            }
            const auto expected = stream->getTotalLength();
            // A .part file until it is whole, so a run cut short (a crash, the host closing) leaves nothing the
            // library or the Sound kit would take for a capture.
            juce::TemporaryFile temp (target, folder.getNonexistentChildFile ("." + target.getFileName(), ".part", false));
            {
                juce::FileOutputStream out (temp.getFile());
                if (! out.openedOk())
                    return "cannot write " + target.getFileName();
                out.writeFromInputStream (*stream, -1);
                out.flush();
                if (out.getStatus().failed())
                    return "cannot write " + target.getFileName() + ": " + out.getStatus().getErrorMessage();
            }
            // A dropped connection ends the stream early without an error: check the file before it counts.
            if (! looksComplete (temp.getFile(), expected, target.getFileExtension()))
            {
                retry = true;
                return "the download was cut off";
            }
            if (! temp.overwriteTargetFileWithTemporary())
                return "cannot write " + target.getFileName();
            return {};
        }
        return errorText ({}, 401);
    };

    juce::StringArray taken;
    for (int i = 0; i < models.size() && keepGoing (i); ++i)
    {
        const auto& m = models.getReference (i);
        const auto target = fileFor (folder, tone, m, taken);
        taken.add (target.getFileName());
        // Already here in one piece (an earlier Download, Try or a run that stopped): keep it.
        if (target.existsAsFile() && looksComplete (target, m.bytes))
        {
            written.add (target);
            stored.models.addIfNotAlreadyThere (m.id);
            continue;
        }
        juce::String error;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            bool retry = false;
            error = fetch (m, target, retry);
            if (error.isEmpty() || ! retry || attempt == 2 || ! pause (retryDelayMs * (attempt + 1), i))
                break;
        }
        if (stopped)
            break;
        if (error.isEmpty())
        {
            written.add (target);
            stored.models.addIfNotAlreadyThere (m.id);
        }
        else
        {
            failed.add ((m.name.isNotEmpty() ? m.name : "model " + juce::String (m.id)) + " (" + error + ")");
        }
    }
    if (! stopped && progress)
        progress (models.size(), models.size());

    // Stopped, failed or done: the manifest lists every file in the folder (earlier downloads of this tone too)
    // and which of the tone's models are in, so a partial download never looks complete.
    juce::Array<juce::File> all;
    for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFiles))
        if (entry.getFile().getFileName() != manifestName && ! entry.getFile().hasFileExtension ("part"))
            all.add (entry.getFile());
    if (! all.isEmpty())
        writeManifest (folder, tone, all, stored.models, juce::jmax (tone.models, models.size(), stored.total));

    if (stopped)
        return juce::Result::fail ("stopped");
    if (! failed.isEmpty())
        return juce::Result::fail (failed.size() == 1 ? failed[0]
                                                      : juce::String (failed.size()) + " of " + juce::String (models.size())
                                                            + " models failed: " + failed.joinIntoString (", "));
    return juce::Result::ok();
}

void Client::sizes (juce::Array<Model>& models, std::function<bool()> keepGoing)
{
    for (auto& m : models)
    {
        if (keepGoing && ! keepGoing())
            return;
        if (m.bytes >= 0)
            continue;
        // A one-byte range: the 302 leads to the file host, which answers 206 with the whole length in Content-Range.
        // (Not HEAD: JUCE's curl request would wait for a body that never comes.)
        const auto token = isTone3000Url (m.url);
        int status = 0;
        juce::StringPairArray headers;
        auto stream = juce::URL (m.url).createInputStream (
            juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                .withExtraHeaders ((token ? "Authorization: Bearer " + library.getText ("t3k_access") + "\r\n" : juce::String()) + "Range: bytes=0-0")
                .withConnectionTimeoutMs (10000)
                .withStatusCode (&status)
                .withResponseHeaders (&headers));
        if (stream != nullptr && status == 206)
        {
            juce::String range;
            for (const auto& key : headers.getAllKeys())
                if (key.equalsIgnoreCase ("content-range"))
                    range = headers[key];
            if (const auto total = range.fromLastOccurrenceOf ("/", false, false).trim(); total.containsOnly ("0123456789") && total.isNotEmpty())
                m.bytes = total.getLargeIntValue();
        }
        else if (stream != nullptr && status == 200 && stream->getTotalLength() > 0)
            m.bytes = stream->getTotalLength(); // the range was ignored: the length is the file's, the stream is dropped unread
        else if (status == 429)
            return; // asked too much: the rest stay unknown
    }
}

} // namespace diesl::t3k
