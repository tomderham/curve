#!/usr/bin/env python3
"""
Parallel AU plugin load/unload stability tester using Curve's JUCE AU host.

Runs each AU plugin in its own isolated worker subprocess so crashes, aborts,
and hangs are caught without killing the test run, and runs multiple workers in
parallel so large plugin collections finish quickly.

Each run tears the editor and the AU down in one configuration, TEARDOWN/POOL:

  teardown  preset       As a preset change: windows deleted, then the AU disposed, in one message
            remove-node  As deleting a node: the AU disposed inside the window's destructor
            deferred     The window deleted, then the AU disposed in a later message
  pool      none         No autorelease pool of the host's own, as Curve and JUCE are now
            editor       A pool around deleting the editor (the proposed JUCE fix)
            window       A pool around deleting the whole window (a pool in PluginGraph)

--configs all runs every plugin in every configuration, and --repeats runs each
several times, so a configuration's effect on the whole cohort can be compared.
"""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import json
import os
import random
import re
import signal
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BUILD_DIR = REPO_ROOT / "build"
WORKER_REL_PATH = (
    Path("tests/au-stability/au_stability_worker_artefacts")
    / "Release/AUStabilityWorker.app/Contents/MacOS/AUStabilityWorker"
)
DIAGNOSTIC_REPORTS = Path.home() / "Library/Logs/DiagnosticReports"

TEARDOWNS = ("preset", "remove-node", "deferred")
POOLS = ("none", "editor", "window")
ALL_CONFIGS = (
    "preset/none",
    "preset/editor",
    "preset/window",
    "remove-node/none",
    "remove-node/editor",
    "remove-node/window",
    "deferred/none",
)
HAZARD_FATES = ("after_dispose_same_message", "after_dispose_later")
FATES = ("before_dispose",) + HAZARD_FATES + ("not_freed",)

ZOMBIE_RX = re.compile(r"\*\*\* -\[(\S+) (\S+)\]: message sent to deallocated instance")


def find_worker_binary(build_dir: Path) -> Path:
    candidates = [
        build_dir / WORKER_REL_PATH,
        build_dir
        / "tests/au-stability/au_stability_worker_artefacts/Debug/AUStabilityWorker.app/Contents/MacOS/AUStabilityWorker",
        build_dir
        / "tests/au-stability/au_stability_worker_artefacts/AUStabilityWorker.app/Contents/MacOS/AUStabilityWorker",
    ]
    for p in candidates:
        if p.is_file():
            return p
    return candidates[0]


def ensure_worker_built(build_dir: Path, force_build: bool) -> Path:
    worker = find_worker_binary(build_dir)
    if worker.is_file() and not force_build:
        return worker

    if not (build_dir / "CMakeCache.txt").is_file():
        print(f"Configuring CMake build in {build_dir}...", file=sys.stderr)
        subprocess.run(
            ["cmake", "-B", str(build_dir), "-DCMAKE_BUILD_TYPE=Release", str(REPO_ROOT)],
            check=True,
        )

    print("Building au_stability_worker...", file=sys.stderr)
    subprocess.run(
        ["cmake", "--build", str(build_dir), "--target", "au_stability_worker", "-j"],
        check=True,
    )
    worker = find_worker_binary(build_dir)
    if not worker.is_file():
        raise FileNotFoundError(f"Worker binary not found after build: {worker}")
    return worker


def list_plugins(worker: Path) -> list[dict[str, str]]:
    proc = subprocess.run(
        [str(worker), "--list"],
        capture_output=True,
        text=True,
        timeout=30,
        check=True,
    )
    plugins: list[dict[str, str]] = []
    for line in proc.stdout.splitlines():
        line = line.strip()
        if not line.startswith("{"):
            continue
        try:
            item = json.loads(line)
            if "id" in item and "name" in item:
                plugins.append(item)
        except json.JSONDecodeError:
            pass
    return plugins


def is_apple_au(plugin: dict[str, str]) -> bool:
    return plugin["id"].endswith(",appl")


def signal_name(returncode: int) -> str:
    if returncode >= 0:
        return f"exit {returncode}"
    sig = -returncode
    try:
        return f"{signal.Signals(sig).name} ({sig})"
    except ValueError:
        return f"SIG {sig}"


def parse_config(text: str) -> tuple[str, str]:
    teardown, _, pool = text.partition("/")
    if teardown not in TEARDOWNS or pool not in POOLS:
        raise argparse.ArgumentTypeError(
            f"bad config {text!r}: expected TEARDOWN/POOL with TEARDOWN in {TEARDOWNS} and POOL in {POOLS}"
        )
    return teardown, pool


def find_crash_report(pid: int, since: float, wait_s: float) -> dict | None:
    """The crash report ReportCrash writes for a worker, which can take a few seconds."""
    deadline = time.monotonic() + wait_s
    while True:
        try:
            candidates = [
                p for p in DIAGNOSTIC_REPORTS.glob("AUStabilityWorker*.ips") if p.stat().st_mtime >= since - 1
            ]
        except OSError:
            candidates = []
        for path in sorted(candidates, key=lambda p: p.stat().st_mtime, reverse=True):
            try:
                header, _, body = path.read_text(errors="replace").partition("\n")
                report = json.loads(body)
            except (OSError, json.JSONDecodeError):
                continue
            if report.get("pid") == pid:
                report["_path"] = str(path)
                return report
        if time.monotonic() >= deadline:
            return None
        time.sleep(0.5)


def crash_signature(report: dict, max_frames: int = 4) -> dict:
    """The exception and top frames of the crashed thread, to tell whose code crashed."""
    images = report.get("usedImages", [])
    threads = report.get("threads", [])
    idx = report.get("faultingThread", 0)
    frames = []
    thread_name = ""
    if 0 <= idx < len(threads):
        thread = threads[idx]
        thread_name = thread.get("name") or thread.get("queue") or ""
        for f in thread.get("frames", [])[:max_frames]:
            image = ""
            ii = f.get("imageIndex")
            if isinstance(ii, int) and 0 <= ii < len(images):
                image = images[ii].get("name") or Path(images[ii].get("path", "?")).name
            symbol = f.get("symbol") or f"+{f.get('imageOffset', '?')}"
            frames.append(f"{image} {symbol}".strip())
    exc = report.get("exception", {})
    return {
        "exception": " ".join(x for x in (exc.get("type"), exc.get("signal")) if x),
        "thread": thread_name,
        "frames": frames,
        "report": report.get("_path", ""),
    }


@dataclass
class RunResult:
    plugin_id: str
    name: str
    config: str
    repeat: int
    status: str  # PASS, FAIL, CRASH, TIMEOUT
    duration_s: float
    last_phase: str = ""
    detail: str = ""
    warnings: list[str] = field(default_factory=list)
    view_fates: dict[str, int] = field(default_factory=dict)
    view_class: str = ""
    zombie: str = ""
    crash: dict | None = None
    stderr_tail: str = ""
    sequential: bool = False

    @property
    def hazard_cycles(self) -> int:
        return sum(self.view_fates.get(f, 0) for f in HAZARD_FATES)


def test_one_plugin(
    worker: Path,
    plugin: dict[str, str],
    config: str,
    repeat: int,
    args: argparse.Namespace,
    sequential: bool = False,
) -> RunResult:
    teardown, pool = parse_config(config)
    cmd = [
        str(worker),
        "--test", plugin["id"],
        "--cycles", str(args.cycles),
        "--teardown", teardown,
        "--pool", pool,
        "--ui-ms", str(args.ui_ms),
        "--drain-ms", str(args.drain_ms),
        "--sample-rate", str(args.sample_rate),
        "--block-size", str(args.block_size),
    ]
    if args.no_ui:
        cmd.append("--no-ui")
    if args.visible_ui:
        cmd.append("--visible-ui")
    if args.audio_thread:
        cmd.append("--audio-thread")
    if args.release_before_dispose:
        cmd.append("--release-before-dispose")
    if args.window_change:
        cmd += ["--window-change", args.window_change]

    env = os.environ.copy()
    if args.zombies:
        env["NSZombieEnabled"] = "YES"

    result = RunResult(plugin["id"], plugin["name"], config, repeat, "PASS", 0.0, sequential=sequential)
    wall_start = time.time()
    t0 = time.monotonic()
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
    timed_out = False
    try:
        stdout, stderr = proc.communicate(timeout=args.timeout)
    except subprocess.TimeoutExpired:
        timed_out = True
        proc.kill()
        stdout, stderr = proc.communicate()
    result.duration_s = time.monotonic() - t0
    stdout = stdout or ""
    stderr = stderr or ""

    last_phase = "startup"
    fail_detail = ""
    fates: collections.Counter[str] = collections.Counter()
    for line in stdout.splitlines():
        if line.startswith("PHASE "):
            last_phase = line[len("PHASE "):].strip()
        elif line.startswith("WARN "):
            result.warnings.append(line[len("WARN "):].strip())
        elif line.startswith("FAIL "):
            fail_detail = line[len("FAIL "):].strip()
        elif line.startswith("VIEW "):
            fields = dict(kv.split("=", 1) for kv in line[len("VIEW "):].split() if "=" in kv)
            fates[fields.get("fate", "?")] += 1
            result.view_class = result.view_class or fields.get("class", "")
    result.last_phase = last_phase
    result.view_fates = dict(fates)

    if m := ZOMBIE_RX.search(stderr):
        result.zombie = f"-[{m.group(1)} {m.group(2)}]"

    stderr_lines = [l for l in stderr.splitlines() if l.strip()]
    result.stderr_tail = " | ".join(stderr_lines[-3:]) if stderr_lines else ""

    if timed_out:
        result.status = "TIMEOUT"
        result.detail = f"Hung > {args.timeout:.0f}s at {last_phase}"
    elif proc.returncode == 0 and "PASS " in stdout:
        result.status = "PASS"
        result.stderr_tail = ""
    elif proc.returncode < 0:
        result.status = "CRASH"
        result.detail = f"{signal_name(proc.returncode)} during {last_phase}"
        if args.crash_reports:
            if report := find_crash_report(proc.pid, wall_start, args.crash_report_wait):
                result.crash = crash_signature(report)
    else:
        result.status = "FAIL"
        result.detail = fail_detail or f"{signal_name(proc.returncode)} during {last_phase}"
    return result


def describe(r: RunResult) -> str:
    text = f"{r.status:<7} {r.duration_s:5.2f}s  {r.name}  [{r.config} #{r.repeat}]"
    if r.status != "PASS":
        text += f"  -> {r.detail}"
        if r.zombie:
            text += f"  zombie {r.zombie}"
        if r.crash and r.crash["frames"]:
            text += f"  at {r.crash['frames'][0]}"
    elif r.hazard_cycles:
        text += f"  [view freed after dispose in {r.hazard_cycles} cycle(s)]"
    return text


def summarise(results: list[RunResult], configs: list[str]) -> dict:
    by_config: dict[str, list[RunResult]] = {c: [] for c in configs}
    for r in results:
        by_config[r.config].append(r)

    config_summary = {}
    for c, runs in by_config.items():
        statuses = collections.Counter(r.status for r in runs)
        fates: collections.Counter[str] = collections.Counter()
        for r in runs:
            fates.update(r.view_fates)
        plugins_failing = {r.plugin_id for r in runs if r.status != "PASS"}
        plugins_hazard = {r.plugin_id for r in runs if r.hazard_cycles}
        config_summary[c] = {
            "runs": len(runs),
            "statuses": dict(statuses),
            "plugins": len({r.plugin_id for r in runs}),
            "plugins_failing": len(plugins_failing),
            "plugins_with_view_freed_after_dispose": len(plugins_hazard),
            "view_fates": {f: fates.get(f, 0) for f in FATES},
        }

    per_plugin: dict[str, dict] = {}
    for r in results:
        p = per_plugin.setdefault(r.plugin_id, {"name": r.name, "view_class": "", "configs": {}})
        p["view_class"] = p["view_class"] or r.view_class
        c = p["configs"].setdefault(r.config, {"runs": 0, "failed": 0, "hazard_runs": 0, "not_freed_runs": 0,
                                               "outcomes": []})
        c["runs"] += 1
        c["failed"] += r.status != "PASS"
        c["hazard_runs"] += r.hazard_cycles > 0
        c["not_freed_runs"] += r.view_fates.get("not_freed", 0) > 0
        if r.status != "PASS":
            c["outcomes"].append(r.detail)

    return {"configs": config_summary, "plugins": per_plugin}


def print_summary(summary: dict, configs: list[str], results: list[RunResult], total_s: float) -> None:
    print("\n" + "=" * 100)
    print(f"Finished {len(results)} runs in {total_s:.1f}s\n")

    width = max(len(c) for c in configs)
    print(f"{'config':<{width}}  {'runs':>5} {'pass':>5} {'crash':>5} {'hang':>5} {'fail':>5}  "
          f"{'plugins failing':>15}  {'plugins hazard':>14}  view fates per cycle (before / same msg / later / not freed)")
    for c in configs:
        s = summary["configs"][c]
        st = s["statuses"]
        vf = s["view_fates"]
        print(f"{c:<{width}}  {s['runs']:>5} {st.get('PASS', 0):>5} {st.get('CRASH', 0):>5} "
              f"{st.get('TIMEOUT', 0):>5} {st.get('FAIL', 0):>5}  "
              f"{s['plugins_failing']:>15}  {s['plugins_with_view_freed_after_dispose']:>14}  "
              f"{vf['before_dispose']} / {vf['after_dispose_same_message']} / {vf['after_dispose_later']} / "
              f"{vf['not_freed']}")
    print("\n  plugins hazard: plugins whose view was freed after its AU was disposed in at least one run")

    # Plugins whose stability differs between configurations
    if len(configs) > 1:
        differing = []
        for pid, p in summary["plugins"].items():
            cells = [p["configs"].get(c) for c in configs]
            failed = [cell["failed"] if cell else None for cell in cells]
            if len({f for f in failed if f is not None}) > 1:
                differing.append((p["name"], pid, cells))
        if differing:
            print(f"\nPlugins whose failures differ between configurations ({len(differing)}), failed/runs:")
            print(f"  {'plugin':<32} " + " ".join(f"{c:>{max(len(c), 7)}}" for c in configs))
            for name, pid, cells in sorted(differing, key=lambda x: x[0].lower()):
                row = " ".join(
                    f"{(str(cell['failed']) + '/' + str(cell['runs'])) if cell else '-':>{max(len(c), 7)}}"
                    for c, cell in zip(configs, cells)
                )
                print(f"  {name[:32]:<32} {row}")

    always = [
        (p["name"], p) for p in summary["plugins"].values()
        if all((p["configs"].get(c) or {}).get("failed", 0) == (p["configs"].get(c) or {}).get("runs", -1)
               for c in configs)
    ]
    if always:
        print(f"\nPlugins failing every run in every configuration ({len(always)}):")
        for name, p in sorted(always, key=lambda x: x[0].lower()):
            first = next((o for c in configs for o in (p["configs"].get(c) or {}).get("outcomes", [])), "")
            print(f"  - {name}: {first}")

    crashes = [r for r in results if r.status == "CRASH"]
    if crashes:
        print("\nCrashes, by plugin and where they crashed:")
        grouped: dict[tuple[str, str], list[RunResult]] = collections.defaultdict(list)
        for r in crashes:
            where = r.zombie or (r.crash["frames"][0] if r.crash and r.crash["frames"] else r.last_phase)
            grouped[(r.name, where)].append(r)
        for (name, where), runs in sorted(grouped.items(), key=lambda x: x[0][0].lower()):
            cfgs = collections.Counter(r.config for r in runs)
            cfg_text = ", ".join(f"{c} x{n}" for c, n in sorted(cfgs.items()))
            thread = next((r.crash["thread"] for r in runs if r.crash and r.crash["thread"]), "")
            print(f"  - {name}: {where}{'  (thread ' + thread + ')' if thread else ''}  [{cfg_text}]")

    not_freed = collections.Counter()
    for p in summary["plugins"].values():
        if any(cell["not_freed_runs"] for cell in p["configs"].values()):
            not_freed[p["view_class"] or p["name"]] += 1
    if not_freed:
        print(f"\nViews not freed by the end of their drain, in some run ({sum(not_freed.values())} plugins): "
              + ", ".join(sorted(not_freed)))


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Stress-test installed AU plugins for load/unload stability via Curve's JUCE host.",
        epilog=__doc__.split("\n\n", 2)[-1],
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR, help="CMake build directory")
    parser.add_argument("--rebuild", action="store_true", help="Force rebuild of au_stability_worker")
    parser.add_argument("--jobs", "-j", type=int, default=6, help="Parallel worker processes (default: 6)")
    parser.add_argument("--cycles", "-c", type=int, default=3, help="Load/unload cycles per run (default: 3)")
    parser.add_argument("--repeats", "-r", type=int, default=1,
                        help="Runs of each plugin in each configuration (default: 1)")
    parser.add_argument("--teardown", choices=TEARDOWNS, default="preset",
                        help="How the editor and AU are torn down, when --configs isn't given (default: preset)")
    parser.add_argument("--pool", choices=POOLS, default="none",
                        help="Where the host drains an autorelease pool, when --configs isn't given (default: none)")
    parser.add_argument("--configs", type=str, default="",
                        help="Comma-separated TEARDOWN/POOL configurations to compare, or 'all' for "
                             + ", ".join(ALL_CONFIGS))
    parser.add_argument("--drain-pool-on-ui-close", action="store_true",
                        help="The earlier name for --pool window")
    parser.add_argument("--release-before-dispose", action="store_true",
                        help="Call releaseResources() before disposing the AU, which Curve's graph doesn't")
    parser.add_argument("--window-change", default="",
                        choices=["", "hide-after", "hide-before", "toggle", "reattach", "lock", "lock-toggle", "lock-name"],
                        help="Change the editor's window as it opens: hide-after hides the title bar as Curve "
                             "does for a locked window, hide-before creates the window without one, toggle hides "
                             "then shows it, reattach recreates the window, lock, lock-toggle and lock-name (only the name in "
                             "the title bar) lock the window with Curve's own WindowArrangement code")
    parser.add_argument("--seed", type=int, default=None,
                        help="Seed for the order runs are shuffled into (default: random)")
    parser.add_argument("--timeout", "-t", type=float, default=120.0,
                        help="Per-run timeout in seconds; some plug-ins take 10 s or more to load (default: 120)")
    parser.add_argument("--no-ui", action="store_true", help="Skip opening/closing plugin editor windows")
    parser.add_argument("--visible-ui", action="store_true", help="Show plugin editor windows at full opacity (alpha=1)")
    parser.add_argument("--audio-thread", action="store_true",
                        help="Render audio on a background thread while the editor is open")
    parser.add_argument("--zombies", action="store_true", default=True,
                        help="Enable NSZombieEnabled=YES in worker to catch ObjC over-releases deterministically (default: on)")
    parser.add_argument("--no-zombies", dest="zombies", action="store_false",
                        help="Disable NSZombieEnabled in worker")
    parser.add_argument("--no-crash-reports", dest="crash_reports", action="store_false",
                        help="Don't read crash reports for where each crash happened")
    parser.add_argument("--crash-report-wait", type=float, default=10.0,
                        help="Seconds to wait for a crash's report to be written (default: 10)")
    parser.add_argument("--ui-ms", type=int, default=150, help="RunLoop pump time while UI is open in ms (default: 150)")
    parser.add_argument("--drain-ms", type=int, default=150, help="Post-unload RunLoop drain time in ms (default: 150)")
    parser.add_argument("--sample-rate", type=int, default=48000, help="Sample rate in Hz (default: 48000)")
    parser.add_argument("--block-size", type=int, default=512, help="Block size in samples (default: 512)")
    parser.add_argument("--skip-apple", action="store_true", help="Skip built-in Apple AUs (manufacturer 'appl')")
    parser.add_argument("--filter", "-f", type=str, default="", help="Case-insensitive regex filter on plugin name or ID")
    parser.add_argument("--list", action="store_true", help="Only list matching AU plugins and exit")
    parser.add_argument("--retest-sequential", action="store_true", default=True,
                        help="Re-run each failed plugin and configuration once sequentially (default: on)")
    parser.add_argument("--no-retest-sequential", dest="retest_sequential", action="store_false",
                        help="Disable the sequential re-run of failures")
    parser.add_argument("--json-out", type=Path, default=None, help="Write full results to a JSON file")
    args = parser.parse_args()

    if args.configs == "all":
        configs = list(ALL_CONFIGS)
    elif args.configs:
        configs = [c.strip() for c in args.configs.split(",") if c.strip()]
    else:
        configs = [f"{args.teardown}/{'window' if args.drain_pool_on_ui_close else args.pool}"]
    for c in configs:
        try:
            parse_config(c)
        except argparse.ArgumentTypeError as e:
            parser.error(str(e))
    configs = list(dict.fromkeys(configs))

    worker = ensure_worker_built(args.build_dir, args.rebuild)
    plugins = list_plugins(worker)

    if args.skip_apple:
        plugins = [p for p in plugins if not is_apple_au(p)]
    if args.filter:
        rx = re.compile(args.filter, re.IGNORECASE)
        plugins = [p for p in plugins if rx.search(p["name"]) or rx.search(p["id"])]

    plugins.sort(key=lambda p: p["name"].lower())

    if args.list:
        for p in plugins:
            print(f"{p['name']}\t{p['id']}")
        print(f"\nTotal: {len(plugins)} AU plugins", file=sys.stderr)
        return 0

    if not plugins:
        print("No matching AU plugins found.")
        return 0

    # Shuffled, so no configuration runs only while the machine is busier
    seed = args.seed if args.seed is not None else random.randrange(1 << 30)
    jobs = [(p, c, rep) for p in plugins for c in configs for rep in range(1, max(1, args.repeats) + 1)]
    random.Random(seed).shuffle(jobs)

    mode = "audio+state" if args.no_ui else "audio+state+UI"
    print(
        f"Testing {len(plugins)} AU plugins x {len(configs)} config(s) x {args.repeats} repeat(s) = {len(jobs)} runs "
        f"({args.cycles} cycles each, {mode}, {args.jobs} parallel workers, {args.timeout:.0f}s timeout, seed {seed}"
        + (f", window change {args.window_change}" if args.window_change else "") + ")"
    )
    print("Configs: " + ", ".join(configs))

    t_start = time.monotonic()
    results: list[RunResult] = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futures = [pool.submit(test_one_plugin, worker, p, c, rep, args) for p, c, rep in jobs]
        for done_count, fut in enumerate(concurrent.futures.as_completed(futures), 1):
            res = fut.result()
            results.append(res)
            print(f"[{done_count:4d}/{len(jobs)}] {describe(res)}")
            sys.stdout.flush()

    # Re-run each failing plugin and configuration once on its own, to tell contention from a real failure
    sequential: list[RunResult] = []
    if args.retest_sequential and args.jobs > 1:
        to_retest = sorted({(r.plugin_id, r.config) for r in results if r.status != "PASS"})
        if to_retest:
            print(f"\nRe-running {len(to_retest)} failed plugin/config pair(s) sequentially...")
            plugin_by_id = {p["id"]: p for p in plugins}
            for pid, c in to_retest:
                seq = test_one_plugin(worker, plugin_by_id[pid], c, 0, args, sequential=True)
                sequential.append(seq)
                verdict = "CONFIRMED" if seq.status != "PASS" else "PASSED (parallel only)"
                print(f"  {verdict:<22} {describe(seq)}")

    total_s = time.monotonic() - t_start
    summary = summarise(results, configs)
    print_summary(summary, configs, results, total_s)

    if sequential:
        confirmed = collections.Counter(r.config for r in sequential if r.status != "PASS")
        print("\nFailures confirmed by a sequential re-run: "
              + ", ".join(f"{c} {confirmed.get(c, 0)}/{sum(1 for r in sequential if r.config == c)}"
                          for c in configs if any(r.config == c for r in sequential)))

    if args.json_out:
        payload = {
            "seed": seed,
            "window_change": args.window_change,
            "configs": configs,
            "cycles": args.cycles,
            "repeats": args.repeats,
            "jobs": args.jobs,
            "elapsed_s": round(total_s, 2),
            "summary": summary,
            "runs": [
                {
                    "id": r.plugin_id,
                    "name": r.name,
                    "config": r.config,
                    "repeat": r.repeat,
                    "sequential": r.sequential,
                    "status": r.status,
                    "duration_s": round(r.duration_s, 3),
                    "last_phase": r.last_phase,
                    "detail": r.detail,
                    "warnings": r.warnings,
                    "view_class": r.view_class,
                    "view_fates": r.view_fates,
                    "zombie": r.zombie,
                    "crash": r.crash,
                    "stderr_tail": r.stderr_tail,
                }
                for r in sorted(results + sequential, key=lambda x: (x.name.lower(), x.config, x.repeat))
            ],
        }
        args.json_out.write_text(json.dumps(payload, indent=2) + "\n")
        print(f"\nWrote JSON report to {args.json_out}")

    return 1 if any(r.status != "PASS" for r in results) else 0


if __name__ == "__main__":
    raise SystemExit(main())
