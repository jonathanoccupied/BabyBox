const choices = ["practice", "known"];

export function course(tsv) {
  return tsv.trim().split(/\r?\n/).map(line => {
    const [term, stage, theme, example] = line.split("\t");
    if (!term || !stage || !theme || !example) throw Error("Incomplete lesson");
    return {term, stage, theme, example};
  });
}

export function matches(row, saved, query, stage, filter) {
  return (!stage || stage === row.stage) &&
    (!filter || saved[row.term] === filter) &&
    [row.term, row.example, row.theme].some(text => text.includes(query.trim()));
}

export function mark(saved, term, value) {
  if (!/^[\p{Script=Han}]{1,12}$/u.test(term) || (value !== "" && !choices.includes(value)))
    throw Error("Invalid practice mark");
  const {[term]: old, ...rest} = saved;
  return value ? {...rest, [term]: value} : rest;
}

export function statuses(rows, text) {
  let values;
  try { values = JSON.parse(text); } catch { return {}; }
  return Object.fromEntries(rows.filter(row => choices.includes(values?.[row.term]))
    .map(row => [row.term, values[row.term]]));
}

export function progress(rows, saved) {
  return Object.fromEntries(choices.map(value =>
    [value, rows.filter(row => saved[row.term] === value).length]));
}

export function mediaKind({type, size}) {
  if (size > 0 && size <= 100 * 1024 ** 2 &&
    /^(image\/(jpeg|png|webp)|video\/(mp4|webm)|audio\/(mpeg|mp4|ogg|wav|x-wav|webm))$/.test(type))
    return type.split("/")[0];
  throw Error("请选择 100 MiB 以内的常用图片、音频或视频文件。");
}
