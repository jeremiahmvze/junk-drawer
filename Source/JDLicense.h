// Jeremiah's Junk Drawer license keys. This file is identical in junk-drawer, locksmith, vocalseek and send-to-uvr:
// change it in one, copy it to all.
//
// Key: 25 Crockford base32 chars in 5 groups (XXXXX-XXXXX-XXXXX-XXXXX-XXXXX) = 125 bits:
//      the first 93 bits of HMAC-SHA256(secret, "jd-key-v1" + serial as 4 big-endian bytes), then the 32-bit serial.
// Junk Drawer checks a typed key and writes it to licenseFile(); plugins only read that file. No network.
// junk-drawer/tools/jdkeys.py (make-key) makes keys with the same secret and logic; tools/test_keys.py checks they agree.
// Junk Drawer also deletes the license file if the key's serial is in the manifest's "revoked" list.
#pragma once
#include <juce_cryptography/juce_cryptography.h>
#if JUCE_MODULE_AVAILABLE_juce_gui_basics
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#ifndef JD_LICENSE_SECRET
 #error "JD_LICENSE_SECRET is not set: configure with -DJD_LICENSE_SECRET=<hex> or the JD_LICENSE_SECRET env var (~/.config/junk-drawer/key-secret)"
#endif

namespace jdlicense
{
// ponytail: embedded-secret HMAC, extractable by a cracker; upgrade to signed keys (juce::RSAKey) or a licensing service before real sales
inline juce::MemoryBlock hmacSha256 (const juce::MemoryBlock& message)
{
    juce::MemoryBlock key;
    key.loadFromHexString (JD_LICENSE_SECRET);
    jassert (key.getSize() > 0 && key.getSize() <= 64);

    juce::uint8 ipad[64], opad[64];
    for (size_t i = 0; i < 64; ++i)
    {
        const auto k = (juce::uint8) (i < key.getSize() ? key[i] : 0);
        ipad[i] = (juce::uint8) (k ^ 0x36);
        opad[i] = (juce::uint8) (k ^ 0x5c);
    }
    juce::MemoryBlock inner (ipad, 64), outer (opad, 64);
    inner.append (message.getData(), message.getSize());
    outer.append (juce::SHA256 (inner).getRawData().getData(), 32);
    return juce::SHA256 (outer).getRawData();
}

inline const char* alphabet() { return "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; }   // Crockford: no I L O U

// Returns the 125 key bits, first bit = top bit of byte 0, or empty if `key` isn't 25 Crockford chars. Dashes, spaces and case don't matter;
// O reads as 0, I and L as 1.
inline juce::MemoryBlock decode (const juce::String& key)
{
    juce::MemoryBlock out (16, true);
    int bit = 0;
    for (auto c : key.toUpperCase())
    {
        if (c == '-' || juce::CharacterFunctions::isWhitespace (c)) continue;
        if (c == 'O') c = '0';
        if (c == 'I' || c == 'L') c = '1';
        const int v = juce::String (alphabet()).indexOfChar (c);
        if (v < 0 || bit >= 125) return {};
        for (int b = 4; b >= 0; --b, ++bit)
            if ((v >> b) & 1) static_cast<juce::uint8*> (out.getData())[bit / 8] |= (juce::uint8) (0x80 >> (bit % 8));
    }
    return bit == 125 ? out : juce::MemoryBlock();
}

// The key's serial, or -1 if the key is wrong.
inline juce::int64 parse (const juce::String& key)
{
    const auto raw = decode (key);
    if (raw.isEmpty()) return -1;
    auto bit = [] (const juce::MemoryBlock& b, int i) { return (static_cast<const juce::uint8*> (b.getData())[i / 8] >> (7 - i % 8)) & 1; };

    juce::uint32 serial = 0;
    for (int i = 93; i < 125; ++i)
        serial = (serial << 1) | (juce::uint32) bit (raw, i);

    const juce::uint8 be[] = { (juce::uint8) (serial >> 24), (juce::uint8) (serial >> 16), (juce::uint8) (serial >> 8), (juce::uint8) serial };
    juce::MemoryBlock msg ("jd-key-v1", 9);
    msg.append (be, 4);
    const auto mac = hmacSha256 (msg);

    int diff = 0;
    for (int i = 0; i < 93; ++i)
        diff |= bit (raw, i) ^ bit (mac, i);
    return diff == 0 ? (juce::int64) serial : -1;
}

inline bool isValidKey (const juce::String& key) { return parse (key) >= 0; }

// Mac: $HOME/Library/Application Support/Junk Drawer/license.txt   Win: %LOCALAPPDATA%\Junk Drawer\license.txt
// Env vars first, like Junk Drawer's Core.cpp (JUCE's own Mac home lookup ignores $HOME, which tests set).
inline juce::File licenseFile()
{
   #if JUCE_WINDOWS
    const auto env = juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", {});
    const auto base = env.isNotEmpty() ? juce::File (env) : juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
    return base.getChildFile ("Junk Drawer/license.txt");
   #else
    const auto env = juce::SystemStats::getEnvironmentVariable ("HOME", {});
    const auto base = env.isNotEmpty() ? juce::File (env) : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    return base.getChildFile ("Library/Application Support/Junk Drawer/license.txt");
   #endif
}

inline bool isUnlocked() { return isValidKey (licenseFile().loadFileAsString().trim()); }

#if JUCE_MODULE_AVAILABLE_juce_gui_basics
// Covers a plugin editor while there's no valid key. Add it last, call check() from the editor's constructor
// (Live makes a new editor each time the window opens, so that's the re-check) and keep its bounds = the editor's.
// Clicking it checks again.
struct LockOverlay final : juce::Component
{
    std::function<void (bool unlocked)> onCheck;

    LockOverlay() { setAlwaysOnTop (true); }

    void check()
    {
        const bool unlocked = isUnlocked();
        setVisible (! unlocked);
        if (onCheck) onCheck (unlocked);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xf0101114));
        g.setColour (juce::Colour (0xffeceef1));
        g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
        g.drawFittedText ("Locked: open Jeremiah's Junk Drawer and enter your key",
                          getLocalBounds().reduced (24).withTrimmedBottom (30), juce::Justification::centred, 3);
        g.setColour (juce::Colour (0xff8d929b));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Click here to check again", getLocalBounds().reduced (24).withTrimmedTop (60), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override { check(); }
};
#endif
}
