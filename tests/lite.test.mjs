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
