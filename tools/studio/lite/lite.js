import tsv from "../lesson_assets/course.tsv?raw";
import { course, matches, mark, statuses, progress } from "./plan.js";
import { startLibrary } from "./media.js";

const $ = id => document.getElementById(id);
function node(tag, text) {
  const el = document.createElement(tag);
  el.textContent = text;
  return el;
}
function warn(text) {
  $("warning").textContent = text;
  $("warning").hidden = !text;
}
const rows = course(tsv);
const key = "babybox.reading.v1";
const pageSize = 24;
let saved = {};
let page = 0;
try { saved = statuses(rows, localStorage.getItem(key)); }
catch { warn("浏览器未开放本地存储，学习标记只能临时使用。"); }

function card(row) {
  const item = node("article", "");
  const buttons = node("div", "");
  buttons.className = "choices";
  for (const [value, label] of [["practice","想练习"], ["known","已认识"]]) {
    const button = node("button", label);
    const active = saved[row.term] === value;
    button.setAttribute("aria-pressed", String(active));
    button.onclick = () => {
      saved = mark(saved, row.term, active ? "" : value);
      try { localStorage.setItem(key, JSON.stringify(saved)); }
      catch { warn("无法保存练习标记，请检查浏览器存储权限和剩余空间。"); }
      render();
    };
    buttons.append(button);
  }
  item.append(node("small", row.theme), node("strong", row.term), node("span", row.example), buttons);
  return item;
}

function render() {
  const view = rows.filter(row => matches(row, saved, $("query").value, $("stage").value, $("filter").value));
  const pages = Math.ceil(view.length / pageSize);
  const counts = progress(rows, saved);
  page = Math.max(0, Math.min(page, pages - 1));
  $("counts").textContent = [`找到 ${view.length} 张`, `想练习 ${counts.practice}`, `已认识 ${counts.known}`].join(" · ");
  const current = view.slice(page * pageSize, (page + 1) * pageSize);
  $("cards").replaceChildren(...current.map(card));
  if (!current.length) $("cards").append(node("p", "没有符合条件的卡片，换个关键词或筛选条件试试。"));
  $("prev").disabled = page === 0;
  $("next").disabled = page + 1 >= pages;
  $("pager").hidden = pages <= 1;
  $("page").textContent = `${page + 1} / ${pages}`;
  $("print").disabled = !view.length;
}

for (const stage of new Set(rows.map(r => r.stage))) $("stage").add(new Option(stage, stage));
for (const id of ["stage","filter","query"]) $(id).oninput = () => { page = 0; render(); };
for (const id of ["prev","next"]) $(id).onclick = () => {
  page += id === "prev" ? -1 : 1;
  render();
  $("query").scrollIntoView();
};
$("print").onclick = () => window.print();
let loaded = false;
function select(media) {
  $("media").hidden = !media;
  $("study").hidden = media;
  $("library").setAttribute("aria-pressed", String(media));
  $("read").setAttribute("aria-pressed", String(!media));
  if (media && !loaded) {
    loaded = true;
    startLibrary($, node, warn).catch(() => {
      loaded = false;
      warn("无法打开素材库，请允许此网站使用浏览器储存空间，再重新打开素材库。");
    });
  }
}
$("library").onclick = () => select(true);
$("read").onclick = () => select(false);
render();
