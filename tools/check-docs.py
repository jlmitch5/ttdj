#!/usr/bin/env python3
"""Validate documentation coverage, repository links and generated Pages links."""
from __future__ import annotations

import argparse
import re
import sys
import unicodedata
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
LINK = re.compile(r"(?P<all>!?\[(?P<text>[^\]]+)\]\((?P<url>[^)\s]+)(?:\s+\"[^\"]*\")?\))")
HTML_LINK = re.compile(r"""(?:href|src)=["']([^"']+)["']""", re.I)
IGNORED_SCHEMES = {"http", "https", "mailto", "data"}


def github_slug(text: str) -> str:
    text = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode("ascii").lower()
    text = re.sub(r"[^\w\s-]", "", text)
    return re.sub(r"\s", "-", text).strip("-")


def markdown_links(path: Path):
    for match in LINK.finditer(path.read_text()):
        yield match.group("url")


def check_source_links(files, errors):
    for path in files:
        headings = set()
        for line in path.read_text().splitlines():
            if line.startswith("#"):
                headings.add(github_slug(line.lstrip("#").strip()))
        for raw in markdown_links(path):
            split = urlsplit(raw)
            if split.scheme in IGNORED_SCHEMES:
                continue
            target_text = unquote(split.path)
            if not target_text:
                if split.fragment and split.fragment not in headings:
                    errors.append(f"{path}: missing same-page anchor #{split.fragment}")
                continue
            target = (path.parent / target_text).resolve()
            try:
                relative = target.relative_to(ROOT)
            except ValueError:
                errors.append(f"{path}: link escapes repository {raw}")
                continue
            if relative.parts and relative.parts[0] == "build":
                continue
            if not target.exists():
                errors.append(f"{path}: missing link target {raw}")
                continue
            if split.fragment:
                if target.suffix == ".md":
                    targets = {github_slug(x.lstrip("#").strip())
                               for x in target.read_text().splitlines() if x.startswith("#")}
                    if split.fragment not in targets:
                        errors.append(f"{path}: missing anchor {raw}")
                elif target.suffix == ".html":
                    parser = AnchorParser()
                    parser.feed(target.read_text())
                    if split.fragment not in parser.ids:
                        errors.append(f"{path}: missing generated anchor {raw}")


class AnchorParser(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids = set()

    def handle_starttag(self, tag, attrs):
        if tag in {"a", "h1", "h2", "h3", "h4", "h5", "h6"}:
            for name, value in attrs:
                if name == "id" and value:
                    self.ids.add(value)


def check_generated_links(site: Path, errors):
    pages = sorted((site / "docs").glob("*.html")) + [site / "index.html"]
    for page in pages:
        if not page.exists():
            errors.append(f"missing generated page {page}")
            continue
        parser = AnchorParser()
        parser.feed(page.read_text())
        for raw in HTML_LINK.findall(page.read_text()):
            split = urlsplit(raw)
            if split.scheme in IGNORED_SCHEMES:
                continue
            if split.netloc:
                continue
            target = (page.parent / unquote(split.path)).resolve() if split.path else page
            if target.is_dir() or split.path.endswith("/"):
                target = target / "index.html"
            if not target.is_file():
                errors.append(f"{page}: missing generated link {raw}")
            elif split.fragment and target.suffix == ".html":
                parser = AnchorParser()
                parser.feed(target.read_text())
                if split.fragment not in parser.ids:
                    errors.append(f"{page}: missing generated anchor {raw}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", type=Path, help="also validate a generated build/site directory")
    args = parser.parse_args()

    errors = []
    docs = {p.name for p in (ROOT / "docs").glob("*.md")} - {"README.md"}
    index_links = {Path(urlsplit(x).path).name for x in markdown_links(ROOT / "docs/README.md")}
    missing_docs = docs - index_links
    if missing_docs:
        errors.append("docs index missing: " + ", ".join(sorted(missing_docs)))

    plans = {p.name for p in (ROOT / "plans").glob("*.md")} - {"README.md"}
    plan_links = {Path(urlsplit(x).path).name for x in markdown_links(ROOT / "plans/README.md")}
    missing_plans = plans - plan_links
    if missing_plans:
        errors.append("plans index missing: " + ", ".join(sorted(missing_plans)))

    source_files = [ROOT / "README.md", ROOT / "AGENTS.md", *sorted((ROOT / "docs").glob("*.md")),
                    *sorted((ROOT / "plans").glob("*.md"))]
    check_source_links(source_files, errors)
    if args.site:
        check_generated_links(args.site.resolve(), errors)

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    print(f"Documentation checks passed: {len(docs)} guides, {len(plans)} plans indexed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
