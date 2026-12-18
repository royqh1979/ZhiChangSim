#!/usr/bin/env python3

import pathlib
import re
import sys


ATTRIBUTE_URL = re.compile(r'(?P<prefix>\b(?:href|src)=")(?P<url>[^"]+)(?P<suffix>")')
ALTERNATE_LINK = re.compile(
    r'\s*<link rel="alternate"\s+href="[^"]+"\s+hreflang="[^"]+"\s*/?>')


def rewrite(text, callback):
    return ATTRIBUTE_URL.sub(
        lambda match: match.group("prefix") + callback(match.group("url")) + match.group("suffix"),
        text)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: finalize_documentation.py <SITE_DIRECTORY>")
    root = pathlib.Path(sys.argv[1]).resolve()
    english = root / "en"
    english.mkdir(exist_ok=True)

    def english_url(url):
        if url.startswith(("assets/", "zh-CN/")):
            return "../" + url
        return url

    for source in list(root.glob("*.html")):
        if source.name == "404.html":
            source.unlink()
            continue
        target = english / source.name
        text = ALTERNATE_LINK.sub("", source.read_text(encoding="utf-8"))
        source.write_text(rewrite(text, english_url), encoding="utf-8")
        source.replace(target)

    def chinese_url(url):
        if url.startswith("../") and not url.startswith(("../assets/", "../en/", "../../")):
            return "../en/" + url[3:]
        return url

    for path in (root / "zh-CN").glob("*.html"):
        text = ALTERNATE_LINK.sub("", path.read_text(encoding="utf-8"))
        path.write_text(rewrite(text, chinese_url), encoding="utf-8")

    (root / "index.html").write_text(
        '<!doctype html><html lang="en"><head><meta charset="utf-8">'
        '<meta http-equiv="refresh" content="0; url=en/index.html">'
        '<title>ZhiChangSim documentation</title></head>'
        '<body><a href="en/index.html">ZhiChangSim documentation</a></body></html>\n',
        encoding="utf-8")
    for name in ("sitemap.xml", "sitemap.xml.gz"):
        path = root / name
        if path.exists():
            path.unlink()
    print(f"english_pages={len(list(english.glob('*.html')))} "
          f"chinese_pages={len(list((root / 'zh-CN').glob('*.html')))}")


if __name__ == "__main__":
    main()
