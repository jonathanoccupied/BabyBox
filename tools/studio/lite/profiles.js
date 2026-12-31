const selectedKey = "babybox.activeProfile.v1";
const labels = {family:"家庭", sprout:"新芽", star:"星星", guest:"访客"};

export function profileFor(value) {
  const id = value == null ? "family" : Object.hasOwn(labels, value) ? value : "guest";
  const suffix = id === "family" ? "" : "." + id;
  return {
    id, name: labels[id], guest: id === "guest",
    puzzleKey: id === "guest" ? null : "babybox.puzzle.v1" + suffix,
    marksDB: id === "guest" ? null : "babybox.reading.v2" + suffix,
  };
}

export function connectProfile($) {
  const picker = $("profile");
  let profile;
  try { profile = profileFor(sessionStorage.getItem(selectedKey)); }
  catch {
    profile = profileFor("guest");
    picker.disabled = true;
  }
  picker.value = profile.id;
  $("library").disabled = profile.guest;
  $("scope").textContent = profile.guest
    ? "访客仅临时试玩。刷新或切换后清空，不可打开素材库。"
    : "题卡和标记按档案保存，素材库共用。任何人都可以切换档案。";
  picker.onchange = () => {
    const next = profileFor(picker.value);
    if (next.id === profile.id) return;
    try {
      sessionStorage.setItem(selectedKey, next.id);
    } catch {
      picker.value = profile.id;
      $("scope").textContent = "切换失败。请检查浏览器储存权限，仍在使用「" + profile.name + "」。";
      return;
    }
    // A new document disposes the previous undo buffer, media URLs, open
    // file pickers and game state. An old callback cannot write as a new user.
    document.querySelector("main").inert = true;
    if (next.guest && location.hash === "#library") history.replaceState(null, "", "#play");
    location.reload();
  };
  addEventListener("pageshow", e => {
    if (e.persisted) location.reload();
    else picker.value = profile.id;
  });
  return profile;
}
