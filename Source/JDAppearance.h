// Jeremiah's Junk Drawer appearances: which look each product paints with.
// This file is identical in every product (like JDLicense.h): change it in one, copy it to all.
//
// One small shared file, written by the Junk Drawer app's Appearances section and by each product's own picker:
//   Mac: $HOME/Library/Application Support/Junk Drawer/appearance.json   Win: %APPDATA%\Junk Drawer\appearance.json
//   { "global": "cereal", "products": { "locksmith": "follow", "vocalseek": "telemetry" } }
// "global" is the sweep across every product; a product entry is "follow" (use global) or an appearance id.
// Product ids are the manifest ids of the products with a window: junk-drawer, locksmith, vocalseek, send-to-uvr.
// Not themed: kilohearts-wrappers keep the Kilohearts look, mvze-plugin-helper has no window.
// A missing file, entry or unknown id means the default, so older products meet newer looks safely.
// Needs juce_events only (no fonts): the Junk Drawer app uses it without JDLook.h.
#pragma once
#include <juce_events/juce_events.h>
#include <functional>

namespace jdappearance
{
struct Appearance { const char* id; const char* name; };

// The registry. To add a look: add it here (the first is the default), add its namespace and a
// makeLookAndFeel() case to JDLook.h, then paint it in each product that uses JDLook.
inline constexpr Appearance all[] = {
    { "cereal",    "Cereal Box" },
    { "telemetry", "Telemetry Glass" },
};
inline constexpr const char* follow = "follow";

// Products whose windows follow appearance.json so far (manifest ids). The Junk Drawer app greys out the rest.
inline constexpr const char* adopted[] = { "locksmith", "junk-drawer", "vocalseek", "send-to-uvr" };
inline bool isAdopted (const juce::String& product)
{
    for (auto* id : adopted) if (product == id) return true;
    return false;
}

inline bool isKnown (const juce::String& id)
{
    for (auto& a : all) if (id == a.id) return true;
    return false;
}
inline juce::String nameOf (const juce::String& id)
{
    for (auto& a : all) if (id == a.id) return a.name;
    return all[0].name;
}

// Env vars first, like Junk Drawer's Core.cpp (JUCE's own Mac home lookup ignores $HOME, which tests set).
inline juce::File file()
{
   #if JUCE_WINDOWS
    const auto env = juce::SystemStats::getEnvironmentVariable ("APPDATA", {});
    const auto base = env.isNotEmpty() ? juce::File (env) : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    return base.getChildFile ("Junk Drawer/appearance.json");
   #else
    const auto env = juce::SystemStats::getEnvironmentVariable ("HOME", {});
    const auto base = env.isNotEmpty() ? juce::File (env) : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    return base.getChildFile ("Library/Application Support/Junk Drawer/appearance.json");
   #endif
}

inline juce::var load()
{
    auto v = juce::JSON::parse (file().loadFileAsString());
    return v.isObject() ? v : juce::var (new juce::DynamicObject());
}

inline juce::String global()
{
    const auto id = load()["global"].toString();
    return isKnown (id) ? id : juce::String (all[0].id);
}

// "follow" or an appearance id.
inline juce::String productChoice (const juce::String& product)
{
    const auto id = load()["products"][juce::Identifier (product)].toString();
    return isKnown (id) ? id : juce::String (follow);
}

// The appearance `product` should paint with now.
inline juce::String resolve (const juce::String& product)
{
    const auto choice = productChoice (product);
    return choice == follow ? global() : choice;
}

// Read, change, write back under a cross-process lock; the write goes through a temp file so readers never see half.
inline bool edit (const std::function<void (juce::DynamicObject&)>& change)
{
    juce::InterProcessLock lock ("JunkDrawerAppearance");
    const juce::InterProcessLock::ScopedLockType hold (lock);
    auto v = load();
    change (*v.getDynamicObject());
    const auto f = file();
    f.getParentDirectory().createDirectory();
    juce::TemporaryFile tmp (f);
    return tmp.getFile().replaceWithText (juce::JSON::toString (v)) && tmp.overwriteTargetFileWithTemporary();
}

inline bool setGlobal (const juce::String& id)
{
    return isKnown (id) && edit ([&] (juce::DynamicObject& o) { o.setProperty ("global", id); });
}

// id = "follow" or an appearance id.
inline bool setProduct (const juce::String& product, const juce::String& id)
{
    if (id != follow && ! isKnown (id)) return false;
    return edit ([&] (juce::DynamicObject& o)
    {
        auto products = o.getProperty ("products");
        if (! products.isObject()) products = new juce::DynamicObject();
        products.getDynamicObject()->setProperty (product, id);
        o.setProperty ("products", products);
    });
}

// Calls onChange (on the message thread) with the product's appearance whenever appearance.json changes.
// ponytail: polls the file's modified time once a second; a file-system watcher is overkill for one tiny file.
class Watcher : private juce::Timer
{
public:
    Watcher (juce::String productId, std::function<void (const juce::String&)> onChange)
        : product (std::move (productId)), callback (std::move (onChange))
    {
        stamp = file().getLastModificationTime();
        startTimer (1000);
    }

private:
    juce::String product;
    std::function<void (const juce::String&)> callback;
    juce::Time stamp;

    void timerCallback() override
    {
        const auto t = file().getLastModificationTime();
        if (t == stamp) return;
        stamp = t;
        callback (resolve (product));
    }
};
} // namespace jdappearance
