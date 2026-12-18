#!/usr/bin/env bash
# Usage: [JD_FROM_DIR=<folder>] tools/publish.sh [--dry-run] <id> <version>
# Pulls build artifacts <id>-<version>-* from jeremiahmvze/<id> (or JD_FROM_DIR), leak-scans, releases on junk-drawer, updates manifest.json.
set -euo pipefail

DRY=0
[ "${1:-}" = "--dry-run" ] && { DRY=1; shift; }
[ $# -eq 2 ] || { echo "usage: $0 [--dry-run] <id> <version>" >&2; exit 2; }
ID=$1 VER=$2
SRC="jeremiahmvze/$ID"
HUB="jeremiahmvze/junk-drawer"
ROOT=$(git rev-parse --show-toplevel)
if [ "$ID" = junk-drawer ]; then TAG="v$VER" LATEST=true; else TAG="$ID-v$VER" LATEST=false; fi
TITLE="$(jq -r --arg id "$ID" 'if $id=="junk-drawer" then "Junk Drawer" else (.products[]|select(.id==$id)|.name) end' "$ROOT/manifest.json") $VER"

TMP=$(mktemp -d)
MNT=()
cleanup() {
  for m in ${MNT[@]+"${MNT[@]}"}; do hdiutil detach "$m" -quiet -force 2>/dev/null || true; done
  rm -rf "$TMP"
}
trap cleanup EXIT
die() { echo "error: $*" >&2; exit 1; }

command -v gh >/dev/null || die "gh not installed"
command -v jq >/dev/null || die "jq not installed"
# private strings to scan for, one ERE line, kept outside the repo
LEAKS="${JD_LEAK_FILE:-$HOME/.config/junk-drawer/leak-pattern}"
[ -s "$LEAKS" ] || die "missing leak pattern file $LEAKS"
PATTERN=$(head -n1 "$LEAKS")
gh release view "$TAG" -R "$HUB" >/dev/null 2>&1 && die "release $TAG already exists on $HUB"

mkdir "$TMP/out"
if [ -n "${JD_FROM_DIR:-}" ]; then
  # local builds (e.g. when CI can't upload artifacts): take <id>-<version>-* from this folder
  RUN="local:$JD_FROM_DIR"
  cp "$JD_FROM_DIR"/"$ID-$VER"-* "$TMP/out/" || die "no $ID-$VER-* in $JD_FROM_DIR"
else
  # newest successful build.yml run that has artifacts for this id/version
  RUN=""
  for r in $(gh run list -R "$SRC" -w build.yml -s success -L 20 --json databaseId -q '.[].databaseId'); do
    n=$(gh api "repos/$SRC/actions/artifacts?per_page=100" --paginate -q \
        ".artifacts[] | select(.workflow_run.id==$r and .expired==false and (.name|startswith(\"$ID-$VER-\"))) | .name" | wc -l)
    [ "$n" -gt 0 ] && { RUN=$r; break; }
  done
  [ -n "$RUN" ] || die "no successful build.yml run in $SRC has artifacts $ID-$VER-*"

  DL="$TMP/dl"; mkdir "$DL"
  gh run download "$RUN" -R "$SRC" -p "$ID-$VER-*" -D "$DL"
  # each artifact lands in its own dir named after it; flatten
  find "$DL" -type f -exec mv {} "$TMP/out/" \;
fi
OUT="$TMP/out"
ls "$OUT"
ls "$OUT"/"$ID-$VER"-mac.* >/dev/null 2>&1 || die "missing $ID-$VER-mac.* in run $RUN"

# leak scan
SCAN="$TMP/scan"; mkdir "$SCAN"
for f in "$OUT"/*; do
  b=$(basename "$f")
  case "$f" in
    *.zip) mkdir "$SCAN/$b" && ditto -x -k "$f" "$SCAN/$b" ;;
    *.dmg) mkdir "$SCAN/$b" && hdiutil attach -readonly -nobrowse -mountpoint "$SCAN/$b" "$f" -quiet && MNT+=("$SCAN/$b") ;;
    *.exe) cp "$f" "$SCAN/" ;;
  esac
done
if HITS=$(grep -rli --binary-files=binary -E "$PATTERN" "$SCAN" 2>/dev/null) && [ -n "$HITS" ]; then
  echo "LEAK: personal strings found in:" >&2; echo "$HITS" >&2; exit 1
fi
echo "leak scan clean"

# manifest asset entries
WIN=$(ls "$OUT"/"$ID-$VER"-win.zip "$OUT"/"$ID-$VER"-win.exe 2>/dev/null | head -n1 || true)
MAC="$OUT/$ID-$VER-mac.zip"
[ -f "$MAC" ] || die "need $ID-$VER-mac.zip"
asset() { # file -> json
  jq -n --arg u "https://github.com/$HUB/releases/download/$TAG/$(basename "$1")" \
        --arg s "$(shasum -a 256 "$1" | cut -d' ' -f1)" --argjson z "$(stat -f%z "$1")" '{url:$u,sha256:$s,size:$z}'
}
M="$ROOT/manifest.json"
if [ "$ID" = junk-drawer ]; then SEL='.installer'; else
  jq -e --arg id "$ID" 'any(.products[]; .id==$id)' "$M" >/dev/null \
    || die "no product '$ID' in manifest.json; add an entry with name/blurb/requires first"
  SEL=".products[] | select(.id==\"$ID\")"
fi
# Windows is optional only for Mac-only products (no win asset in the manifest yet, e.g. send-to-uvr)
if [ -z "$WIN" ]; then
  jq -e "($SEL) | .assets.win // empty" "$M" >/dev/null && die "need $ID-$VER-win.(zip|exe): $ID ships for Windows"
  ASSETS=$(jq -n --argjson m "$(asset "$MAC")" '{mac:$m}')
else
  ASSETS=$(jq -n --argjson w "$(asset "$WIN")" --argjson m "$(asset "$MAC")" '{win:$w,mac:$m}')
fi
NEW=$(jq --arg v "$VER" --argjson a "$ASSETS" "($SEL) |= (.version=\$v | .assets=\$a)" "$M")

if [ $DRY -eq 1 ]; then echo "dry run: would release $TAG and write manifest:"; diff <(cat "$M") <(echo "$NEW") || true; exit 0; fi

if [ "$ID" = junk-drawer ]; then
  HOW="Download the **.exe** (Windows) or the **.dmg** (Mac)."
else
  HOW="Install this through Junk Drawer rather than downloading the files by hand."
fi
gh release create "$TAG" "$OUT"/* -R "$HUB" --title "$TITLE" --latest="$LATEST" --notes "$(cat <<NOTES
$HOW

These builds are **unsigned**, so the OS will warn you the first time.

- **Windows:** SmartScreen says "Windows protected your PC". Click **More info**, then **Run anyway**.
- **Mac:** Open the app once (it will be blocked), then go to System Settings, Privacy & Security, and click **Open Anyway**.
NOTES
)"

echo "$NEW" > "$M"
git -C "$ROOT" add manifest.json
git -C "$ROOT" commit -m "Publish $ID $VER

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>" -- manifest.json
git -C "$ROOT" push
