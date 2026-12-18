#!/usr/bin/env python3

import html.parser
import pathlib
import re
import sys
import urllib.parse


class DocumentLinks(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.targets = []
        self.hrefs = set()
        self.navigation_toggles = 0

    def handle_starttag(self, tag, attrs):
        attributes = dict(attrs)
        if attributes.get("class") and "md-nav__toggle" in attributes["class"]:
            self.navigation_toggles += 1
        for name, value in attrs:
            if name in ("href", "src") and value:
                self.targets.append((tag, name, value))
                if name == "href":
                    self.hrefs.add(value)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: check_documentation.py <PACKAGE_ROOT>")
    root = pathlib.Path(sys.argv[1]).resolve()
    documents = sorted((root / "docs").rglob("*.html"))
    required = [
        root / "docs" / language / f"{name}.html"
        for language in ("zh-CN", "en")
        for name in ("user-guide", "modeling-reference", "causal-analysis")
    ]
    required.extend([root / "examples" / "README.md", root / "README.md"])
    for path in required:
        if not path.is_file() or path.stat().st_size == 0:
            raise SystemExit(f"Missing documentation payload: {path}")
    if len(documents) < 22:
        raise SystemExit(f"Incomplete HTML site: {len(documents)} pages")

    link_count = 0
    remote_resource_errors = []
    for path in documents:
        parser = DocumentLinks()
        parser.feed(path.read_text(encoding="utf-8"))
        if path.parent.name in ("en", "zh-CN") and path.name != "404.html":
            if parser.navigation_toggles < 1:
                raise SystemExit(f"Missing collapsible navigation in {path}")
            if not any('hreflang="en"' in line for line in path.read_text(encoding="utf-8").splitlines()):
                raise SystemExit(f"Missing language switcher in {path}")
        for tag, attribute, target in parser.targets:
            parsed = urllib.parse.urlparse(target)
            if parsed.scheme in ("http", "https"):
                if attribute == "src" or tag in ("link", "script", "img", "source"):
                    remote_resource_errors.append(f"{path}: {target}")
                continue
            if parsed.scheme or target.startswith(("#", "data:", "javascript:")) or not parsed.path:
                continue
            if target.startswith(("/", "\\")):
                raise SystemExit(f"Root-relative offline link in {path}: {target}")
            resolved = (path.parent / urllib.parse.unquote(parsed.path)).resolve()
            if root not in resolved.parents or not resolved.is_file():
                raise SystemExit(f"Broken local link in {path}: {target}")
            link_count += 1
    if remote_resource_errors:
        raise SystemExit("Remote documentation resources:\n" + "\n".join(remote_resource_errors))

    for path in (root / "docs").rglob("*.css"):
        text = path.read_text(encoding="utf-8")
        if re.search(r"(@import|url\()\s*['\"]?https?://", text, re.IGNORECASE):
            raise SystemExit(f"Remote CSS resource in {path}")
    feature_coverage = {
        "en": ["Model Parameters", "Parameter Panel", "Live simulation", "Interactive simulation",
               "Manage Runs", "Compare Parameters", "Causes Tree", "Uses Tree", "Causal Chain",
               "Causes Strip", "Loop Analysis", "Units Check", "Monte Carlo", "Sensitivity",
               "Lookup", "Data", "Arrays", "Macros", "Assertions"],
        "zh-CN": ["模型参数", "参数面板", "实时仿真", "交互式仿真", "管理 Run", "参数比较",
                  "因果树", "使用树", "因果链", "原因图", "回路分析", "单位检查", "蒙特卡洛",
                  "敏感性", "查表", "数据", "数组", "宏", "断言"]
    }
    for language, terms in feature_coverage.items():
        text = (root / "docs" / language / "user-guide.html").read_text(encoding="utf-8")
        missing = [term for term in terms if term not in text]
        if missing:
            raise SystemExit(f"Missing feature introduction in {language}: {missing}")
    if not (root / "docs" / "assets" / "docs.css").is_file():
        raise SystemExit("Missing local documentation stylesheet")
    readme = root / "README.md"
    readme_links = 0
    for target in re.findall(r"\[[^\]]+\]\(([^)]+)\)", readme.read_text(encoding="utf-8")):
        parsed = urllib.parse.urlparse(target)
        if parsed.scheme or target.startswith("#"):
            continue
        resolved = (readme.parent / urllib.parse.unquote(parsed.path)).resolve()
        if root not in resolved.parents and resolved != root:
            raise SystemExit(f"README link leaves package: {target}")
        if not resolved.exists():
            raise SystemExit(f"Broken README link: {target}")
        readme_links += 1
    if not (root / "skills" / "zhichangsim-modeling" / "SKILL.md").is_file():
        raise SystemExit("Missing modeling skill")
    qds_count = len(list((root / "examples").glob("*.qds")))
    if qds_count < 14 or not (root / "examples" / "external-sales.csv").is_file():
        raise SystemExit("Incomplete examples payload")
    print(f"html={len(documents)} links={link_count} readme_links={readme_links} qds={qds_count} skill=1")


if __name__ == "__main__":
    main()
