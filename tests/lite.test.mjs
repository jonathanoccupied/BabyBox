import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";
import { course, matches, mark, mediaKind, progress, statuses } from "../tools/studio/lite/plan.js";

const rows = course(readFileSync("tools/studio/lesson_assets/course.tsv", "utf8"));
test("the browser uses the same reading course as Studio", () => {
  assert.equal(rows.length, 3635);
  assert.equal(new Set(rows.map(r => r.term)).size, 3635);
  assert.equal(rows.filter(r => [...r.term].length === 1).length, 3000);
  assert.equal(rows[0].term, "鱼");
  assert.equal(rows[0].example, "小鱼");
  assert.throws(() => course("incomplete"));
});
test("combine search, stage and practice status", () => {
  const initial = Object.freeze({});
  const saved = mark(initial, "鱼", "practice");
  assert.deepEqual(initial, {});
  assert.equal(matches(rows[0], saved, "小鱼 ", "看图启蒙", "practice"), true);
  assert.equal(matches(rows[0], saved, "小伙伴", "", ""), true);
  assert.equal(matches(rows[0], saved, "", "生活识字", ""), false);
  assert.equal(matches(rows[0], saved, "牛", "", ""), false);
  assert.equal(matches(rows[0], saved, "", "", "known"), false);
  assert.deepEqual(progress(rows, saved), {practice: 1, known: 0});
  assert.deepEqual(progress(rows, mark(saved, "鱼", "known")), {practice: 0, known: 1});
  assert.deepEqual(mark(saved, "鱼", ""), {});
  assert.throws(() => mark(saved, "鱼", "secret"));
  assert.throws(() => mark(saved, "__proto__", "known"));
});
test("recover from invalid browser data and ignore unknown entries", () => {
  for (const item of ["not JSON", "null", "[]", "{}", '{"鱼":"bad","missing":"known"}'])
    assert.deepEqual(statuses(rows, item), {});
  assert.deepEqual(statuses(rows, '{"鱼":"known"}'), {"鱼":"known"});
});
test("accept only supported browser media under the size limit", () => {
  for (const [type, expected] of [["image/png", "image"], ["video/mp4", "video"], ["audio/mpeg", "audio"]])
    assert.equal(mediaKind({type, size:128}), expected);
  for (const file of [{type:"image/svg+xml",size:1}, {type:"text/html",size:30},
    {type:"image/jpeg",size:0}, {type:"audio/mpeg",size:101*1024**2}])
    assert.throws(() => mediaKind(file));
});

import { changes, decodeBackup, encodeBackup, revisionPlan, visibleMarks } from "../tools/studio/lite/records.js";
import { loadPuzzle, pickStart, sample } from "../tools/studio/lite/rolling.js";
const motion = JSON.parse(readFileSync("tools/studio/lite/trajectories.json", "utf8"));

test("merge independent tabs; stale edits, stale restores and stale undo fail atomically", () => {
  const empty = {};
  const fish = changes(empty, {鱼:"practice"});
  const hill = changes(empty, {山:"known"});
  const first = revisionPlan(empty, fish);
  const both = revisionPlan(first.records, hill);
  assert.deepEqual(visibleMarks(both.records), {鱼:"practice",山:"known"});
  assert.deepEqual(visibleMarks(revisionPlan(both.records, first.undo).records), {山:"known"});
  const stale = changes(empty, {鱼:"known",小:"practice"});
  assert.throws(() => revisionPlan(both.records, stale), /鱼/);
  const removed = revisionPlan(both.records, changes(both.records, {鱼:""}));
  assert.throws(() => revisionPlan(removed.records, first.undo), /鱼/);
  assert.throws(() => revisionPlan(removed.records, fish), /鱼/);
  assert.deepEqual(visibleMarks(revisionPlan(removed.records, removed.undo).records), {鱼:"practice",山:"known"});
});

test("a reading backup has no device data and validates every term and mark before merge", () => {
  const backup = encodeBackup({鱼:"practice",山:"known"});
  assert.deepEqual(decodeBackup(rows, backup), {鱼:"practice",山:"known"});
  for (const invalid of ["", "null", "[]", "{}", backup.replace("鱼", "unknown"),
    backup.replace("practice", "oops"), backup.replace("鱼", "__proto__"), backup.replace("鱼", "constructor")]) {
    assert.throws(() => decodeBackup(rows, invalid));
  }
});

test("device trajectories stay on the ramp and each goal can be replayed", () => {
  assert.equal(motion.runs.length,121);
  assert.equal(pickStart(motion,91,155),0);
  assert.equal(pickStart(motion,211,340),120);
  for (const [i,r] of motion.runs.entries()) {
    assert.equal(r.start,i+91);
    assert.deepEqual(sample(r,0),r.frames[0]);
    assert.deepEqual(sample(r,1e5),[240,348]);
    assert.equal(r.hit,Number(r.peak[0] === 374));
    assert.ok(r.peak[0] > 240);
    assert.deepEqual(sample(r,r.event),r.peak);
    const card={version:1,start:i,goal:r.hit};
    assert.deepEqual(loadPuzzle(JSON.stringify(card),motion),card);
    assert.equal(loadPuzzle(JSON.stringify({...card,goal:1-r.hit}),motion),null);
  }
  assert.equal(motion.runs[0].hit,1);
  assert.equal(motion.runs[67].hit,0);
  for(const bad of ["","null","{}",'{"version":1,"start":-1,"goal":1}',
    '{"version":2,"start":0,"goal":1}', '{"version":1,"start":"0","goal":1}']) {
    assert.equal(loadPuzzle(bad,motion),null);
  }
});

import { profileFor } from "../tools/studio/lite/profiles.js";
test("only the family inherits the original storage keys", () => {
  const family = profileFor(null);
  assert.equal(family.id, "family");
  assert.equal(family.puzzleKey, "babybox.puzzle.v1");
  assert.equal(family.marksDB, "babybox.reading.v2");
  for (const key of ["puzzleKey", "marksDB"]) {
    const keys = ["family", "sprout", "star"].map(value => profileFor(value)[key]);
    assert.equal(new Set(keys).size, 3);
    assert.equal(profileFor("guest")[key], null);
    assert.equal(profileFor("unknown")[key], null);
  }
});

import { storyPage, nextPage } from "../tools/studio/lite/story.js";
test("the four turns give the child and family agency and distinct visible endings", () => {
  const endings = new Set();
  for (let bits = 0; bits < 16; bits++) {
    let path = [];
    for (let i = 0; i < 4; i++) {
      const current = storyPage(path);
      assert.equal(current.choices.length, 2);
      const newPath = nextPage(path, (bits >> i) & 1);
      assert.equal(path.length, i);
      path = newPath;
    }
    const page = storyPage(path);
    assert.equal(page.choices.length, 0);
    assert.ok(page.text.includes(path[0] ? "小鸭" : "灯塔"));
    assert.equal(page.star, path[3] ? "sky" : path[0] ? "nest" : "tower");
    endings.add(page.star + page.destination);
    assert.throws(() => nextPage(path, 0));
  }
  assert.equal(endings.size, 4);
  assert.throws(() => nextPage([], "1"));
});
