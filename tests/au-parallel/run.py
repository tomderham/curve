#!/usr/bin/env python3
"""
Checks installed Audio Units stand Curve's Multi-Core Processing: several copies of each plug-in
rendered at the same time on several threads, as Curve renders a preset with the plug-in on more
than one branch. Run by hand, not by tests/run_all.sh.

Each plug-in runs in its own AUParallelWorker process (au_parallel_worker.mm), so a crash or a
hang only ends that plug-in's run. The worker renders the copies in real time on one thread, then
on several, then switching between the two, and reports:

  PASS      every copy's level on several threads matched its level on one, nothing wasn't finite
  WARN      a copy's level changed by more than 12 dB, output that wasn't finite, or the copies
            never ran at the same time
  FAIL      the plug-in didn't load
  HANG      the rendering thread stopped
  CRASH     the worker crashed (with the crashed thread's top frames, from the crash report)
  TIMEOUT   the worker didn't finish

Usage:
  python3 tests/au-parallel/run.py --preset ~/Library/Application\\ Support/Curve/Presets/NAME.filtergraph
      The AUs in a Curve preset, each with the state saved in it
  python3 tests/au-parallel/run.py --filter 'piano|amp'
      Installed AUs whose name or identifier matches
  python3 tests/au-parallel/run.py --skip-apple
      Every installed AU but Apple's own (takes a while: about 20 s each)
"""

from __future__ import annotations

import argparse
import json
import re
import signal
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BUILD_DIR = REPO_ROOT / "build"
WORKER_REL_PATH = Path("tests/au-parallel/au_parallel_worker_artefacts/Release/AUParallelWorker.app/Contents/MacOS/AUParallelWorker")
DIAGNOSTIC_REPORTS = Path.home() / "Library/Logs/DiagnosticReports"


def find_worker(build_dir: Path) -> Path:
    for p in (build_dir / WORKER_REL_PATH,
              build_dir / str(WORKER_REL_PATH).replace("/Release/", "/Debug/"),
              build_dir / str(WORKER_REL_PATH).replace("/Release/", "/")):
        if p.is_file():
            return p
    return build_dir / WORKER_REL_PATH


def ensure_worker(build_dir: Path, rebuild: bool) -> Path:
    worker = find_worker(build_dir)
    if rebuild or not worker.is_file():
        print(f"Building au_parallel_worker in {build_dir}...", flush=True)
        subprocess.run(["cmake", "--build", str(build_dir), "--target", "au_parallel_worker", "-j", "8"], check=True)
        worker = find_worker(build_dir)
    if not worker.is_file():
        sys.exit(f"No worker at {worker}")
    return worker


def list_installed(worker: Path) -> list[dict[str, str]]:
    out = subprocess.run([str(worker), "--list"], capture_output=True, text=True, timeout=60, check=True).stdout
    plugins = []
    for line in out.splitlines():
        line = line.strip()
        if line.startswith("{"):
            try:
                item = json.loads(line)
                if "id" in item and "name" in item:
                    plugins.append(item)
            except json.JSONDecodeError:
                pass
    return plugins


def plugins_in_preset(path: Path) -> list[dict[str, str]]:
    root = ET.parse(path).getroot()
    seen, plugins = set(), []
    for f in root.iter("FILTER"):
        p = f.find("PLUGIN")
        if p is None or p.get("format") != "AudioUnit":
            continue
        ident = p.get("file", "")
        if ident and ident not in seen:
            seen.add(ident)
            plugins.append({"id": ident, "name": p.get("name", ident)})
    return plugins


def signal_name(code: int) -> str:
    if code >= 0:
        return f"exit {code}"
    try:
        return signal.Signals(-code).name
    except ValueError:
        return f"signal {-code}"


def find_crash(pid: int, since: float, wait_s: float = 10.0) -> list[str]:
    """The crashed thread's name and top frames, from the crash report, which can take a moment."""
    deadline = time.monotonic() + wait_s
    while time.monotonic() < deadline:
        for path in sorted(DIAGNOSTIC_REPORTS.glob("AUParallelWorker*.ips"), key=lambda p: p.stat().st_mtime, reverse=True):
            if path.stat().st_mtime < since - 1:
                continue
            try:
                _, _, body = path.read_text(errors="replace").partition("\n")
                report = json.loads(body)
            except (OSError, json.JSONDecodeError):
                continue
            if report.get("pid") != pid:
                continue
            images = report.get("usedImages", [])
            threads = report.get("threads", [])
            idx = report.get("faultingThread", 0)
            lines = []
            if 0 <= idx < len(threads):
                t = threads[idx]
                lines.append(f"thread: {t.get('name') or t.get('queue') or idx}")
                for fr in t.get("frames", [])[:5]:
                    ii = fr.get("imageIndex")
                    image = images[ii].get("name", "?") if isinstance(ii, int) and 0 <= ii < len(images) else "?"
                    lines.append(f"  {image} {fr.get('symbol') or '+' + str(fr.get('imageOffset', '?'))}")
            lines.append(f"report: {path}")
            return lines
        time.sleep(0.5)
    return []


@dataclass
class Result:
    plugin: dict[str, str]
    status: str = "PASS"
    seconds: float = 0.0
    detail: str = ""
    lines: list[str] = field(default_factory=list)


def run_one(worker: Path, plugin: dict[str, str], args: argparse.Namespace) -> Result:
    cmd = [str(worker), "--test", plugin["id"], "--copies", str(args.copies), "--seconds", str(args.seconds),
           "--warm-up", str(args.warm_up),
           "--sample-rate", str(args.sample_rate), "--block-size", str(args.block_size)]
    if args.preset:
        cmd += ["--state-from-filtergraph", str(args.preset)]

    r = Result(plugin)
    wall = time.time()
    t0 = time.monotonic()
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    timeout = args.timeout or (args.seconds + args.warm_up) * 4 + 90
    try:
        out, err = proc.communicate(timeout=timeout)
        timed_out = False
    except subprocess.TimeoutExpired:
        proc.kill()
        out, err = proc.communicate()
        timed_out = True
    r.seconds = time.monotonic() - t0

    last_phase = "startup"
    for line in (out or "").splitlines():
        if line.startswith("PHASE "):
            last_phase = line[6:]
        if line.startswith(("RESULT", "TIMING", "WARN", "FAIL", "INFO tasks")):
            r.lines.append(line)

    if timed_out:
        r.status, r.detail = "TIMEOUT", f"no end after {timeout:.0f} s, in {last_phase}"
    elif proc.returncode == 0:
        r.status = "PASS"
    elif proc.returncode == 1:
        r.status, r.detail = "WARN", "; ".join(l[5:] for l in r.lines if l.startswith("WARN ") and "total=" not in l)
    elif proc.returncode == 3:
        r.status, r.detail = "HANG", next((l[5:] for l in r.lines if l.startswith("FAIL ")), last_phase)
    elif proc.returncode < 0:
        r.status, r.detail = "CRASH", f"{signal_name(proc.returncode)} in {last_phase}"
        r.lines += find_crash(proc.pid, wall)
    else:
        r.status = "FAIL"
        r.detail = next((l[5:] for l in r.lines if l.startswith("FAIL ")), f"{signal_name(proc.returncode)} in {last_phase}")
    if r.status != "PASS" and err:
        tail = [l for l in err.splitlines() if l.strip()][-3:]
        if tail:
            r.lines.append("stderr: " + " | ".join(tail))
    return r


def timing_summary(r: Result) -> str:
    t = {}
    for line in r.lines:
        if line.startswith("TIMING "):
            fields = dict(kv.split("=", 1) for kv in line.split()[1:] if "=" in kv)
            t[fields.get("phase")] = fields
    if "serial" in t and "parallel" in t:
        s, p = t["serial"], t["parallel"]
        return (f"block time median {s['median']} -> {p['median']}, worst {s['worst']} -> {p['worst']}, "
                f"late {s['late']}/{s['blocks']} -> {p['late']}/{p['blocks']}")
    return ""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    parser.add_argument("--rebuild", action="store_true", help="Build the worker again first")
    parser.add_argument("--preset", type=Path, help="Test the AUs in this Curve preset, with their saved states")
    parser.add_argument("--filter", "-f", default="", help="Regex on the plug-in's name or identifier")
    parser.add_argument("--skip-apple", action="store_true", help="Leave out Apple's own AUs")
    parser.add_argument("--list", action="store_true", help="Only list the AUs that would be tested")
    parser.add_argument("--copies", type=int, default=3, help="Copies rendered at once (default 3)")
    parser.add_argument("--seconds", type=float, default=12.0, help="Rendering time per plug-in (default 12)")
    parser.add_argument("--warm-up", type=float, default=5.0,
                        help="Seconds rendered first, not measured, for plug-ins that load in the background (default 5)")
    parser.add_argument("--block-size", type=int, default=128)
    parser.add_argument("--sample-rate", type=int, default=48000)
    parser.add_argument("--jobs", "-j", type=int, default=1,
                        help="Plug-ins at once (default 1: each already uses 4 cores, and timing is measured)")
    parser.add_argument("--timeout", type=float, default=0.0, help="Seconds before a worker counts as stuck")
    parser.add_argument("--json-out", type=Path)
    args = parser.parse_args()

    worker = ensure_worker(args.build_dir, args.rebuild)

    if args.preset:
        args.preset = args.preset.expanduser().resolve()
        plugins = plugins_in_preset(args.preset)
    else:
        plugins = list_installed(worker)
    if args.filter:
        rx = re.compile(args.filter, re.I)
        plugins = [p for p in plugins if rx.search(p["name"]) or rx.search(p["id"])]
    if args.skip_apple:
        plugins = [p for p in plugins if not p["id"].endswith(",appl")]

    if args.list or not plugins:
        for p in plugins:
            print(f"{p['name']}  ({p['id']})")
        if not plugins:
            print("No AUs to test.")
        return 0

    print(f"Testing {len(plugins)} AU(s), {args.copies} copies each, {args.seconds:.0f} s, "
          f"block {args.block_size} at {args.sample_rate} Hz\n", flush=True)

    results: list[Result] = []
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        for r in pool.map(lambda p: run_one(worker, p, args), plugins):
            results.append(r)
            print(f"{r.status:<8} {r.seconds:5.1f}s  {r.plugin['name']}" + (f"  -> {r.detail}" if r.detail else ""), flush=True)
            if timing := timing_summary(r):
                print(f"{'':16}{timing}")
            if r.status not in ("PASS", "WARN"):
                for line in r.lines:
                    print(f"{'':16}{line}")

    counts = {}
    for r in results:
        counts[r.status] = counts.get(r.status, 0) + 1
    print("\n" + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))

    if args.json_out:
        args.json_out.write_text(json.dumps([r.__dict__ for r in results], indent=2))

    return 0 if all(r.status == "PASS" for r in results) else 1


if __name__ == "__main__":
    sys.exit(main())
