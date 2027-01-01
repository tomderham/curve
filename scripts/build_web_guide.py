#!/usr/bin/env python3
"""Builds the website's copy of Curve Help, in site/help/ and site/<language>/help/, and
site/sitemap.xml, from the same Markdown as the app's Help book.

The output isn't committed: the Pages workflow runs this before publishing. Run it locally to
preview the pages. It fails if a link between pages, or to a heading, leads nowhere.
"""

import html
import json
import re
import shutil
import sys

from build_help import convert, page_title, toc_html
from build_site import BASE_URL, LOCALIZATION, NATIVE_NAMES, ROOT, SITE

GUIDE = ROOT / "docs" / "guide"
LANGUAGES = {"en": "English", **NATIVE_NAMES}
DOWNLOAD_URL = "https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg"
DESCRIPTION_LENGTH = 160

PAGE_TEMPLATE = """<!doctype html>
<html lang="{language}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<meta name="description" content="{description}">
<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#20262b">
<link rel="canonical" href="{canonical}">
{alternates}
<link rel="icon" href="{root}favicon.svg" type="image/svg+xml">
<meta property="og:type" content="article">
<meta property="og:title" content="{title}">
<meta property="og:description" content="{description}">
<meta property="og:url" content="{canonical}">
<link rel="stylesheet" href="{root}style.css">
</head>
<body>

<header class="top">
  <a class="brand" href="../">
    <img src="{root}favicon.svg" width="30" height="30" alt="">
    Curve
  </a>
  <nav aria-label="{main_label}">
    <a href="{download}">{download_label}</a>
    <a href="https://github.com/tomderham/curve">GitHub</a>
    <details class="languages" aria-label="{language_label}">
      <summary>{language_name}</summary>
      <ul>
{languages}
      </ul>
    </details>
  </nav>
</header>

<div class="doc">
  <details class="doc-menu">
    <summary>{help_label}</summary>
    <nav class="doc-toc" aria-label="{help_label}">{toc}</nav>
  </details>
  <nav class="doc-toc doc-side" aria-label="{help_label}">{toc}</nav>
  <main class="doc-body">
{body}
  </main>
</div>

</body>
</html>
"""


def page_url(language, name):
    prefix = "" if language == "en" else f"{language}/"
    return f"{BASE_URL}{prefix}help/{'' if name == 'index.html' else name}"


def guide_dir(language):
    return GUIDE if language == "en" else LOCALIZATION / language / "guide"


def site_strings(language):
    """The website's own translations, for the words in the header."""
    if language == "en":
        return {}

    return json.loads((LOCALIZATION / language / "site.json").read_text(encoding="utf-8"))


def description(markdown):
    """The page's first paragraph as plain text, skipping the note about machine translation."""
    for block in re.split(r"\n\s*\n", markdown):
        if re.match(r"\s*([#|`>!]|[-*] |\d+\. )", block) or "/curve/issues" in block:
            continue

        text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", " ".join(block.split()))
        text = re.sub(r"[*`]", "", text)

        if len(text) > DESCRIPTION_LENGTH:
            cut = text[:DESCRIPTION_LENGTH]
            # Japanese and Chinese have few spaces to break at
            space = cut.rfind(" ")
            text = (cut[:space] if space > DESCRIPTION_LENGTH // 2 else cut).rstrip(" ,;:") + "…"

        return text

    return ""


def sidebar(source, language, current):
    toc = toc_html(source, language)
    return toc.replace(f'<a href="{current}">', f'<a href="{current}" aria-current="page">')


def build_language(language):
    source = guide_dir(language)
    output = (SITE if language == "en" else SITE / language) / "help"
    # From the output folder back to site/
    root = "../" if language == "en" else "../../"
    strings = site_strings(language)

    shutil.rmtree(output, ignore_errors=True)
    output.mkdir(parents=True)

    for path in sorted(source.glob("*.md")):
        markdown = path.read_text(encoding="utf-8")
        name = "index.html" if path.name == "README.md" else path.with_suffix(".html").name
        title = page_title(markdown, path.stem)

        alternates = [f'<link rel="alternate" hreflang="{other}" href="{page_url(other, name)}">'
                      for other in LANGUAGES]
        alternates.append(f'<link rel="alternate" hreflang="x-default" href="{page_url("en", name)}">')

        languages = []

        for other, native in LANGUAGES.items():
            folder = "help/" if other == "en" else f"{other}/help/"
            target = root + folder + ("" if name == "index.html" else name)
            languages.append(f'        <li><a href="{target}" lang="{other}" hreflang="{other}">{native}</a></li>')

        (output / name).write_text(PAGE_TEMPLATE.format(
            language=language,
            title=html.escape(title if name == "index.html" else f"{title} – Curve Help"),
            description=html.escape(description(markdown)),
            canonical=page_url(language, name),
            alternates="\n".join(alternates),
            root=root,
            main_label=html.escape(strings.get("Main", "Main")),
            language_label=html.escape(strings.get("Language", "Language")),
            language_name=LANGUAGES[language],
            languages="\n".join(languages),
            download=DOWNLOAD_URL,
            download_label=html.escape(strings.get("Download for Mac", "Download for Mac")),
            help_label=html.escape(strings.get("Help", "Help")),
            toc=sidebar(source, language, name),
            body=convert(markdown)), encoding="utf-8")

    images = source / "images"

    if not images.is_dir():
        # Translations share the English pages' images
        images = GUIDE / "images"

    if images.is_dir():
        shutil.copytree(images, output / "images")


def broken_links(folder):
    """Links between a language's pages, and to their headings, that lead nowhere."""
    pages = {path.name: path.read_text(encoding="utf-8") for path in folder.glob("*.html")}
    anchors = {name: set(re.findall(r' id="([^"]+)"', text)) for name, text in pages.items()}
    problems = []

    for name, text in pages.items():
        body = text.split('<main class="doc-body">', 1)[1]

        for target in re.findall(r'(?:href|src)="([^"]+)"', body):
            if re.match(r"[a-z]+:", target):
                continue

            file, _, anchor = target.partition("#")
            file = file or name

            if not (folder / file).is_file() or (anchor and html.unescape(anchor) not in anchors.get(file, ())):
                problems.append(f"{folder.relative_to(SITE)}/{name}: broken link {target}")

    return problems


def write_sitemap():
    urls = []

    for language in LANGUAGES:
        urls.append(BASE_URL if language == "en" else f"{BASE_URL}{language}/")

        if language == "en":   # the website's other pages, which are in English only
            pages = sorted(path.parent.relative_to(SITE) for path in SITE.glob("*/**/index.html"))
            urls += [f"{BASE_URL}{page}/" for page in pages if page.parts[0] not in (*LANGUAGES, "help", "forum")]

        folder = (SITE if language == "en" else SITE / language) / "help"
        urls += sorted(page_url(language, path.name) for path in folder.glob("*.html"))

    entries = "".join(f"  <url><loc>{url}</loc></url>\n" for url in urls)
    (SITE / "sitemap.xml").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        f'<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n{entries}</urlset>\n',
        encoding="utf-8")


def main():
    problems = []

    for language in LANGUAGES:
        build_language(language)
        problems += broken_links((SITE if language == "en" else SITE / language) / "help")

    write_sitemap()
    print(f"Web guide built in {len(LANGUAGES)} languages")

    for problem in problems:
        print(f"  {problem}")

    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
