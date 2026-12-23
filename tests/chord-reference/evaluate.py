"""Scores the chord detection against .lab files of the right chords (see evaluate.sh). Each score is the
share of the time that's right:

  root      the root
  triad     the root, and major or minor (or diminished, augmented or suspended)
  sevenths  the whole chord, but for its bass
  bass      the lowest note: the root, unless the chord's written with another, e.g. E:maj/7

Songs without a .lab beside them just have their chords printed.
"""
import pathlib
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

PITCH = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
DEGREES = {d: i for i, d in enumerate("1 b2 2 b3 3 4 b5 5 #5 6 b7 7".split())}
FAMILY = {"maj": "maj", "7": "maj", "maj7": "maj", "maj6": "maj", "min": "min", "min7": "min", "min6": "min",
          "minmaj7": "min", "dim": "dim", "dim7": "dim", "hdim7": "dim", "aug": "aug", "sus2": "sus", "sus4": "sus"}


def parse(label):
    """(root, family, quality, bass), None for no chord, or False for one that isn't scored."""
    m = re.match(r"([A-G])([#b]*)(?::([^/(]*))?", label)
    if label == "N":
        return None
    if not m:
        return False
    root = (PITCH[m[1]] + m[2].count("#") - m[2].count("b")) % 12
    quality = {"9": "7", "maj9": "maj7", "min9": "min7", "11": "7", "13": "7", "": "maj", None: "maj"}.get(m[3], m[3])
    bass = (root + DEGREES.get(label.partition("/")[2], 0)) % 12
    return (root, FAMILY[quality], quality, bass) if quality in FAMILY else False


def read(text):
    return [(float(a), float(b), parse(c)) for a, b, c in (line.split()[:3] for line in text.splitlines() if line.strip())]


def at(segments, t):
    return next((c for a, b, c in segments if a <= t < b), None)


def score(right, found):
    totals, n, end = [0, 0, 0, 0], 0, max(b for _, b, _ in right)
    for i in range(int(end * 50)):
        want, got = at(right, i / 50), at(found, i / 50)
        if not want:
            continue
        n += 1
        if got:
            same = [want[:k] == got[:k] for k in (1, 2, 3)] + [want[3] == got[3]]
            totals = [x + s for x, s in zip(totals, same)]
    return [100 * x / max(1, n) for x in totals]


def main():
    tool, model, *rest = sys.argv[1:]
    options = rest[:rest.index("--")]
    songs = [pathlib.Path(p) for p in rest[rest.index("--") + 1:]]

    def run(song):
        return subprocess.run([tool, model, song, *options], capture_output=True, text=True)

    with ThreadPoolExecutor(4) as pool:
        results = list(pool.map(run, songs))

    scores = []
    print(f"{'':24} {'root':>6} {'triad':>6} {'sevenths':>8} {'bass':>6}")
    for song, result in zip(songs, results):
        if result.returncode != 0:
            sys.exit(f"{song}: {result.stderr}")
        lab = song.with_suffix(".lab")
        if lab.exists():
            s = score(read(lab.read_text()), read(result.stdout))
            scores.append(s)
            print(f"{song.stem[:24]:24} {s[0]:6.1f} {s[1]:6.1f} {s[2]:8.1f} {s[3]:6.1f}   {result.stderr.strip()}")
        else:
            print(f"{song.name}   {result.stderr.strip()}\n{result.stdout}")
    if scores:
        print(f"{'average':24} " + "{:6.1f} {:6.1f} {:8.1f} {:6.1f}".format(*(sum(c) / len(scores) for c in zip(*scores))))


main()
