// Test helper (not shipped), driven by tools/test_keys.py:
//  JDKeyCheck <key>            prints the serial Source/JDLicense.h reads from the key (-1 = wrong key); exit 0 if valid
//  JDKeyCheck --lockout        KeyLock checks
//  JDKeyCheck --revoke <key>   manifest "revoked" checks; writes and deletes license.txt, so it refuses to run unless
//                              license.txt is inside $JD_TEST_SCRATCH (set HOME / LOCALAPPDATA there)
#include "../Source/Core.h"
#include "../Source/JDLicense.h"
#include <iostream>

static int lockoutChecks()
{
    int failed = 0;
    auto check = [&] (bool ok, const char* what) { std::cout << (ok ? "PASS " : "FAIL ") << what << "\n"; failed += ok ? 0 : 1; };
    constexpr juce::int64 min = 60 * 1000;
    jd::KeyLock k;

    k.record (false, 0);
    k.record (false, 0);
    check (k.waitMs (0) == 0, "two wrong keys: no wait yet");
    k.record (false, 0);
    check (k.waitMs (0) == 15 * min, "third wrong key: 15 min wait");
    check (k.waitMs (14 * min) == min, "wait counts down");
    check (k.waitMs (15 * min) == 0, "wait ends");

    for (int i = 0; i < 3; ++i) k.record (false, 15 * min);
    check (k.waitMs (15 * min) == 30 * min, "second lockout: 30 min");
    for (int i = 0; i < 3; ++i) k.record (false, 45 * min);
    check (k.waitMs (45 * min) == 60 * min, "third lockout: 60 min");

    k.record (true, 200 * min);
    check (k.fails == 0 && k.lockouts == 0 && k.waitMs (200 * min) == 0, "valid key resets everything");
    return failed;
}

static int revokeChecks (const juce::String& key)
{
    int failed = 0;
    auto check = [&] (bool ok, const char* what) { std::cout << (ok ? "PASS " : "FAIL ") << what << "\n"; failed += ok ? 0 : 1; };
    const auto serial = jdlicense::parse (key);
    const auto f = jdlicense::licenseFile();
    const auto scratch = juce::SystemStats::getEnvironmentVariable ("JD_TEST_SCRATCH", {});
    if (scratch.isEmpty() || ! f.isAChildOf (juce::File (scratch)))
    {
        std::cout << "REFUSED: license.txt " << f.getFullPathName() << " isn't inside $JD_TEST_SCRATCH: not touching it\n";
        return 1;
    }
    auto manifest = [] (const juce::String& revoked)
    {
        jd::Manifest m;
        jd::parseManifest ("{\"installer\": {}, \"products\": [], \"revoked\": [" + revoked + "]}", m);
        return m;
    };

    f.getParentDirectory().createDirectory();
    f.replaceWithText (key);
    check (! jd::dropRevokedKey (manifest (juce::String (serial + 1) + ", 7")), "other serials revoked: key kept");
    check (jdlicense::isUnlocked(), "still unlocked");
    check (! jd::dropRevokedKey (manifest ("\"" + juce::String (serial) + "\"")), "a revoked string isn't a number: ignored");
    check (jd::dropRevokedKey (manifest ("3, " + juce::String (serial))), "own serial revoked: key dropped");
    check (! f.exists() && ! jdlicense::isUnlocked(), "license.txt deleted, plugins locked");
    jd::Manifest none;
    check (jd::parseManifest ("{\"installer\": {}, \"products\": []}", none).wasOk() && none.revoked.isEmpty(), "no revoked list is fine");
    return failed;
}

int main (int argc, char** argv)
{
    if (argc == 2 && juce::String (argv[1]) == "--lockout")
        return lockoutChecks() == 0 ? 0 : 1;
    if (argc == 3 && juce::String (argv[1]) == "--revoke")
        return revokeChecks (argv[2]) == 0 ? 0 : 1;
    if (argc != 2)
        return 2;
    const auto serial = jdlicense::parse (argv[1]);
    std::cout << serial << std::endl;
    return serial >= 0 ? 0 : 1;
}
