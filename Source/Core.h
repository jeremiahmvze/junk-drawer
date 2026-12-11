// Junk Drawer core: manifest, settings, install/remove, self-update. No UI here.
#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <map>

namespace jd
{
using namespace juce;

constexpr auto defaultManifestUrl = "https://raw.githubusercontent.com/jeremiahmvze/junk-drawer/main/manifest.json";

String platformKey();                                  // "win" or "mac"
int compareVersions (const String& a, const String& b); // <0, 0, >0. Empty sorts lowest. "1.10.0" > "1.9.0"

struct Asset   { String url, sha256; int64 size = 0; };   // sha256 lowercase hex
struct Product
{
    String id, name, version, blurb;   // version empty = not released yet
    StringArray requires;
    Asset asset;                       // this platform's asset; url empty = not available here
};
struct Manifest { Product installer; Array<Product> products; };

// json is manifest.json text. Fills `out` with this platform's assets. "installer" key is the app itself.
Result parseManifest (const String& json, Manifest& out);
// Loads from an http(s) URL or a local file path (for tests). Blocking.
Result loadManifest (const String& urlOrPath, Manifest& out);

// Where settings.json and installed.json live.
// Win: %APPDATA%\Junk Drawer   Mac: $HOME/Library/Application Support/Junk Drawer
File settingsDir();

struct Settings
{
    File userLibrary;                  // Ableton User Library
    static File defaultUserLibrary();  // Win: %USERPROFILE%\Documents\Ableton\User Library  Mac: $HOME/Music/Ableton/User Library
    void load();                       // missing file/key = defaults
    void save() const;
};

struct InstalledEntry { String version; StringArray files; };  // files = absolute paths written by install
using Installed = std::map<String, InstalledEntry>;
Installed loadInstalled();
void saveInstalled (const Installed&);

// Destination root for a zip top-level folder (see README table). Invalid File for unknown folders.
//  VST3          Win %CommonProgramFiles%\VST3            Mac $HOME/Library/Audio/Plug-Ins/VST3
//  RemoteScripts <userLibrary>/Remote Scripts
//  UserLibrary   <userLibrary>
//  App           Win %LOCALAPPDATA%\Junk Drawer\<id>       Mac $HOME/Library/Application Support/Junk Drawer/<id>
File destinationFor (const String& topFolder, const String& productId, const Settings&);

// ids to install for `id`, dependencies first, each once. Unknown ids are skipped.
StringArray installOrder (const Manifest&, const String& id);

using Progress = std::function<void (double)>;  // 0..1, called on the calling (worker) thread

// Downloads asset into memory, checks size and sha256.
Result download (const Asset&, MemoryBlock& out, const Progress&);

// Install or update ONE product (no dependencies; caller uses installOrder). Downloads, verifies,
// removes the previous version's files, extracts each top-level folder to destinationFor(), sets
// exec bits from the zip's unix attributes, records files in installed.json.
Result installProduct (const Product&, const Settings&, const Progress&);

// Deletes recorded files, then empty parent folders up to (not including) the destination roots.
Result removeProduct (const String& id);

// Downloads manifest.installer, verifies, starts the replacement. On ok the caller must quit now.
//  Win: asset is the Inno setup exe; run it with /SILENT /SUPPRESSMSGBOXES /NORESTART /RELAUNCH.
//  Mac: asset is a zip holding "Junk Drawer.app"; swap it over the running bundle, open the new one.
Result selfUpdate (const Product& installer, const Progress&);
}
