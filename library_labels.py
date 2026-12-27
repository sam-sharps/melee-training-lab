"""Names, match details and dates for the rows of the situation library."""

from collections import defaultdict
from datetime import datetime
import re

from preview_settings import elapsed_time


def replay_player_names(row):
    names = (row.get("player_name"), row.get("opponent_name"))
    if not any(names):
        return ()
    codes = (row.get("connect_code"), row.get("opponent_code"))
    if names[0] == names[1] and all(codes) and codes[0] != codes[1]:
        return codes
    # Only one identity may be present, and singles can use any two ports.
    sides = zip(names, ("port", "opponent_port"), ("player", "opponent"))
    return tuple(name or (f"P{row[port] + 1}" if isinstance(row.get(port), int)
                          else row.get(fighter) or "?") for name, port, fighter in sides)


def fit_row_pair(names, width, measure, separator):
    """Give both labels room, letting a short one yield space to its neighbor."""
    join = separator.join
    if measure(join(names)) <= width:
        return join(names)
    available = width - measure(separator)
    widths = [measure(name) for name in names]
    shortened = []
    for i, name in enumerate(names):
        limit = max(available // 2, available - widths[1 - i])
        if widths[i] > limit:
            low, high = 0, len(name)
            while low < high:
                middle = (low + high + 1) // 2
                if measure(name[:middle] + "…") <= limit:
                    low = middle
                else:
                    high = middle - 1
            name = name[:low] + "…"
        shortened.append(name)
    return join(shortened)


SHORT_NAMES = {"Captain Falcon": "Falcon", "Mr. Game & Watch": "G&W", "Donkey Kong": "DK",
               "Ice Climbers": "ICs", "Jigglypuff": "Puff", "Ganondorf": "Ganon"}


def matchup(row, names=None):
    fighters = [f for f in (row.get("player"), row.get("opponent")) if f]
    return " vs. ".join((names or {}).get(f, f) for f in fighters)


def situation_name(row):
    """What to call a situation in a sentence or heading: its title, or the fighters in it."""
    return row.get("title") or matchup(row) or "Untitled situation"


def automatic_title(row):
    """Whether an older version made up this title from the fighters or Slippi's file name."""
    title = row.get("title") or ""
    return bool(title in ("", matchup(row)) or re.fullmatch(r"Game_\d{8}T\d{6}", title)
                or re.fullmatch(re.escape(matchup(row)) + r" · \d+:\d\d\.\d\d", title))


def local_day(row):
    try:
        return datetime.fromisoformat(row["date"].replace("Z", "+00:00")).astimezone().date()
    except (KeyError, ValueError, TypeError, AttributeError):
        return None


def library_labels(rows, format_names=" vs. ".join):
    """Up to three lines per row. A title leads when there is one, otherwise the players do."""
    labels, groups = {}, defaultdict(list)
    for row in rows:
        title, stage, names = row.get("title") or "", row.get("stage") or "", replay_player_names(row)
        fighters = matchup(row, SHORT_NAMES if names else None)
        if title:
            detail = " · ".join(filter(None, (stage, fighters if fighters != title else "")))
            lines = (title, format_names(names), detail) if names else (title, detail)
        elif names:
            lines = format_names(names), " · ".join(filter(None, (fighters, stage)))
        else:
            lines = situation_name(row), stage
        groups[lines, bool(title or not names)].append((row, local_day(row)))

    # Rows that would read the same also say which match and which moment.
    for (lines, full), entries in groups.items():
        days = {day for row, day in entries if day and row.get("kind") != "version"}
        date_format = "%b %d, %Y" if len({d.year for d in days}) > 1 else "%b %d"
        contexts = defaultdict(list)
        for row, day in entries:
            kind, parts = row.get("kind"), []
            if day and len(days) > 1 and kind != "version":
                parts.append(day.strftime(date_format))
            if not row.get("title") and kind == "replay":
                parts.append("Full match")
            elif not row.get("title") and kind == "custom" and row.get("replay_id"):
                parts.append(elapsed_time(row["marker"] - row["first_frame"], precise=True))
            contexts[" · ".join(parts), kind == "bookmark"].append(row)
        for (context, bookmarks), group in contexts.items():
            group.sort(key=lambda r: (r.get("date") or "", r.get("path") or "", r.get("marker", 0), r["id"]))
            for ordinal, row in enumerate(group, 1):
                extra = " · ".join(filter(None, (context, f"Mark {ordinal}" if bookmarks and len(group) > 1 else "")))
                shown = list(lines)
                if extra and not full:
                    shown.append(extra)
                elif extra:
                    shown[-1] = " · ".join(filter(None, (shown[-1], extra)))
                labels[row["id"]] = "\n".join(shown)
    return labels
