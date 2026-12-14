#!/usr/bin/env python3
"""License key checks: tools/make-key and jdkeys.py (Python) against Source/JDLicense.h (C++, via JDKeyCheck),
plus the C++ lockout and manifest "revoked" logic.
Usage: python3 tools/test_keys.py <path to JDKeyCheck>
Uses the build's secret: $JD_LICENSE_SECRET, else ~/.config/junk-drawer/key-secret. Never touches the real keys.csv or license.txt."""
import os, re, subprocess, sys, tempfile
from pathlib import Path

checker = sys.argv[1]
tools = Path(__file__).resolve().parent
sys.path.insert(0, str(tools))
import jdkeys

secret = (os.environ.get("JD_LICENSE_SECRET") or (Path.home() / ".config/junk-drawer/key-secret").read_text()).strip()
failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    failed += not ok


def cpp(key):
    """Serial the C++ header reads from key, or None."""
    out = subprocess.run([checker, key], capture_output=True, text=True).stdout.strip()
    return None if out == "-1" else int(out)


with tempfile.TemporaryDirectory() as d:
    Path(d, "key-secret").write_text(secret + "\n")
    env = dict(os.environ, JD_KEYS_DIR=d)
    cli = [sys.executable, str(tools / "jdkeys.py")] if os.name == "nt" else [str(tools / "make-key")]  # make-key is a sh wrapper
    make = lambda name: subprocess.run(cli + [name], env=env, capture_output=True, text=True, check=True).stdout.strip()
    key, key2 = make("Test Friend"), make("Other, Friend")
    print(key)
    check(re.fullmatch(r"([0-9A-HJKMNP-TV-Z]{5}-){4}[0-9A-HJKMNP-TV-Z]{5}", key) is not None, "key format")
    check(cpp(key) == 1 and cpp(key2) == 2, "make-key keys: C++ reads serials 1 and 2")
    check(jdkeys.parse(key, secret) == 1 and jdkeys.parse(key2, secret) == 2, "make-key keys: Python reads serials 1 and 2")
    rows = Path(d, "keys.csv").read_text().splitlines()
    check(len(rows) == 2 and rows[0].endswith(",Test Friend,1") and rows[1].endswith(',"Other, Friend",2'), "keys.csv logs date,name,serial")

for serial in (0, 3, 99999, 2 ** 31, 2 ** 32 - 1):
    k = jdkeys.mint(serial, secret)
    check(cpp(k) == serial == jdkeys.parse(k, secret), f"serial {serial}: Python mint, C++ and Python parse agree")
check(jdkeys.make_key(secret, 5) == jdkeys.mint(5, secret) == jdkeys.mint(5, bytes.fromhex(secret)), "make_key alias and bytes secret")

loose = key.lower().replace("-", " ").replace("0", "o").replace("1", "l")
check(cpp(loose) == 1 == jdkeys.parse(loose, secret), "case, spaces, O for 0 and L for 1 don't matter (both)")
for i in (0, 14, 28):  # start of the MAC, middle, serial
    wrong = key[:i] + ("2" if key[i] != "2" else "3") + key[i + 1:]
    check(cpp(wrong) is None and jdkeys.parse(wrong, secret) is None, f"one wrong char at {i}: both reject")
for bad in (key[:-1], key + "0", "", "UUUUU-UUUUU-UUUUU-UUUUU-UUUUU"):
    check(cpp(bad) is None and jdkeys.parse(bad, secret) is None, f"malformed {bad!r}: both reject")
check(jdkeys.parse(key, "00" * 32) is None, "Python: another secret rejects the key")

check(subprocess.run([checker, "--lockout"]).returncode == 0, "lockout checks")
with tempfile.TemporaryDirectory() as scratch:  # never the real license.txt
    env = dict(os.environ, JD_TEST_SCRATCH=scratch, HOME=scratch, LOCALAPPDATA=scratch)
    check(subprocess.run([checker, "--revoke", key], env=env).returncode == 0, "revoke checks")
    check(subprocess.run([checker, "--revoke", key], env=dict(env, JD_TEST_SCRATCH=scratch + "x")).returncode != 0,
          "revoke checks refuse a license.txt outside the scratch folder")

print("FAILED" if failed else "ALL PASSED")
sys.exit(1 if failed else 0)
