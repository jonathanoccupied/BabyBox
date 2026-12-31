// Branches live only in this document. No recording, timer or stored answers.
const helpers = [
  [
    ["🍃", "举起叶帆", "小船竖起一片大叶子。呼，风把它送到了岸边！", "sail"],
    ["🐟", "请鱼帮忙", "红鱼钻出浪花，轻轻一顶，纸船靠岸了。", "fish"]
  ],
  [
    ["🔔", "摇响铃铛", "叮当，叮当！岸边传来回声，小船循着声音穿过了雾。", "bell"],
    ["✨", "跟着萤火虫", "一点、两点，萤火虫排成一行，领着纸船钻出了雾。", "fireflies"]
  ]
];

function validate(path) {
  if (!Array.isArray(path) || path.length > 4 || path.some(n => n !== 0 && n !== 1))
    throw Error("Invalid story turn");
}

export function nextPage(path, choice) {
  const next = [...path, choice];
  validate(next);
  return next;
}

export function storyPage(path) {
  validate(path);
  const [duck, fog, help, sky] = path;
  const helper = helpers[fog]?.[help];
  const destination = duck ? "nest" : "tower";
  const name = duck ? "小鸭的窝" : "灯塔";
  const story = [
    {turn:"小朋友选一选", text:"扑通！一颗星星掉进纸船里。河岸一片漆黑，星星想去送一点光。",
      ask:"哪儿最需要光？指给家人看，猜猜那里发生了什么。",
      choices:[["🏠","去灯塔"],["🦆","去小鸭的窝"]]},
    {turn:"交给家人接一句", text:duck ? "“嘎嘎，我找不到自己的窝啦！”小鸭急得直转圈。纸船赶紧出发。"
      : "灯塔眨了眨眼，灯灭了。晚归的小船找不到码头。星星说：“我去帮忙！”",
      ask:"轮到你添一点麻烦。选好后，把“船刚出发，忽然……”讲给孩子听。",
      choices:[["🌬️","刮起大风"],["🌫️","飘来浓雾"]]},
    {turn:"小朋友想办法", text:fog ? "白雾像一床大被子，盖住了河岸。星星看不见" + name + "了。"
      : "风把水面吹出一排浪花。小纸船原地打转，怎么也到不了" + name + "。",
      ask:fog ? "看不清路，还能听什么、找什么？选一个办法，先猜它会怎样帮忙。"
        : "想借风的力，还是找个朋友？试着用手比划一下，再选一个办法。",
      choices:helpers[fog]},
    {turn:"一起决定结局", text:helper?.[2],
      ask:"星星会住在哪儿？一个人指一指，另一个人猜猜，水面会有什么变化？",
      choices:[["🏮",duck ? "留在小窝" : "点亮灯塔"],["🌙","飞回夜空"]]},
    {turn:"故事讲完啦", text:sky
      ? duck ? "星星跳回月亮身旁。河里也亮起一颗星，小鸭跟着倒影游回了窝。"
        : "星星飞回夜空，在水上铺了一条金色的小路。晚归的船沿着光，找到了灯塔。"
      : duck ? "星星在芦苇间亮了起来。小鸭找到了窝，把半边小被子盖到星星身上。"
        : "灯塔戴上了星星做的金帽子。晚归的小船看见一束光，嘟嘟，靠岸啦！",
      ask:"说一说，纸船是怎么到岸的？如果把星星放在另一个地方，你会怎么讲结尾？",
      choices:[]}
  ];
  return {...story[path.length], destination:path.length ? destination : "both",
    sky:path.length === 2 ? (fog ? "fog" : "wind") : "clear",
    helper:helper?.[3] ?? "", star:path.length < 4 ? "boat" : sky ? "sky" : destination};
}

export function relay($) {
  let path = [];
  const change = next => {
    path = next;
    const page = storyPage(path);
    const stage = path.length;
    $("chapter").textContent = (stage+1) + " / 5";
    $("reader").textContent = page.turn;
    $("tale").textContent = page.text;
    $("continue-tale").textContent = page.ask;
    const picture = $("river");
    picture.dataset.destination = page.destination;
    picture.dataset.weather = page.sky;
    picture.dataset.helper = page.helper;
    picture.dataset.light = page.star;
    const location = {boat:"0 0",nest:"434 195",tower:"446 117",sky:"174 91"};
    const x = [121, 171, 208, 300, 300][stage];
    $("paper-boat").setAttribute("transform", "translate(" + x + " 269)");
    const star = $("star-location");
    star.dataset.place = page.star;
    const point = page.star === "boat" ? (x-15) + " 213" : location[page.star];
    star.setAttribute("transform", "translate(" + point + ")");
    picture.setAttribute("aria-label", page.text);
    $("previous-scene").disabled = !stage;
    $("restart-story").disabled = !stage;
    $("options").replaceChildren(...page.choices.map(([icon, name], i) => {
      const button = document.createElement("button");
      const symbol = document.createElement("span");
      symbol.textContent = icon;
      symbol.setAttribute("aria-hidden","true");
      button.append(symbol, name);
      button.onclick = () => change(nextPage(path, i));
      return button;
    }));
    $("another-ending").hidden = stage !== 4;
  };
  $("previous-scene").onclick = () => change(path.slice(0,-1));
  $("restart-story").onclick = () => change([]);
  $("another-ending").onclick = () => change([...path.slice(0,3),1-path[3]]);
  change([]);
}
