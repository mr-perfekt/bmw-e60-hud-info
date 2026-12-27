#!/bin/sh
# Packs build/INF into the release's two archives, one that installs and one that removes.
#
# Usage: stick/make-zips.sh VERSION
set -eu

VERSION=${1:?usage: make-zips.sh VERSION}
HERE=$(cd "$(dirname "$0")/.." && pwd)
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

for KIND in install remove; do
    mkdir "$STAGE/$KIND"
    python3 -I "$HERE/tools/copiescr.py" "$HERE/stick/copie_scr.plain.sh" "$STAGE/$KIND/copie_scr.sh"
    cp "$HERE/LICENSE" "$STAGE/$KIND/LICENSE.TXT"
done

mkdir "$STAGE/install/INF"
cp -X "$HERE/build/INF/"* "$STAGE/install/INF/"
: > "$STAGE/remove/NOINFO.TXT"

for KIND in install remove; do
    ZIP="$HERE/build/bmw-e60-hud-info-$VERSION-$KIND.zip"
    rm -f "$ZIP"
    (cd "$STAGE/$KIND" && zip -q -X -r "$ZIP" .)
    unzip -l "$ZIP"
done
