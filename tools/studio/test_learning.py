"""Synthetic learning records only. No production files, audio or credentials."""
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta, timezone
from hashlib import sha256
import json
import sqlite3
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import learning
import test_server

TODAY = int(datetime(2026, 1, 12, 9, tzinfo=timezone(timedelta(hours=8))).timestamp())
DAY = 86400
OWNER = bytes(range(32))
FIRST = list("鱼山小兔猫水日月鸟")
ITEMS = {term: dict(stage="看图识字", theme="小伙伴", example="看，小鱼！")
         for term in FIRST + list("火木雨云风花草马人手足口上下一二三") + ["小鱼", "小兔", "小猫", "小鸟", "山上", "小鱼小鱼", "小兔小兔"]}


def result(n=0, term="鱼", helped=False, at=TODAY):
    return dict(id=f"{n:032x}", term=term, helped=helped, at=at)


class LearningTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.store = learning.Learning(self.root, ITEMS)
        self.now = TODAY
        clock = patch("learning.time", side_effect=lambda: self.now)
        clock.start()
        self.addCleanup(clock.stop)

    def save(self, *args):
        return self.store.record(OWNER, result(*args))

    def summary(self):
        return self.store.summary(OWNER)

    def test_order_stages_and_distractors(self):
        self.assertEqual(self.store.deck(OWNER), FIRST)
        self.assertEqual(self.summary()["stage"]["seen"], 0)
        self.assertEqual(self.summary()["items"], [])
        for i, term in enumerate(["鱼", "小", "兔", "猫"]):
            self.save(i, term, term == "猫")
        deck = self.store.deck(OWNER)
        self.assertEqual(len(set(deck)), 9)
        self.assertIn("小鱼", deck[:3])
        self.assertIn("小兔", deck)
        self.assertNotIn("小猫", deck)
        self.assertFalse(set(deck) & set("鱼小兔猫"))
        self.assertEqual(self.summary()["stage"]["seen"], 4)
        self.assertEqual(self.summary()["counts"]["independent"], 3)
        self.assertEqual(self.summary()["counts"]["helped"], 1)
        self.save(8, "小兔")
        self.assertEqual(self.summary()["counts"]["words"], 1)

    def test_stage_map_and_real_last_seven_days(self):
        items = {**ITEMS, "海":dict(stage="海边", theme="大海", example="海星")}
        path = learning.Learning(self.root, items)
        self.assertEqual(path.summary(None)["stages"][0]["sample"], FIRST[:3])
        singles = [t for t in ITEMS if len(t) == 1]
        for i, term in enumerate(singles):
            self.save(i, term, i == 0, TODAY - (len(singles)-1-i)*DAY)
        report = path.summary(OWNER)
        self.assertEqual(report["stage"]["name"], "海边")
        self.assertEqual(report["stages"][0]["seen"], sum(len(t)==1 for t in ITEMS))
        self.assertEqual(report["week"]["days"], 7)
        self.assertEqual(report["week"]["independent"], 7)
        self.assertEqual(report["week"]["helped"], 0)
        self.assertEqual(report["items"][0]["first"], TODAY)

    def test_character_map_preserves_course_order_for_an_empty_or_unpaired_device(self):
        course = learning.Learning(self.root)
        self.save(1, "鱼")
        singles = [term for term in learning.ITEMS if len(term) == 1]
        for owner in (None, bytes(32)):
            report = course.summary(owner)
            self.assertEqual(report["paired"], owner is not None)
            self.assertEqual(report["items"], [])
            self.assertEqual(report["synced"], 0)
            counts = report["counts"]
            self.assertEqual(counts["totalCharacters"], len(singles))
            self.assertEqual(counts["unstarted"], len(singles))
            self.assertEqual((counts["familiar"], counts["learning"]), (0, 0))
            stages = report["stages"]
            self.assertEqual([s["name"] for s in stages],
                             list(dict.fromkeys(learning.ITEMS[t]["stage"] for t in singles)))
            for stage in stages:
                expected = "".join(t for t in singles if learning.ITEMS[t]["stage"] == stage["name"])
                self.assertEqual(stage["characters"], expected)
                self.assertEqual((stage["seen"], stage["total"]), (0, len(expected)))
                self.assertEqual(stage["sample"], list(expected[:3]))

    def test_character_counts_exclude_words_and_reconcile_with_current_mastery(self):
        items = {term: ITEMS[term] for term in ("鱼", "山", "小", "小鱼")}
        course = learning.Learning(self.root, items)
        for i, day in enumerate((0, 1, 4)):
            self.now = TODAY + day * DAY
            self.save(i, "鱼", False, self.now)
            self.save(i + 10, "小鱼", False, self.now)
        self.save(20, "山", True, self.now)
        report = course.summary(OWNER)
        self.assertEqual(report["stages"][0]["characters"], "鱼山小")
        self.assertEqual({r["term"] for r in report["items"] if r["familiar"]}, {"鱼", "小鱼"})
        counts = report["counts"]
        self.assertEqual((counts["characters"], counts["words"]), (2, 1))
        self.assertEqual(counts["totalCharacters"], 3)
        self.assertEqual((counts["familiar"], counts["learning"], counts["unstarted"]), (1, 1, 1))
        self.save(21, "鱼", True, self.now)
        counts = course.summary(OWNER)["counts"]
        self.assertEqual((counts["familiar"], counts["learning"], counts["unstarted"]), (0, 2, 1))

    def test_delayed_duplicate_and_conflict(self):
        original = result(at=0)
        with ThreadPoolExecutor(max_workers=5) as pool:
            self.assertTrue(all(pool.map(lambda _: self.store.record(OWNER, original), range(5))))
        self.now += 2 * DAY
        restored = learning.Learning(self.root, ITEMS)
        self.assertTrue(restored.record(OWNER, original))
        self.assertFalse(restored.record(OWNER, result(at=0, helped=True)))
        self.assertFalse(restored.record(OWNER, result(at=0, term="山")))
        self.assertFalse(restored.record(OWNER, result()))
        only, = self.summary()["items"]
        self.assertEqual((only["independent"], only["last"]), (1, TODAY))
        self.assertEqual(restored.summary(bytes(32))["items"], [])
        self.assertTrue(restored.record(bytes(32), result(helped=True)))
        self.assertEqual(self.summary()["counts"]["helped"], 0)

    def test_spacing_and_out_of_order_replay(self):
        self.now += DAY * 5
        for i, age in enumerate([4, 0, 1, 1, 2, 4]):
            self.save(i, "鱼", False, TODAY + age * DAY)
        row, = self.summary()["items"]
        self.assertEqual((row["level"], row["due"], row["independent"]), (3, TODAY + DAY*11, 6))
        self.assertEqual(self.summary()["counts"]["familiar"], 1)
        self.assertNotIn("鱼", self.store.deck(OWNER))
        self.save(9, "鱼", True, self.now)
        self.save(10, "鱼", False, self.now + 5)
        row, = self.summary()["items"]
        self.assertEqual((row["level"], row["helped"], row["due"]), (0, 1, self.now + 1800))
        self.now += 1800
        self.assertIn("鱼", self.store.deck(OWNER)[:3])
        self.assertEqual(self.summary()["counts"]["due"], 1)
        self.save(11, "鱼", False, self.now + 10)
        self.assertEqual(self.summary()["counts"]["familiar"], 0)
        self.assertGreater(self.summary()["items"][0]["due"], self.now + DAY - 1)

    def test_preview_counts_but_does_not_establish_recall(self):
        def preview(day, helped=False):
            self.now = TODAY+DAY*day
            data = dict(result(day, "山", helped, self.now), preview=True)
            self.assertTrue(self.store.record(OWNER, data))
            self.assertTrue(self.store.record(OWNER, data))
            self.assertFalse(self.store.record(OWNER, dict(data, preview=False)))
            return self.summary()["items"][0]
        for day in (0,1,4,11):
            row = preview(day)
            self.assertEqual((row["level"], row["due"], row["lastPreview"]), (1, TODAY+DAY, True))
            self.assertFalse(row["familiar"])
        self.assertEqual(row["independent"], 4)
        self.now += DAY
        self.assertTrue(self.store.record(OWNER,dict(result(12, "山", False, self.now), preview=False)))
        self.assertEqual(preview(15)["level"], 2)
        self.save(16, "山", False, self.now)
        self.assertTrue(preview(24)["familiar"])
        self.assertEqual(preview(25, True)["level"], 0)

    def test_existing_result_table_upgrade(self):
        old = self.root/"older"
        old.mkdir()
        db = sqlite3.connect(old/"learning.sqlite3")
        with db:
            db.execute("""CREATE TABLE practice(
                owner BLOB NOT NULL, event TEXT NOT NULL, term TEXT NOT NULL,
                helped INTEGER NOT NULL, device_at INTEGER NOT NULL,
                practiced INTEGER NOT NULL, received INTEGER NOT NULL,
                PRIMARY KEY(owner,event))""")
            db.execute("INSERT INTO practice VALUES (?,?,'鱼',0,?,?,?)",
                       (OWNER, result()["id"], TODAY, TODAY, TODAY))
        db.close()
        store = learning.Learning(old, ITEMS)
        self.assertTrue(store.record(OWNER, result()))
        self.assertTrue(store.record(OWNER, dict(result(1), preview=True)))
        only, = learning.Learning(old, ITEMS).summary(OWNER)["items"]
        self.assertEqual((only["level"],only["independent"],only["lastPreview"]), (1,2,True))

    def test_short_daily_rounds_do_not_starve_words(self):
        history = {}
        practiced = []
        for i in range(25):
            now = TODAY + i*DAY
            terms = learning.schedule(ITEMS, history, now)
            for t in terms[:3]:
                practiced.append(t)
                history[t] = history.get(t, learning.Progress()).practice(now, False)
        self.assertIn("小鱼", practiced[:30])
        self.assertIn("小兔", practiced[:45])
        self.assertIn("水", practiced)

    def test_homophones_are_never_offered_together(self):
        order = ["鱼","渔","小鱼","小渔","小猫","小鸟","山","小","兔","猫","水","树","花"]
        with patch.object(learning, "reading", lambda text: text.replace("渔", "鱼")):
            deck = learning.paired_deck(order)
            self.assertEqual(len(deck), 9)
            self.assertNotIn("渔", deck)
            self.assertNotIn("小渔", deck)
            self.assertIn("小鱼", deck)

    def test_all_homophones_and_longer_phrases_can_be_reached(self):
        course = list("鱼渔余于兔小山河猫跳看月水土田马鸟") + [
            "小鱼", "小渔", "小兔", "小猫", "小兔跳", "看小猫", "小鱼小鱼", "小兔小兔"]
        def sounds(t):
            return t.translate(str.maketrans("渔余于", "鱼鱼鱼"))
        with patch("learning.reading", sounds):
            history = {}
            for i in range(35):
                now = TODAY + i * DAY
                deck = learning.schedule(course, history, now)
                self.assertEqual(len({sounds(t) for t in deck}), 9)
                for term in deck[:3]:
                    self.assertTrue(len(term) == 1 or all(c in history for c in term))
                    history[term] = history.get(term, learning.Progress()).practice(now, False)
            self.assertEqual(set(course), set(history))

    def test_mixed_reviews_and_final_deck(self):
        for i, term in enumerate(FIRST):
            self.save(i, term)
        self.now += DAY
        deck = self.store.deck(OWNER)
        self.assertTrue(set(deck[:3]) & set(FIRST))
        self.assertTrue(set(deck[:3]) - set(FIRST))
        for i, term in enumerate(ITEMS):
            self.save(100+i, term, False, self.now)
        deck = self.store.deck(OWNER)
        self.assertEqual(len(set(deck)), 9)
        self.assertTrue(all(sum(len(item)==len(a) for item in deck) >= 2 for a in deck))
        self.assertEqual(self.summary()["stage"]["seen"], self.summary()["stage"]["total"])

    def test_reject_invalid_values(self):
        for data in [None, 1, [], {}, dict(result(), other=1), dict(result(), id="E"*32),
                     dict(result(), id=1), dict(result(), term="未知"), dict(result(), term=[]),
                     dict(result(), helped=1), dict(result(), preview=1), dict(result(), at=1), dict(result(), at=TODAY + DAY),
                     dict(result(), at=False), dict(result(), at=0.0)]:
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.store.record(OWNER, data)
        self.assertFalse(self.summary()["items"])


class LearningHTTP(unittest.TestCase):
    setUp = test_server.Endpoints.setUp
    call = test_server.Endpoints.call

    def test_authenticated_sync_and_ownership(self):
        self.http.is_toy = True
        self.call("GET", "/learn/deck", status=403)
        self.call("GET", "/api/learning", self.toy, status=404)
        with patch("learning.pack", return_value=b"HZ01abc") as pack:
            self.assertEqual(self.call("GET", "/learn/deck", self.toy), b"HZ01abc")
            pack.assert_called_once_with(FIRST, reviews=set())
            pack.return_value=b"X" * (512 * 1024 + 1)
            self.call("GET", "/learn/deck", self.toy, status=503)
        headers = {**self.toy, "Content-Type":"application/json"}
        for _ in range(2):
            self.assertEqual(self.call("POST", "/learn/result", headers, json.dumps(result())), b"ok")
        self.call("POST", "/learn/result", headers, json.dumps(result(helped=True)), 409)
        self.http.is_toy = False
        self.call("GET", "/api/learning", status=401)
        self.call("GET", "/learn/deck", self.parent, status=404)
        data = self.call("GET", "/api/learning", self.parent)
        self.assertNotIn(result()["id"].encode(), data)
        report = json.loads(data)
        self.assertEqual(report["items"][0]["independent"], 1)
        self.assertIn("鱼", report["stages"][0]["characters"])
        self.assertEqual(report["counts"]["learning"], 1)
        (self.root/"paired").write_text(sha256(b"new owner").hexdigest())
        fresh = json.loads(self.call("GET", "/api/learning", self.parent))
        self.assertEqual(fresh["items"], [])
        self.assertEqual(fresh["counts"]["unstarted"], report["counts"]["totalCharacters"])
        (self.root/"paired").unlink()
        self.assertFalse(json.loads(self.call("GET", "/api/learning", self.parent))["paired"])

    def test_deck_uses_no_preview_only_for_review(self):
        self.http.is_toy = True
        raw = self.call("GET", "/learn/deck", self.toy)
        self.assertEqual(raw[:8], b"HZ01\x09\0\0\0")
        self.assertEqual(raw[8:24], "鱼".encode().ljust(16,b"\0"))
        headers = {**self.toy, "Content-Type":"application/json"}
        self.call("POST", "/learn/result", headers, json.dumps(result()))
        self.call("POST", "/learn/result", headers, json.dumps(result(1, "山", True)))
        with patch("learning.time", return_value=TODAY + DAY):
            review = self.call("GET", "/learn/deck", self.toy)
        self.assertEqual(review[8:24], "山".encode().ljust(15,b"\0") + b"\x01")
        self.assertIn("鱼".encode().ljust(15,b"\0") + b"\x01", review)
        self.assertIn("小".encode().ljust(16,b"\0"), review)

    def test_preview_contract(self):
        self.http.is_toy = True
        headers = {**self.toy, "Content-Type":"application/json"}
        for flag in ("false",1,None):
            self.call("POST","/learn/result",headers,json.dumps(dict(result(), preview=flag)),400)
        for day in (0,1,4):
            body = dict(result(day, "鱼", False, TODAY+day*DAY), preview=True)
            with patch("learning.time", return_value=TODAY+day*DAY):
                self.assertEqual(self.call("POST","/learn/result",headers,json.dumps(body)), b"ok")
        self.http.is_toy = False
        row, = json.loads(self.call("GET","/api/learning",self.parent))["items"]
        self.assertEqual((row["independent"], row["level"], row["familiar"]), (3,1,False))

    def test_no_records_if_pairing_is_incomplete_or_changed(self):
        (self.root/"paired").write_bytes(b"\xff")
        self.assertFalse(json.loads(self.call("GET", "/api/learning", self.parent))["paired"])
        self.http.is_toy = True
        self.call("GET", "/learn/deck", self.toy, status=403)
        self.http.is_toy = False
        with patch.object(self.app, "pairing", side_effect=[OWNER, bytes(32)]):
            self.call("GET", "/api/learning", self.parent, status=409)
        with patch.object(self.app, "allow", side_effect=lambda peer, group, *a, **k: group != "learning"):
            self.call("GET", "/api/learning", self.parent, status=429)

    def test_request_guards(self):
        self.http.is_toy = True
        headers = {**self.toy, "Content-Type":"application/json"}
        self.call("POST", "/learn/result", self.toy, b"{}", 415)
        self.call("POST", "/learn/result", headers, b"a"*513, 413)
        self.call("POST", "/learn/result", headers, b'{"id":1, "id":2}', 400)
        self.call("POST", "/learn/result", headers, b'[]', 400)
        self.call("GET", "/learn/deck", self.toy, b'a', 400)
        with patch.object(self.app, "paired", side_effect=[True, False]):
            self.call("GET", "/learn/deck", self.toy, status=403)
        with patch.object(self.app, "paired", side_effect=[True, False]):
            self.call("POST", "/learn/result", headers, json.dumps(result()), 403)
        with patch.object(self.app, "allow", side_effect=lambda peer, group, *a, **k: group in ("login","requests")):
            self.call("POST", "/learn/result", headers, json.dumps(result()), 429)
            self.call("GET", "/learn/deck", self.toy, status=429)
