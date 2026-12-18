#!/usr/bin/env python3

import html.parser
import pathlib
import sys
import urllib.parse


class Links(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.targets = []

    def handle_starttag(self, tag, attrs):
        for name, value in attrs:
            if name in ("href", "src") and value:
                self.targets.append(value)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: check_documentation.py <PACKAGE_ROOT>")
    root = pathlib.Path(sys.argv[1]).resolve()
    documents = [
        root / "docs" / language / f"{name}.html"
        for language in ("zh-CN", "en")
        for name in ("user-guide", "modeling-reference")
    ]
    documents.append(root / "examples" / "README.md")
    for path in documents:
        if not path.is_file() or path.stat().st_size == 0:
            raise SystemExit(f"Missing documentation payload: {path}")
    link_count = 0
    for path in documents[:4]:
        parser = Links()
        parser.feed(path.read_text(encoding="utf-8"))
        for target in parser.targets:
            parsed = urllib.parse.urlparse(target)
            if parsed.scheme or target.startswith("#") or not parsed.path:
                continue
            resolved = (path.parent / urllib.parse.unquote(parsed.path)).resolve()
            if root not in resolved.parents or not resolved.is_file():
                raise SystemExit(f"Broken local link in {path}: {target}")
            link_count += 1
    if not (root / "docs" / "guide.css").is_file():
        raise SystemExit("Missing guide.css")
    if not (root / "skills" / "zhichangsim-modeling" / "SKILL.md").is_file():
        raise SystemExit("Missing modeling skill")
    qds_count = len(list((root / "examples").glob("*.qds")))
    if qds_count < 14 or not (root / "examples" / "external-sales.csv").is_file():
        raise SystemExit("Incomplete examples payload")
    print(f"html=4 links={link_count} qds={qds_count} skill=1")


if __name__ == "__main__":
    main()
