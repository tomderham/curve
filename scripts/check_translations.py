#!/usr/bin/env python3
"""Checks each language in localization/ against docs/guide and the app's Info.plist strings.

For every page, a translation must keep the English page's structure and links, and every label
in localization/app-terms.txt that the English page uses (the app itself isn't translated yet).
"""

import re
import sys
from pathlib import Path

from build_help import slug

ROOT = Path(__file__).resolve().parent.parent
GUIDE = ROOT / "docs" / "guide"
LOCALIZATION = ROOT / "localization"
LINK = re.compile(r"\[[^\]]*\]\(([^)]+)\)")
# A block of code whole, or code in a line
CODE = re.compile(r"```\n(.*?)\n```|`([^`\n]+)`", re.S)
# Only on each language's home page, in the note that the translation is machine made
CORRECTIONS_LINK = "https://github.com/tomderham/curve/issues"
# Where the English guide starts a sentence with an ordinary word that's also a label
NOT_LABELS = ("Save each setup", "Tools you always", "Volume trim")
PLIST_KEYS = ("NSMicrophoneUsageDescription", "NSAudioCaptureUsageDescription",
              "NSBluetoothAlwaysUsageDescription", "NSBluetoothPeripheralUsageDescription",
              "NSAppleEventsUsageDescription")


def labels():
    lines = (LOCALIZATION / "app-terms.txt").read_text(encoding="utf-8").splitlines()
    return [line for line in lines if line and not line.startswith("#")]


def used_labels(text, terms):
    """Removes each label once matched, so that 'Audio Settings' doesn't also count as 'Settings'.
    A link's text names a guide page, which is translated, unless it's a label itself."""
    found = []
    text = re.sub(r"\[([^\]]*)\]\(", lambda m: m.group(0) if m.group(1) in terms else "](", text)

    for term in terms:
        # Not the start of a longer word: the label High isn't used by "Higher"
        pattern = re.escape(term) + (r"(?![a-z])" if term[-1].isalpha() else "")

        if re.search(pattern, text):
            found.append(term)
            text = re.sub(pattern, "\0", text)

    return found


def heading_numbers(links, page):
    """A translation's headings have their own anchors, so a link to one is compared by the
    heading's position on its page. An anchor that no heading has is left as it is."""
    numbered = []

    for link in links:
        name, hash_, anchor = link.partition("#")
        target = page.parent / name if name else page

        if hash_ and target.is_file():
            headings = re.findall(r"^#+ +(.*)$", target.read_text(encoding="utf-8"), re.MULTILINE)
            slugs = [slug(heading) for heading in headings]

            if anchor in slugs:
                link = f"{name}#{slugs.index(anchor) + 1}"

        numbered.append(link)

    return sorted(numbered)


def structure(text):
    lines = text.splitlines()
    return {
        "headings": [len(m.group(1)) for line in lines if (m := re.match(r"^(#+) ", line))],
        # Plain text, which has no marks of its own to compare
        "paragraphs": sum(not re.match(r"^(#| *([-*]|\d+\.) |\||<|!\[|---|```)", block)
                          for block in re.split(r"\n\s*\n", text.strip())),
        "list items": sum(bool(re.match(r"^ *([-*]|\d+\.) ", line)) for line in lines),
        "table rows": sum(line.startswith("|") for line in lines),
        "links": sorted(LINK.findall(text)),
        "code": sorted(CODE.findall(text)),
    }


def check_page(source, translated, terms):
    english = source.read_text(encoding="utf-8")
    text = translated.read_text(encoding="utf-8")
    problems = []

    expected = structure(english)
    actual = structure(text)

    if source.name == "README.md" and CORRECTIONS_LINK in actual["links"]:
        actual["links"].remove(CORRECTIONS_LINK)
    elif source.name == "README.md":
        problems.append("the machine translation note is missing")

    if source.name == "README.md":
        expected["paragraphs"] += 1  # That note

    expected["links"] = heading_numbers(expected["links"], source)
    actual["links"] = heading_numbers(actual["links"], translated)

    for name, value in expected.items():
        if actual[name] != value:
            problems.append(f"{name} differ: {actual[name]} vs English {value}")

    for phrase in NOT_LABELS:
        english = english.replace(phrase, "")

    for term in used_labels(english, terms):
        if term not in text:
            problems.append(f"missing app label: {term}")

    return problems


def check_strings(folder):
    path = folder / "InfoPlist.strings"

    if not path.exists():
        return ["InfoPlist.strings is missing"]

    strings = dict(re.findall(r'^(\w+) = "(.*)";$', path.read_text(encoding="utf-8"), re.MULTILINE))

    return [f"InfoPlist.strings has no {key}" for key in PLIST_KEYS if not strings.get(key)]


def main():
    terms = labels()
    failed = False

    for folder in sorted(LOCALIZATION.iterdir()):
        if not (folder / "guide").is_dir():
            continue

        problems = check_strings(folder)

        for source in sorted(GUIDE.glob("*.md")):
            translated = folder / "guide" / source.name

            if not translated.exists():
                problems.append(f"{source.name}: missing")
                continue

            problems += [f"{source.name}: {p}" for p in check_page(source, translated, terms)]

        print(f"{folder.name}: {'OK' if not problems else f'{len(problems)} problem(s)'}")

        for problem in problems:
            print(f"  {problem}")

        failed = failed or bool(problems)

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
