#!/usr/bin/env python3
"""Writes Source/Assets/ThirdPartyNotices.txt: Curve's own license, and those of the third-party code and data in it.

The file is copied into the app bundle's Resources with the other assets, and About Curve opens it. Run it again after updating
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


nam = root / "third_party" / "NeuralAmpModelerCore"
capture = root / "third_party" / "nam-capture"
resampling = root / "third_party" / "AudioDSPTools" / "dsp" / "ResamplingContainer"


def comment_block(path):
    """A file's first /* ... */ comment: the license it carries."""
    text = path.read_text(encoding="utf-8", errors="replace")
    start = text.index("/*") + 2
    return "\n".join(l.rstrip() for l in text[start:text.index("*/", start)].strip("\n").splitlines()).strip()


def iplug_notice():
    """The iPlug 2 license ResamplingContainer.h carries, from its comment."""
    text = comment_block(resampling / "ResamplingContainer.h")
    return text[:text.index("iPlug 2 includes the following")].strip()


def nlohmann_notice():
    """json.hpp's copyright line, with the MIT terms it points to (the same as NeuralAmpModelerCore's)."""
    header = (nam / "Dependencies" / "nlohmann" / "json.hpp").read_text(encoding="utf-8", errors="replace")
    copyright = next(l for l in header.splitlines() if "SPDX-FileCopyrightText" in l).split(":", 1)[1].strip()
    terms = whole(nam / "LICENSE").split("\n\n", 2)[2]
    return f"Copyright (c) {copyright}\n\n{terms}"


# (name, what it does in Curve, license name, license text)
components = [
    ("JUCE", "the application framework",
     "AGPLv3, as Curve itself: its text is above",
     whole(root / "JUCE" / "LICENSE.md").split("## The JUCE Framework Dependencies")[0].strip()),
    ("Signalsmith Stretch", "the Pitch plug-in's High quality, and the Loop Player's tempo and key", "MIT",
     whole(root / "third_party" / "signalsmith-stretch" / "LICENSE.txt")),
    ("Signalsmith Linear", "the FFT used by Signalsmith Stretch", "MIT",
     whole(root / "third_party" / "signalsmith-stretch" / "signalsmith-linear" / "LICENSE.txt")),
    ("NeuralAmpModelerCore (Steven Atkinson)", "the NAM Loader's models", "MIT",
     whole(nam / "LICENSE")),
    ("AudioDSPTools (Steven Atkinson)", "the NAM Loader's resampling", "MIT",
     whole(root / "third_party" / "AudioDSPTools" / "LICENSE")),
    ("NeuralAmpModelerPlugin (Steven Atkinson)", "the NAM Loader's tone stack, which follows its formulas", "MIT",
     whole(root / "third_party" / "neural-amp-modeler-plugin" / "LICENSE.txt")),
    ("iPlug 2", "the NAM Loader's resampling (in AudioDSPTools)", "zlib-style",
     iplug_notice()),
    ("WDL (Cockos)", "the NAM Loader's resampling (in AudioDSPTools)", "zlib-style",
     comment_block(resampling / "Dependencies" / "WDL" / "ptrlist.h")),
    ("Eigen", "the NAM Loader's linear algebra (in NeuralAmpModelerCore)", "Mozilla Public License 2.0",
     "Eigen's source is available at https://gitlab.com/libeigen/eigen; Curve uses it unmodified.\n\n"
     + whole(nam / "Dependencies" / "eigen" / "COPYING.MPL2")),
    ("JSON for Modern C++ (Niels Lohmann)", "reading NAM models (in NeuralAmpModelerCore)", "MIT",
     nlohmann_notice()),
    ("Neural Amp Modeler (Steven Atkinson)", "the NAM Capture's training, and the sound it measures loudness with", "MIT",
     whole(capture / "LICENSE-neural-amp-modeler.txt")),
    ("auraloss (Christian Steinmetz)", "the NAM Capture's training: its spectral loss, written anew", "Apache License 2.0",
     whole(capture / "LICENSE-auraloss.txt")),
    ("nam-wasm (TONE3000)", "the recorded playing in the NAM Capture's test sound", "MIT",
     whole(capture / "LICENSE-nam-wasm.txt")),
    ("ChordMini", "the Chords plug-in's model: its weights, converted to Core ML", "MIT",
     whole(root / "third_party" / "chord-model" / "LICENSE-ChordMini.txt")),
    ("BTC (Jonggwon Park)", "the Chords plug-in's model: its network", "MIT",
     whole(root / "third_party" / "chord-model" / "LICENSE-BTC.txt")),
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
    ("ChoCo, the Chord Corpus", "the chord habits of the genres in the Harmony Ideas plug-in", "CC BY 4.0",
     "By Jacopo de Berardinis, Albert Meroño-Peñuela, Andrea Poltronieri and Valentina Presutti.\n"
     "https://github.com/smashub/choco\n\n"
     "Licensed under the Creative Commons Attribution 4.0 International License:\n"
     "https://creativecommons.org/licenses/by/4.0/\n\n"
     "Changed from the original: Curve includes none of its charts, only how often chords and their changes\n"
     "occur in each genre, counted from a selection of them, in HarmonyIdeas.txt."),
]

acknowledgements = [
    "Fast Pitch (alvin-wrn, MIT): the method of the Pitch plug-in's low-delay shifter.",
    'Dempwolf, Holters and Zoelzer, "A physically-motivated triode model for circuit simulations" (DAFx 2011): the triodes of the Saturation plug-in\'s Tube model, and of the Guitar Amp and Bass Amp.',
    'Julian Parker and Stefan Bilbao, "Spring Reverberation: A Physical Perspective" (DAFx 2009): the springs of the Reverb\'s Spring and of the Guitar Amp.',
    "Jatin Chowdhury, \"Real-time Physical Modelling for Analog Tape Machines\" (DAFx 2019): the "
    "hysteresis of the Saturation plug-in's Transformer model and of Tape Echo's tape, and the starting point of Saturation's Tape model.",
    'Martin Holters and Julian Parker, "A Combined Model for a Bucket Brigade Device and its Input and Output Filters" (DAFx 2018): the delay chips of BBD Modulation.',
]

rule = "=" * 78
out = [
    "Curve: licenses and third-party notices",
    "",
    "Curve is Copyright (c) 2026 Thomas Derham, and free software under the GNU Affero General Public License,",
    "version 3 or later, which follows. Its source code: https://github.com/tomderham/curve",
    "",
    "Curve includes the following third-party software. Each is used under the license that follows it.",
    "",
    "Contents:",
]
out += [f"  - {name}: {what} ({lic})" for name, what, lic, _ in components]
out += ["", rule, "Curve", "License: AGPLv3", rule, "", whole(root / "LICENSE")]
for name, what, lic, text in components:
    out += ["", rule, f"{name}: {what}", f"License: {lic}", rule, "", text]
out += ["", rule, "Acknowledgements", rule, "",
        "Curve's own code follows these designs; none of their code is included, so no license applies,",
        "but they deserve the credit:", ""]
out += [f"  - {a}" for a in acknowledgements]
out += ["", "The headphone profiles that Curve downloads when asked are from AutoEQ, by Jaakko Pasanen (MIT):",
        "https://github.com/jaakkopasanen/AutoEq"]

target = root / "Source" / "Assets" / "ThirdPartyNotices.txt"
target.write_text("\n".join(out) + "\n", encoding="utf-8")
print(f"Wrote {target.relative_to(root)} ({len(components)} components)")
