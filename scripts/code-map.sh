#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# What each UI source file is for, from its own header comment, so you can pick
# the one file to open instead of reading a whole folder.
#   scripts/code-map.sh              areas and their size
#   scripts/code-map.sh files        every module of one area (core, shell, or a domain)
#   scripts/code-map.sh -g trash     modules anywhere whose name or summary mentions a word
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../frontend/src"

# One line per module: path, lines, first sentence of the header comment
# (the .h's when it has one, else the .c's).
describe() {
    find "$@" -type f \( -name '*.c' -o -name '*.h' \) | sort | while IFS= read -r f; do
        case "$f" in
            *.h) [ -f "${f%.h}.c" ] && continue; h="" ;;
            *)   h="${f%.c}.h"; [ -f "$h" ] || h="" ;;
        esac
        awk -v f="$f" -v src="$f" '
            FILENAME == src { n++ }
            FNR == 1 { inc = 0 }
            done || /SPDX-License/ { next }
            !inc && /^\/\*/ { inc = 1; sub(/^\/\*[* ]*/, "") }
            inc {
                line = $0; end = index(line, "*/")
                if (end) line = substr(line, 1, end - 1)
                sub(/^ *\* ?/, "", line); sub(/ +$/, "", line)
                text = text (text == "" ? "" : " ") line
                if (end || text ~ /\.( |$)/ || length(text) > 130) { inc = 0; if (text != "") done = 1 }
            }
            END {
                if (match(text, /\.( |$)/)) text = substr(text, 1, RSTART)
                if (length(text) > 130) text = substr(text, 1, 127) "..."
                printf "%-44s %4d  %s\n", f, n, text
            }' ${h:+"$h"} "$f"
    done
}

case "${1:-}" in
    "")
        for d in core shell domains/*; do
            find "$d" -type f \( -name '*.c' -o -name '*.h' \) -exec cat {} + | wc -l | awk -v d="${d#domains/}" '{ printf "%-10s %6d lines\n", d, $1 }'
        done ;;
    -g) describe core shell domains | grep -i -- "${2:?word to look for}" ;;
    core|shell) describe "$1" ;;
    *)  [ -d "domains/$1" ] || { echo "no area '$1': core, shell, $(ls domains | tr '\n' ' ')" >&2; exit 1; }
        describe "domains/$1" ;;
esac
