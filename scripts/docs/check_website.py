#!/usr/bin/env python3

import html.parser
import pathlib
import re
import sys
import urllib.parse


PAGES = ("index", "modeling", "examples", "ai", "project")


class SitePage(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids = set()
        self.targets = []
        self.anchors = []
        self.images = []
        self.lang = ""
        self.alternates = []
        self.language_switches = []
        self.current_pages = 0
        self.iframes = 0
        self.headings = {"h1": [], "h2": [], "h3": []}
        self.platforms = {}
        self._heading_tag = None
        self._heading_parts = []
        self._platform_name = None
        self._platform_depth = 0
        self._platform_parts = []

    def handle_starttag(self, tag, attrs):
        attributes = dict(attrs)
        if self._platform_name is not None:
            self._platform_depth += 1
        if tag == "article" and attributes.get("data-platform"):
            self._platform_name = attributes["data-platform"]
            self._platform_depth = 1
            self._platform_parts = []
        if tag in self.headings:
            self._heading_tag = tag
            self._heading_parts = []
        if tag == "html":
            self.lang = attributes.get("lang", "")
        if attributes.get("id"):
            self.ids.add(attributes["id"])
        if attributes.get("aria-current") == "page":
            self.current_pages += 1
        if tag == "iframe":
            self.iframes += 1
        if tag == "img":
            self.images.append(attributes)
        if tag == "link" and attributes.get("rel") == "alternate":
            self.alternates.append(attributes)
        if tag == "a":
            self.anchors.append(attributes)
        if tag == "a" and "data-language-switch" in attributes:
            self.language_switches.append(attributes.get("href", ""))
        for name, value in attrs:
            if name in ("href", "src", "srcset") and value:
                self.targets.append((tag, name, value))

    def handle_data(self, data):
        if self._heading_tag is not None:
            self._heading_parts.append(data)
        if self._platform_name is not None:
            self._platform_parts.append(data)

    def handle_endtag(self, tag):
        if tag == self._heading_tag:
            self.headings[tag].append(" ".join("".join(self._heading_parts).split()))
            self._heading_tag = None
            self._heading_parts = []
        if self._platform_name is not None:
            self._platform_depth -= 1
            if self._platform_depth == 0:
                self.platforms[self._platform_name] = " ".join("".join(self._platform_parts).split())
                self._platform_name = None
                self._platform_parts = []


def fail(message):
    raise SystemExit(message)


def local_path(page, target):
    parsed = urllib.parse.urlparse(target)
    path = urllib.parse.unquote(parsed.path)
    return (page.parent / path).resolve(), urllib.parse.unquote(parsed.fragment)


def anchors_with_class(parser, class_name):
    return [anchor for anchor in parser.anchors
            if class_name in anchor.get("class", "").split()]


def require_safe_external(anchor, expected_url, description):
    relations = set(anchor.get("rel", "").split())
    if (anchor.get("href") != expected_url or anchor.get("target") != "_blank"
            or not {"noopener", "noreferrer"}.issubset(relations)):
        fail(f"Unsafe or incorrect {description}: {anchor}")


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: check_website.py <SITE_DIRECTORY>")
    root = pathlib.Path(sys.argv[1]).resolve()
    if not root.is_dir():
        fail(f"Website directory does not exist: {root}")

    marketing = [root / f"{name}.html" for name in PAGES]
    marketing += [root / "zh-CN" / f"{name}.html" for name in PAGES]
    for path in marketing:
        if not path.is_file():
            fail(f"Missing marketing page: {path}")
    for path in (root / "documentation.html", root / "zh-CN" / "documentation.html"):
        if path.exists():
            fail(f"Removed documentation landing page is present: {path}")

    required_docs = [
        root / "docs" / language / f"{name}.html"
        for language in ("en", "zh-CN")
        for name in ("index", "user-guide", "modeling", "causal-analysis", "runs",
                     "parameters", "experiments", "data-arrays", "advanced",
                     "troubleshooting", "modeling-reference")
    ]
    for path in required_docs:
        if not path.is_file() or path.stat().st_size == 0:
            fail(f"Missing complete documentation page: {path}")
    documents = sorted((root / "docs").rglob("*.html"))
    if len(documents) < 22:
        fail(f"Incomplete documentation site: {len(documents)} pages")
    if len(list((root / "examples").glob("*.qds"))) != 15:
        fail("The combined website must contain all 15 QDS examples")
    if not (root / "examples" / "external-sales.csv").is_file():
        fail("Missing external-sales.csv")

    html_files = sorted(root.rglob("*.html"))
    parsed_pages = {}
    link_count = 0
    for path in html_files:
        parser = SitePage()
        text = path.read_text(encoding="utf-8")
        parser.feed(text)
        parsed_pages[path] = parser
        if not parser.lang:
            fail(f"Missing HTML language: {path}")
        if parser.iframes:
            fail(f"iframe is not allowed: {path}")
        for image in parser.images:
            if "alt" not in image:
                fail(f"Image without alt in {path}: {image.get('src', '')}")
        for tag, attribute, target in parser.targets:
            parsed = urllib.parse.urlparse(target)
            if parsed.scheme in ("http", "https"):
                if attribute in ("src", "srcset") or tag in ("link", "script", "img", "source"):
                    fail(f"Remote resource in {path}: {target}")
                continue
            if parsed.scheme in ("data", "mailto") or target.startswith("#"):
                continue
            if parsed.scheme or parsed.scheme == "javascript":
                fail(f"Unsupported URL scheme in {path}: {target}")
            if not parsed.path:
                continue
            if target.startswith(("/", "\\")):
                fail(f"Root-relative link in {path}: {target}")
            if parsed.path.lower().endswith((".md", ".markdown")):
                fail(f"Markdown used as an online reading page in {path}: {target}")
            resolved, fragment = local_path(path, target)
            if root not in resolved.parents or not resolved.is_file():
                fail(f"Broken local link in {path}: {target}")
            if fragment and resolved.suffix.lower() == ".html":
                target_parser = parsed_pages.get(resolved)
                if target_parser is None:
                    target_parser = SitePage()
                    target_parser.feed(resolved.read_text(encoding="utf-8"))
                    parsed_pages[resolved] = target_parser
                if fragment not in target_parser.ids:
                    fail(f"Broken fragment in {path}: {target}")
            link_count += 1

    for path in marketing:
        parser = parsed_pages[path]
        is_chinese = path.parent.name == "zh-CN"
        expected_lang = "zh-CN" if is_chinese else "en"
        if parser.lang != expected_lang:
            fail(f"Wrong language on {path}: {parser.lang}")
        if parser.current_pages != 1:
            fail(f"Expected one current navigation item in {path}")
        if len(parser.language_switches) != 1:
            fail(f"Expected one language switch in {path}")
        counterpart = root / ("zh-CN" if not is_chinese else "") / path.name
        if not is_chinese:
            counterpart = root / "zh-CN" / path.name
        else:
            counterpart = root / path.name
        actual, _ = local_path(path, parser.language_switches[0])
        if actual != counterpart.resolve():
            fail(f"Language switch does not preserve the page in {path}: {parser.language_switches[0]}")
        alternate_languages = {item.get("hreflang") for item in parser.alternates}
        if not {"en", "zh-CN"}.issubset(alternate_languages):
            fail(f"Missing hreflang alternates in {path}")

        github = anchors_with_class(parser, "nav-github")
        if len(github) != 1:
            fail(f"Expected one header GitHub link in {path}")
        require_safe_external(github[0], "https://github.com/royqh1979/ZhiChangSim",
                              f"header GitHub link in {path}")
        friendly = anchors_with_class(parser, "friendly-link")
        if len(friendly) != 1:
            fail(f"Expected one Friendly links entry in {path}")
        require_safe_external(friendly[0], "https://royqh.net/redpandacpp",
                              f"Friendly links entry in {path}")

        expected_docs = (root / "docs" / expected_lang / "index.html").resolve()
        documentation_links = 0
        for anchor in parser.anchors:
            href = anchor.get("href", "")
            parsed = urllib.parse.urlparse(href)
            if parsed.scheme or not parsed.path:
                continue
            resolved = (path.parent / urllib.parse.unquote(parsed.path)).resolve()
            docs_root = (root / "docs").resolve()
            if resolved == docs_root or docs_root in resolved.parents:
                if resolved != expected_docs:
                    fail(f"Marketing documentation link does not open the language home in {path}: {href}")
                documentation_links += 1
        if documentation_links < 1:
            fail(f"Missing documentation home navigation in {path}")

    for relative in ("index.html", "zh-CN/index.html"): 
        path = root / relative
        text = path.read_text(encoding="utf-8")
        slides = len(re.findall(r"\sdata-slide(?:\s|>)", text))
        dots = text.count("data-slide-to=")
        if slides < 5 or dots != slides:
            fail(f"Incomplete Carousel in {path}: slides={slides}, dots={dots}")
        for control in ("data-carousel", "data-prev", "data-next", "data-current"):
            if control not in text:
                fail(f"Missing Carousel control {control} in {path}")

    example_titles = [
        "查表需求", "需求分布", "外部销售数据", "供应链", "市场分配", "财务投资",
        "资产折旧", "宏汇总", "数组操作", "矩阵分析", "市场均衡",
    ]
    chinese_examples = parsed_pages[root / "zh-CN" / "examples.html"]
    if chinese_examples.headings["h3"] != example_titles:
        fail(f"Chinese example titles or order regressed: {chinese_examples.headings['h3']}")

    platform_terms = {
        "en": {
            "windows": ("Windows", "64-bit NSIS", "Setup.exe"),
            "macos": ("macOS", "source", "CMake"),
            "linux": ("Linux", "source", "CMake"),
        },
        "zh-CN": {
            "windows": ("Windows", "64 位 NSIS", "Setup.exe"),
            "macos": ("macOS", "源码构建", "CMake"),
            "linux": ("Linux", "源码构建", "CMake"),
        },
    }
    for language, relative in (("en", "project.html"), ("zh-CN", "zh-CN/project.html")):
        project = parsed_pages[root / relative]
        if set(project.platforms) != set(platform_terms[language]):
            fail(f"Missing or unexpected platform entries in {relative}: {sorted(project.platforms)}")
        for platform, terms in platform_terms[language].items():
            if f"platform-{platform}" not in project.ids:
                fail(f"Missing stable platform anchor platform-{platform} in {relative}")
            text = project.platforms[platform]
            missing = [term for term in terms if term not in text]
            if missing:
                fail(f"Incomplete {platform} guidance in {relative}: missing {missing}")

    for path in documents:
        if path.parent.name not in ("en", "zh-CN") or path.name == "404.html":
            continue
        text = path.read_text(encoding="utf-8")
        if "qds-site-header" not in text or "../assets/brand.svg" not in text:
            fail(f"Documentation lacks the shared website header: {path}")
        parser = parsed_pages[path]
        github = anchors_with_class(parser, "qds-site-github")
        if len(github) != 1:
            fail(f"Documentation lacks the shared header GitHub link: {path}")
        require_safe_external(github[0], "https://github.com/royqh1979/ZhiChangSim",
                              f"documentation header GitHub link in {path}")
        docs_home = anchors_with_class(parser, "qds-docs-home")
        if len(docs_home) != 1 or docs_home[0].get("href") != "index.html":
            fail(f"Documentation shared header does not use the language home: {path}")
        language = anchors_with_class(parser, "qds-site-language")
        expected_language = "../zh-CN/index.html" if path.parent.name == "en" else "../en/index.html"
        if len(language) != 1 or language[0].get("href") != expected_language:
            fail(f"Documentation shared language switch is incorrect: {path}")

    guide_terms = {
        "en": ("Monte Carlo", "Interactive simulation"),
        "zh-CN": ("蒙特卡洛", "交互式仿真"),
    }
    for language in ("en", "zh-CN"):
        guide = (root / "docs" / language / "user-guide.html").read_text(encoding="utf-8")
        reference = (root / "docs" / language / "modeling-reference.html").read_text(encoding="utf-8")
        if any(term not in guide for term in guide_terms[language]):
            fail(f"User Guide appears truncated: {language}")
        if "13.13" not in reference or "RANDOM TRIANGULAR" not in reference:
            fail(f"Modeling Reference appears truncated: {language}")

    for path in root.rglob("*.css"):
        text = path.read_text(encoding="utf-8")
        if re.search(r"(@import|url\()\s*['\"]?https?://", text, re.IGNORECASE):
            fail(f"Remote CSS resource in {path}")

    print(f"website_html={len(html_files)} marketing=10 documentation={len(documents)} "
          f"links={link_count} examples=15 platforms=6 zh_example_titles=11 "
          f"header_github=10 friendly_links=10 remote_resources=0")


if __name__ == "__main__":
    main()
