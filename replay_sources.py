"""Merge the trainer's replay folders while retaining the original bookmark identities."""

from collections import defaultdict
from contextlib import closing
import hashlib
import json
import os
import struct
from pathlib import Path
from typing import NamedTuple

import replay_store as slp


class IndexedFile(NamedTuple):
    source_order: int
    insertion: int
    modified: int
    size: int


def configured_folders(settings):
    return [settings["replay_dir"], *settings.get("replay_dirs", [])]


def _roots(folders):
    if isinstance(folders, (str, os.PathLike)):
        folders = [folders]
    return list(dict.fromkeys(slp._root(folder) for folder in folders if folder))


def _contains(folder, path):
    return path == folder or path.startswith(os.path.join(folder, ""))


def _file_digest(db, path, modified, size):
    cached = db.execute("SELECT digest FROM replay_content WHERE path=? AND modified=? AND size=?",
                        (path, modified, size)).fetchone()
    if cached:
        return cached[0]
    try:
        with open(path, "rb") as stream:
            before = os.fstat(stream.fileno())
            if (before.st_mtime_ns, before.st_size) != (modified, size):
                return None
            digest = hashlib.sha256()
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
            after = os.fstat(stream.fileno())
            if (after.st_mtime_ns, after.st_size) != (modified, size):
                return None
    except OSError:
        return None
    value = digest.hexdigest()
    db.execute("INSERT OR REPLACE INTO replay_content VALUES (?,?,?,?)", (path, modified, size, value))
    return value


def _location_tables(db):
    db.execute("""CREATE TABLE IF NOT EXISTS replay_content (
        path TEXT PRIMARY KEY, modified INTEGER NOT NULL, size INTEGER NOT NULL, digest TEXT NOT NULL)""")
    db.execute("""CREATE TABLE IF NOT EXISTS replay_locations (
        path TEXT PRIMARY KEY, original_path TEXT NOT NULL, original_modified INTEGER NOT NULL,
        modified INTEGER NOT NULL, size INTEGER NOT NULL, digest TEXT NOT NULL)""")


def _locations(db):
    return {path: (origin, original_modified, modified, size, digest)
            for path, origin, original_modified, modified, size, digest in db.execute(
                "SELECT path,original_path,original_modified,modified,size,digest FROM replay_locations")}


def relocate_folders(cache_path, replacements, code, audited_markers, sequence=slp.DEFAULT_SEQUENCE):
    """Bind previously indexed bookmarks to matching files at a user-chosen location."""
    with closing(slp._db(cache_path)) as db, db:
        _location_tables(db)
        locations = _locations(db)
        indexed = db.execute("SELECT path,modified,size,version,summary FROM replay_index "
                             "WHERE version BETWEEN 1 AND ? AND summary IS NOT NULL", (slp.CACHE_VERSION,)).fetchall()
        for old_root, new_root in replacements.items():
            old_root, new_root = slp._root(old_root), slp._root(new_root)
            if old_root == new_root:
                continue
            for old, modified, size, version, packed in indexed:
                if not _contains(old_root, os.path.normcase(old)):
                    continue
                previous = json.loads(packed)
                if not any(previous["presses"]) and not any(previous.get("button_edges", ())):
                    continue
                new = Path(new_root, os.path.relpath(old, old_root))
                try:
                    stat = new.stat()
                except OSError:
                    continue
                if stat.st_size != size:
                    continue
                origin, original_modified = old, modified
                previous_location = locations.get(os.path.normcase(old))
                old_digest = _file_digest(db, old, modified, size)
                if previous_location and previous_location[3] == size and (
                    previous_location[2] == modified or previous_location[4] == old_digest
                ):
                    origin, original_modified = previous_location[:2]
                    old_digest = previous_location[4]
                if not old_digest and audited_markers:
                    marks = slp._results([(origin, packed, None)], code, sequence)["markers"]
                    old_digest = next((audited_markers[m["id"]]["source_sha256"] for m in marks
                                       if audited_markers.get(m["id"], {}).get("source_sha256")), None)
                digest = _file_digest(db, str(new), stat.st_mtime_ns, size)
                if not digest or (old_digest and old_digest != digest):
                    continue
                if not old_digest:
                    # Old installations may have indexed a replay before gathering its hash.
                    # Verify its complete cached match summary, including RNG seed and every
                    # D-pad press, before attaching a user's work to the chosen file.
                    if stat.st_mtime_ns != modified:
                        continue
                    try:
                        current, _ = slp._inspect(new)
                    except (OSError, slp.ReplayError, struct.error):
                        continue
                    if version == 1:
                        current.pop("button_edges", None)
                    if previous != current:
                        continue
                db.execute("INSERT OR REPLACE INTO replay_locations VALUES (?,?,?,?,?,?)",
                           (os.path.normcase(str(new)), origin, original_modified, stat.st_mtime_ns, size, digest))
                db.execute("INSERT OR REPLACE INTO replay_index VALUES (?,?,?,?,?,?,NULL)",
                           (str(new), new_root, stat.st_mtime_ns, size, version, packed))


def replay_names(players, port):
    """Library labels follow the row's fighter ports, including a bookmark made by P2."""
    player = next((p for p in players if p["port"] == port), None)
    if player is None:
        return {}
    rivals = [p for p in players if p["port"] != port]

    def label(p):
        return " ".join((p.get("name") or "").split()) or p.get("code") or ""

    return dict(player_name=label(player), connect_code=player.get("code") or "",
                opponent_name=", ".join(filter(None, map(label, rivals))),
                opponent_code=", ".join(p["code"] for p in rivals if p.get("code")))


def _read(cache_path, roots, code, sequence, *, remember_content=False):
    with closing(slp._db(cache_path)) as db, db:
        _location_tables(db)
        locations = _locations(db)
        files = {}
        records = {}
        # A path can belong to nested roots. The old index's folder column
        # contains whichever root last scanned it; ownership is determined
        # by the configured folders so changing that root keeps its ID.
        for path, modified, size, packed, error, insertion in db.execute(
            "SELECT path,modified,size,summary,error,rowid FROM replay_index WHERE version BETWEEN 1 AND ?", (slp.CACHE_VERSION,)
        ):
            key = os.path.normcase(path)
            priority = next((i for i, root in enumerate(roots) if _contains(root, key)), None)
            if priority is not None and key not in files:
                files[key] = IndexedFile(priority, insertion, modified, size)
                records[path] = (path, packed, error)
        result = slp._results(records.values(), code, sequence)
        by_size = defaultdict(set)
        for mark in result["markers"]:
            path = mark["path"]
            by_size[files[os.path.normcase(path)].size].add(path)
        # Fingerprint each bookmarked file after a full scan, so a later explicit
        # folder repair can verify its contents even if the old location is gone.
        duplicates = set()
        for paths in by_size.values():
            if len(paths) < 2 and not remember_content:
                continue
            seen = set()
            # A marked copy in an extra folder must never replace its primary
            # bookmark ID, because saved variations and notes reference it.
            # Among copies within one folder, prefer the one already indexed.
            for path in sorted(paths, key=lambda p: files[os.path.normcase(p)]):
                entry = files[os.path.normcase(path)]
                digest = _file_digest(db, path, entry.modified, entry.size)
                if digest is None:
                    continue
                if digest in seen:
                    duplicates.add(path)
                seen.add(digest)
        if duplicates:
            result["markers"] = [m for m in result["markers"] if m["path"] not in duplicates]
        # The index already retains identities for every port. Read each marked
        # game's cached setup once, including when the original file is offline.
        names_by_file = {}
        for mark in result["markers"]:
            path = mark["path"]
            if path not in names_by_file:
                players = json.loads(records[path][1])["players"]
                names_by_file[path] = {p["port"]: replay_names(players, p["port"]) for p in players}
            mark.update(names_by_file[path][mark["port"]])
            key = os.path.normcase(path)
            location = locations.get(key)
            if not location:
                continue
            original, original_modified, modified, size, digest = location
            entry = files[key]
            if entry.size != size or (entry.modified != modified and
                    _file_digest(db, mark["path"], entry.modified, size) != digest):
                continue
            # Keep the bookmark IDs that earlier releases derived from the original path.
            identity = os.path.normcase(original) + f"\0{mark['port']}\0{mark['frame']}"
            mark.update(id=hashlib.sha256(identity.encode("utf-8")).hexdigest()[:24],
                        original_path=original, original_mtime_ns=original_modified, indexed_mtime_ns=entry.modified)
        return dict(result, cached=len(records), parsed=0)


def load_library(cache_path, folders, connect_code=slp.DEFAULT_CODE, sequence=slp.DEFAULT_SEQUENCE):
    return _read(cache_path, _roots(folders), connect_code, sequence)


def _adopt_indexed_files(cache_path, root):
    # The single-root scanner updates and prunes its own records. Transfer
    # ownership when an existing source is expanded or narrowed so even a
    # deleted file receives the appropriate rescan, without reparsing the rest.
    with closing(slp._db(cache_path)) as db, db:
        previous = [row[0] for row in db.execute("SELECT DISTINCT folder FROM replay_index WHERE folder<>?", (root,))]
        for other in previous:
            if _contains(root, other):
                db.execute("UPDATE replay_index SET folder=? WHERE folder=?", (root, other))
            elif _contains(other, root):
                paths = db.execute("SELECT path FROM replay_index WHERE folder=?", (other,)).fetchall()
                db.executemany("UPDATE replay_index SET folder=? WHERE path=?",
                               ((root, path) for path, in paths if _contains(root, os.path.normcase(path))))


def scan_library(folders, cache_path, connect_code=slp.DEFAULT_CODE, progress=None, sequence=slp.DEFAULT_SEQUENCE):
    roots = _roots(folders)
    cached = parsed = completed = 0
    errors = []
    for root in roots:
        if any(parent != root and _contains(parent, root) for parent in roots):
            continue

        def advance(done, total):
            progress(completed + done, completed + total)

        try:
            _adopt_indexed_files(cache_path, root)
            part = slp.scan_library(root, cache_path, connect_code, advance if progress else None, sequence)
        except OSError as exc:
            errors.append(dict(path=root, error=str(exc)))
            continue
        cached += part["cached"]
        parsed += part["parsed"]
        completed += part["cached"] + part["parsed"]
        errors.extend(part["errors"])
    result = _read(cache_path, roots, connect_code, sequence, remember_content=True)
    reported = {(problem["path"], problem["error"]) for problem in result["errors"]}
    result["errors"].extend(problem for problem in errors if (problem["path"], problem["error"]) not in reported)
    result.update(cached=cached, parsed=parsed)
    return result
