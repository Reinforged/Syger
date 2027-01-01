#!/bin/bash
set -euo pipefail

ARCHIVE="$(cd "$(dirname "$1")" && pwd)"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/syger-package-test.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
export HOME="$WORK/home" SYGER_BIN_DIR="$WORK/bin" SYGER_DOWNLOADS="file://$ARCHIVE"
mkdir -p "$HOME"
cd "$ROOT"

CC=no-compiler "$ROOT/scripts/get.sh" > /dev/null
CC=no-compiler "$ROOT/scripts/get.sh" > /dev/null
SYGER="$WORK/bin/syger"

CC=no-compiler "$SYGER" version
CC=no-compiler "$SYGER" tests/selfhost/features.sg | cmp tests/selfhost/features.expected.txt -
CC=no-compiler "$SYGER" tests/selfhost/modules.sg | cmp tests/selfhost/modules.expected.txt -
"$SYGER" build tests/selfhost/modules.sg -o "$WORK/modules" > /dev/null
"$WORK/modules" | cmp tests/selfhost/modules.expected.txt -
echo "Package tests passed."
