import tsv from "../lesson_assets/course.tsv?raw";
import { course, matches, progress } from "./plan.js";
import { connectProfile } from "./profiles.js";
import { startLibrary } from "./media.js";

import { bookmarks } from "./backup.js";
import { relay } from "./story.js";
import { playground } from "./play.js";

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
const pageSize = 24;
let saved = {};
let page = 0;
let changeMark;

function card(row) {
  const item = node("article", "");
  const buttons = node("div", "");
  buttons.className = "choices";
  for (const [value, label] of [["practice","想练习"], ["known","已认识"]]) {
    const button = node("button", label);
    const active = saved[row.term] === value;
    button.setAttribute("aria-pressed", String(active));
    button.disabled = !changeMark;
    button.onclick = () => changeMark(row.term, active ? "" : value);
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
const profile = connectProfile($);
const game = playground($, profile);
relay($);
let loaded = false;
function select() {
  const requested = location.hash.slice(1);
  const current = ["read","story"].includes(requested) || (requested === "library" && !profile.guest) ? requested : "play";
  for (const [tab, panel] of [["play","game"], ["story","storytime"], ["read","study"], ["library","media"]]) {
    $(panel).hidden = current !== tab;
    $(tab).setAttribute("aria-pressed", String(current === tab));
  }
  if (current !== "play") game.leave();
  if (current !== "library") {
    for (const player of $("items").querySelectorAll("video,audio")) player.pause();
  } else if (!loaded) {
    loaded = true;
    startLibrary($, node, warn).catch(() => {
      loaded = false;
      warn("无法打开素材库，请允许此网站使用浏览器储存空间，再重新打开素材库。");
    });
  }
}
for (const tab of ["read","play","story","library"]) {
  $(tab).onclick = () => {
    history.pushState(null, "", "#" + tab);
    select();
  };
}
addEventListener("hashchange", select);
select();
bookmarks($, rows, profile, marks => { saved = marks; render(); })
  .then(change => { changeMark = change; render(); })
  .catch(() => {
    $("mark-info").textContent = "无法打开浏览器存储。可以浏览和打印，开放网站存储后刷新以查看和保存标记。";
    render();
  });
