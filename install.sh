#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET="$ROOT/scripts/syger"

on_path() {
    [[ ":$PATH:" == *":$1:"* ]]
}

DIRECTORY="${SYGER_BIN_DIR:-}"
if [[ -z "$DIRECTORY" ]]; then
    DIRECTORY="$HOME/.local/bin"
    for candidate in "$HOME/.local/bin" /opt/homebrew/bin /usr/local/bin; do
        if on_path "$candidate" && [[ -d "$candidate" && -w "$candidate" ]]; then
            DIRECTORY="$candidate"
            break
        fi
    done
fi

COMMAND="$DIRECTORY/syger"
if [[ -e "$COMMAND" && ! -L "$COMMAND" ]]; then
    echo "$COMMAND already exists and isn't a link, so it was left alone." >&2
    exit 1
fi

"$TARGET" "$ROOT/examples/hello.sg" > /dev/null
mkdir -p "$DIRECTORY"
ln -sfn "$TARGET" "$COMMAND"
echo "Installed: $COMMAND"

if on_path "$DIRECTORY"; then
    echo "Try it: syger $ROOT/examples/hello.sg"
else
    echo "Add it to your PATH by putting this line in ~/.zshrc or ~/.bashrc:"
    echo "  export PATH=\"$DIRECTORY:\$PATH\""
fi
