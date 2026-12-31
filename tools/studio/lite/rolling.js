export function pickStart({runs}, x, y) {
  const distance = ([a,b]) => (x - a) ** 2 + (y - b) ** 2;
  return runs.reduce((best, run, i) =>
    distance(run.frames[0]) < distance(runs[best].frames[0]) ? i : best, 0);
}

// Interpolate the 50 ms display samples, retaining the exact 10 ms contact
// frame so the bell never begins swinging before the ball gets there.
export function sample(run, ms) {
  const {frames, end, peak, event} = run;
  if (ms >= end) return frames.at(-1);
  if (ms === event) return peak;
  const i = Math.floor(ms / 50);
  const before = i * 50, after = Math.min(end, before + 50);
  const fromEvent = event > before && event < ms;
  const toEvent = event < after && event > ms;
  const start = fromEvent ? event : before;
  const fraction = (ms - start) / ((toEvent ? event : after) - start);
  const a = fromEvent ? peak : frames[i];
  const b = toEvent ? peak : frames[i+1];
  return a.map((value, j) => value + (b[j] - value) * fraction);
}

export function loadPuzzle(text, motion) {
  let card;
  try { card = JSON.parse(text); } catch { return null; }
  if (card?.version !== 1 || !Number.isInteger(card.start) || ![0,1].includes(card.goal)) return null;
  if (motion.runs[card.start]?.hit !== card.goal) return null;
  return {version:1, start:card.start, goal:card.goal};
}

export function trackPath({track}) {
  // Same normal offset used by the device renderer, including half the outline.
  // The playable interval begins at x=91. Round off the unused lip by
  // hand; its tighter curvature would fold the normal back on itself.
  return "M-10 149H31Q41 149 45 158 " + track.map(([x,y], i) => {
    if (x < 91) return "";
    const a = track[Math.max(i-1, 0)], b = track[Math.min(i+1, track.length-1)];
    const slope = (b[1]-a[1]) / (b[0]-a[0]);
    const d = 43 / Math.hypot(1,slope);
    return "L" + (x-slope*d) + " " + (y+d);
  }).join(" ");
}
