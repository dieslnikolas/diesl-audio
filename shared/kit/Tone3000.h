#pragma once

#include "shared/core/LibraryFolder.h"

#include <juce_data_structures/juce_data_structures.h>

#include <map>
#include <memory>

namespace diesl::t3k
{

// TONE3000 (tone3000.com) through its public API, v1 (beta): sign in, list and search tones, read a tone's models
// and download them into the library. Every call here blocks on the network, so it runs off the message thread.
//
// Terms the plugin keeps to (https://www.tone3000.com/api/terms): downloads only when the user asks for one, nothing
// cached or passed on (the files land in the user's own library, never in presets or the repository), the
// creator's name and licence stay with the files (tone3000.json next to them), and the browser says
// "Powered by TONE3000". The T3K licence lets the user play a tone, not share it.

inline constexpr const char* apiBase = "https://www.tone3000.com/api/v1";
inline constexpr const char* site = "https://www.tone3000.com";
// What a pack folder keeps about its tone: creator, licence and where it came from.
inline constexpr const char* manifestName = "tone3000.json";

struct Tone
{
    int id = 0;
    juce::String title, description, creator, gear, format, licence, url;
    juce::StringArray images, makes, tags, sizes;
    int models = 0, downloads = 0, favourites = 0;
    bool favourite = false;
};

struct Model
{
    int id = 0;
    juce::String name, url, size;
    juce::int64 bytes = -1; // the file's size, once Client::sizes has asked (-1: not known)
};
struct Page { juce::Array<Tone> tones; int page = 1, totalPages = 1, total = 0; };

// The device sign-in (OAuth 2.0 device authorization): the user opens verificationUri and types userCode.
struct DeviceCode { juce::String deviceCode, userCode, verificationUri, verificationUriComplete; int interval = 5, expiresIn = 600; };

enum class Source { favourites, downloaded, trending, search };

Tone parseTone (const juce::var& json);
Page parsePage (const juce::var& json);
juce::Array<Model> parseModels (const juce::var& json);
DeviceCode parseDeviceCode (const juce::var& json);

// The tone id at the end of a tone page's address ("https://www.tone3000.com/tones/marshall-2203-no-cab-34593"), 0 if none.
int toneIdFromUrl (const juce::String& url);

// The Diesl plugins play NAM captures and impulse responses; other formats (AIDA-X, Proteus...) are listed but not downloaded.
bool isPlayable (const Tone& tone);
// Where a tone goes in the library: pedals to Pedals, IRs to Cabs (rooms to Spaces), the rest to Amps.
juce::String categoryFor (const Tone& tone);
juce::File folderFor (const Tone& tone);
// Only an https address on tone3000.com (or a subdomain) gets the sign-in token.
bool isTone3000Url (const juce::String& url);
// What the window shows for a tone's gear ("full-rig" -> "Full rig") and licence ("t3k" -> "T3K licence: ...").
juce::String gearLabel (const juce::String& gear);
juce::String licenceLabel (const juce::String& licence);
// The model Try downloads and plays: the first "standard" size (the full NAM model), else the first one; -1 if none.
int pickModel (const juce::Array<Model>& models);
// A name that is safe as a file or folder name on every system.
juce::String safeName (const juce::String& name);
// The file a model is saved as inside folder, kept apart from the other models' files there.
juce::File fileFor (const juce::File& folder, const Tone& tone, const Model& model, const juce::StringArray& taken = {});

// models: the ids of the tone's models in the folder; total: how many the tone has (0 = not known).
void writeManifest (const juce::File& folder, const Tone& tone, const juce::Array<juce::File>& files,
                    const juce::Array<int>& models = {}, int total = 0);
// The tone a folder was downloaded from (id 0 when it has no manifest).
Tone readManifest (const juce::File& folder);

// What a folder with a manifest holds of its tone. Manifests from before the model ids were kept count as complete.
struct Stored
{
    juce::File folder;
    juce::Array<int> models; // ids of the models that are in it
    int total = 0;           // models of the tone (0 = not known)
    int files = 0;
    juce::int64 bytes = 0;
    bool isComplete() const { return total <= 0 || models.size() >= total; }
};
Stored readStored (const juce::File& folder);
// Every downloaded tone under roots (folders with a manifest, up to two levels deep, so Amps/Bass/... counts), by
// tone id. The Sound kit's folders are found this way too. roots: storage::defaultRoots() for the library.
std::map<int, Stored> findStored (const juce::Array<juce::File>& roots);

// A downloaded file that is whole: the expected size when it is known (> 0), and the start of the format
// (a NAM capture is a JSON object with weights, an IR starts like a WAV, AIFF or FLAC file). asType: judge it as
// this extension (".nam") instead of its own, for a file still under its temporary name.
bool looksComplete (const juce::File& file, juce::int64 expectedBytes = -1, const juce::String& asType = {});
// Worth trying again: no connection, too many requests or a server error.
bool isTransient (int status);

// The TONE3000 key and sign-in, shared by every Diesl plugin on the machine: one file (Tone3000.settings, next to the
// plugins' settings), so signing in once in AmpStack, BassStack or the Diesl Reverb is enough. Each read picks up
// what another plugin wrote meanwhile and each write saves at once. Takes AmpStack's old sign-in over once.
class Settings
{
public:
    explicit Settings (const juce::File& file);
    // The one for the current settings folder (the tests move it with AMPSTACK_HOME).
    static Settings& shared();
    juce::String getText (const juce::String& name) const;
    void setText (const juce::String& name, const juce::String& value);
    const juce::File& getFile() const { return file; }

private:
    void reloadIfChanged() const;
    juce::File file;
    mutable std::unique_ptr<juce::PropertiesFile> props;
    mutable std::int64_t loadedAt = 0;
    juce::CriticalSection lock;
};

class Client
{
public:
    explicit Client (Settings& settings = Settings::shared());

    // The publishable key (client id) of a TONE3000 app: from the settings, else the one built in.
    juce::String getClientId() const;
    void setClientId (const juce::String& id);
    bool isSignedIn() const;
    juce::String getUserName() const;
    void signOut();

    enum class Poll { pending, slowDown, done, denied, expired, failed };
    static Poll pollResult (const juce::String& error);

    juce::Result startSignIn (DeviceCode& code);
    Poll pollSignIn (const DeviceCode& code, juce::String& error);

    juce::Result list (Source source, const juce::String& query, const juce::String& gear, int page, Page& out);
    juce::Result tone (int id, Tone& out);
    juce::Result models (int toneId, juce::Array<Model>& out);
    juce::Result setFavourite (int toneId, bool favourite);
    // Downloads the models into folder (created when missing) and writes the manifest, also when it stops or fails
    // partway. progress (done, total) returns false to stop. A model already in the folder in one piece is not
    // fetched again (it still counts as written). A cut-off or damaged file is never kept: each model gets three
    // tries on a dropped connection, a busy server or a short file, then the rest go on and the result names the
    // ones that failed.
    juce::Result download (const Tone& tone, const juce::Array<Model>& models, const juce::File& folder,
                           std::function<bool (int, int)> progress, juce::Array<juce::File>& written);
    // The size of each model's file (Model::bytes), asked without downloading it (a one-byte range). Stops when keepGoing
    // returns false; models it could not ask stay at -1.
    void sizes (juce::Array<Model>& models, std::function<bool()> keepGoing = nullptr);
    // How long download waits before trying a model again (tests make it short).
    int retryDelayMs = 1500;

private:
    juce::var call (const juce::String& method, const juce::String& path, const juce::StringPairArray& params,
                    int& status, bool retried = false);
    juce::var postForm (const juce::String& path, const juce::StringPairArray& form, int& status);
    void storeSession (const juce::var& json);
    bool refreshSession();
    static juce::String errorText (const juce::var& json, int status);

    Settings& library;
    juce::CriticalSection sessionLock;
};

} // namespace diesl::t3k
