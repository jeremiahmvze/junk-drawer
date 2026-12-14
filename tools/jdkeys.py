#!/usr/bin/env python3
"""License keys for Jeremiah's Junk Drawer. Same logic as Source/JDLicense.h (tools/test_keys.py checks they agree).

Import (stdlib only, no side effects):
    mint(serial, secret) -> "XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"   the caller picks the serial
    parse(key, secret)   -> serial (int) or None if the key is wrong
secret: the hex text of ~/.config/junk-drawer/key-secret, or raw bytes. serial: 0..2**32-1, unique per person.
Revoke a key by adding its serial to "revoked" in junk-drawer's manifest.json.

CLI: tools/make-key "Their Name"  (= python3 tools/jdkeys.py "Their Name")
    Prints a key and appends date,name,serial to ~/.config/junk-drawer/keys.csv; serial = highest there + 1.
    First run makes the secret ~/.config/junk-drawer/key-secret (mode 600; never commit it).
    Builds need the same secret: cmake -DJD_LICENSE_SECRET=$(cat ~/.config/junk-drawer/key-secret)
    JD_KEYS_DIR overrides ~/.config/junk-drawer (tests use it)."""
import csv, datetime, hashlib, hmac, os, secrets, sys
from pathlib import Path

ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"  # Crockford base32: no I L O U
# Key = 125 bits: the first 93 bits of HMAC-SHA256(secret, "jd-key-v1" + serial as 4 big-endian bytes), then the serial.
# ponytail: embedded-secret HMAC, extractable by a cracker; upgrade to signed keys (juce::RSAKey) or a licensing service before real sales


def _secret(secret):
    return bytes.fromhex(secret.strip()) if isinstance(secret, str) else secret


def _mac93(secret, serial):
    mac = hmac.new(_secret(secret), b"jd-key-v1" + serial.to_bytes(4, "big"), hashlib.sha256).digest()
    return int.from_bytes(mac[:12], "big") >> 3


def mint(serial, secret):
    if not 0 <= serial < 2 ** 32:
        raise ValueError("serial must fit in 32 bits")
    bits = _mac93(secret, serial) << 32 | serial
    chars = "".join(ALPHABET[(bits >> (5 * (24 - i))) & 31] for i in range(25))
    return "-".join(chars[i:i + 5] for i in range(0, 25, 5))


def parse(key, secret):
    """Dashes, spaces and case don't matter; O reads as 0, I and L as 1."""
    s = "".join(key.split()).replace("-", "").upper().replace("O", "0").replace("I", "1").replace("L", "1")
    if len(s) != 25 or any(c not in ALPHABET for c in s):
        return None
    bits = 0
    for c in s:
        bits = bits << 5 | ALPHABET.index(c)
    serial = bits & 0xFFFFFFFF
    return serial if hmac.compare_digest((bits >> 32).to_bytes(12, "big"), _mac93(secret, serial).to_bytes(12, "big")) else None


def make_key(secret, serial):
    """Same as mint(serial, secret)."""
    return mint(serial, secret)


def load_secret(d):
    f = d / "key-secret"
    if not f.exists():
        d.mkdir(parents=True, exist_ok=True)
        fd = os.open(f, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        os.write(fd, (secrets.token_hex(32) + "\n").encode())
        os.close(fd)
        print(f"made a new secret in {f}: rebuild the plugins with it", file=sys.stderr)
    return f.read_text().strip()


def main():
    if len(sys.argv) != 2 or not sys.argv[1].strip():
        sys.exit('usage: tools/make-key "Their Name"')
    name = sys.argv[1].strip()
    d = Path(os.environ.get("JD_KEYS_DIR") or Path.home() / ".config" / "junk-drawer")
    secret = load_secret(d)
    log = d / "keys.csv"
    rows = list(csv.reader(log.open())) if log.exists() else []
    serial = max((int(r[2]) for r in rows if len(r) == 3 and r[2].isdigit()), default=0) + 1
    key = mint(serial, secret)
    with log.open("a", newline="") as f:
        csv.writer(f).writerow([datetime.date.today().isoformat(), name, serial])
    print(key)


if __name__ == "__main__":
    main()
