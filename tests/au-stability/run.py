#!/usr/bin/env python3
"""
Parallel AU plugin load/unload stability tester using Curve's JUCE AU host.

Runs each AU plugin in its own isolated worker subprocess so crashes, aborts,
and hangs are caught without killing the test run, and runs multiple workers in
parallel so large plugin collections finish quickly.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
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


@dataclass
class PluginResult:
    plugin_id: str
    name: str
    status: str  # PASS, FAIL, CRASH, TIMEOUT
    duration_s: float
    last_phase: str = ""
    detail: str = ""
    warnings: list[str] = field(default_factory=list)
    stderr_tail: str = ""


def test_one_plugin(
    worker: Path,
    plugin: dict[str, str],
    cycles: int,
    no_ui: bool,
    visible_ui: bool,
    drain_pool_on_ui_close: bool,
    audio_thread: bool,
    zombies: bool,
    timeout_s: float,
    ui_ms: int,
    drain_ms: int,
    sample_rate: int,
    block_size: int,
) -> PluginResult:
    cmd = [
        str(worker),
        "--test",
        plugin["id"],
        "--cycles",
        str(cycles),
        "--ui-ms",
        str(ui_ms),
        "--drain-ms",
        str(drain_ms),
        "--sample-rate",
        str(sample_rate),
        "--block-size",
        str(block_size),
    ]
    if no_ui:
        cmd.append("--no-ui")
    if visible_ui:
        cmd.append("--visible-ui")
    if drain_pool_on_ui_close:
        cmd.append("--drain-pool-on-ui-close")
    if audio_thread:
        cmd.append("--audio-thread")

    env = os.environ.copy()
    if zombies:
        env["NSZombieEnabled"] = "YES"

    t0 = time.monotonic()
    last_phase = "startup"
    warnings: list[str] = []
    fail_detail = ""

    try:
        proc = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=timeout_s,
            env=env,
        )
        elapsed = time.monotonic() - t0
        stdout = proc.stdout or ""
        stderr = proc.stderr or ""

        for line in stdout.splitlines():
            if line.startswith("PHASE "):
                last_phase = line[len("PHASE ") :].strip()
            elif line.startswith("WARN "):
                warnings.append(line[len("WARN ") :].strip())
            elif line.startswith("FAIL "):
                fail_detail = line[len("FAIL ") :].strip()

        stderr_lines = [l for l in stderr.splitlines() if l.strip()]
        stderr_tail = " | ".join(stderr_lines[-3:]) if stderr_lines else ""

        if proc.returncode == 0 and "PASS " in stdout:
            return PluginResult(
                plugin_id=plugin["id"],
                name=plugin["name"],
                status="PASS",
                duration_s=elapsed,
                last_phase=last_phase,
                warnings=warnings,
            )
        if proc.returncode < 0:
            return PluginResult(
                plugin_id=plugin["id"],
                name=plugin["name"],
                status="CRASH",
                duration_s=elapsed,
                last_phase=last_phase,
                detail=f"{signal_name(proc.returncode)} during {last_phase}",
                warnings=warnings,
                stderr_tail=stderr_tail,
            )
        return PluginResult(
            plugin_id=plugin["id"],
            name=plugin["name"],
            status="FAIL",
            duration_s=elapsed,
            last_phase=last_phase,
            detail=fail_detail or f"{signal_name(proc.returncode)} during {last_phase}",
            warnings=warnings,
            stderr_tail=stderr_tail,
        )
    except subprocess.TimeoutExpired as exc:
        elapsed = time.monotonic() - t0
        out = exc.stdout.decode("utf-8", errors="replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        for line in out.splitlines():
            if line.startswith("PHASE "):
                last_phase = line[len("PHASE ") :].strip()
        return PluginResult(
            plugin_id=plugin["id"],
            name=plugin["name"],
            status="TIMEOUT",
            duration_s=elapsed,
            last_phase=last_phase,
            detail=f"Hung > {timeout_s:.0f}s at {last_phase}",
        )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Stress-test installed AU plugins for load/unload stability via Curve's JUCE host."
    )
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR, help="CMake build directory")
    parser.add_argument("--rebuild", action="store_true", help="Force rebuild of au_stability_worker")
    parser.add_argument("--jobs", "-j", type=int, default=6, help="Parallel worker processes (default: 6)")
    parser.add_argument("--cycles", "-c", type=int, default=3, help="Load/unload cycles per plugin (default: 3)")
    parser.add_argument("--timeout", "-t", type=float, default=20.0, help="Per-plugin timeout in seconds (default: 20)")
    parser.add_argument("--no-ui", action="store_true", help="Skip opening/closing plugin editor windows")
    parser.add_argument("--visible-ui", action="store_true", help="Show plugin editor windows at full opacity (alpha=1)")
    parser.add_argument("--drain-pool-on-ui-close", action="store_true",
                        help="Wrap editor window teardown in @autoreleasepool before disposing the AU instance")
    parser.add_argument("--audio-thread", action="store_true",
                        help="Render audio on a background thread while the editor is open")
    parser.add_argument("--zombies", action="store_true", default=True,
                        help="Enable NSZombieEnabled=YES in worker to catch ObjC over-releases deterministically (default: on)")
    parser.add_argument("--no-zombies", dest="zombies", action="store_false",
                        help="Disable NSZombieEnabled in worker")
    parser.add_argument("--ui-ms", type=int, default=150, help="RunLoop pump time while UI is open in ms (default: 150)")
    parser.add_argument("--drain-ms", type=int, default=150, help="Post-unload RunLoop drain time in ms (default: 150)")
    parser.add_argument("--sample-rate", type=int, default=48000, help="Sample rate in Hz (default: 48000)")
    parser.add_argument("--block-size", type=int, default=512, help="Block size in samples (default: 512)")
    parser.add_argument("--skip-apple", action="store_true", help="Skip built-in Apple AUs (manufacturer 'appl')")
    parser.add_argument("--filter", "-f", type=str, default="", help="Case-insensitive regex filter on plugin name or ID")
    parser.add_argument("--list", action="store_true", help="Only list matching AU plugins and exit")
    parser.add_argument("--retest-sequential", action="store_true", default=True,
                        help="Automatically re-test any failed/timed-out plugins sequentially (default: on)")
    parser.add_argument("--no-retest-sequential", dest="retest_sequential", action="store_false",
                        help="Disable automatic sequential re-test of failures")
    parser.add_argument("--json-out", type=Path, default=None, help="Write full results to a JSON file")
    args = parser.parse_args()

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

    mode = "audio+state" if args.no_ui else "audio+state+UI"
    print(
        f"Testing {len(plugins)} AU plugins ({args.cycles} cycles each, {mode}, "
        f"{args.jobs} parallel workers, {args.timeout:.0f}s timeout)..."
    )

    t_start = time.monotonic()
    results: list[PluginResult] = []
    done_count = 0

    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        future_map = {
            pool.submit(
                test_one_plugin,
                worker,
                p,
                args.cycles,
                args.no_ui,
                args.visible_ui,
                args.drain_pool_on_ui_close,
                args.audio_thread,
                args.zombies,
                args.timeout,
                args.ui_ms,
                args.drain_ms,
                args.sample_rate,
                args.block_size,
            ): p
            for p in plugins
        }

        for fut in concurrent.futures.as_completed(future_map):
            res = fut.result()
            results.append(res)
            done_count += 1
            warn_tag = f" [WARN: {len(res.warnings)}]" if res.warnings else ""
            if res.status == "PASS":
                print(f"[{done_count:3d}/{len(plugins)}] PASS    {res.duration_s:5.2f}s  {res.name}{warn_tag}")
            else:
                print(
                    f"[{done_count:3d}/{len(plugins)}] {res.status:<7} {res.duration_s:5.2f}s  "
                    f"{res.name}  -> {res.detail}"
                )
            sys.stdout.flush()

    failures = [r for r in results if r.status != "PASS"]

    # Re-test failures sequentially to rule out parallel contention / WindowServer load
    retested_map: dict[str, PluginResult] = {}
    if failures and args.retest_sequential and args.jobs > 1:
        print(f"\nRe-testing {len(failures)} failed plugin(s) sequentially to confirm...")
        plugin_by_id = {p["id"]: p for p in plugins}
        for r in failures:
            seq_res = test_one_plugin(
                worker,
                plugin_by_id[r.plugin_id],
                args.cycles,
                args.no_ui,
                args.visible_ui,
                args.drain_pool_on_ui_close,
                args.audio_thread,
                args.zombies,
                args.timeout,
                args.ui_ms,
                args.drain_ms,
                args.sample_rate,
                args.block_size,
            )
            retested_map[r.plugin_id] = seq_res
            verdict = "CONFIRMED " + seq_res.status if seq_res.status != "PASS" else "FLAKY/PARALLEL-ONLY (passed sequentially)"
            print(f"  RETEST {seq_res.name}: {verdict} ({seq_res.duration_s:.2f}s) {seq_res.detail}")

    total_s = time.monotonic() - t_start
    passed = [r for r in results if r.status == "PASS"]
    warned = [r for r in results if r.warnings]
    slowest = sorted(results, key=lambda r: r.duration_s, reverse=True)[:5]

    print("\n" + "=" * 72)
    print(f"Summary: {len(passed)}/{len(results)} passed, {len(failures)} failed in {total_s:.1f}s")
    if failures:
        print("\nFailures:")
        for r in sorted(failures, key=lambda x: x.name.lower()):
            seq_note = ""
            if r.plugin_id in retested_map:
                sr = retested_map[r.plugin_id]
                seq_note = f" [sequential retest: {sr.status}]"
            print(f"  - {r.name} ({r.plugin_id})")
            print(f"      {r.status}: {r.detail}{seq_note}")
            if r.stderr_tail:
                print(f"      stderr: {r.stderr_tail}")
    if warned:
        print("\nWarnings (non-fatal):")
        for r in warned:
            print(f"  - {r.name}: {', '.join(r.warnings)}")
    print("\nSlowest 5 plugins:")
    for r in slowest:
        print(f"  - {r.duration_s:5.2f}s  {r.name} ({r.status})")

    if args.json_out:
        payload = {
            "total": len(results),
            "passed": len(passed),
            "failed": len(failures),
            "elapsed_s": round(total_s, 2),
            "results": [
                {
                    "id": r.plugin_id,
                    "name": r.name,
                    "status": r.status,
                    "duration_s": round(r.duration_s, 3),
                    "last_phase": r.last_phase,
                    "detail": r.detail,
                    "warnings": r.warnings,
                    "stderr_tail": r.stderr_tail,
                    "sequential_retest": (
                        {
                            "status": retested_map[r.plugin_id].status,
                            "detail": retested_map[r.plugin_id].detail,
                        }
                        if r.plugin_id in retested_map
                        else None
                    ),
                }
                for r in sorted(results, key=lambda x: x.name.lower())
            ],
        }
        args.json_out.write_text(json.dumps(payload, indent=2) + "\n")
        print(f"\nWrote JSON report to {args.json_out}")

    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
