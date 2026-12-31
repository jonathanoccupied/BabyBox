import { backupLimit, changes, Conflict, decodeBackup, encodeBackup,
         openMarks, revisionPlan, transact, visibleMarks } from "./records.js";

export async function bookmarks($, rows, profile, render) {
  const db = profile.guest ? null : await openMarks(rows, profile);
  let records = db ? (await transact(db)).records : {};
  let undo = [], pending = [], busy = false;
  const info = text => { $("mark-info").textContent = text; };
  const refresh = () => {
    $("undo").disabled = busy || undo.length === 0;
    $("merge").disabled = busy || pending.length === 0;
    $("mark-actions").disabled = busy;
    $("cards").inert = busy;
    if (!profile.guest) $("profile").disabled = busy;
  };

  function cancel() {
    pending = [];
    $("preview").hidden = true;
    refresh();
  }

  async function write(edits, reversing = false) {
    if (busy || !edits.length) return;
    busy = true;
    cancel();
    try {
      const committed = db ? await transact(db, edits) : revisionPlan(records, edits);
      records = committed.records;
      undo = reversing ? [] : committed.undo;
      const prefix = profile.guest ? "已临时标记 " : "已保存 ";
      info(reversing ? "已撤销上次改动。" : prefix + edits.length + " 张卡片。");
    } catch (e) {
      if (e instanceof Conflict) {
        records = e.records;
        if (reversing) undo = [];
        info(e.message);
      } else info("未能保存，原有标记未变。请检查浏览器存储权限或空间，再重试。");
    } finally {
      busy = false;
      render(visibleMarks(records));
      refresh();
    }
  }

  $("export").onclick = async () => {
    if (busy) return;
    busy = true;
    cancel();
    try {
      if (db) ({records} = await transact(db));
      render(visibleMarks(records));
      const file = new Blob([encodeBackup(visibleMarks(records))], {type:"application/json"});
      const link = document.createElement("a");
      link.href = URL.createObjectURL(file);
      link.download = "BabyBox-" + profile.name + "-识字标记.json";
      link.click();
      setTimeout(() => URL.revokeObjectURL(link.href), 30000);
      info("备份只包含识字标记，不含素材或题卡。");
    } catch { info("备份失败，请检查浏览器存储和下载权限。"); }
    finally { busy = false; refresh(); }
  };

  $("backup").onchange = async event => {
    const file = event.target.files[0];
    event.target.value = "";
    if (busy || !file) return;
    busy = true;
    cancel();
    try {
      if (file.size > backupLimit) throw Error("文件超过 256 KiB。");
      const data = decodeBackup(rows, await file.text());
      pending = changes(records, data);
      if (!pending.length) return info("没有需要合并的标记。");
      const replaced = pending.filter(r => records[r.term]?.value).length;
      const preview = pending.slice(0, 5).map(r => r.term).join("、");
      $("preview-summary").textContent =
        "「" + profile.name + "」将改动 " + pending.length + " 项（" + preview + (pending.length > 5 ? "…" : "") +
        "），其中覆盖 " + replaced + " 项。其余标记保留。";
      info("");
      $("preview").hidden = false;
    } catch { info("未导入。请使用工作台导出的识字标记文件（JSON，最多 256 KiB）。"); }
    finally { busy = false; refresh(); }
  };
  $("import").onclick = () => $("backup").click();
  $("merge").onclick = () => write(pending);
  $("cancel-merge").onclick = cancel;
  $("undo").onclick = () => write(undo, true);
  refresh();
  render(visibleMarks(records));
  return (term, value) => write(changes(records, {[term]:value}));
}
