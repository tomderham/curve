"""Makes test recordings whose chords are known: a drummer, bass, piano, guitar, pads and a melody with
passing notes, in a few styles, through macOS's General MIDI synth, some of them out of tune.
Each NAME.wav gets a NAME.lab beside it. Run by evaluate.sh.

A second set, NAME-bass, has basses that aren't the chord's root: inversions, pedal notes and lines
that walk down under a chord. A third, with "check", has more of both for checking what was tuned on them.

Usage: make_band.py RENDER_EVENTS OUTPUT_FOLDER [roots|bass|check]
"""
import pathlib
import random
import subprocess
import sys

SHAPES = {"maj": (0, 4, 7), "min": (0, 3, 7), "7": (0, 4, 7, 10), "maj7": (0, 4, 7, 11), "min7": (0, 3, 7, 10),
          "sus4": (0, 5, 7), "sus2": (0, 2, 7), "dim": (0, 3, 6), "hdim7": (0, 3, 6, 10), "maj6": (0, 4, 7, 9)}
NAMES = "C C# D D# E F F# G G# A A# B".split()

# name, tempo, cents off, key, beats a chord, (steps from the key, quality[/steps from the root to the bass])...
SONGS = [
    ("pop", 118, 0, 7, 4, "0 maj 7 maj 9 min 5 maj 0 maj 7 maj 5 maj 5 maj"),
    ("rock-flat", 132, -35, 4, 4, "0 maj 10 maj 5 maj 0 maj 0 maj 10 maj 5 maj 7 maj"),
    ("ballad", 72, 0, 3, 4, "0 maj 4 min 9 min 5 maj 2 min 7 sus4 7 maj 0 maj"),
    ("soul-sharp", 96, 28, 8, 4, "0 maj7 9 min7 2 min7 7 7 0 maj7 4 min7 5 maj7 7 7"),
    ("jazz", 140, 0, 10, 4, "2 min7 7 7 0 maj7 9 min7 2 hdim7 7 7 0 min7 0 maj6"),
    ("minor-fast", 150, 0, 9, 2, "0 min 8 maj 3 maj 10 maj 0 min 5 min 7 maj 7 maj"),
    ("funk", 104, 12, 2, 8, "0 min7 0 min7 5 7 5 7 0 min7 0 min7 10 maj7 9 min7"),
    ("folk", 90, 0, 0, 4, "0 maj 5 maj 0 maj 7 sus4 9 min 5 maj 7 maj 0 sus2"),
]
BASSES = [
    ("vamp-bass", 124, 0, 4, 8, "0 maj 0 maj7/11 0 maj 0 maj7/11 0 maj 0 maj7/11 9 min 5 maj"),
    ("descend-bass", 80, 0, 0, 2, "0 maj 0 maj/11 9 min 9 min/10 5 maj 5 maj/4 2 min7 7 maj"),
    ("inversions-bass", 108, 0, 7, 4, "0 maj 7 maj/4 9 min 5 maj/4 0 maj/7 5 maj 0 maj/4 7 sus4"),
    ("pedal-bass", 116, 0, 9, 4, "0 maj 5 maj/7 7 maj/5 0 maj 0 maj 10 maj/2 5 maj/7 0 maj"),
    ("minor-line-bass", 92, 0, 2, 4, "0 min 0 min/11 0 min/10 0 min/9 10 maj 5 maj/4 7 7 0 min"),
    ("seventh-bass", 100, 0, 5, 4, "0 maj7 0 maj7/4 5 maj7 5 maj7/7 2 min7 2 min7/10 7 7/4 0 maj"),
    ("vamp-trio-bass", 120, 0, 4, 8, "0 maj 0 maj7/11 0 maj 0 maj7/11 0 maj 0 maj7/11 4 min 5 maj"),
    ("line-trio-bass", 96, 0, 7, 4, "0 maj 0 maj/11 9 min 9 min/10 5 maj 0 maj/4 2 min 7 maj/4"),
    ("mixed-trio-bass", 110, 0, 9, 4, "0 min 0 min/10 5 maj 8 maj7 3 maj/4 10 maj 0 min7/3 7 min"),
]
CHECKS = [
    ("vamp-check", 112, 0, 9, 8, "0 maj 0 maj7/11 0 maj 0 maj7/11 5 maj 5 maj7/11 0 maj 7 maj"),
    ("ballad-check", 68, 0, 10, 4, "0 maj 7 maj/4 9 min 9 min/7 5 maj 0 maj/4 2 min7 7 7"),
    ("rock-check", 128, 0, 2, 4, "0 maj 0 maj/4 5 maj 7 maj/5 0 maj/4 5 maj 7 sus4 7 maj"),
    ("soul-check", 88, 15, 1, 4, "0 maj7 4 min7 9 min7 9 min7/10 2 min7 7 7/4 0 maj6 7 7/7"),
    ("plain-check", 104, 0, 6, 4, "0 maj 9 min 5 maj 7 maj 4 min 9 min 2 min 7 maj"),
    ("jazz-check", 132, 0, 3, 4, "9 min7 2 min7 7 7 0 maj7 5 maj7 11 hdim7 4 7 9 min7"),
    ("vamp-trio-check", 100, 0, 11, 8, "0 maj 0 maj7/11 0 maj 0 maj7/11 4 min 9 min 5 maj 0 maj"),
    ("line-trio-check", 126, 0, 2, 4, "0 maj 7 maj/4 9 min 9 min/7 5 maj 0 maj/4 4 min 7 maj/5"),
    ("plain-trio-check", 116, 0, 5, 4, "0 maj 4 min 9 min 5 maj 2 min 4 min 5 maj 7 maj"),
]
SETS = {"roots": SONGS, "bass": BASSES, "check": CHECKS}
DEGREES = "1 b2 2 b3 3 4 b5 5 #5 6 b7 7".split()
PIANO, BASS, GUITAR, PAD, LEAD, DRUMS = 0, 1, 2, 3, 4, 9


def song(seed, name, tempo, cents, key, beats, text):
    rng, beat, events, lab = random.Random(seed), 60 / tempo, [], []
    parts = text.split()
    chords = [((key + int(parts[i])) % 12, *(parts[i + 1] + "/0").split("/")[:2]) for i in range(0, len(parts), 2)]
    acoustic, trio = name in ("folk", "ballad"), "trio" in name      # a trio is guitar, bass and drums alone
    programs = {PIANO: 4 if name in ("soul-sharp", "funk") else 0, BASS: 32 if name == "jazz" else 33,
                GUITAR: {"jazz": 26, "rock-flat": 29}.get(name, 25 if acoustic else 27), PAD: 48, LEAD: rng.choice((65, 73, 56, 81))}
    bend = 8192 + round(cents / 200 * 8192)
    for channel, program in programs.items():
        events += [(0, 0xC0 | channel, program, 0), (0, 0xE0 | channel, bend & 127, bend >> 7)]

    def note(channel, at, length, pitch, velocity):
        if trio and channel not in (BASS, GUITAR, DRUMS):
            return
        at = max(0.01, at + rng.gauss(0, 0.006))
        events.extend([(at, 0x90 | channel, pitch, max(1, min(127, velocity + rng.randint(-8, 8)))), (at + length * 0.95, 0x80 | channel, pitch, 0)])

    t, turn = 1.0, 0
    lab.append((0, t, "N"))
    while t < 60:
        root, quality, under = chords[turn % len(chords)]
        under = int(under)
        shape, length = SHAPES[quality], beats * beat
        tones = [(root + s) % 12 for s in shape]
        lab.append((t, t + length, f"{NAMES[root]}:{quality}" + (f"/{DEGREES[under]}" if under else "")))
        low = 28 + (root + under - 4) % 12
        for b in range(beats):
            at = t + b * beat
            walk = low if b % 4 == 0 else low + rng.choice([s for s in shape] + ([2] if name == "jazz" else []))
            note(BASS, at, beat, walk if name in ("jazz", "funk") else low, 95)
            if b % 2 == 0:
                for s in shape:                                       # in an inversion around middle C
                    note(PIANO, at, beat * 2, 54 + (root + s - 54) % 12, 70)
            for half in (0, 0.5):
                if acoustic or rng.random() < 0.7:
                    for i, tone in enumerate(tones[:3] + tones[:1]):
                        note(GUITAR, at + half * beat + i * 0.008, beat / 2, 48 + (tone - 48) % 12 + (12 if i == 3 else 0), 100 if trio else 62)
                note(DRUMS, at + half * beat, 0.1, 42, 70)
            note(DRUMS, at, 0.1, 36 if b % 2 == 0 else 38, 100)
            if turn % 8 in (0, 4) and b == 0:
                note(DRUMS, at, 0.5, 49, 85)
            if turn >= 4 and rng.random() < 0.8:                       # a melody: chord tones, and the key's own passing notes
                scale = [(key + s) % 12 for s in (0, 2, 4, 5, 7, 9, 11)]
                note(LEAD, at, beat * 0.6, 72 + rng.choice(tones), 85)
                if rng.random() < 0.5:
                    note(LEAD, at + beat * 0.6, beat * 0.4, 72 + rng.choice(scale), 78)
        for tone in tones:
            note(PAD, t, length, 60 + tone, 45)
        t, turn = t + length, turn + 1
    lab.append((t, t + 1.5, "N"))
    return events, lab, t + 1.5


def main():
    renderer, folder = sys.argv[1], pathlib.Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    which = sys.argv[3] if len(sys.argv) > 3 else "roots"
    for seed, entry in enumerate(SETS[which], {"roots": 0, "bass": 100, "check": 200}[which]):
        events, lab, length = song(seed, *entry)
        text = "".join(f"{at:.5f} {s} {a} {b}\n" for at, s, a, b in sorted(events, key=lambda e: e[0]))
        subprocess.run([renderer, folder / (entry[0] + ".wav"), str(length)], input=text, text=True, check=True)
        (folder / (entry[0] + ".lab")).write_text("".join(f"{a:.3f} {b:.3f} {c}\n" for a, b, c in lab))


main()
