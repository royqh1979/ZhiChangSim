#!/usr/bin/env bash

set -euo pipefail

fail() {
    printf 'Error: %s\n' "$1" >&2
    exit 1
}

SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)"
PYTHON=""
OUTPUT_DIR=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            printf 'Usage: scripts/docs/build-site.sh [--python <FILE>] --output-dir <DIR>\n'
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
    ""|/|"$SOURCE_DIR") fail "Unsafe documentation output directory: $OUTPUT_DIR" ;;
esac

"$PYTHON" -c 'import material, mkdocs, mkdocs_static_i18n' \
    || fail "MkDocs Material and mkdocs-static-i18n are required; install docs/requirements.txt"
started=$SECONDS
NO_MKDOCS_2_WARNING=1 "$PYTHON" -m mkdocs build --quiet \
    --config-file "$SOURCE_DIR/mkdocs.yml" --site-dir "$OUTPUT_DIR"
"$PYTHON" "$SOURCE_DIR/scripts/docs/finalize_documentation.py" "$OUTPUT_DIR"
cp "$SOURCE_DIR/docs/website/assets/brand.svg" "$OUTPUT_DIR/assets/brand.svg"
printf 'Documentation time: %s s\n' "$((SECONDS - started))"
