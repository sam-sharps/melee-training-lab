"""Scan a Windows replay library and report statistics without writing to replays."""
import argparse
from collections import Counter
import json
from pathlib import Path
import time

from replay_sources import scan_library
from replay_store import DEFAULT_CODE


def main():
    args = argparse.ArgumentParser()
    args.add_argument("folder", type=Path)
    args.add_argument("cache", type=Path)
    args.add_argument("--extra-folder", action="append", type=Path, default=[])
    args.add_argument("--code", default=DEFAULT_CODE)
    opts = args.parse_args()
    started = time.monotonic()

    def progress(done, total):
        if done % 512 == 0 or done == total:
            print(f"{done}/{total} [{time.monotonic() - started:.1f}s]", flush=True)

    result = scan_library([opts.folder, *opts.extra_folder], opts.cache, opts.code, progress)
    markers = result.pop("markers")
    print(json.dumps(dict(result, markers=len(markers), marked_games=len({m["path"] for m in markers}),
                          stages=Counter(m["stage"] for m in markers),
                          newest_marker=markers[0] if markers else None,
                          elapsed=round(time.monotonic() - started, 2)), ensure_ascii=True))


if __name__ == "__main__":
    main()
