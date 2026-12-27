"""Names, match details and dates for the rows of the situation library."""

from collections import defaultdict
from datetime import datetime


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


def library_labels(rows, format_names=" vs. ".join, format_heading=None):
    """Use explicit titles and match details, independent of the player's notes."""
    labels, groups = {}, defaultdict(list)
    short = {"Captain Falcon": "Falcon", "Mr. Game & Watch": "G&W", "Donkey Kong": "DK",
             "Ice Climbers": "ICs", "Jigglypuff": "Puff", "Ganondorf": "Ganon"}
    for row in rows:
        fighters = tuple(f for f in (row.get("player"), row.get("opponent")) if f)
        matchup = " vs. ".join(fighters)
        compact = " vs. ".join(short.get(f, f) for f in fighters)
        title, stage = row.get("title") or "Untitled", row.get("stage") or ""
        names = replay_player_names(row)
        if row.get("kind") != "bookmark":
            detail = " · ".join(filter(None, (stage, (compact if names else matchup) if matchup != title else "")))
            lines = [title, format_names(names), detail] if names else [title, detail]
            labels[row["id"]] = "\n".join(lines)
            continue
        heading = row.get("custom_title") or matchup or title
        try:
            day = datetime.fromisoformat(row["date"].replace("Z", "+00:00")).astimezone().date()
        except (KeyError, ValueError, TypeError, AttributeError):
            day = None
        groups[(heading, matchup, compact, stage, names)].append((row, day))

    for (heading, matchup, compact, stage, names), marks in groups.items():
        days = {day for _, day in marks if day}
        date_format = "%b %d, %Y" if len({d.year for d in days}) > 1 else "%b %d"
        contexts = defaultdict(list)
        for row, day in marks:
            context = day.strftime(date_format) if day and len(days) > 1 else ""
            contexts[context].append(row)
        formatter = format_heading if heading == matchup and format_heading else format_names
        people = formatter(names) if names else ""
        for context, entries in contexts.items():
            entries.sort(key=lambda r: (r.get("date") or "", r.get("path") or "", r.get("marker", 0), r["id"]))
            for ordinal, row in enumerate(entries, 1):
                mark = f"Mark {ordinal}" if len(entries) > 1 else ""
                if people and heading == matchup:
                    lines = [people, " · ".join(filter(None, (compact, stage)))]
                    if mark or context:
                        lines.append(" · ".join(filter(None, (context, mark))))
                else:
                    detail = " · ".join(filter(None, (stage, compact if heading != matchup else "", context, mark)))
                    lines = [heading, people, detail] if people else [heading, detail]
                labels[row["id"]] = "\n".join(lines)
    return labels
