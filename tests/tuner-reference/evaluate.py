"""Scores the Tuner's pitch detection on public recordings with pitch labels. Run by hand: see
evaluate.sh, which builds tuner_timeline first.

NSynth (https://magenta.tensorflow.org/datasets/nsynth, CC BY 4.0): single notes, 4 seconds each,
of real and synthetic instruments, labelled with their MIDI note. Its test set's examples.json
and audio/ folder. For each note: whether the tuner names it, any frame an octave or more off, how
soon it shows the right note, and how much the steady reading moves.

GuitarSet (https://guitarset.weebly.com, CC BY 4.0): acoustic guitar through a microphone, with
each string's pitch contour from a hexaphonic pickup. Only the solos, and only where one string
sounds: the share of those moments the tuner reads, and how often it reads the same note as the
contour.

Usage: python3 evaluate.py TIMELINE_TOOL [--nsynth DIR] [--guitarset DIR] [--limit N]
"""

import argparse
import collections
import json
import math
import os
import statistics
import subprocess
import sys

STEADY, SETTLING = 2, 1


def run_timelines(tool, paths, batch=64):
    """{path: [(time, state, hz, note, cents, sigma), ...]}"""
    out = {}
    for start in range(0, len(paths), batch):
        text = subprocess.run([tool] + paths[start:start + batch], capture_output=True, text=True, check=True).stdout
        current = None
        for line in text.splitlines():
            if line.startswith('# '):
                current = line[2:]
                out[current] = []
            elif current is not None:
                t, state, hz, note, cents, sigma = line.split()
                out[current].append((float(t), int(state), float(hz), int(note), float(cents), float(sigma)))
    return out


def percent(part, whole):
    return 100.0 * part / whole if whole else float('nan')


def evaluate_nsynth(tool, folder, limit):
    examples = json.load(open(os.path.join(folder, 'examples.json')))
    chosen = [(name, ex) for name, ex in sorted(examples.items()) if 21 <= ex['pitch'] <= 108]
    if limit:
        chosen = chosen[:limit]

    paths = [os.path.join(folder, 'audio', name + '.wav') for name, _ in chosen]
    timelines = run_timelines(tool, paths)

    groups = collections.defaultdict(lambda: collections.Counter())
    locks = collections.defaultdict(list)
    jitters = collections.defaultdict(list)
    offsets = collections.defaultdict(list)
    worst = []

    for (name, ex), path in zip(chosen, paths):
        frames = timelines.get(path, [])
        key = (ex['instrument_family_str'], ex['instrument_source_str'])
        g = groups[key]
        g['notes'] += 1
        midi = ex['pitch']

        active = [f for f in frames if f[1] in (STEADY, SETTLING) and f[2] > 0]
        steady = [f for f in active if f[1] == STEADY]
        if not active:
            g['unread'] += 1
            continue

        octave = any(abs(12 * math.log2(f[2] / (440.0 * 2 ** ((midi - 69) / 12)))) > 6 for f in active)
        g['octave'] += octave
        if octave:
            worst.append(name)

        # The note it settles on: the commonest among steady frames, or among all if none are
        notes = collections.Counter(f[3] for f in (steady or active))
        settled = notes.most_common(1)[0][0]
        g['right'] += settled == midi
        g['steady'] += bool(steady)

        first_right = next((f[0] for f in active if f[3] == midi), None)
        first_sound = next((f[0] for f in active), None)
        if first_right is not None and first_sound is not None:
            locks[key].append(first_right - frames[0][0])

        # How much a steady reading moves over a second from 0.5 s in, and where it sits
        window = [f[4] for f in steady if 0.5 <= f[0] <= 1.5 and f[3] == midi]
        if len(window) > 20:
            jitters[key].append(statistics.pstdev(window))
            offsets[key].append(statistics.median(window))

    print('NSynth test set: %d notes from A0 to C8' % sum(g['notes'] for g in groups.values()))
    print('%-22s %6s %8s %8s %8s %9s %10s %10s' % ('family, source', 'notes', 'right %', 'octave', 'unread', 'steady %', 'lock (ms)', 'sd (c)'))
    totals = collections.Counter()
    for key in sorted(groups):
        g = groups[key]
        totals.update(g)
        lock = 1000 * statistics.median(locks[key]) if locks[key] else float('nan')
        jitter = statistics.median(jitters[key]) if jitters[key] else float('nan')
        print('%-22s %6d %8.1f %8d %8d %9.1f %10.0f %10.3f' % (', '.join(key), g['notes'], percent(g['right'], g['notes']),
              g['octave'], g['unread'], percent(g['steady'], g['notes']), lock, jitter))
    print('%-22s %6d %8.1f %8d %8d %9.1f' % ('all', totals['notes'], percent(totals['right'], totals['notes']),
          totals['octave'], totals['unread'], percent(totals['steady'], totals['notes'])))
    if worst:
        print('Notes with a frame an octave or more off (first 20):')
        for name in worst[:20]:
            print('   ', name)
    print()


def contour_frames(jams):
    """Per string, a list of (time, hz or 0) from its pitch contour."""
    strings = {}
    for a in jams['annotations']:
        if a['namespace'] != 'pitch_contour':
            continue
        data = a['data']
        if isinstance(data, dict):
            rows = zip(data['time'], data['value'])
        else:
            rows = ((d['time'], d['value']) for d in data)
        strings[a['annotation_metadata']['data_source']] = [(t, v['frequency'] if v.get('voiced') else 0.0) for t, v in rows]
    return strings


def evaluate_guitarset(tool, folder, limit):
    annotations = os.path.join(folder, 'annotation')
    audio = os.path.join(folder, 'audio_mono-mic')
    names = sorted(n[:-5] for n in os.listdir(annotations) if n.endswith('_solo.jams'))
    if limit:
        names = names[:limit]
    paths = [os.path.join(audio, n + '_mic.wav') for n in names]
    timelines = run_timelines(tool, paths)

    counts = collections.Counter()
    errors = []
    for name, path in zip(names, paths):
        frames = timelines.get(path, [])
        if not frames:
            continue
        strings = contour_frames(json.load(open(os.path.join(annotations, name + '.jams'))))

        # The contours, on the tuner's 5 ms grid: which strings sound, and at what pitch
        grid = collections.defaultdict(dict)
        for s, rows in strings.items():
            for t, hz in rows:
                if hz > 0:
                    grid[int(round(t / 0.005))][s] = hz

        for t, state, hz, note, cents, sigma in frames:
            # The tuner's frame stands for about 20 ms earlier (its window and its lag)
            sounding = grid.get(int(round((t - 0.02) / 0.005)), {})
            if len(sounding) != 1:
                continue
            truth = next(iter(sounding.values()))
            counts['mono'] += 1
            if state not in (STEADY, SETTLING) or hz <= 0:
                continue
            counts['read'] += 1
            c = 1200 * math.log2(hz / truth)
            if abs(c) > 600:
                counts['octave'] += 1
                counts['octave down' if c < 0 else 'octave up'] += 1
            elif abs(c) > 50:
                counts['other'] += 1
            else:
                counts['same'] += 1
                if state == STEADY:
                    errors.append(abs(c))

    print('GuitarSet solos, microphone: %d moments with one string sounding' % counts['mono'])
    print('  read:                           %5.1f %%' % percent(counts['read'], counts['mono']))
    print('  of those read, same note:       %5.1f %%' % percent(counts['same'], counts['read']))
    print('  octave or more off:             %5.2f %% (%.2f %% down, %.2f %% up)' % (percent(counts['octave'], counts['read']),
          percent(counts['octave down'], counts['read']), percent(counts['octave up'], counts['read'])))
    print('  another note, under an octave:  %5.2f %%' % percent(counts['other'], counts['read']))
    if errors:
        errors.sort()
        print('  steady readings against the contour: median %.1f, 90th percentile %.1f cents' %
              (errors[len(errors) // 2], errors[int(len(errors) * 0.9)]))
        print('  (the contours come from a pitch tracker on the pickup, not a reference: a few cents\n'
              '   either way is theirs as much as the tuner\'s, and slides and vibrato are in them)')
    print()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('tool')
    parser.add_argument('--nsynth')
    parser.add_argument('--guitarset')
    parser.add_argument('--limit', type=int, default=0)
    args = parser.parse_args()

    if args.nsynth:
        evaluate_nsynth(args.tool, args.nsynth, args.limit)
    if args.guitarset:
        evaluate_guitarset(args.tool, args.guitarset, args.limit)
    if not args.nsynth and not args.guitarset:
        print('Give --nsynth and/or --guitarset', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
