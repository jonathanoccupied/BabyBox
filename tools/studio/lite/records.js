import { statuses } from "./plan.js";

const schema = "babybox.reading.v2";
export const backupLimit = 256 * 1024;
export const encodeBackup = marks => JSON.stringify({schema, marks}, null, 2);

export function decodeBackup(rows, text) {
  const fail = () => { throw Error("请选择本工作台导出的识字标记 JSON 文件。"); };
  if (text.length > backupLimit) fail();
  let data;
  try { data = JSON.parse(text); } catch { fail(); }
  if (data?.schema !== schema || !data.marks || typeof data.marks !== "object" ||
      Array.isArray(data.marks) || Object.keys(data).length !== 2) fail();
  const clean = statuses(rows, JSON.stringify(data.marks));
  if (Object.keys(clean).length !== Object.keys(data.marks).length) fail();
  return clean;
}

export const visibleMarks = records => Object.fromEntries(
  Object.values(records).filter(r => r.value).map(r => [r.term, r.value]));

export function changes(records, marks) {
  return Object.entries(marks)
    .filter(([term, value]) => value !== (records[term]?.value ?? ""))
    .map(([term, value]) => ({term, value, revision: records[term]?.revision ?? 0}));
}

export class Conflict extends Error {
  constructor(term, records) {
    super("「" + term + "」在别处已改。已显示最新标记，这次没有写入，请核对后再操作。");
    this.records = records;
  }
}

// Deleted entries retain their revision so stale tabs cannot revive them.
export function revisionPlan(records, edits) {
  const updates = edits.map(({term, value, revision}) => {
    if ((records[term]?.revision ?? 0) !== revision) throw new Conflict(term, records);
    return {term, value, revision: revision + 1};
  });
  const undo = updates.map(r => ({...r, value: records[r.term]?.value ?? ""}));
  const delta = Object.fromEntries(updates.map(r => [r.term, r]));
  return {records: {...records, ...delta}, updates, undo};
}

export function openMarks(rows, profile) {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(profile.marksDB, 1);
    request.onupgradeneeded = () => {
      try {
        const store = request.result.createObjectStore("marks", {keyPath:"term"});
        if (profile.id !== "family") return;
        const legacy = statuses(rows, localStorage.getItem("babybox.reading.v1"));
        for (const [term,value] of Object.entries(legacy)) store.add({term, value, revision:1});
      } catch {
        request.transaction.abort();
      }
    };
    request.onerror = () => reject(request.error);
    request.onsuccess = () => {
      const db = request.result;
      db.onversionchange = () => db.close();
      resolve(db);
    };
  });
}

// Read/check/write under one IndexedDB transaction, including multi-card imports.
export function transact(db, edits = []) {
  return new Promise((resolve, reject) => {
    const tx = db.transaction("marks", edits.length ? "readwrite" : "readonly");
    const store = tx.objectStore("marks");
    const query = store.getAll();
    let plan, error;
    query.onsuccess = () => {
      try {
        const current = Object.fromEntries(query.result.map(r => [r.term,r]));
        plan = revisionPlan(current, edits);
        for (const update of plan.updates) store.put(update);
      } catch (cause) {
        error = cause;
        tx.abort();
      }
    };
    tx.oncomplete = () => resolve(plan);
    tx.onabort = () => reject(error ?? tx.error);
  });
}
