#!/usr/bin/env python3

import pathlib
import sys


def nsis_path(relative):
    text = relative.as_posix().replace("/", "\\")
    if any(character in text for character in ('"', "\n", "\r")):
        raise SystemExit(f"Unsafe installed path: {relative}")
    return text


def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: generate_nsis_uninstall.py <STAGE_DIRECTORY> <OUTPUT_INCLUDE>")
    stage = pathlib.Path(sys.argv[1]).resolve()
    output = pathlib.Path(sys.argv[2]).resolve()
    if not stage.is_dir():
        raise SystemExit(f"Missing staging directory: {stage}")
    files = sorted((path for path in stage.rglob("*") if path.is_file()),
                   key=lambda path: path.relative_to(stage).as_posix())
    if not files:
        raise SystemExit("The staging directory is empty")
    directories = {parent for path in files for parent in path.parents if parent != stage and stage in parent.parents}
    lines = [f'Delete "$INSTDIR\\{nsis_path(path.relative_to(stage))}"' for path in files]
    for directory in sorted(directories, key=lambda path: (len(path.parts), path.as_posix()), reverse=True):
        lines.append(f'RMDir "$INSTDIR\\{nsis_path(directory.relative_to(stage))}"')
    output.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"installed_files={len(files)} installed_directories={len(directories)}")


if __name__ == "__main__":
    main()
