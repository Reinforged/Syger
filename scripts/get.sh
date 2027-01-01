#!/bin/bash
set -euo pipefail

main() {
    local target base folder work
    case "$(uname -s)-$(uname -m)" in
        Darwin-*) target="macos" ;;
        Linux-x86_64) target="linux-x86_64" ;;
        Linux-aarch64) target="linux-aarch64" ;;
        *)
            echo "There is no Syger download for $(uname -s) $(uname -m)." >&2
            echo "You can build it from source: https://github.com/Reinforged/Syger" >&2
            exit 1
            ;;
    esac

    base="${SYGER_DOWNLOADS:-https://github.com/Reinforged/Syger/releases/latest/download}"
    folder="$HOME/.syger"
    if [[ -e "$folder" && ! -f "$folder/scripts/syger" ]]; then
        echo "$folder already exists and isn't a Syger install, so it was left alone." >&2
        exit 1
    fi

    work="$(mktemp -d "$HOME/.syger-download.XXXXXX")"
    trap "rm -rf '$work'" EXIT
    echo "Downloading Syger..."
    curl -fsSL "$base/syger-$target.tar.gz" -o "$work/syger.tar.gz"
    tar -xzf "$work/syger.tar.gz" -C "$work"
    "$work/syger/build/syger" "$work/syger/examples/hello.sg" > /dev/null

    if [[ -e "$folder" ]]; then
        mv "$folder" "$work/previous"
    fi
    mv "$work/syger" "$folder"
    "$folder/install.sh"
}

main
