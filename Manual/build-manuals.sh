#!/usr/bin/env bash
# Builds the user manual PDF of every language from the HTML sources.
# Prints "code bytes" for each language; a missing or empty file prints MISSING.
# Optional argument: only build the language codes that match this grep pattern.
set -uo pipefail

edge="${EDGE:-/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe}"
dir="$(cd "$(dirname "$0")" && pwd)"
out="$dir/pdf"
profile="${TEMP:-/tmp}/signalizer-manual-edge"

mkdir -p "$out"

for html in "$dir"/manual.html "$dir"/manual-*.html; do
    [ -f "$html" ] || continue

    base="$(basename "$html" .html)"
    code="${base#manual-}"
    [ "$base" = "manual" ] && code="en"

    target="$out/SIGNALIZER-User-Manual-$code.pdf"
    source_url="file:///$(cygpath -m "$html" | sed 's/ /%20/g')"

    if [ -n "${1:-}" ] && ! printf '%s' "$code" | grep -qE "$1"; then
        continue
    fi

    rm -f "$target"

    MSYS2_ARG_CONV_EXCL='*' "$edge" --headless=new --disable-gpu --no-first-run \
        --no-pdf-header-footer --virtual-time-budget=15000 \
        --user-data-dir="$(cygpath -m "$profile")" \
        --print-to-pdf="$(cygpath -m "$target")" \
        "$source_url" >/dev/null 2>&1

    size=$(stat -c%s "$target" 2>/dev/null || echo 0)
    if [ "$size" -lt 200000 ]; then
        echo "$code MISSING"
    else
        echo "$code $size"
    fi
done
