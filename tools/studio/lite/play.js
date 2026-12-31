import motion from "./trajectories.json";
import { loadPuzzle, pickStart, sample, trackPath } from "./rolling.js";

const lastStart = motion.runs.length - 1;

function chime($) {
  let context, enabled = false;
  const button = $("sound");
  function unavailable() {
    enabled = false;
    button.setAttribute("aria-pressed", "false");
    button.querySelector("span").textContent = "无法发声";
  }
  button.onclick = () => {
    try {
      context ??= new AudioContext();
      enabled = !enabled;
      (enabled ? context.resume() : context.suspend()).catch(unavailable);
      button.setAttribute("aria-pressed", String(enabled));
      button.querySelector("span").textContent = enabled ? "有声" : "静音";
    } catch { unavailable(); }
  };
  let active;
  function stop() { active?.disconnect(); active = null; }
  function ring() {
    if (!enabled) return;
    stop();
    const at = context.currentTime;
    const volume = context.createGain();
    volume.gain.setValueAtTime(0, at);
    volume.gain.linearRampToValueAtTime(0.045, at + 0.008);
    volume.gain.exponentialRampToValueAtTime(0.0001, at + 0.65);
    volume.connect(context.destination);
    active = volume;
    // One short impact, with an inharmonic overtone.
    for (const frequency of [1050, 2687]) {
      const partial = context.createOscillator();
      partial.frequency.value = frequency;
      partial.connect(volume);
      partial.start(at);
      partial.stop(at + 0.7);
    }
  }
  return {ring, stop};
}

function drawScene($) {
  const path = trackPath(motion);
  $("ground").setAttribute("d", path + "L500 253V445H-10V148Z");
  $("track").setAttribute("d", path + "L500 253");
  $("guide").setAttribute("d", "M" + motion.runs.map(r => r.frames[0].join(" ")).join("L"));
  const show = (id, visible) => $(id).setAttribute("visibility", visible ? "visible" : "hidden");
  function point(id, [x,y]) {
    $(id).setAttribute("cx", x);
    $(id).setAttribute("cy", y);
  }
  function place([x,y], angle = 0) {
    $("ball").setAttribute("transform", "translate(" + x + "," + y + ")");
    $("face").setAttribute("transform", "rotate(" + angle + ")");
  }
  function reset(start) {
    point("mark", start);
    place(start);
    show("ding", false);
    show("peak", false);
    $("bell").removeAttribute("transform");
    $("world").classList.remove("woke");
  }
  return {show, point, place, reset};
}

function bindDrag($, drag, drop, cancel) {
  const svg = $("world");
  let id = null;
  function move(event) {
    if (id === null && event.target.closest("#bear")) return false;
    const p = new DOMPoint(event.clientX, event.clientY).matrixTransform(svg.getScreenCTM().inverse());
    if (id === null && (p.x > 280 || p.y < 95)) return false;
    drag(pickStart(motion, p.x, p.y));
    return true;
  }
  svg.onpointerdown = event => {
    if (id !== null || event.button !== 0 || !event.isPrimary || !move(event)) return;
    id = event.pointerId;
    svg.setPointerCapture(id);
  };
  svg.onpointermove = event => { if (id === event.pointerId) move(event); };
  svg.onpointerup = event => {
    if (id !== event.pointerId) return;
    const bounds = svg.getBoundingClientRect();
    if (event.clientX < bounds.left || event.clientX > bounds.right ||
        event.clientY < bounds.top || event.clientY > bounds.bottom) return abort();
    move(event);
    id = null;
    drop();
  };
  function abort() {
    if (id === null) return;
    const pointer = id;
    id = null;
    if (svg.hasPointerCapture(pointer)) svg.releasePointerCapture(pointer);
    cancel();
  }
  svg.onpointercancel = svg.onlostpointercapture = event => { if (id === event.pointerId) abort(); };
  return abort;
}

function puzzle($, profile, replay) {
  const {puzzleKey, guest} = profile;
  let temporary = null;
  const status = text => { $("puzzle-info").textContent = text; };
  function read() {
    try {
      const raw = guest ? temporary : localStorage.getItem(puzzleKey);
      const card = loadPuzzle(raw, motion);
      $("replay").disabled = !card;
      if (card) status("上次的题 · " + (card.goal ? "碰响铃铛" : "保持安静"));
      else if (raw) status("这张题卡与当前版本不匹配，请重新出题。");
      else status("达成目标后，把这次的玩法存下来。");
      return card;
    } catch { status("未开放本地存储，仍能玩，但无法读取题卡。"); }
  }
  $("replay").onclick = () => {
    const card = read();
    if (card) replay(card);
  };
  addEventListener("storage", e => { if (!e.key || e.key === puzzleKey) read(); });
  read();
  return (start, goal) => {
    try {
      const data = JSON.stringify({version:1, start, goal});
      if (guest) temporary = data;
      else localStorage.setItem(puzzleKey, data);
      $("replay").disabled = false;
      status(guest ? "已临时保存。刷新或切换后清空。" : "已保存 · 仅保留最近一题。换人挑战后可重放。");
    } catch { status("未保存，请检查浏览器存储权限和剩余空间。"); }
  };
}

function animate(run, scene, cue, finish) {
  const start = performance.now();
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  let shown = false, frame, last = run.frames[0], angle = 0;
  function draw(now) {
    const ms = still ? run.end : Math.max(0, now - start);
    const p = sample(run, ms);
    angle += Math.sign(p[0]-last[0]) * Math.hypot(p[0]-last[0], p[1]-last[1]) * 180 / (39 * Math.PI);
    last = p;
    scene.place(p, still ? 0 : angle);
    if (!shown && ms >= run.event) {
      shown = true;
      scene.point("peak", run.peak);
      scene.show("peak", true);
      scene.show("ding", Boolean(run.hit));
      cue();
    }
    if (shown && run.hit) {
      const t = ms - run.event;
      const swing = still ? -8 : 20 * Math.sin(t * 0.022) * Math.exp(-t / 510);
      document.getElementById("bell").setAttribute("transform", "rotate(" + swing + " 418 153)");
    }
    if (ms < run.end) frame = requestAnimationFrame(draw);
    else finish();
  }
  frame = requestAnimationFrame(draw);
  return () => cancelAnimationFrame(frame);
}

export function playground($, profile) {
  const scene = drawScene($), sound = chime($);
  const slider = $("height");
  let goal = 1, start = 17, stop, solved = false;
  const say = text => { $("result").textContent = text; };
  function reset(i) {
    stop?.();
    sound.stop();
    start = i;
    solved = false;
    slider.value = lastStart - i;
    scene.reset(motion.runs[i].frames[0]);
    $("save-card").disabled = true;
  }
  function play() {
    reset(start);
    say("小球出发了…");
    const run = motion.runs[start];
    stop = animate(run, scene, () => {
      say(run.hit ? "叮！碰到铃了。" : "好安静，小球回来了。");
      if (run.hit) {
        $("world").classList.add("woke");
        sound.ring();
      }
    }, () => {
      solved = run.hit === goal;
      $("save-card").disabled = !solved;
      say((run.hit ? "叮！碰到铃了。" : "好安静，小球回来了。") +
          (solved ? "换你出题吧！" : "换个起点再试试？"));
    });
  }
  function choose(target, i = 17) {
    abort();
    goal = target;
    $("ring").setAttribute("aria-pressed", String(Boolean(goal)));
    $("quiet").setAttribute("aria-pressed", String(!goal));
    $("world").classList.toggle("night", !goal);
    reset(i);
    say(goal ? "从左坡的哪里出发，才能碰到铃铛？" : "嘘，小熊睡着了。试着让小球不碰铃。");
  }
  const abort = bindDrag($, i => {
    reset(i);
    say("松开手，猜猜会滚到哪里？");
  }, play, () => { reset(start); say("已停下。准备好了再试。"); });
  const save = puzzle($, profile, card => { choose(card.goal, card.start); play(); });
  $("bear").onclick = () => choose(1 - goal);
  $("ring").onclick = () => choose(1);
  $("quiet").onclick = () => choose(0);
  $("go").onclick = () => { abort(); play(); };
  $("low").onclick = () => { abort(); reset(67); play(); };
  $("high").onclick = () => { abort(); reset(0); play(); };
  $("pass").onclick = () => { choose(goal); say("换你啦！" + (goal ? "想办法碰响铃铛。" : "让小熊再睡一会。")); };
  $("save-card").onclick = () => { if (solved) save(start, goal); };
  slider.oninput = () => { abort(); reset(lastStart - Number(slider.value)); say("选好起点，点「松手试试」。"); };
  slider.onkeydown = e => { if (e.key === "Enter") play(); };
  addEventListener("pagehide", () => choose(goal, start));
  choose(1);
  return {leave:() => choose(goal, start)};
}
