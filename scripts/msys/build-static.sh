#!/usr/bin/env bash

set -euo pipefail

print_help() {
    cat <<'EOF'
Usage:
  scripts/msys/build-static.sh --qt-dir <DIR> --mingw-dir <DIR>
    [--wix-dir <DIR>] [--pandoc <FILE>] [--build-dir <DIR>]
    [--output-dir <DIR>] [--clean] [--jobs <N>]

Build static Release executables with MinGW and package them as a WiX v3 MSI.
The WIX environment variable may be used instead of --wix-dir.
EOF
}

fail() {
    printf 'Error: %s\n' "$1" >&2
    exit 1
}

canonical_dir() {
    local path
    path="$(cygpath -u "$1")"
    [[ -d "$path" ]] || fail "Directory does not exist: $1"
    (cd "$path" && pwd -P)
}

absolute_path() {
    local path
    path="$(cygpath -u "$1")"
    if [[ "$path" != /* ]]; then
        path="$CALLER_DIR/$path"
    fi
    realpath -m "$path"
}

require_file() {
    [[ -f "$1" ]] || fail "Required file does not exist: $1"
}

canonical_file() {
    local path
    path="$(cygpath -u "$1")"
    require_file "$path"
    (cd "$(dirname "$path")" && printf '%s/%s\n' "$(pwd -P)" "$(basename "$path")")
}

check_static_executable() {
    local executable="$1"
    local imports
    local forbidden
    require_file "$executable"
    imports="$("$OBJDUMP" -p "$executable" | sed -n 's/^[[:space:]]*DLL Name:[[:space:]]*//p')"
    forbidden="$(printf '%s\n' "$imports" | grep -Ei '^(Qt5|libgcc|libstdc\+\+|libwinpthread).*\.dll' || true)"
    [[ -z "$forbidden" ]] || fail "Non-static runtime dependencies in $executable: $forbidden"
    printf 'PE dependencies for %s:\n' "$executable"
    printf '%s\n' "$imports" | sed 's/^/  /'
}

SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)"
CALLER_DIR="$(pwd -P)"
QT_DIR=""
MINGW_DIR=""
WIX_DIR="${WIX:-}"
PANDOC=""
BUILD_DIR="$SOURCE_DIR/build-mingw-static-release"
OUTPUT_DIR="$SOURCE_DIR/dist"
CLEAN=0
JOBS=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            print_help
            exit 0
            ;;
        --qt-dir|--mingw-dir|--wix-dir|--pandoc|--build-dir|--output-dir|--jobs)
            [[ $# -ge 2 ]] || fail "Missing value for $1"
            option="$1"
            value="$2"
            case "$option" in
                --qt-dir) QT_DIR="$value" ;;
                --mingw-dir) MINGW_DIR="$value" ;;
                --wix-dir) WIX_DIR="$value" ;;
                --pandoc) PANDOC="$value" ;;
                --build-dir) BUILD_DIR="$value" ;;
                --output-dir) OUTPUT_DIR="$value" ;;
                --jobs) JOBS="$value" ;;
            esac
            shift 2
            ;;
        -c|--clean)
            CLEAN=1
            shift
            ;;
        *)
            fail "Unknown argument: $1"
            ;;
    esac
done

[[ -n "$QT_DIR" ]] || { print_help >&2; fail "--qt-dir is required"; }
[[ -n "$MINGW_DIR" ]] || { print_help >&2; fail "--mingw-dir is required"; }
[[ -n "$WIX_DIR" ]] || { print_help >&2; fail "--wix-dir or WIX is required"; }
if [[ -n "$JOBS" && ! "$JOBS" =~ ^[1-9][0-9]*$ ]]; then
    fail "--jobs must be a positive integer"
fi

command -v cygpath >/dev/null || fail "cygpath is required"
command -v realpath >/dev/null || fail "realpath is required"
command -v cmake >/dev/null || fail "cmake is required"
command -v cpack >/dev/null || fail "cpack is required"

QT_DIR="$(canonical_dir "$QT_DIR")"
MINGW_DIR="$(canonical_dir "$MINGW_DIR")"
WIX_DIR="$(canonical_dir "$WIX_DIR")"
BUILD_DIR="$(absolute_path "$BUILD_DIR")"
OUTPUT_DIR="$(absolute_path "$OUTPUT_DIR")"

case "$BUILD_DIR" in
    ""|/|/[a-zA-Z]|"$SOURCE_DIR"|"$QT_DIR"|"$MINGW_DIR"|"$WIX_DIR")
        fail "Unsafe build directory: $BUILD_DIR"
        ;;
esac

if [[ -z "$JOBS" ]] && command -v nproc >/dev/null; then
    JOBS="$(nproc)"
fi

MAKE="$MINGW_DIR/bin/mingw32-make.exe"
CXX="$MINGW_DIR/bin/g++.exe"
OBJDUMP="$MINGW_DIR/bin/objdump.exe"
require_file "$MAKE"
require_file "$CXX"
require_file "$OBJDUMP"
require_file "$QT_DIR/bin/qmake.exe"
if [[ -z "$PANDOC" ]]; then
    PANDOC="$(command -v pandoc || true)"
fi
[[ -n "$PANDOC" ]] || fail "Pandoc is required; use --pandoc or add it to PATH"
PANDOC="$(canonical_file "$PANDOC")"
if [[ -f "$WIX_DIR/bin/candle.exe" && -f "$WIX_DIR/bin/light.exe" ]]; then
    WIX_BIN="$WIX_DIR/bin"
elif [[ -f "$WIX_DIR/candle.exe" && -f "$WIX_DIR/light.exe" ]]; then
    WIX_BIN="$WIX_DIR"
else
    fail "WiX v3 candle.exe and light.exe were not found under $WIX_DIR"
fi

export PATH="$MINGW_DIR/bin:$QT_DIR/bin:$WIX_BIN:$PATH"
export WIX="$(cygpath -m "$WIX_DIR")"

if [[ "$CLEAN" -eq 1 ]]; then
    cmake -E remove_directory "$BUILD_DIR"
fi
mkdir -p "$OUTPUT_DIR"

phase_started=$SECONDS
cmake -S "$SOURCE_DIR" -B "$BUILD_DIR" \
    -G "MinGW Makefiles" \
    -DCMAKE_MAKE_PROGRAM="$MAKE" \
    -DCMAKE_CXX_COMPILER="$CXX" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_DIR" \
    -DCMAKE_EXE_LINKER_FLAGS=-static \
    -DQDS_GENERATED_DOCUMENTATION_DIR="$BUILD_DIR/docs" \
    -DBUILD_TESTING=OFF
printf 'Configure time: %s s\n' "$((SECONDS - phase_started))"

phase_started=$SECONDS
parallel_args=(--parallel)
if [[ -n "$JOBS" ]]; then
    parallel_args+=("$JOBS")
fi
cmake --build "$BUILD_DIR" --target zhichangsim zhichangsim-ai "${parallel_args[@]}"
printf 'Compile/link time: %s s\n' "$((SECONDS - phase_started))"

phase_started=$SECONDS
check_static_executable "$BUILD_DIR/src/app/ZhiChangSim.exe"
check_static_executable "$BUILD_DIR/src/ai/zhichangsim-ai.exe"
printf 'PE check time: %s s\n' "$((SECONDS - phase_started))"

phase_started=$SECONDS
"$SOURCE_DIR/scripts/docs/build-html.sh" --pandoc "$PANDOC" --output-dir "$BUILD_DIR/docs"
printf 'Documentation time: %s s\n' "$((SECONDS - phase_started))"

app_version="$(sed -n 's/^#define QDS_APPLICATION_VERSION "\(.*\)"$/\1/p' "$BUILD_DIR/src/app/AppVersion.h")"
[[ "$app_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || fail "Unexpected application version: $app_version"
msi_path="$OUTPUT_DIR/ZhiChangSim-${app_version}-win64.msi"

phase_started=$SECONDS
cpack --config "$BUILD_DIR/CPackConfig.cmake" -G WIX -B "$OUTPUT_DIR"
[[ -s "$msi_path" ]] || fail "Expected MSI was not created: $msi_path"
printf 'CPack time: %s s\n' "$((SECONDS - phase_started))"
printf 'MSI: %s\nBytes: %s\n' "$msi_path" "$(wc -c < "$msi_path")"
