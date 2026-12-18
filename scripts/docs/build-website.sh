#!/usr/bin/env bash

set -euo pipefail

fail() {
    printf 'Error: %s\n' "$1" >&2
    exit 1
}

SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)"
WEBSITE_DIR="$SOURCE_DIR/docs/website"
PYTHON=""
OUTPUT_DIR=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            printf 'Usage: scripts/docs/build-website.sh [--python <FILE>] --output-dir <EMPTY_DIR>\n'
            exit 0
            ;;
        --python|--output-dir)
            [[ $# -ge 2 ]] || fail "Missing value for $1"
            if [[ "$1" == "--python" ]]; then
                PYTHON="$2"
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
if [[ -z "$PYTHON" ]]; then
    PYTHON="$(command -v python || true)"
fi
[[ -n "$PYTHON" ]] || fail "Python is required; use --python or add it to PATH"
PYTHON="$(cygpath -u "$PYTHON")"
[[ -f "$PYTHON" ]] || fail "Python executable does not exist: $PYTHON"
OUTPUT_DIR="$(realpath -m "$(cygpath -u "$OUTPUT_DIR")")"
case "$OUTPUT_DIR" in
    ""|/|"$SOURCE_DIR"|"$WEBSITE_DIR"|"$WEBSITE_DIR"/*) fail "Unsafe website output directory: $OUTPUT_DIR" ;;
esac
if [[ -d "$OUTPUT_DIR" && -n "$(ls -A "$OUTPUT_DIR")" ]]; then
    fail "Website output directory must be empty: $OUTPUT_DIR"
fi
mkdir -p "$OUTPUT_DIR"

QDS_WEBSITE_ROOT=../../ "$SOURCE_DIR/scripts/docs/build-site.sh" --python "$PYTHON" --output-dir "$OUTPUT_DIR/docs"

for page in index modeling examples ai project; do
    cp "$WEBSITE_DIR/$page.html" "$OUTPUT_DIR/$page.html"
    mkdir -p "$OUTPUT_DIR/zh-CN"
    cp "$WEBSITE_DIR/zh-CN/$page.html" "$OUTPUT_DIR/zh-CN/$page.html"
done
cp "$WEBSITE_DIR/styles.css" "$WEBSITE_DIR/script.js" "$OUTPUT_DIR/"
cp -R "$WEBSITE_DIR/assets" "$OUTPUT_DIR/assets"

mkdir -p "$OUTPUT_DIR/examples"
cp "$SOURCE_DIR"/examples/*.qds "$OUTPUT_DIR/examples/"
cp "$SOURCE_DIR"/examples/*.csv "$OUTPUT_DIR/examples/"

printf 'Website output: %s\n' "$OUTPUT_DIR"
printf 'Marketing pages: 10; documentation pages: %s; examples: %s\n' \
    "$(find "$OUTPUT_DIR/docs" -name '*.html' -type f | wc -l)" \
    "$(find "$OUTPUT_DIR/examples" -name '*.qds' -type f | wc -l)"
