#include "Core.h"
#include "JDLicense.h"
#include <juce_cryptography/juce_cryptography.h>

namespace jd
{
constexpr auto dmgHint = "Download the DMG from https://github.com/jeremiahmvze/junk-drawer/releases/latest";

String platformKey()
{
   #if JUCE_WINDOWS
    return "win";
   #else
    return "mac";
   #endif
}

int compareVersions (const String& a, const String& b)
{
    if (a.isEmpty() || b.isEmpty())
        return (int) b.isEmpty() - (int) a.isEmpty();

    auto ta = StringArray::fromTokens (a, ".", ""), tb = StringArray::fromTokens (b, ".", "");

    for (int i = 0; i < jmax (ta.size(), tb.size()); ++i)
        if (auto d = ta[i].getIntValue() - tb[i].getIntValue())
            return d;

    return 0;
}

//==============================================================================
static Product parseProduct (const var& v)
{
    Product p;
    p.id      = v.getProperty ("id", {}).toString();
    p.name    = v.getProperty ("name", {}).toString();
    p.version = v.getProperty ("version", {}).toString();
    p.blurb   = v.getProperty ("blurb", {}).toString();

    if (auto* r = v.getProperty ("requires", {}).getArray())
        for (auto& id : *r)
            p.requires.add (id.toString());

    auto a = v.getProperty ("assets", {}).getProperty (platformKey(), {});
    p.asset.url    = a.getProperty ("url", {}).toString();
    p.asset.sha256 = a.getProperty ("sha256", {}).toString().toLowerCase();
    p.asset.size   = (int64) a.getProperty ("size", 0);
    return p;
}

Result parseManifest (const String& json, Manifest& out)
{
    var v;

    if (auto r = JSON::parse (json, v); r.failed())
        return r;

    auto* products = v.getProperty ("products", {}).getArray();

    if (! v.getProperty ("installer", {}).isObject() || products == nullptr)
        return Result::fail ("Manifest needs \"installer\" and \"products\"");

    out = {};
    out.installer = parseProduct (v["installer"]);

    for (auto& p : *products)
    {
        out.products.add (parseProduct (p));

        if (out.products.getLast().id.isEmpty())
            return Result::fail ("Manifest product without id");
    }

    if (auto* revoked = v.getProperty ("revoked", {}).getArray())
        for (auto& serial : *revoked)
            if (serial.isInt() || serial.isInt64())
                out.revoked.add ((int64) serial);

    return Result::ok();
}

bool dropRevokedKey (const Manifest& m)
{
    const auto f = jdlicense::licenseFile();
    const auto serial = jdlicense::parse (f.loadFileAsString().trim());
    return serial >= 0 && m.revoked.contains (serial) && f.deleteFile();
}

// http(s):// or file:// URL into memory. Progress is reported if the length is known (or `expectedSize`).
static Result fetch (const String& urlText, MemoryBlock& out, int64 expectedSize, const Progress& progress)
{
    URL url (urlText);
    std::unique_ptr<InputStream> in;
    int status = 0;

    if (url.isLocalFile())
        in = url.getLocalFile().createInputStream();
    else
        in = url.createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                        .withConnectionTimeoutMs (30000)
                                        .withNumRedirectsToFollow (10)
                                        .withStatusCode (&status));

    if (in == nullptr || status >= 400)
        return Result::fail ("Could not download " + urlText + (status != 0 ? " (HTTP " + String (status) + ")" : ""));

    auto total = in->getTotalLength() > 0 ? in->getTotalLength() : expectedSize;
    out.reset();
    MemoryOutputStream mo (out, false);
    char buf[65536];

    while (auto n = in->read (buf, (int) sizeof (buf)))
    {
        if (n < 0)
            return Result::fail ("Download interrupted: " + urlText);

        mo.write (buf, (size_t) n);

        if (progress && total > 0)
            progress (jmin (1.0, (double) mo.getDataSize() / (double) total));
    }

    mo.flush();
    return Result::ok();
}

Result loadManifest (const String& urlOrPath, Manifest& out)
{
    MemoryBlock data;

    if (urlOrPath.contains ("://"))
    {
        if (auto r = fetch (urlOrPath, data, 0, {}); r.failed())
            return r;
    }
    else if (! File (urlOrPath).loadFileAsData (data))
        return Result::fail ("Could not read " + urlOrPath);

    return parseManifest (data.toString(), out);
}

//==============================================================================
static File envDir (const char* name, File::SpecialLocationType fallback)
{
    auto v = SystemStats::getEnvironmentVariable (name, {});
    return v.isNotEmpty() ? File (v) : File::getSpecialLocation (fallback);
}

static File homeDir()
{
   #if JUCE_WINDOWS
    return envDir ("USERPROFILE", File::userHomeDirectory);
   #else
    return envDir ("HOME", File::userHomeDirectory);
   #endif
}

// <settingsDir>/Junk Drawer is also the parent of every App/<id> folder.
static File jdDir()
{
   #if JUCE_WINDOWS
    return envDir ("APPDATA", File::userApplicationDataDirectory).getChildFile ("Junk Drawer");
   #else
    return homeDir().getChildFile ("Library/Application Support/Junk Drawer");
   #endif
}

File settingsDir() { return jdDir(); }

static void writeJson (const File& f, const var& v)
{
    f.getParentDirectory().createDirectory();
    TemporaryFile tmp (f);

    if (tmp.getFile().replaceWithText (JSON::toString (v)))
        tmp.overwriteTargetFileWithTemporary();
}

File Settings::defaultUserLibrary()
{
   #if JUCE_WINDOWS
    return homeDir().getChildFile ("Documents/Ableton/User Library");
   #else
    return homeDir().getChildFile ("Music/Ableton/User Library");
   #endif
}

void Settings::load()
{
    const auto json = JSON::parse (settingsDir().getChildFile ("settings.json"));
    auto path = json.getProperty ("userLibrary", {}).toString();
    userLibrary = path.isNotEmpty() ? File (path) : defaultUserLibrary();
    keyLock.fails = json.getProperty ("keyFails", 0);
    keyLock.lockouts = json.getProperty ("keyLockouts", 0);
    keyLock.lockedUntilMs = json.getProperty ("keyLockedUntil", 0);
}

void Settings::save() const
{
    auto* o = new DynamicObject();
    o->setProperty ("userLibrary", userLibrary.getFullPathName());
    o->setProperty ("keyFails", keyLock.fails);
    o->setProperty ("keyLockouts", keyLock.lockouts);
    o->setProperty ("keyLockedUntil", keyLock.lockedUntilMs);
    writeJson (settingsDir().getChildFile ("settings.json"), var (o));
}

Installed loadInstalled()
{
    Installed result;

    const auto json = JSON::parse (settingsDir().getChildFile ("installed.json"));   // keep alive: o points into it

    if (auto* o = json.getDynamicObject())
        for (auto& kv : o->getProperties())
        {
            InstalledEntry e { kv.value.getProperty ("version", {}).toString(), {} };

            if (auto* files = kv.value.getProperty ("files", {}).getArray())
                for (auto& f : *files)
                    e.files.add (f.toString());

            result[kv.name.toString()] = e;
        }

    return result;
}

void saveInstalled (const Installed& installed)
{
    auto* all = new DynamicObject();

    for (auto& [id, e] : installed)
    {
        Array<var> files;

        for (auto& f : e.files)
            files.add (f);

        auto* o = new DynamicObject();
        o->setProperty ("version", e.version);
        o->setProperty ("files", files);
        all->setProperty (id, var (o));
    }

    writeJson (settingsDir().getChildFile ("installed.json"), var (all));
}

File destinationFor (const String& topFolder, const String& productId, const Settings& s)
{
    if (topFolder == "VST3")
       #if JUCE_WINDOWS
        return envDir ("CommonProgramFiles", File::globalApplicationsDirectory).getChildFile ("VST3");
       #else
        return homeDir().getChildFile ("Library/Audio/Plug-Ins/VST3");
       #endif

    if (topFolder == "RemoteScripts") return s.userLibrary.getChildFile ("Remote Scripts");
    if (topFolder == "UserLibrary")   return s.userLibrary;

   #if JUCE_WINDOWS
    if (topFolder == "App") return envDir ("LOCALAPPDATA", File::windowsLocalAppData).getChildFile ("Junk Drawer").getChildFile (productId);
   #else
    if (topFolder == "App") return jdDir().getChildFile (productId);
   #endif

    return {};
}

StringArray installOrder (const Manifest& m, const String& id)
{
    StringArray seen, order;
    std::function<void (const String&)> visit = [&] (const String& pid)
    {
        if (seen.contains (pid))
            return;

        seen.add (pid);

        for (auto& p : m.products)
            if (p.id == pid)
            {
                for (auto& r : p.requires)
                    visit (r);

                order.add (pid);
            }
    };

    visit (id);
    return order;
}

//==============================================================================
Result download (const Asset& a, MemoryBlock& out, const Progress& progress)
{
    if (a.url.isEmpty())
        return Result::fail ("No download available for this platform yet");

    if (auto r = fetch (a.url, out, a.size, progress); r.failed())
        return r;

    if (a.size != 0 && (int64) out.getSize() != a.size)
        return Result::fail ("Download is the wrong size");

    if (a.sha256.isEmpty() || ! SHA256 (out).toHexString().equalsIgnoreCase (a.sha256))
        return Result::fail ("Download failed its checksum");

    if (progress)
        progress (1.0);

    return Result::ok();
}

// Extracts one zip entry; JUCE doesn't restore unix exec bits, so do it here.
static Result extractEntry (ZipFile& zip, int i, const File& dir)
{
    auto r = zip.uncompressEntry (i, dir);
   #if JUCE_MAC
    auto& e = *zip.getEntry (i);

    if (r.wasOk() && ! e.isSymbolicLink && ((e.externalFileAttributes >> 16) & 0111) != 0)
        dir.getChildFile (e.filename).setExecutePermission (true);
   #endif
    return r;
}

static bool skipEntry (const String& name)
{
    return name.startsWith ("__MACOSX/") || name.fromLastOccurrenceOf ("/", false, false) == ".DS_Store";
}

// Deletes files (and symlinks), then now-empty folders above them, stopping at the destination roots.
static void deleteFiles (const StringArray& files)
{
    Settings s;
    s.load();
    Array<File> roots;

    for (auto* top : { "VST3", "RemoteScripts", "UserLibrary", "App" })
        roots.add (destinationFor (top, {}, s));

    for (auto& path : files)
    {
        File f (path);
        f.deleteFile();

        for (auto d = f.getParentDirectory(); ! roots.contains (d)
                                              && std::any_of (roots.begin(), roots.end(), [&] (auto& r) { return d.isAChildOf (r); })
                                              && d.getNumberOfChildFiles (File::findFilesAndDirectories) == 0
                                              && d.deleteFile();
             d = d.getParentDirectory())
        {}
    }
}

Result removeProduct (const String& id)
{
    auto installed = loadInstalled();

    if (auto it = installed.find (id); it != installed.end())
    {
        deleteFiles (it->second.files);
        installed.erase (it);
        saveInstalled (installed);
    }

    return Result::ok();
}

Result installProduct (const Product& p, const Settings& s, const Progress& progress)
{
    MemoryBlock data;

    if (auto r = download (p.asset, data, progress); r.failed())
        return r;

    MemoryInputStream in (data, false);
    ZipFile zip (in);

    // Check every entry before touching the disk. Maps entry index -> destination file.
    std::map<int, File> targets;
    Array<File> vst3Bundles;

    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        auto name = zip.getEntry (i)->filename.replaceCharacter ('\\', '/');

        if (skipEntry (name))
            continue;

        auto parts = StringArray::fromTokens (name, "/", "");
        auto root = destinationFor (parts[0], p.id, s);

        if (name.startsWithChar ('/') || name.containsChar (':') || parts.contains ("..") || root == File())
            return Result::fail ("Bad entry in zip: " + name);

        if (! name.endsWithChar ('/'))
            targets[i] = root.getChildFile (name.fromFirstOccurrenceOf ("/", false, false));

        if (parts[0] == "VST3" && parts[1].endsWithIgnoreCase (".vst3"))
            vst3Bundles.addIfNotAlreadyThere (root.getChildFile (parts[1]));
    }

    // Extract to a staging folder first so a bad zip leaves the old install alone.
    TemporaryFile stage;
    stage.getFile().createDirectory();

    for (auto& [i, target] : targets)
        if (auto r = extractEntry (zip, i, stage.getFile()); r.failed())
            return r;

    removeProduct (p.id);

    StringArray written;

    for (auto& [i, target] : targets)
    {
        auto staged = stage.getFile().getChildFile (zip.getEntry (i)->filename.replaceCharacter ('\\', '/'));
        bool ok = target.getParentDirectory().createDirectory();

        if (ok && staged.isSymbolicLink())   // moveFileTo can't handle links that are dangling mid-move
            ok = target.deleteFile() && File::createSymbolicLink (target, staged.getNativeLinkedTarget(), true);
        else if (ok)
            ok = staged.moveFileTo (target);

        if (! ok)
        {
            deleteFiles (written);
            return Result::fail ("Could not write " + target.getFullPathName());
        }

        written.add (target.getFullPathName());
    }

   #if JUCE_MAC
    // Live won't load a .vst3 whose signature doesn't match its files, and the plugin builds sign before
    // JUCE writes moduleinfo.json. So re-sign each bundle ad hoc here, then record any file codesign added.
    for (auto& bundle : vst3Bundles)
    {
        ChildProcess proc;
        if (! (proc.start (StringArray { "/usr/bin/codesign", "--force", "--sign", "-", bundle.getFullPathName() })
               && proc.waitForProcessToFinish (60000) && proc.getExitCode() == 0))
        {
            deleteFiles (written);
            return Result::fail ("Could not sign " + bundle.getFileName());
        }
        for (auto& f : bundle.findChildFiles (File::findFiles, true))
            written.addIfNotAlreadyThere (f.getFullPathName());
    }
   #endif

    auto installed = loadInstalled();
    installed[p.id] = { p.version, written };
    saveInstalled (installed);
    return Result::ok();
}

//==============================================================================
#if JUCE_MAC
static bool mv (const File& from, const File& to)   // /bin/mv also works across volumes, rename() doesn't
{
    ChildProcess proc;
    return proc.start (StringArray { "/bin/mv", from.getFullPathName(), to.getFullPathName() })
        && proc.waitForProcessToFinish (60000) && proc.getExitCode() == 0;
}
#endif

Result selfUpdate (const Product& installer, const Progress& progress)
{
    MemoryBlock data;

    if (auto r = download (installer.asset, data, progress); r.failed())
        return r;

   #if JUCE_WINDOWS
    auto setup = File::getSpecialLocation (File::tempDirectory).getChildFile ("JunkDrawerSetup.exe");

    if (! setup.replaceWithData (data.getData(), data.getSize()))
        return Result::fail ("Could not save the update");

    if (! setup.startAsProcess ("/SILENT /SUPPRESSMSGBOXES /NORESTART /RELAUNCH"))
        return Result::fail ("Could not start the update");

    return Result::ok();
   #else
    auto current = File::getSpecialLocation (File::currentApplicationFile);

    if (! current.getParentDirectory().hasWriteAccess())
        return Result::fail ("Can't write to " + current.getParentDirectory().getFullPathName() + ". " + dmgHint);

    // The old bundle is left in this folder for the OS to clear out (it's still running).
    auto work = File::getSpecialLocation (File::tempDirectory).getNonexistentChildFile ("JunkDrawerUpdate", "");
    auto fail = [&] (const String& why) { work.deleteRecursively(); return Result::fail (why + ". " + dmgHint); };
    MemoryInputStream in (data, false);
    ZipFile zip (in);

    for (int i = 0; i < zip.getNumEntries(); ++i)
        if (! skipEntry (zip.getEntry (i)->filename) && extractEntry (zip, i, work).failed())
            return fail ("Could not unpack the update");

    auto newApp = work.findChildFiles (File::findDirectories, true, "Junk Drawer.app").getFirst();
    auto oldApp = work.getChildFile ("old.app");

    if (newApp == File() || ! mv (current, oldApp))
        return fail ("Could not install the update");

    if (! mv (newApp, current))
    {
        mv (oldApp, current);
        return fail ("Could not install the update");
    }

    ChildProcess().start (StringArray { "/usr/bin/open", "-n", current.getFullPathName() }, 0);
    return Result::ok();
   #endif
}
}
