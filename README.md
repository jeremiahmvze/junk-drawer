# Junk Drawer

Junk Drawer is a small app that installs, updates and removes a family of Ableton Live plugins on Windows and Mac. Pick what you want, it downloads, checks and installs it, and later it can update or remove it cleanly.

**Install all** (top right, shown when two or more things need installing or updating) does everything in one go, dependencies first. **Settings** (top right; on Mac also the **Plugins** menu and Junk Drawer > Settings...) has Check for Updates, Install All, Remove All Plugins, and the Settings window: **Authorization** (enter, replace or remove your key), **Library** (Ableton User Library location) and **Appearance**. Headless: `"Junk Drawer" --install all` and `--remove all`.

## Download

Get the latest from [Releases](https://github.com/jeremiahmvze/junk-drawer/releases/latest): the `.exe` for Windows, the `.dmg` for Mac.

The builds are unsigned, so your OS will warn you once:

- **Windows:** SmartScreen shows "Windows protected your PC". Click **More info**, then **Run anyway**.
- **Mac:** Open the app once (it gets blocked), then System Settings, Privacy & Security, **Open Anyway**.

## After installing: enable MVZE Plugin Helper in Live

MVZE Plugin Helper is an Ableton Live Remote Script. Installing it isn't enough; enable it once per Live install:

1. Restart Live.
2. Open Settings -> Link, Tempo & MIDI.
3. Under Control Surface, pick **MVZE Plugin Helper**, with Input and Output set to **None**.

The app also shows these steps after installing it, from the **Live setup** button on its row, and from **Help** in the footer.

## Where things install

Each plugin zip has top-level folders that decide where its files go.

| Zip folder | Windows | Mac |
|---|---|---|
| `VST3` | `%CommonProgramFiles%\VST3` | `~/Library/Audio/Plug-Ins/VST3` |
| `RemoteScripts` | `<User Library>\Remote Scripts` | `<User Library>/Remote Scripts` |
| `UserLibrary` | `<User Library>` | `<User Library>` |
| `App` | `%LOCALAPPDATA%\Junk Drawer\<id>` | `~/Library/Application Support/Junk Drawer/<id>` |

On Mac, Junk Drawer re-signs each `.vst3` ad hoc right after installing it: the plugin builds sign before JUCE writes `moduleinfo.json`, and Live refuses a bundle whose signature doesn't match its files ("a sealed resource is missing or invalid").

The default Ableton User Library is `Documents\Ableton\User Library` on Windows and `~/Music/Ableton/User Library` on Mac. You can change it in the app.

Junk Drawer keeps its own settings and a record of installed files in `%APPDATA%\Junk Drawer` (Windows) or `~/Library/Application Support/Junk Drawer` (Mac).

## manifest.json

The app reads `manifest.json` from this repo's `main` branch.

```json
{
  "installer": {"id": "junk-drawer", "name": "Junk Drawer", "version": "1.0.0",
                "assets": {"win": {"url": "...", "sha256": "...", "size": 123},
                           "mac": {"url": "...", "sha256": "...", "size": 123}}},
  "products": [
    {"id": "locksmith", "name": "Locksmith", "version": "1.0.0", "requires": ["mvze-plugin-helper"],
     "blurb": "One line shown in the app.", "assets": {"win": {...}, "mac": {...}}}
  ]
}
```

`sha256` is lowercase hex, `size` is bytes. An empty `version` means not released yet. `requires` lists product ids installed first. `installer` is the app itself (Windows: the setup `.exe`; Mac: a zip containing `Junk Drawer.app`).

## For maintainers

**Plugin repos** build with a `build.yml` workflow and upload one artifact per platform, named `<id>-<version>-<win|mac>.zip`. The zip's top-level folders are from the table above (`VST3`, `RemoteScripts`, `UserLibrary`, `App`) and nothing else. Unix exec bits in the zip are preserved on install.

**Publish** a version (needs `gh`, `jq`, macOS):

```
tools/publish.sh <id> <version>        # add --dry-run to stop before release/commit/push
```

It takes the newest successful `build.yml` run of `jeremiahmvze/<id>` that has those artifacts, scans them for personal strings, creates the GitHub release here, updates `manifest.json` and pushes. A new product needs its entry in `manifest.json` first.

**Build locally** (CMake 3.22+, JUCE as a submodule):

```
git clone --recurse-submodules https://github.com/jeremiahmvze/junk-drawer
cd junk-drawer
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJD_LICENSE_SECRET=$(cat ~/.config/junk-drawer/key-secret)
cmake --build build --config Release
```

**License keys.** Locksmith, VocalSeek and Send to UVR need a key; one key unlocks all of them. Keys are entered in Junk Drawer, which saves them to `license.txt` (Mac `~/Library/Application Support/Junk Drawer/`, Windows `%LOCALAPPDATA%\Junk Drawer\`). Plugins read that file with `Source/JDLicense.h`, the same file in every repo. After 3 wrong keys Junk Drawer waits 15 minutes, doubling with each further lockout; the count lives in `settings.json`.

- Make a key: `tools/make-key "Friend Name"` prints it and logs `date,name,serial` to `~/.config/junk-drawer/keys.csv`. The first run creates the secret `~/.config/junk-drawer/key-secret` (mode 600). Keep it out of every repo.
- Every build needs that secret, via `-DJD_LICENSE_SECRET=...` or the `JD_LICENSE_SECRET` environment variable (the CI secret of the same name). Without it, configuring fails.
- `tools/jdkeys.py` is the same logic as a stdlib-only module: `mint(serial, secret)` and `parse(key, secret)` (serial or `None`). Serials must be unique and increasing; `make-key` uses the highest serial in `keys.csv` + 1.
- Revoke a key: add its serial to `"revoked": [3, 17]` at the top level of `manifest.json` (numbers only, never names). On its next update check Junk Drawer deletes a revoked `license.txt` and shows "This key was revoked"; it also refuses the key when typed.
- Test (Python against C++, lockout, revocation): `python3 tools/test_keys.py build/JDKeyCheck_artefacts/Release/JDKeyCheck`.

On Windows the installer is built with Inno Setup: `iscc /DAppVersion=1.0.0 installer/win.iss`.
