#!/usr/bin/env bash

set -euo pipefail

fail() {
    printf 'Error: %s\n' "$1" >&2
    exit 1
}

SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)"
PANDOC=""
OUTPUT_DIR=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            printf 'Usage: scripts/docs/build-html.sh [--pandoc <FILE>] --output-dir <DIR>\n'
            exit 0
            ;;
        --pandoc|--output-dir)
            [[ $# -ge 2 ]] || fail "Missing value for $1"
            if [[ "$1" == "--pandoc" ]]; then
                PANDOC="$2"
            else
                OUTPUT_DIR="$2"
            fi
            shift 2
            ;;
        *)
            fail "Unknown argument: $1"
            ;;
    esac
done

[[ -n "$OUTPUT_DIR" ]] || fail "--output-dir is required"
if [[ -z "$PANDOC" ]]; then
    PANDOC="$(command -v pandoc || true)"
fi
[[ -n "$PANDOC" ]] || fail "Pandoc is required"
PANDOC="$(cygpath -u "$PANDOC")"
[[ -f "$PANDOC" ]] || fail "Pandoc executable does not exist: $PANDOC"
OUTPUT_DIR="$(realpath -m "$(cygpath -u "$OUTPUT_DIR")")"

for language in zh-CN en; do
    for document in user-guide modeling-reference; do
        input="$SOURCE_DIR/docs/guide/$language/$document.md"
        [[ -f "$input" ]] || fail "Missing document source: $input"
        mkdir -p "$OUTPUT_DIR/$language"
        started=$SECONDS
        "$PANDOC" "$input" --standalone --toc --mathml \
            --metadata "lang=$language" --css=../guide.css \
            --output="$OUTPUT_DIR/$language/$document.html"
        [[ -s "$OUTPUT_DIR/$language/$document.html" ]] || fail "Empty HTML output: $language/$document.html"
        printf 'Document: %s/%s.html\nTime: %s s\nBytes: %s\n' "$language" "$document" \
            "$((SECONDS - started))" "$(wc -c < "$OUTPUT_DIR/$language/$document.html")"
    done
done

cp "$SOURCE_DIR/docs/guide/guide.css" "$OUTPUT_DIR/guide.css"
if grep -ER '(src|href)="https?://' "$OUTPUT_DIR" --include='*.html' --include='*.css'; then
    fail "Remote HTML assets are not allowed"
fi
