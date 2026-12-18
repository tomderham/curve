#!/usr/bin/env python3
"""Writes Source/Assets/ThirdPartyNotices.txt: the licenses of the third-party code compiled into Curve.

The file is copied into the app bundle's Resources with the other assets. Run it again after updating
JUCE or anything in third_party, and after enabling a JUCE feature that brings in another library
(the list follows JUCE/LICENSE.md, limited to what the macOS app links).

    python3 scripts/make_third_party_notices.py
"""

from pathlib import Path

root = Path(__file__).resolve().parent.parent
juce = root / "JUCE" / "modules"
lv2 = juce / "juce_audio_processors_headless" / "format_types" / "LV2_SDK"


def section(path, start, end=None):
    """The lines of a file from the line that is start up to (not including) the line that is end."""
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    first = next(i for i, l in enumerate(lines) if l.strip() == start)
    last = next((i for i in range(first + 1, len(lines)) if end and lines[i].strip() == end), len(lines))
    return "\n".join(lines[first:last]).strip()


def whole(path):
    return path.read_text(encoding="utf-8", errors="replace").strip()


# (name, what it does in Curve, license name, license text)
components = [
    ("JUCE", "the application framework",
     "AGPLv3, as Curve itself: see LICENSE in Curve's source",
     whole(root / "JUCE" / "LICENSE.md").split("## The JUCE Framework Dependencies")[0].strip()),
    ("Signalsmith Stretch", "the Pitch plug-in's High quality", "MIT",
     whole(root / "third_party" / "signalsmith-stretch" / "LICENSE.txt")),
    ("Signalsmith Linear", "the FFT used by Signalsmith Stretch", "MIT",
     whole(root / "third_party" / "signalsmith-stretch" / "signalsmith-linear" / "LICENSE.txt")),
    ("FLAC", "reading and writing FLAC files (in JUCE)", "BSD",
     whole(juce / "juce_audio_formats" / "codecs" / "flac" / "Flac Licence.txt")),
    ("Ogg Vorbis", "reading and writing Ogg Vorbis files (in JUCE)", "BSD",
     whole(juce / "juce_audio_formats" / "codecs" / "oggvorbis" / "Ogg Vorbis Licence.txt")),
    ("libjpeg (Independent JPEG Group)", "JPEG images (in JUCE)", "IJG License",
     "This software is based in part on the work of the Independent JPEG Group.\n\n"
     + section(juce / "juce_graphics" / "image_formats" / "jpglib" / "README", "LEGAL ISSUES", "REFERENCES")),
    ("libpng", "PNG images (in JUCE)", "libpng License",
     whole(juce / "juce_graphics" / "image_formats" / "pnglib" / "LICENSE")),
    ("zlib", "compression (in JUCE)", "zlib License",
     section(juce / "juce_core" / "zip" / "zlib" / "README", "Copyright notice:")),
    ("HarfBuzz", "text shaping (in JUCE)", "Old MIT",
     whole(juce / "juce_graphics" / "fonts" / "harfbuzz" / "COPYING")),
    ("SheenBidi", "bidirectional text (in JUCE)", "Apache License 2.0",
     whole(juce / "juce_graphics" / "unicode" / "sheenbidi" / "LICENSE")),
    ("VST3 SDK", "hosting VST3 plug-ins (in JUCE)", "MIT",
     whole(juce / "juce_audio_processors_headless" / "format_types" / "VST3_SDK" / "LICENSE.txt")),
    ("LV2", "hosting LV2 plug-ins (in JUCE)", "ISC", whole(lv2 / "lv2" / "COPYING")),
    ("Lilv", "hosting LV2 plug-ins (in JUCE)", "ISC", whole(lv2 / "lilv" / "COPYING")),
    ("Serd", "hosting LV2 plug-ins (in JUCE)", "ISC", whole(lv2 / "serd" / "COPYING")),
    ("Sord", "hosting LV2 plug-ins (in JUCE)", "ISC", whole(lv2 / "sord" / "COPYING")),
    ("Sratom", "hosting LV2 plug-ins (in JUCE)", "ISC", whole(lv2 / "sratom" / "COPYING")),
    ("SADIE II database (University of York, AudioLab)",
     "the Headphone Speaker Emulation's measured head (data derived from subject D1's responses; "
     "the changes are listed in Source/Plugins/SpeakerEmulationHeadData.h)", "Apache License 2.0",
     "Copyright 2018, University of York.\n\n"
     + whole(juce / "juce_graphics" / "unicode" / "sheenbidi" / "LICENSE")),
]

acknowledgements = [
    "Fast Pitch (alvin-wrn, MIT): the method of the Pitch plug-in's low-delay shifter.",
    "Airwindows Tube2 (Chris Johnson, MIT): the waveshaper chain of the Saturation plug-in's Tube model.",
    "Jatin Chowdhury, \"Real-time Physical Modelling for Analog Tape Machines\" (DAFx 2019): the "
    "Saturation plug-in's Tape model.",
]

rule = "=" * 78
out = [
    "Curve: third-party notices",
    "",
    "Curve includes the following third-party software. Each is used under the license that follows it.",
    "",
    "Contents:",
]
out += [f"  - {name}: {what} ({lic})" for name, what, lic, _ in components]
for name, what, lic, text in components:
    out += ["", rule, f"{name}: {what}", f"License: {lic}", rule, "", text]
out += ["", rule, "Acknowledgements", rule, "",
        "Curve's own code follows these designs; none of their code is included, so no license applies,",
        "but they deserve the credit:", ""]
out += [f"  - {a}" for a in acknowledgements]

target = root / "Source" / "Assets" / "ThirdPartyNotices.txt"
target.write_text("\n".join(out) + "\n", encoding="utf-8")
print(f"Wrote {target.relative_to(root)} ({len(components)} components)")
