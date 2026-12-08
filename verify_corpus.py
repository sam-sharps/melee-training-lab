"""Measure native Melee replay fidelity at actual bookmarks in a separate profile."""
from __future__ import annotations

import argparse
from collections import Counter
from concurrent.futures import ProcessPoolExecutor, as_completed
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import sys
import time

from engine_session import Engine, read_json, write_json
from replay_sources import configured_folders, load_library, scan_library
from replay_store import DEFAULT_CODE, DEFAULT_SEQUENCE, STAGES, compare_fidelity, export_timeline, replay_runtime_sha256


def select_games(markers, mode, count):
    by_path = {}
    for marker in markers:
        by_path.setdefault(marker["path"], []).append(marker)
    games = list(by_path.values())
    if mode == "all":
        return games
    # Start with a game per competitive stage, then fill the requested
    # number in recency order. Measure every mark in each selected game.
    first_per_stage = {}
    for game in games:
        stage = game[0]["stage_id"]
        if stage in STAGES:
            first_per_stage.setdefault(stage, game)
    balanced = list(first_per_stage.values())
    if mode == "stages":
        return balanced
    picked = {g[0]["path"] for g in balanced}
    return (balanced + [g for g in games if g[0]["path"] not in picked])[:count]


def verify_game(marks, run_dir, offsets, timeout, mode, engine_state=None):
    first = marks[0]
    targets = sorted([{"id": m["id"], "marker": m["frame"], "offset": offset,
                "target": max(m["first_frame"], min(m["last_frame"], m["frame"] + offset))}
               for m in marks for offset in offsets], key=lambda t: t["target"])
    row = dict(path=first["path"], stage=first["stage"], player=first["character"],
               opponent=first["opponent_character"], port=first["port"], targets=targets,
               mode=mode, status="incomplete", complete=False)
    engine = Engine(engine_state or run_dir)
    start_time = time.monotonic()
    prepared = run_dir / "prepared"
    try:
        row["source_sha256"] = hashlib.sha256(Path(first["path"]).read_bytes()).hexdigest()
        setup = export_timeline(first["path"], prepared)
        setup["audit"] = True
        setup["embedded"] = True
        setup["assist"] = int(mode == "assisted")
        if mode == "pure":
            (prepared / "prestate.bin").unlink(missing_ok=True)
        if len(setup["players"]) != 2 or setup["teams"]:
            row.update(status="unsupported", error="Native takeover supports singles")
            return row
        target = max(t["target"] for t in targets)
        engine.launch(first["id"], prepared, run_dir / "empty-slots", setup, first["port"], target,
                      min(setup["last_frame"], target + 1), assist=(mode == "assisted"))
        state = {}
        deadline = time.monotonic() + timeout
        while engine.running() and time.monotonic() < deadline:
            state = engine.poll()
            if state.get("error"):
                row["engine_error"] = state["error"]
                break
            if state.get("ready") and state.get("frame", -2**31) >= target and not state.get("seeking"):
                row["reached"] = True
                break
            time.sleep(0.1)
        row["reached"] = row.get("reached", False)
        row["observed_frame"] = state.get("frame")
        row["assisted"] = state.get("assisted")
        row["corrections"] = state.get("corrections")
        row["first_correction"] = state.get("first_correction")
        row["last_correction"] = state.get("last_correction")
        mode_error = ((mode == "pure" and row["assisted"] is True)
                      or (mode == "assisted" and row["assisted"] is not True))
        if mode_error:
            row["engine_error"] = f"Native game did not confirm requested mode {mode!r}"
        row["exit_code"] = engine.proc.poll()
        row["session"] = str(engine.directory)
        for t in targets:
            report = compare_fidelity(prepared / "reference.csv", engine.directory / "observed.csv",
                                      setup["first_frame"], t["target"])
            if report["status"] == "match" and (state.get("frame", -2**31) < t["target"] or mode_error):
                # A paused source tree or torn status stream can leave a stale
                # result. Require both a complete trace and execution to target.
                report["status"] = "incomplete"
                report["complete_coverage"] = False
            at_target = compare_fidelity(prepared / "reference.csv", engine.directory / "observed.csv",
                                         t["target"], t["target"])
            if at_target["status"] == "match" and (state.get("frame", -2**31) < t["target"] or mode_error):
                at_target["status"] = "incomplete"
                at_target["complete_coverage"] = False
            t["at_target"] = at_target
            t["report"] = report
        last = targets[-1]["report"]
        row["status"] = last["status"]
        row["complete"] = bool(last["complete_coverage"] and row["reached"])
        if row["status"] == "match" and not row["complete"]:
            row["status"] = "incomplete"
        if not row["reached"] and "engine_error" not in row:
            row["engine_error"] = ("Native game exited before reaching the target" if not engine.running()
                                   else "Timed out before reaching the target")
    except (OSError, ValueError, RuntimeError) as exc:
        row["error"] = str(exc)
    finally:
        engine.stop()
        row["elapsed_seconds"] = round(time.monotonic() - start_time, 3)
    return row


def verify_isolated(marks, run, offsets, timeout, mode, engine_state):
    # Each worker owns its imports, native sessions and shader-cache writer.
    worker = f"worker-{os.getpid()}"
    folder = run / worker
    folder.mkdir(exist_ok=True)
    state = (engine_state or run) / worker
    state.mkdir(parents=True, exist_ok=True)
    return verify_game(marks, folder, offsets, timeout, mode, state)


def measure_games(games, run, offsets, args):
    if args.workers == 1:
        for marks in games:
            yield verify_game(marks, run, offsets, args.timeout, args.mode, args.engine_state)
        return
    with ProcessPoolExecutor(max_workers=args.workers) as pool:
        futures = [pool.submit(verify_isolated, marks, run, offsets, args.timeout,
                               args.mode, args.engine_state) for marks in games]
        for future in as_completed(futures):
            yield future.result()


def aggregates(rows):
    first_fields = Counter()
    first_frames = []
    target_statuses = Counter()
    exact_statuses = Counter()
    offsets = {}
    coverage = Counter()
    for row in rows:
        for target in row["targets"]:
            report = target.get("report") or {}
            target_statuses[report.get("status", row["status"])] += 1
            spot = target.get("at_target", {})
            verdict = spot.get("status", row["status"])
            exact_statuses[verdict] += 1
            group = offsets.setdefault(str(target.get("offset", 0)), dict(
                statuses={}, mismatching_fields={}, max_abs_error={}, all_fields_checked=0))
            group["statuses"][verdict] = 1 + group["statuses"].get(verdict, 0)
            if spot.get("complete_coverage"):
                group["all_fields_checked"] += 1
            for field in spot.get("field_mismatches", {}):
                group["mismatching_fields"][field] = 1 + group["mismatching_fields"].get(field, 0)
            for field, diff in spot.get("max_abs_error", {}).items():
                group["max_abs_error"][field] = max(group["max_abs_error"].get(field, 0.0), diff)
        last = row["targets"][-1].get("report") or {}
        first = last.get("first_divergence")
        if first:
            first_fields[first["field"]] += 1
            first_frames.append(first["frame"])
        coverage["complete" if row["complete"] else "partial"] += 1
    return dict(games=len(rows), statuses=dict(Counter(r["status"] for r in rows)),
                coverage=dict(coverage), targets=dict(target_statuses), target_frames_only=dict(exact_statuses),
                exact_targets_by_offset=offsets, first_divergent_fields=dict(first_fields),
                first_divergent_frame_min=min(first_frames, default=None),
                first_divergent_frame_max=max(first_frames, default=None))


def compact_summary(report):
    """Portable per-bookmark report for the desktop library and deployment."""
    markers = {}
    results = report.get("results", [])
    for game in results:
        for target in game["targets"]:
            marker = markers.setdefault(target["id"], dict(source_sha256=game.get("source_sha256"),
                                     marker_frame=target["marker"], checks={}))
            spot = target.get("at_target", {})
            prefix = target.get("report", {})
            fields = sorted(spot.get("field_mismatches", {}))
            marker["checks"][str(target["offset"])] = dict(
                frame=target["target"], at_frame=spot.get("status", game["status"]),
                through_frame=prefix.get("status", game["status"]),
                complete_coverage=spot.get("complete_coverage", False),
                mismatch_fields=fields,
                mismatch_sizes={field: spot["max_abs_error"][field] for field in fields},
                first_divergence=prefix.get("first_divergence"),
                at_frame_difference=spot.get("first_divergence"),
                checked_fields=sorted(spot.get("fields_compared", {})),
                matched_rows=spot.get("matched_rows", 0), expected_rows=spot.get("expected_rows", 0))
    counts = {}
    for offset in report["offsets"]:
        checks = [m["checks"][str(offset)] for m in markers.values() if str(offset) in m["checks"]]
        spot = Counter(v["at_frame"] for v in checks)
        prefix = Counter(v["through_frame"] for v in checks)
        counts[str(offset)] = dict(at_frame=dict(spot), through_frame=dict(prefix),
                                   complete_coverage=sum(v["complete_coverage"] for v in checks))
    return dict(schema_version=1, generated_at=report["created_utc"],
                engine_sha256=report["sha256"], disc_sha256=report.get("disc_sha256"),
                replay_runtime_sha256=report.get("replay_runtime_sha256"),
                mode=report["mode"], offsets=sorted(set(report["offsets"])),
                complete=report.get("complete", False),
                totals=dict(checked_games=len(results), requested_games=report["games_requested"],
                            measured_markers=len(markers), library_markers=report["library_marks"],
                            by_offset=counts), markers=markers)


def main():
    local = Path(os.environ.get("LOCALAPPDATA", Path.home() / ".local/share"))
    app = local / "Programs/Melee Training Lab"
    state = local / "MeleeTrainingLab"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--folder", type=Path, help="Replay directory; defaults to your configured replay folders")
    parser.add_argument("--extra-folder", type=Path, action="append", default=[])
    parser.add_argument("--cache", type=Path, default=state / "library.sqlite3")
    parser.add_argument("--code", help="Override the configured Slippi connect code")
    parser.add_argument("--cached-only", action="store_true", help="Read the existing library index")
    parser.add_argument("--mode", choices=("pure", "assisted"), default="pure",
                        help="Use pure input replay or allow pre-frame position/percent correction")
    parser.add_argument("--resume", type=Path,
                        help="Resume a report for this exact engine, disc, mode and target offsets")
    parser.add_argument("--prior-report", type=Path,
                        help="Check previously failing targets and unmeasured games first")
    parser.add_argument("--sample", choices=("stages", "count", "all"), default="stages")
    parser.add_argument("--count", type=int, default=6, help="Number of marked games for --sample count")
    parser.add_argument("--offset-frames", type=int, default=0, help="Frames from each bookmark to check through")
    parser.add_argument("--also-offset-frames", type=int, action="append", default=[],
                        help="Check an additional target per bookmark, e.g. -180 for a three-second takeover")
    parser.add_argument("--work", type=Path, default=state / "verification", help="Parent for isolated test profiles")
    parser.add_argument("--engine-state", type=Path,
                        help="Reuse a verification-only game profile and shader cache across batches")
    parser.add_argument("--engine", type=Path, default=app / "runtime/melee.exe")
    parser.add_argument("--disc", type=Path, help="Defaults to resources/game.iso next to the engine")
    parser.add_argument("--workers", type=int, default=1, help="Number of isolated native replay checks to run concurrently")
    parser.add_argument("--timeout", type=float, default=120, help="Maximum seconds per game")
    args = parser.parse_args()
    if min(args.count, args.workers) < 1 or args.timeout <= 0:
        parser.error("--count, --workers and --timeout must be positive")
    exe = args.engine.resolve()
    disc = (args.disc or exe.parent / "resources/game.iso").resolve()
    if not exe.is_file() or not disc.is_file():
        parser.error(f"Missing native engine or disc at {exe} or {disc}")
    os.environ["MELEE_LAB_ENGINE"] = str(exe)
    os.environ["MELEE_LAB_DISC"] = str(disc)
    settings = read_json(args.cache.parent / "preferences.json", {}).get("settings", {})
    if args.code is None:
        args.code = settings.get("connect_code", DEFAULT_CODE)
    sequence = settings.get("bookmark_sequence", DEFAULT_SEQUENCE)
    if args.folder:
        folders = [args.folder]
    else:
        folders = configured_folders({"replay_dir": Path.home() / "Documents/Slippi", **settings})
    folders.extend(args.extra_folder)
    result = (load_library(args.cache, folders, args.code, sequence) if args.cached_only
              else scan_library(folders, args.cache, args.code, sequence=sequence))
    games = select_games(result["markers"], args.sample, args.count)
    if args.prior_report:
        previous = json.loads(args.prior_report.read_text(encoding="utf-8-sig"))
        prior = {g["path"]: g for g in previous["results"]}

        def priority(marks):
            old = prior.get(marks[0]["path"])
            if not old:
                return 1
            failed = any(t.get("at_target", {}).get("status") != "match" for t in old["targets"])
            return 0 if failed else 2

        games.sort(key=priority)
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
    run = args.resume.parent if args.resume else args.work / stamp
    run.mkdir(parents=True, exist_ok=bool(args.resume))
    def file_hash(path):
        digest = hashlib.sha256()
        with path.open("rb") as binary:
            for block in iter(lambda: binary.read(1024 * 1024), b""):
                digest.update(block)
        return digest.hexdigest()
    report = dict(created_utc=stamp, code=args.code, sample=args.sample, mode=args.mode, engine=str(exe),
                  sha256=file_hash(exe), disc_sha256=file_hash(disc), replay_runtime_sha256=replay_runtime_sha256(), checked_library_games=result["games"],
                  library_marks=len(result["markers"]), stages_requested=list(STAGES.values()) if args.sample == "stages" else [],
                  offsets=list(dict.fromkeys([args.offset_frames, *args.also_offset_frames])), games_requested=len(games), results=[], complete=False)
    dest = args.resume or run / "report.json"
    remaining = []
    if args.resume:
        old = json.loads(args.resume.read_text(encoding="utf-8-sig"))
        required = ("sha256", "disc_sha256", "replay_runtime_sha256", "mode", "code", "sample", "offsets")
        if any(old.get(key) != report[key] for key in required):
            parser.error("Previous report has a different engine, disc, mode, player, sampling or offsets")
        report["created_utc"] = old["created_utc"]
        complete = {g["path"]: g for g in old["results"] if g["complete"]}
        for marks in games:
            prior = complete.get(marks[0]["path"])
            expected = {m["id"] for m in marks}
            if (prior and {t["id"] for t in prior["targets"]} == expected
                    and prior["source_sha256"] == file_hash(Path(prior["path"]))):
                report["results"].append(prior)
            else:
                remaining.append(marks)
    else:
        remaining = games
    report["summary"] = aggregates(report["results"])
    write_json(dest, report)
    print(f"{len(games)} marked games; results: {dest}", flush=True)
    measurements = measure_games(remaining, run, report["offsets"], args)
    for index, row in enumerate(measurements, len(report["results"]) + 1):
        report["results"].append(row)
        report["summary"] = aggregates(report["results"])
        write_json(dest, report)
        write_json(run / "fidelity-summary.json", compact_summary(report))
        print(f"{index}/{len(games)} {row['stage']}: {row['status']} ({row['elapsed_seconds']}s)", flush=True)
    source_order = {marks[0]["path"]: i for i, marks in enumerate(games)}
    report["results"].sort(key=lambda row: source_order[row["path"]])
    report["complete"] = len(games) > 0 and len(report["results"]) == len(games)
    report["fully_measured"] = bool(report["results"]) and all(r["complete"] for r in report["results"])
    report["missing_stages"] = (sorted(set(STAGES.values()) - {r["stage"] for r in report["results"]})
                                if args.sample == "stages" else [])
    write_json(dest, report)
    write_json(run / "fidelity-summary.json", compact_summary(report))
    summary = report.get("summary", {})
    print(json.dumps(summary, ensure_ascii=True), flush=True)
    return 0 if report["complete"] and not report["missing_stages"] and all(
        r["status"] == "match" for r in report["results"]) else 1


if __name__ == "__main__":
    sys.exit(main())
