#!/bin/bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: scripts/package.sh <version>" >&2
    exit 2
fi

VERSION="$1"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CC="${CC:-clang}"

case "$(uname -s)" in
    Darwin)
        TARGET="macos"
        FLAGS=(-arch arm64 -arch x86_64 -mmacosx-version-min=11.0)
        ;;
    Linux)
        TARGET="linux-$(uname -m)"
        FLAGS=(-static)
        ;;
    *)
        echo "Packaging isn't supported on $(uname -s)." >&2
        exit 1
        ;;
esac

OUTPUT="$ROOT/build/release"
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/syger-package.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT
PACKAGE="$STAGE/syger"

mkdir -p "$OUTPUT" "$PACKAGE/build" "$PACKAGE/compiler" "$PACKAGE/scripts"
"$CC" -Wall -Wextra -std=gnu17 -O2 "${FLAGS[@]}" "$ROOT"/compiler/*.c -o "$PACKAGE/build/syger" -lm
cp "$ROOT/compiler/data.c" "$ROOT/compiler/data.h" "$PACKAGE/compiler/"
cp "$ROOT/scripts/syger" "$ROOT/scripts/sygerc" "$PACKAGE/scripts/"
cp -R "$ROOT/selfhost" "$ROOT/examples" "$PACKAGE/"
cp "$ROOT/install.sh" "$ROOT/README.md" "$ROOT/LICENSE" "$PACKAGE/"
echo "$VERSION" > "$PACKAGE/VERSION"

COPYFILE_DISABLE=1 tar -czf "$OUTPUT/syger-$TARGET.tar.gz" --exclude .DS_Store -C "$STAGE" syger
echo "$OUTPUT/syger-$TARGET.tar.gz"
