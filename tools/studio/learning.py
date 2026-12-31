"""Single-family practice history, keyed by the current pairing fingerprint."""
from contextlib import closing
from dataclasses import dataclass
import re
import sqlite3
from time import time

from lessons import ITEMS, pack, reading

DAY = 86400
CST = 8 * 3600
RETRY = 30 * 60
INTERVALS = (1, 3, 7, 14, 30, 60, 90)
DECK = 9
FAMILIAR = 3


@dataclass(frozen=True)
class Progress:
    independent: int = 0
    helped: int = 0
    level: int = 0
    last: int = 0
    due: int = 0
    last_helped: bool = False
    first: int = 0
    last_preview: bool = False

    def practice(self, stamp, helped, preview=False):
        # Early practice still counts as an attempt, never as another spaced recall.
        level, due = self.level, self.due
        if helped:
            level, due = 0, stamp + RETRY
        # A demonstration can start the first interval. Only an unaided
        # review can advance it. Replaying the offline starter is not recall.
        elif stamp >= due and (not preview or level == 0):
            level = min(level + 1, len(INTERVALS))
            due = stamp + INTERVALS[level - 1] * DAY
        return Progress(self.independent + int(not helped), self.helped + int(helped),
                        level, stamp, due, helped, self.first or stamp, preview)


def schedule(items, history, now):
    """Interleave reviews and new concepts. Hold back words with unknown characters."""
    def unlocked(term):
        return len(term) == 1 or all(c in history and history[c].level for c in term)

    eligible = [term for term in items if unlocked(term)]
    practiced = sorted((t for t in eligible if t in history), key=lambda t: history[t].due)
    due = [t for t in practiced if history[t].due <= now]
    new = [t for t in eligible if len(t) == 1 and t not in history]
    words = [t for t in eligible if len(t) > 1 and t not in history]
    # First round: at most two overdue cards when there is new material.
    # Insert eligible words among new characters instead of waiting until
    # every character in the curriculum has been introduced.
    # A family playing just one round a day may always have two due reviews.
    # Rotate the remaining position so new phrases still have a turn.
    lead = words[:1] + new[:1] if len(history) % 3 == 2 else new[:1] + words[:1]
    fresh = lead + new[1:3] + words[1:3] + new[3:] + words[3:]
    ordered = due[:1] + fresh[:1] + due[1:2] + fresh[1:3] + due[2:] + fresh[3:]
    return paired_deck(ordered + practiced[len(due):])


def paired_deck(ordered):
    # Equal-length distractors prevent a child guessing every phrase by its width.
    # Reserve one slot for each length introduced before filling the remainder.
    # Keep the earliest due item per pronunciation so the spoken clue
    # always identifies exactly one of the choices, even with no picture.
    by_sound = {}
    for term in ordered:
        by_sound.setdefault(reading(term), term)
    ordered = by_sound.values()
    lengths = {n: sum(len(t) == n for t in ordered) for n in (1, 2, 3, 4)}
    selected = []
    pending = set()
    for term in ordered:
        width = len(term)
        if lengths[width] < 2:
            continue
        if width in pending:
            pending.remove(width)
        else:
            first = not any(len(t) == width for t in selected)
            if len(selected) + 1 + len(pending) + int(first) > DECK:
                continue
            if first:
                pending.add(width)
        selected.append(term)
        if len(selected) == DECK:
            break
    return selected


class Learning:
    def __init__(self, root, items=ITEMS):
        self.items = items
        self.path = root / "learning.sqlite3"
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("BEGIN IMMEDIATE")
            db.execute("""CREATE TABLE IF NOT EXISTS practice(
                owner BLOB NOT NULL, event TEXT NOT NULL, term TEXT NOT NULL,
                helped INTEGER NOT NULL, device_at INTEGER NOT NULL,
                practiced INTEGER NOT NULL, received INTEGER NOT NULL,
                preview INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(owner,event))""")
            if "preview" not in {c[1] for c in db.execute("PRAGMA table_info(practice)")}:
                db.execute("ALTER TABLE practice ADD COLUMN preview INTEGER NOT NULL DEFAULT 0")
            db.execute("CREATE INDEX IF NOT EXISTS timeline ON practice(owner,practiced)")

    def record(self, owner, data):
        now = int(time())
        if type(data) is not dict or set(data) - {"preview"} != {"id", "term", "at", "helped"}:
            raise ValueError("invalid practice fields")
        uid, term, stamp, helped = data["id"], data["term"], data["at"], data["helped"]
        preview = data.get("preview", False)
        if (type(preview) is not bool or type(uid) is not str or not re.fullmatch("[0-9a-f]{32}", uid)
                or type(term) is not str or term not in self.items or type(helped) is not bool
                or type(stamp) is not int or (stamp != 0 and not 1577836800 <= stamp <= now + 300)):
            raise ValueError("invalid practice result")
        with closing(sqlite3.connect(self.path)) as db, db:
            changed = db.execute("""INSERT INTO practice
                (owner,event,term,helped,device_at,practiced,received,preview)
                VALUES (?,?,?,?,?,?,?,?)
                ON CONFLICT(owner,event) DO NOTHING""",
                (owner, uid, term, helped, stamp, min(stamp or now, now), now, preview))
            if changed.rowcount:
                return True
            # A lost response can be retried even for a toy without a reliable clock.
            previous = db.execute("""SELECT term,helped,device_at,preview FROM practice
                                      WHERE owner=? AND event=?""", (owner, uid)).fetchone()
            return previous == (term, helped, stamp, preview)

    def _snapshot(self, owner, today=None):
        history, synced = {}, 0
        days, independent, hints = set(), 0, 0
        with closing(sqlite3.connect(self.path)) as db:
            # Replaying in device-time order also handles late offline batches.
            rows = db.execute("""SELECT term,helped,practiced,received,preview FROM practice
                                 WHERE owner=? ORDER BY practiced,rowid""", (owner,))
            for term, helped, stamp, received, preview in rows:
                if term in self.items:
                    history[term] = history.get(term, Progress()).practice(stamp, bool(helped), bool(preview))
                    synced = max(received, synced)
                    if today is not None and (stamp+CST)//DAY >= today-6:
                        days.add((stamp+CST)//DAY)
                        hints += int(helped)
                        independent += int(not helped)
        return history, synced, dict(days=len(days), independent=independent, helped=hints)

    def deck(self, owner):
        history, _, _ = self._snapshot(owner)
        return schedule(self.items, history, int(time()))

    def packet(self, owner):
        # Plan and mark reviews from the same read snapshot. A concurrent
        # offline upload should affect the following deck, never half this one.
        history, _, _ = self._snapshot(owner)
        terms = schedule(self.items, history, int(time()))
        return pack(terms, reviews=set(terms).intersection(history))

    def _stages(self, history):
        stages = {}
        for term, item in self.items.items():
            if len(term) == 1:
                stages.setdefault(item["stage"], []).append(term)
        return [dict(name=name, seen=sum(t in history for t in terms),
                     total=len(terms), sample=terms[:3], characters="".join(terms))
                for name, terms in stages.items()]

    def summary(self, owner):
        now = int(time())
        history, synced, week = self._snapshot(owner, (now+CST)//DAY)
        stages = self._stages(history)
        current = next((s for s in stages if s["seen"] < s["total"]), stages[-1])
        recent = sorted(history, key=lambda t: history[t].last, reverse=True)
        rows = [dict(term=t, **self.items[t], independent=p.independent, helped=p.helped,
                     level=p.level, first=p.first, last=p.last, lastHelped=p.last_helped,
                     lastPreview=p.last_preview, due=p.due,
                     ready=p.due <= now, familiar=p.level >= FAMILIAR)
                for t in recent for p in (history[t],)]
        total = sum(stage["total"] for stage in stages)
        seen = sum(stage["seen"] for stage in stages)
        familiar = sum(row["familiar"] for row in rows if len(row["term"]) == 1)
        counts = dict(totalCharacters=total, characters=seen, familiar=familiar,
                      learning=seen - familiar, unstarted=total - seen,
                      words=sum(len(t) > 1 for t in history),
                      independent=sum(p.independent for p in history.values()),
                      helped=sum(p.helped for p in history.values()),
                      due=sum(p.due <= now for p in history.values()))
        return dict(items=rows, counts=counts, stage=current, stages=stages, week=week,
                    synced=synced, paired=owner is not None, now=now)
