"""Present corpus results only for the measured executable, replay and timing."""

import hashlib
import os
from pathlib import Path

from engine_session import read_json
from replay_store import replay_runtime_sha256


class AuditStatus:
    def __init__(self):
        self.root = Path(__file__).resolve().parent
        self.report_path = self.root / "fidelity-summary.json"
        self.report_version = None
        self.report = {}
        self.identity = read_json(self.root / "runtime" / "training-build.json", {})
        self.runtime_sha256 = replay_runtime_sha256()
        self.files = {}

    def describe(self, row, settings, handoff):
        if not row or not row.get("path") or not self.identity:
            return ""
        try:
            report_stat = self.report_path.stat()
        except OSError:
            return ""
        version = report_stat.st_mtime_ns, report_stat.st_size
        if version != self.report_version:
            self.report = read_json(self.report_path, {})
            self.report_version = version
        if self.report.get("replay_runtime_sha256") != self.runtime_sha256:
            return ""
        if (
            self.identity.get("engine_sha256", "").lower()
            != self.report.get("engine_sha256", "").lower()
        ):
            return ""
        if (
            self.identity.get("disc_sha256", "").lower()
            != self.report.get("disc_sha256", "").lower()
        ):
            return ""
        if bool(settings.get("resync")) != (self.report.get("mode") == "assisted"):
            return ""
        rec = self.report.get("markers", {}).get(row["id"])
        if not rec:
            return ""
        path = Path(row["path"])
        try:
            st = path.stat()
            identity = (os.path.normcase(str(path)), st.st_size, st.st_mtime_ns)
            if identity not in self.files:
                self.files[identity] = hashlib.sha256(path.read_bytes()).hexdigest()
        except OSError:
            return ""
        if self.files[identity] != rec.get("source_sha256"):
            return ""
        checks = rec.get("checks", {})

        def summary(check):
            if not check or check.get("at_frame") == "incomplete":
                return "incomplete"
            if check.get("at_frame") == "match":
                return "both fighters matched"
            fields = check.get("mismatch_fields", [])
            return (
                ("differs in " + ", ".join(fields))
                if fields
                else "measured differences"
            )

        offset = handoff - row["marker"]
        key = str(offset - 1)
        rendered = f"Windows corpus check · bookmark: {summary(checks.get('0'))}"
        if key in checks:
            rendered += f" · before takeover ({offset / 60:g}s): {summary(checks[key])}"
        return rendered
