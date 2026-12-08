"""Per-situation playheads, settings, and restorable native input histories."""

from contextlib import contextmanager
import os
from pathlib import Path
import shutil
import struct
from tempfile import TemporaryDirectory
import threading
import uuid

from engine_session import read_json, write_json
from frame_inputs import future_input_end, write_future_inputs

PAD_HEADER = struct.Struct("<8siI")
STREAMS = (
    ("timeline.bin", "attempt.bin", 32),
    ("processed.bin", "attempt-processed.bin", 96),
    ("seeds.bin", "attempt-seeds.bin", 4),
    ("prestate.bin", "attempt-prestate.bin", 64),
)
SETUP_FILES = ("settings.bin", "spawn.bin", "game-info.bin", "ucf.bin", "stage-events.bin")


def source_version(row, previous=None):
    if row.get("path"):
        origin = row.get("original_path") or row["path"]
        try:
            st = Path(row["path"]).stat()
            if row.get("indexed_mtime_ns") == st.st_mtime_ns and row.get("original_mtime_ns") is not None:
                return [origin, st.st_size, row["original_mtime_ns"]]
            return [row["path"], st.st_size, st.st_mtime_ns]
        except OSError:
            # A running game can still park its draft while the folder is offline.
            # Keep the last known file stamp so locating the replay restores it.
            if previous and previous[0] == origin:
                return previous
            return [origin, None]
    return [
        row.get("asset"),
        row["id"],
        row.get("stage"),
        row.get("player"),
        row.get("opponent"),
    ]


class SituationWorkspace:
    def __init__(self, data, catalog=None):
        self.root = Path(data) / "workspace"
        self.root.mkdir(exist_ok=True)
        self.path = self.root / "positions.json"
        self.entries = read_json(self.path, {})
        self.lock = threading.RLock()
        self._pending_write = False
        self._retired_branches = set()
        # A saved child in the catalog commits its parent's staged cursor. If
        # the application stopped before the catalog write, the old draft wins.
        for identity, entry in self.entries.items():
            staged = entry.pop("publishing_variation", None)
            if staged is None:
                continue
            self._pending_write = True
            if catalog is None:
                catalog = read_json(Path(data) / "situations.json", {})
            child = catalog.get(staged["id"], {})
            replacement = staged.get("replacement_asset")
            committed = (child.get("asset") == replacement if replacement
                         else child.get("parent_id") == identity)
            if committed and child.get("kind") == "version":
                self._retire_draft(entry)
                if replacement:
                    entry["source"] = source_version(child)
                entry["practice"] = staged["position"]

    def _entry_for(self, row):
        entry = self.entries.get(row["id"], {})
        previous = entry.get("source")
        version = source_version(row, previous)
        if previous == version:
            return entry
        # Older versions could first park a game after its replay folder moved.
        # The scanner has now verified that file and recovered its original ID.
        if (row.get("original_path") and previous == [row["original_path"], None]
                and len(version) == 3 and version[0] == row["original_path"]):
            return dict(entry, source=version)
        return {"source": version}

    def get(self, row, key):
        if not row:
            return {}
        with self.lock:
            if key not in self.entries.get(row["id"], {}):
                return {}
            return dict(self._entry_for(row).get(key, {}))

    def _retire_draft(self, entry):
        branch = entry.get("practice", {}).get("branch")
        if branch:
            self._retired_branches.add(branch)

    def finish_publications(self):
        with self.lock:
            if self._pending_write:
                write_json(self.path, self.entries)
                self._pending_write = False
                for branch in self._retired_branches:
                    shutil.rmtree(self.root / branch, ignore_errors=True)
                self._retired_branches.clear()

    def publish_variation(self, row, position, child_id, commit_catalog, *, replacement=None):
        """Publish a new child or tape revision and retire the draft atomically."""
        with self.lock:
            self.finish_publications()
            identity = row["id"]
            old = self.entries.get(identity, {})
            parent = self._entry_for(row)
            source = parent["source"]
            publish = {"id": child_id, "position": position}
            if replacement is not None:
                publish["replacement_asset"] = replacement["asset"]
            staged = dict(parent, publishing_variation=publish)
            write_json(self.path, {**self.entries, identity: staged})
            self._pending_write = True
            # The old position and its files stay usable if this write fails.
            commit_catalog()
            self._retire_draft(old)
            self.entries = {**self.entries, identity: dict(parent, practice=position,
                            source=source_version(replacement) if replacement else source)}
            try:
                self.finish_publications()
            except OSError:
                # Both records are durable. The next write or startup resolves
                # the staged cursor using the committed child's identity.
                pass

    def update(self, row, key, value):
        with self.lock:
            identity = row["id"]
            self.finish_publications()
            old = self.entries.get(identity, {})
            entry = {**self._entry_for(row), key: value}
            if entry == old:
                return
            entries = {**self.entries, identity: entry}
            write_json(self.path, entries)
            self.entries = entries
            old_branch = old.get("practice", {}).get("branch")
            if old_branch and old_branch != entry.get("practice", {}).get("branch"):
                shutil.rmtree(self.root / old_branch, ignore_errors=True)

    def branch(self, saved):
        name = saved.get("branch")
        if not name:
            return None
        path = self.root / name
        if not (path / "timeline.bin").is_file():
            raise ValueError("The saved practice input history is missing.")
        return path

    def discard(self, identity):
        with self.lock:
            self.finish_publications()
            if identity not in self.entries:
                return
            entries = self.entries.copy()
            old = entries.pop(identity)
            write_json(self.path, entries)
            self.entries = entries
            branch = old.get("practice", {}).get("branch")
            if branch:
                shutil.rmtree(self.root / branch, ignore_errors=True)

    def capture(self, run, original, frame, *, discard_from=None, first_edit=None):
        """Overlay executed inputs on the full source, retaining its untouched suffix."""
        name = uuid.uuid4().hex
        self.capture_into(self.root / name, run, original, frame, discard_from=discard_from, first_edit=first_edit)
        return name

    @contextmanager
    def source_through(self, original, frame):
        """Let a clean replay continue on neutral pads beyond its recorded end."""
        timeline = original / "timeline.bin"
        if not timeline.is_file():
            yield original
            return
        with timeline.open("rb") as stream:
            head = stream.read(PAD_HEADER.size)
        if len(head) != PAD_HEADER.size:
            raise ValueError("Incomplete source replay header.")
        magic, first, count = PAD_HEADER.unpack(head)
        total = frame - first + 1
        if magic != b"MLABPAD1" or not 0 < count <= 1_000_000 or total > 1_000_000:
            raise ValueError("The saved cursor is outside the supported replay range.")
        if total <= count:
            yield original
            return
        with TemporaryDirectory(prefix="source-", dir=self.root) as folder:
            extended = Path(folder)
            for name, _, stride in STREAMS:
                src = original / name
                if not src.is_file():
                    continue
                header = PAD_HEADER.size if name == "timeline.bin" else 0
                if src.stat().st_size != header + count * stride:
                    raise ValueError("Incomplete source replay stream.")
                with src.open("rb") as inp, (extended / name).open("wb") as out:
                    if header:
                        out.write(PAD_HEADER.pack(magic, first, total))
                        inp.seek(header)
                    shutil.copyfileobj(inp, out)
                    out.truncate(header + total * stride)
            last = first + count - 1
            limits = original / "limits.bin"
            bounds = (last, last)
            if limits.is_file():
                data = limits.read_bytes()
                if len(data) != 8:
                    raise ValueError("Incomplete source replay limits.")
                bounds = struct.unpack("<ii", data)
            (extended / "limits.bin").write_bytes(struct.pack("<ii", *(min(v, last) for v in bounds)))
            for name in SETUP_FILES:
                src = original / name
                if src.is_file():
                    shutil.copyfile(src, extended / name)
            yield extended

    @staticmethod
    def capture_into(dest, run, original, frame, *, discard_from=None, first_edit=None):
        """Write an immutable complete playable timeline into a fresh directory."""
        dest.mkdir(parents=True)
        try:
            with (run / "attempt.bin").open("rb") as stream:
                magic, first, count = PAD_HEADER.unpack(stream.read(PAD_HEADER.size))
            if magic != b"MLABPAD1" or count < 1 or first + count - 1 != frame:
                raise ValueError(
                    "The engine has not finished saving this practice frame."
                )
            source_count = 0
            if (original / "timeline.bin").is_file():
                with (original / "timeline.bin").open("rb") as stream:
                    magic, source_first, source_count = PAD_HEADER.unpack(
                        stream.read(PAD_HEADER.size)
                    )
                if magic != b"MLABPAD1" or source_first != first:
                    raise ValueError(
                        "The recorded practice and source have different origins."
                    )
            if discard_from is None:
                prefix_count = count
                future_end = future_input_end(run, frame, first)
            else:
                if not first < discard_from <= frame or first_edit is None or not first <= first_edit < discard_from:
                    raise ValueError("The exported recording does not cover the part of the take to keep.")
                prefix_count = discard_from - first
                future_end = discard_from
            total = max(source_count, future_end - first + 1)
            limits = run / "attempt-limits.bin"
            if ((discard_from is not None and not limits.is_file())
                    or (limits.is_file() and limits.stat().st_size != 8)):
                raise ValueError("Incomplete native recording limits.")
            for output, recorded, stride in STREAMS:
                header = PAD_HEADER.size if output == "timeline.bin" else 0
                take = run / recorded
                if take.stat().st_size != header + count * stride:
                    raise ValueError("Incomplete native practice input history.")
                with take.open("rb") as prefix, (dest / output).open("wb") as out:
                    if header:
                        out.write(PAD_HEADER.pack(b"MLABPAD1", first, total))
                        prefix.seek(header)
                    shutil.copyfileobj(prefix, out)
                    if prefix_count < count:
                        out.seek(header + prefix_count * stride)
                        out.truncate()
                    if prefix_count < source_count:
                        tail = original / output
                        if tail.is_file():
                            if tail.stat().st_size != header + source_count * stride:
                                raise ValueError("Incomplete source replay stream.")
                            with tail.open("rb") as stream:
                                stream.seek(header + prefix_count * stride)
                                shutil.copyfileobj(stream, out)
                        elif discard_from is not None and output == "processed.bin":
                            # Retain exact normalized inputs before the cut. A
                            # legacy source without this file uses raw pads.
                            raw_frame = (struct.pack("<f", float("nan")) + bytes(20)) * 4
                            remaining = source_count - prefix_count
                            while remaining:
                                rows = min(4096, remaining)
                                out.write(raw_frame * rows)
                                remaining -= rows
                        elif output not in ("seeds.bin", "prestate.bin") or not limits.is_file():
                            # A legacy source without this sidecar replays its raw pads.
                            out.close()
                            (dest / output).unlink()
                            continue
                    # Unobserved RNG/prestates are outside the authority cutoff.
                    # A retained future may extend beyond the original source.
                    out.truncate(header + total * stride)
            first_change = (write_future_inputs(run, dest, original, first, frame, future_end)
                            if discard_from is None else first_edit)
            for filename in SETUP_FILES:
                src = original / filename
                if src.exists():
                    try:
                        os.link(src, dest / filename)
                    except OSError:
                        shutil.copyfile(src, dest / filename)
            if limits.is_file():
                authority, stage = struct.unpack("<ii", limits.read_bytes())
                if discard_from is not None:
                    authority = min(authority, discard_from - 1)
                if first_change is not None:
                    stage = min(stage, first_change - 1)
                (dest / "limits.bin").write_bytes(struct.pack("<ii", authority, stage))
            return first, first + total - 1
        except BaseException:
            shutil.rmtree(dest, ignore_errors=True)
            raise
