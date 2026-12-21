#!/usr/bin/env python3
"""Render the public documentation subset beside the TeletypeDJ harness."""
from __future__ import annotations

import argparse
import html
import re
from pathlib import Path
from urllib.parse import urlsplit

import markdown

ROOT = Path(__file__).resolve().parents[1]
PAGES = {
    "README.md": "index.html",
    "getting-started.md": "getting-started.html",
    "harness.md": "harness.html",
    "pro-dj-link.md": "pro-dj-link.html",
    "roadmap.md": "roadmap.html",
}
GITHUB = "https://github.com/jlmitch5/ttdj/blob/main"
PUBLISHED = {Path("docs", source): output for source, output in PAGES.items()}
LINK = re.compile(r"(?P<all>!?\[(?P<text>[^\]]+)\]\((?P<url>[^)\s]+)(?:\s+\"[^\"]*\")?\))")
STYLE = """
:root{color-scheme:light;--ink:#252622;--paper:#fdfdfb;--muted:#62635d;--line:#d7d8d0;--amber:#725012;--amberink:#d8b25b;--bg:#f4f4f1;--code:#eeece6;--th:#f0efe9;--pre:#252622;--pre-ink:#f1f0e9}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.58 -apple-system,BlinkMacSystemFont,"Helvetica Neue",Arial,sans-serif;color-scheme:light}
html.dark-pre{color-scheme:dark}body.dark,html.dark-pre body{color-scheme:dark;--ink:#eceae3;--paper:#1d1e1b;--muted:#a5a59c;--line:#4d4e49;--amber:#d3a33d;--amberink:#b58147;--bg:#101211;--code:#2a2b28;--th:#232420;--pre:#191a17;--pre-ink:#eceae3}
main{max-width:920px;margin:0 auto;padding:22px 20px 56px;background:var(--paper);min-height:100vh;box-shadow:0 0 36px #0001}
body.dark main,html.dark-pre main{box-shadow:0 0 36px #0006}
nav{display:flex;gap:14px;align-items:center;flex-wrap:wrap;font-size:14px;padding-bottom:16px;border-bottom:1px solid var(--line)}nav strong{margin-right:auto}
nav a,footer a{color:var(--amber);text-underline-offset:3px}nav a[aria-current=page]{color:var(--ink);font-weight:700;text-decoration:none}
article{max-width:760px}h1,h2,h3{line-height:1.2}h1{margin:.4em 0 .6em}h2{border-bottom:1px solid var(--line);padding-bottom:.25em}
a{color:var(--amber)}code{background:var(--code);border-radius:4px;padding:.1em .25em;font:87.5%/1.4 ui-monospace,SFMono-Regular,monospace}
pre{background:var(--pre);color:var(--pre-ink);padding:14px;overflow:auto;border-radius:8px}pre code{background:transparent;color:inherit;padding:0}
table{display:block;overflow-x:auto;border-collapse:collapse;max-width:100%}th,td{border:1px solid var(--line);padding:7px 9px;text-align:left}th{background:var(--th)}
img{max-width:100%;height:auto}blockquote{border-left:3px solid var(--amberink);margin-left:0;padding-left:16px;color:var(--muted)}
footer{display:flex;justify-content:space-between;gap:12px;flex-wrap:wrap;border-top:1px solid var(--line);padding-top:16px;color:var(--muted);font-size:14px}
nav .theme{margin-left:8px;display:flex;align-items:center;gap:6px;font:600 11px ui-monospace,SFMono-Regular,monospace;letter-spacing:1px;text-transform:uppercase;color:var(--muted)}
nav .theme select{font:600 12px ui-monospace,SFMono-Regular,monospace;color:var(--ink);border:1px solid var(--line);background-color:var(--paper);padding:6px 24px 6px 8px;border-radius:6px;appearance:none;-webkit-appearance:none;background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 14 8'%3E%3Cpath d='M1 1l6 6 6-6' fill='none' stroke='%23424241' stroke-width='1.7'/%3E%3C/svg%3E");background-repeat:no-repeat;background-position:right 6px center;background-size:12px 7px}
body.dark nav .theme select,html.dark-pre nav .theme select{background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 14 8'%3E%3Cpath d='M1 1l6 6 6-6' fill='none' stroke='%23c9c9c0' stroke-width='1.7'/%3E%3C/svg%3E")}
@media (max-width:520px){main{padding:14px 12px 40px}table{font-size:14px}nav{font-size:13px}}
"""


def repo_path(source: Path, url: str) -> Path | None:
    split = urlsplit(url)
    if split.scheme or split.netloc:
        return None
    path = Path(split.path)
    if path.is_absolute():
        return None
    return (source.parent / path).resolve()


def github_url(path: Path, fragment: str) -> str:
    relative = path.resolve().relative_to(ROOT).as_posix()
    return f"{GITHUB}/{relative}" + (f"#{fragment}" if fragment else "")


def rewrite_links(source: Path, text: str) -> str:
    def replace(match):
        raw = match.group("url")
        split = urlsplit(raw)
        if split.scheme or split.netloc or not split.path:
            return match.group("all")
        target = repo_path(source, raw)
        if target is None:
            return match.group("all")
        try:
            relative = target.relative_to(ROOT)
        except ValueError:
            return match.group("all")
        fragment = split.fragment
        if relative == Path("build/harness/TeletypeDJ.html"):
            return f"[{match.group('text')}](../index.html)"
        if relative.parts and relative.parts[0] == "build":
            return f"**{match.group('text')}** (local-only build artifact)"
        if relative in PUBLISHED:
            return f"[{match.group('text')}]({PUBLISHED[relative]}{'#' + fragment if fragment else ''})"
        return f"[{match.group('text')}]({github_url(target, fragment)})"

    return LINK.sub(replace, text)


def title_of(text: str) -> str:
    for line in text.splitlines():
        if line.startswith("# "):
            return line[2:].strip()
    return "TeletypeDJ documentation"


def render(source: Path, destination: Path):
    text = source.read_text()
    title = title_of(text)
    body = markdown.markdown(
        rewrite_links(source, text),
        extensions=["fenced_code", "tables", "toc", "sane_lists"],
        extension_configs={"toc": {"permalink": False}},
    )
    nav_theme = '<label class="theme"><span>Theme</span><select id="theme" aria-label="Color theme"><option value="system">System</option><option value="light">Light</option><option value="dark">Dark</option></select></label>'
    script = """<script>
const THEME_KEY="TeletypeDJ.theme";
function themeChoice(){try{const v=localStorage.getItem(THEME_KEY);return["system","light","dark"].includes(v)?v:"system"}catch(e){return"system"}}
function applyTheme(c){if(!c)c=themeChoice();const dark=c==="dark"||c==="system"&&matchMedia("(prefers-color-scheme: dark)").matches;document.documentElement.classList.remove("dark-pre");document.body.classList.toggle("dark",dark);const s=document.getElementById("theme");if(s)s.value=c}
applyTheme();matchMedia("(prefers-color-scheme: dark)").addEventListener("change",()=>{if(themeChoice()==="system")applyTheme("system")});
document.addEventListener("DOMContentLoaded",()=>{const s=document.getElementById("theme");if(s)s.addEventListener("change",e=>{try{localStorage.setItem(THEME_KEY,e.target.value)}catch(e){}applyTheme(e.target.value)})});
</script>"""
    early_script = """<script>try{const v=localStorage.getItem("TeletypeDJ.theme");const d=v==="dark"||!v&&matchMedia("(prefers-color-scheme: dark)").matches||v==="system"&&matchMedia("(prefers-color-scheme: dark)").matches;if(d)document.documentElement.classList.add("dark-pre")}catch(e){}</script>"""
    page = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>{html.escape(title)} · TeletypeDJ</title><style>{STYLE}</style>{early_script}</head>
<body><main><nav><strong>TeletypeDJ</strong>
<a href="index.html">Docs home</a><a href="../index.html">Harness</a><a href="{GITHUB}/README.md">GitHub</a>{nav_theme}
</nav><article>{body}</article>
<footer><span>TeletypeDJ documentation</span><span><a href="index.html">Docs home</a> · <a href="../index.html">Harness</a></span></footer>
</main>{script}</body></html>\n"""
    destination.write_text(page)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "build/site")
    args = parser.parse_args()
    args.output = args.output.resolve()
    docs_out = args.output / "docs"
    docs_out.mkdir(parents=True, exist_ok=True)
    for name, filename in PAGES.items():
        source = ROOT / "docs" / name
        destination = docs_out / filename
        render(source, destination)
        print(destination)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
