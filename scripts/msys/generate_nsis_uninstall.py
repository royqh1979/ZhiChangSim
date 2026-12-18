#!/usr/bin/env python3

import pathlib
import sys


COMPONENTS = ("MAIN", "EXAMPLES", "HELP", "AI")


def nsis_path(relative):
    text = relative.as_posix().replace("/", "\\")
    if any(character in text for character in ('"', "\n", "\r")):
        raise SystemExit(f"Unsafe installed path: {relative}")
    return text


def component_name(relative):
    parts = relative.parts
    if parts[0] == "examples":
        return "EXAMPLES"
    if parts[0] == "docs":
        return "HELP"
    if parts[0] == "skills" or relative.as_posix() == "zhichangsim-ai.exe":
        return "AI"
    return "MAIN"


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

    lines = []
    counts = {}
    for component in COMPONENTS:
        component_files = [path for path in files if component_name(path.relative_to(stage)) == component]
        component_directories = [path for path in directories
                                 if component_name(path.relative_to(stage)) == component]
        if not component_files:
            raise SystemExit(f"Missing staged component: {component}")
        lines.extend((f"!macro QDS_UNINSTALL_{component}",))
        lines.extend(f'    Delete "$INSTDIR\\{nsis_path(path.relative_to(stage))}"'
                     for path in component_files)
        for directory in sorted(component_directories,
                                key=lambda path: (len(path.parts), path.as_posix()), reverse=True):
            lines.append(f'    RMDir "$INSTDIR\\{nsis_path(directory.relative_to(stage))}"')
        lines.append("!macroend")
        lines.append("")
        counts[component] = len(component_files)

    output.write_text("\n".join(lines), encoding="utf-8")
    print(f"installed_files={len(files)} installed_directories={len(directories)}")
    print(" ".join(f"{component.lower()}_files={counts[component]}" for component in COMPONENTS))


if __name__ == "__main__":
    main()
