import { mediaKind } from "./plan.js";

function connect() {
  return new Promise((resolve, reject) => {
    const req = indexedDB.open("babybox.library", 1);
    req.onupgradeneeded = () => req.result.createObjectStore("files", {keyPath:"id"});
    req.onerror = () => reject(req.error);
    req.onsuccess = () => resolve(req.result);
  });
}

function files(db, mode, action) {
  return new Promise((resolve, reject) => {
    const tx = db.transaction("files", mode);
    const req = action(tx.objectStore("files"));
    tx.oncomplete = () => resolve(req.result);
    tx.onabort = () => reject(tx.error);
  });
}

export async function startLibrary($, node, warn) {
  const db = await connect();
  const unavailable = "素材操作失败，请检查浏览器权限和剩余空间。";
  let entries = [];
  let urls = [];
  function tile(item) {
    const box = node("article", "");
    const kind = mediaKind(item.file);
    const player = node(kind === "image" ? "img" : kind, "");
    const url = URL.createObjectURL(item.file);
    urls.push(url);
    if (player.tagName === "IMG") player.alt = item.title;
    else { player.controls = true; player.preload = "metadata"; }
    player.onerror = () => player.replaceWith(node("small", "浏览器无法预览此格式"));
    player.src = url;
    const rename = node("button", "改名");
    const remove = node("button", "移除");
    const actions = node("div", "");
    actions.className = "choices";
    rename.onclick = () => {
      const title = prompt("给素材取个名字", item.title)?.trim();
      if (title) change(store => store.put({...item, title:title.slice(0,80)}));
    };
    remove.onclick = () => {
      if (confirm("从这个浏览器移除素材？原文件会保留。")) change(store => store.delete(item.id));
    };
    actions.append(rename, remove);
    box.append(player, node("b", item.title), actions);
    return box;
  }
  function draw() {
    for (const url of urls) URL.revokeObjectURL(url);
    urls = [];
    const query = $("find").value.trim().toLowerCase();
    const found = entries.filter(item => item.title.toLowerCase().includes(query));
    $("feedback").textContent = !entries.length ? "还没有素材，可以先试试一张画。" : `找到 ${found.length} 份素材`;
    $("items").replaceChildren(...found.map(tile));
  }
  async function refresh() {
    entries = await files(db, "readonly", store => store.getAll());
    draw();
  }
  async function change(action) {
    try { await files(db, "readwrite", action); await refresh(); }
    catch { warn(unavailable); }
  }
  $("find").oninput = draw;
  $("add").onclick = () => $("pick").click();
  $("pick").onchange = async () => {
    const selection = Array.from($("pick").files);
    $("pick").value = "";
    $("add").disabled = true;
    warn("");
    try {
      for (const file of selection) mediaKind(file);
      if (selection.length) await change(store => {
        const items = selection.map(file => ({id:crypto.randomUUID(), title:file.name.slice(0,80), file}));
        return items.map(item => store.add(item)).at(-1);
      });
    } catch (e) { warn(e.message); }
    finally { $("add").disabled = false; }
  };
  await refresh();
  $("add").disabled = false;
}
