#!/usr/bin/env python3
"""End-to-end test of the real Junk Drawer binary against a fake home folder.
Usage: python3 tools/e2e.py <path to app executable>"""
import hashlib, json, os, shutil, subprocess, sys, tempfile, zipfile
from pathlib import Path

WIN = sys.platform.startswith("win")
KEY = "win" if WIN else "mac"
failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    failed += not ok


def make_zip(path, files):
    """files: {name: (text, unix mode)}"""
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, (text, mode) in files.items():
            info = zipfile.ZipInfo(name, (2024, 1, 1, 0, 0, 0))
            info.external_attr = (0o100000 | mode) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, text)


def asset(zip_path, sha=None):
    data = zip_path.read_bytes()
    return {KEY: {"url": zip_path.as_uri(), "size": len(data), "sha256": sha or hashlib.sha256(data).hexdigest()}}


def write_manifest(path, fixture_version, fixture_asset, dep_asset):
    path.write_text(json.dumps({
        "installer": {"id": "junk-drawer", "name": "Junk Drawer", "version": "", "assets": {}},
        "products": [
            {"id": "fixture", "name": "Fixture", "version": fixture_version, "blurb": "", "requires": ["fixture-dep"], "assets": fixture_asset},
            {"id": "fixture-dep", "name": "Fixture Dep", "version": "1.0.0", "blurb": "", "requires": [], "assets": dep_asset},
        ]}, indent=2))


def main():
    app = sys.argv[1]
    tmp = Path(tempfile.mkdtemp(prefix="jd-e2e-")).resolve()
    home = tmp / "home"
    home.mkdir()
    env = dict(os.environ)
    if WIN:
        appdata, local = home / "AppData" / "Roaming", home / "AppData" / "Local"
        env.update(USERPROFILE=str(home), APPDATA=str(appdata), LOCALAPPDATA=str(local))
        # Windows resets CommonProgramFiles for every new process, so VST3 uses the real folder (CI runners are disposable)
        vst3 = Path(os.environ.get("CommonProgramW6432") or os.environ["COMMONPROGRAMFILES"]) / "VST3"
        userlib = home / "Documents" / "Ableton" / "User Library"
        appdir = local / "Junk Drawer" / "fixture"
        installed_json = appdata / "Junk Drawer" / "installed.json"
    else:
        env["HOME"] = str(home)
        vst3 = home / "Library" / "Audio" / "Plug-Ins" / "VST3"
        userlib = home / "Music" / "Ableton" / "User Library"
        appdir = home / "Library" / "Application Support" / "Junk Drawer" / "fixture"
        installed_json = home / "Library" / "Application Support" / "Junk Drawer" / "installed.json"

    amxd = userlib / "Presets/Audio Effects/Max Audio Effect/Junk Drawer/kHs/Fixture.amxd"
    v1_files = [vst3 / "Fixture.vst3/Contents/Resources/x.txt", userlib / "Remote Scripts/Fixture/__init__.py", amxd, appdir / "bin/tool"]
    dep_file = userlib / "Remote Scripts/FixtureDep/__init__.py"

    def run(*args):
        return subprocess.run([app, "--manifest", str(manifest), *args], env=env, timeout=180,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode

    def version(pid):
        try:
            return json.loads(installed_json.read_text()).get(pid, {}).get("version")
        except Exception:
            return None

    # A real (unsigned) bundle, so the Mac install has something to sign: Junk Drawer must re-sign it.
    plist = ('<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>CFBundleExecutable</key><string>Fixture</string>'
             '<key>CFBundleIdentifier</key><string>test.jd.fixture</string><key>CFBundlePackageType</key><string>BNDL</string></dict></plist>')
    body = {
        "VST3/Fixture.vst3/Contents/Info.plist": (plist, 0o644),
        "VST3/Fixture.vst3/Contents/MacOS/Fixture": (b"x" if WIN else Path("/usr/bin/true").read_bytes(), 0o755),
        "VST3/Fixture.vst3/Contents/Resources/x.txt": ("x", 0o644),
        "RemoteScripts/Fixture/__init__.py": ("# fixture", 0o644),
        "UserLibrary/Presets/Audio Effects/Max Audio Effect/Junk Drawer/kHs/Fixture.amxd": ("amxd", 0o644),
        "App/bin/tool": ("#!/bin/sh\n", 0o755),
    }
    make_zip(tmp / "fixture-1.0.0.zip", body)
    make_zip(tmp / "fixture-2.0.0.zip", {k: v for k, v in body.items() if not k.endswith(".amxd")})
    make_zip(tmp / "dep-1.0.0.zip", {"RemoteScripts/FixtureDep/__init__.py": ("# dep", 0o644)})
    dep = asset(tmp / "dep-1.0.0.zip")
    manifest = tmp / "manifest.json"

    try:
        # 1. fresh install, with dependency
        write_manifest(manifest, "1.0.0", asset(tmp / "fixture-1.0.0.zip"), dep)
        check(run("--install", "fixture") == 0, "install v1 exits 0")
        for f in v1_files + [dep_file]:
            check(f.is_file(), f"v1 file exists: {f}")
        if not WIN:
            check(os.access(appdir / "bin/tool", os.X_OK), "tool is executable")
        check(version("fixture") == "1.0.0" and version("fixture-dep") == "1.0.0", "installed.json has fixture 1.0.0 and fixture-dep")
        if not WIN:
            check(subprocess.run(["codesign", "-v", "--strict", str(vst3 / "Fixture.vst3")], capture_output=True).returncode == 0,
                  "installed .vst3 has a valid signature")

        # 2. update to v2: dropped file disappears
        write_manifest(manifest, "2.0.0", asset(tmp / "fixture-2.0.0.zip"), dep)
        check(run("--install", "fixture") == 0, "install v2 exits 0")
        check(not amxd.exists(), "file dropped in v2 is gone")
        check(all(f.is_file() for f in v1_files if f != amxd), "v2 files exist")
        check(version("fixture") == "2.0.0", "installed.json records version 2.0.0")

        # 3. bad checksum on v3: fails, v2 untouched
        write_manifest(manifest, "3.0.0", asset(tmp / "fixture-2.0.0.zip", sha="0" * 64), dep)
        check(run("--install", "fixture") != 0, "install with bad sha exits non-zero")
        check(all(f.is_file() for f in v1_files if f != amxd) and version("fixture") == "2.0.0", "v2 untouched after failed install")

        # 4. remove: files gone, roots and dependency stay
        check(run("--remove", "fixture") == 0, "remove exits 0")
        check(not any(f.exists() for f in v1_files), "fixture files removed")
        check(not (vst3 / "Fixture.vst3").exists() and not appdir.exists(), "fixture folders removed")
        check(vst3.is_dir(), "VST3 root still exists")
        check((userlib / "Remote Scripts").is_dir(), "Remote Scripts root still exists")
        check(userlib.is_dir(), "User Library root still exists")
        check(dep_file.is_file() and version("fixture-dep") == "1.0.0" and version("fixture") is None, "fixture-dep still installed, fixture dropped")

        # 5. install all: puts back what's missing, then has nothing left to do
        write_manifest(manifest, "2.0.0", asset(tmp / "fixture-2.0.0.zip"), dep)
        check(run("--install", "all") == 0, "install all exits 0")
        check(version("fixture") == "2.0.0" and version("fixture-dep") == "1.0.0", "install all installed fixture 2.0.0, kept fixture-dep")
        check(run("--install", "all") == 0, "install all with nothing pending exits 0")

        # 6. remove all: everything goes, the roots stay
        check(run("--remove", "all") == 0, "remove all exits 0")
        check(not any(f.exists() for f in v1_files + [dep_file]), "remove all deleted every file")
        check(json.loads(installed_json.read_text()) == {}, "installed.json is empty after remove all")
        check(vst3.is_dir() and (userlib / "Remote Scripts").is_dir(), "roots still exist after remove all")
    finally:
        if not os.environ.get("JD_KEEP"):
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print("kept", tmp)

    print("FAILED" if failed else "ALL PASSED")
    sys.exit(1 if failed else 0)


main()
