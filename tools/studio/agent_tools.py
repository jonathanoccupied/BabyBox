"""DeepSeek tool schemas and local authorization for the small set of physical actions."""
from dataclasses import dataclass
import json
import random
import re

from agent_memory import Preferences, SLOTS, sensitive
from dialogue import compact, function
from catalog import normalized

KINDS = {"video":2, "music":3, "voice":4, "image":23}
MENUS = {"home":10, "video":22, "music":24, "voice":25, "image":26}
CONTROLS = {"record":5, "pause":6, "resume":7, "next":8, "previous":9, "home":10, "repeat":11}
SCREEN_NAMES = ("首页", "视频", "音乐", "留言", "录音", "对话", "通知", "列表")
# A greeting is not part of the requested title or a child's preference.
ADDRESS_PREFIX = re.compile(r"^\s*(?:你好[\s，,、]*小特|小特(?:[\s，,、]*小特)?)[\s，,、]*")
INTENT = {5:r"(?:你好小特|小特|我想要|我想|我要|请|帮我|给我|现在|开始|想|给(?:妈妈|爸爸|奶奶|爷爷))*(?:录音|录制?一?[段个句]?(?:话|音|语音|留言|声音)|留言|留个言|留一?[句段]话)(?:吧|呀|啦)?",
          6:r"暂停|停一停|停一下|停下|停止|先停|别播了|停播|别放了|^停$",
          7:r"继续|接着|接下去|恢复|再播放",
          8:r"(?:下|换)(?:一)?[个部首张集条段]|换换|跳过|换歌|^下一个$", 9:r"(?:上|前)(?:一)?[个部首张集条段]",
          10:r"回家|回到?主?[屏页]|回到?首[页屏]|退出|返回|主菜单|再见|拜拜|回去|结束对话",
          11:r"重播|重放|重新|重看|重听|再(?:来|听|看|放|播)一?[遍次]|从头"}
CANCEL = re.compile(r"不要|不想|不用|不准|不能|不许|取消|禁止|别再|别(?:帮|给|开|播|录|放|调)|别.*(?:录|留言|开始)|不播放|不录")
QUESTION = re.compile(r"为什么|为啥|怎样|是什么|是啥|多少|哪一|几个|几条|几首|怎么|如何|谁是|会不会|能不能|可不可以|能否|有没有|有哪些|什么歌|[吗么?？]")
SELECT = re.compile(r"^(?:我要|想|我想|就|选|请|给我|来|看|播|放|听|是)*(?:第?[一二三四五六七八九十两\d]+|最后|随便|任意)(?:一)?(?:个|部|段|首|张|条|集)?(?:吧|呀|啦)?$")
MEDIA_INTENT = {"video":r"看|视频|动画|电视|电影", "music":r"听|歌|音乐", "voice":r"听|语音|声音|录音|留言",
                "image":r"看|相册|图片|照片|相片|图画"}


NUMBER = r"[0-9零〇一二两三四五六七八九十百千]+"
LOWER = re.compile(r"小声|调小|调低|小一?点|轻一?点|太大|太响|太吵|小些|降低|减小")
RAISE = re.compile(r"大声|调大|调高|大一?点|响一?点|太小|太轻|听不清|大些|提高|增大")
TARGET = re.compile(r"(?:调到|调成|改到|改成|设置为|设为|设成|音量到?|音量调至|音量调到)(?:百分之)?("+NUMBER+r")")
ORDINAL = re.compile(r"第("+NUMBER+r")|("+NUMBER+r")(?:号录音|号留言)")


def number(text):
    if text.isdecimal():
        return int(text)
    chars = text.replace("两","二").replace("〇","零")
    if chars == "十":
        return 10
    if not re.fullmatch("[一二三四五六七八九]?十[一二三四五六七八九]?|[零一二三四五六七八九]", chars):
        return None
    tens, sep, units = chars.partition("十")
    digit = "零一二三四五六七八九".index
    return (digit(tens or "一") * 10 + digit(units or "零")) if sep else digit(tens)


def record_requested(text):
    words = compact(text)
    return not QUESTION.search(text) and re.fullmatch(INTENT[5], words) is not None


def volume_allowed(words, current, value):
    if not re.search("音量|声音|大声|小声|听不清|太响|太吵|响一?点|轻一?点|调高|调低|调大|调小",words):
        return False
    if re.search("喜欢|唱歌|音量键|故事|不调|别变|不变|不用改", words):
        return False
    target = TARGET.search(words)
    if target:
        return number(target[1]) == value
    if LOWER.search(words):
        return value <= current
    if RAISE.search(words):
        return value >= current
    return bool(re.search(r"(?:调|改|设置|设).{0,5}音量|音量.{0,4}(?:调|改|设置|最大|最小)", words))


def enum(values):
    return {"type":"string", "enum":list(values)}


def integer(maximum):
    return {"type":"integer", "minimum":1, "maximum":maximum}


SLOT = {"slot":enum(SLOTS), "value":{"type":"string","maxLength":16}}
ALL_SLOTS = {"slot":enum((*SLOTS,"all"))}
TOOLS = [
    function("open_menu","打开首页、视频、音乐、语音留言或图片菜单，不播放。",{"menu":enum(MENUS)}),
    function("device_control","录音需明确要求立即录制。也可暂停、继续、换上下条、回家、重播。",{"operation":enum(CONTROLS)}),
    function("device_status","获取设备当前界面、音量、联网状态、开机秒数、留言数量及当前播放编号。",{}),
    function("set_volume","设置绝对音量1到85。相对调整先查设备状态。",{"value":integer(85)}),
    function("list_media","列出一种可播媒体的前几项，不能播放。",{"kind":enum(KINDS)}),
    function("play_video","直接点播视频，query 填孩子说的片名或主题，没指定填“视频”。多个匹配自动随机播其中一个。",{
        "query":{"type":"string","maxLength":42}}),
    function("search_media","按名称或主题搜索。明确要求看视频时会直接选片播放。语音指家庭录音。",{
        "kind":enum(KINDS), "query":{"type":"string","maxLength":42}}),
    function("play_media","按搜索结果的编号和类型播放一个明确选中的条目，不猜测编号。",{
        "kind":enum(KINDS),"id":integer(0x5fffffff)}),
    function("play_recording","按编号播放本机留言，须先确认用户想听哪一条。",{"number":integer(65535)}),
    function("search_memory","回忆之前确认保存的喜好。只查询相关类别。",ALL_SLOTS),
    function("create_memory","仅本轮明确要求记住普通喜好时创建。value 是原话中的喜好本身。",SLOT),
    function("update_memory","按本轮明确要求修改已有喜好，value 取自孩子本轮原话。",SLOT),
    function("delete_memory","仅在本轮明确要求忘记指定偏好时执行。",ALL_SLOTS),
]
SCHEMAS = {t["function"]["name"]:t["function"]["parameters"]["properties"] for t in TOOLS}
EFFECTS = {"play_video","device_control","open_menu","set_volume","play_media","play_recording",
           "create_memory","update_memory","delete_memory"}


def validate_args(name, raw):
    args = json.loads(raw)
    schema = SCHEMAS.get(name)
    if schema is None or type(args) is not dict or args.keys() != schema.keys():
        raise ValueError
    for key, rule in schema.items():
        value = args[key]
        if rule["type"] == "integer":
            if type(value) is not int or not rule["minimum"] <= value <= rule["maximum"]:
                raise ValueError
        elif not isinstance(value,str) or not value.strip() or len(value) > rule.get("maxLength",48):
            raise ValueError
        elif "enum" in rule and value not in rule["enum"]:
            raise ValueError
    return args


@dataclass(frozen=True)
class Action:
    action: int
    clip: int = 0

    def reply(self):
        return {"action":self.action, "clip":self.clip, "answer":""}


# A model search is also a playback request only for an explicit video command.
# Query/list questions and other media types must never start the player.
WATCH = re.compile(r"^(?:你好小特|小特|请|帮我|给我|麻烦|我|想|要|再|还|现在|一起|随便|随机)*(?:播放|放|播|看看|看|来一段|来一个|来个)")
BROWSE_ONLY = re.compile(r"菜单|列表|清单|目录|什么|哪些|有几|哪部|哪个|搜[索一]|推荐|介绍|如果|假如|要是|不看|不放|不播|照片|图片|音乐|歌曲|留言|录音|语音")
VIDEO_NUMBER = re.compile(r"第("+NUMBER+r")(?:个|段|部|条|集)")
VIDEO_FILLER = re.compile(r"随便|随机|任意|给我|一下|视频|短片|电影|[一挑选看播放来个段部条吧呀啊啦呢的]")


def video_topic(words):
    match = WATCH.match(words)
    if not match or BROWSE_ONLY.search(words) or CANCEL.search(words) or QUESTION.search(words):
        return None
    rest = words[match.end():]
    order = VIDEO_NUMBER.search(rest)
    if order:
        rest = rest[:order.start()]+rest[order.end():]
    if not rest and not order:
        return None
    term = re.sub(r"^(?:一下|一?[个段部条]|有关|关于|随机|随便|任意)+","",rest)
    term = re.sub(r"(?:视频|一下|一遍|吧|呀|啊|啦|呢|的)+$","",term)
    topic = normalized(term) if VIDEO_FILLER.sub("",rest) else ""
    return topic, (number(order[1]) or 0) if order else None


def video_matches(visible, term):
    matches = []
    exact = []
    for item in visible.values():
        if sensitive(item["name"]):
            continue
        title = normalized(item["name"])
        if term and title == term:
            exact.append(item["id"])
        elif (not term or term in title or term in normalized(item.get("tags","")) or
              (not re.search(r"\d",term) and term in re.sub(r"\d+","",title))):
            matches.append(item["id"])
    return exact or matches


class ToolSet:
    def __init__(self, catalog, owner, request, offered):
        self.library = catalog
        self.prefs = Preferences(catalog.root,owner)
        self.request = request
        self.text = ADDRESS_PREFIX.sub("", request["text"])
        self.words = compact(self.text)
        self.offered = offered

    def invoke(self, name, raw, single=True):
        try:
            args = validate_args(name, raw)
        except (ValueError, TypeError, RecursionError):
            return {"error":"工具名称或参数无效"}
        if name in EFFECTS and not single:
            return {"error":"请先确认孩子想做哪一件事，再单独调用一个操作"}
        if name.endswith("_memory"):
            return self.prefs.invoke(name, self.text, **args)
        if name == "device_status":
            state = {k:self.request[k] for k in ("volume","recordings","online","uptime","current")}
            return {**state, "screen":SCREEN_NAMES[self.request["screen"]]}
        if name == "play_video" or (name == "search_media" and args["kind"] == "video" and single):
            intent = video_topic(self.words)
            if intent and not sensitive(args["query"]) and not QUESTION.search(self.text):
                selected = self.video(*intent)
                if selected:
                    return selected
                if name == "play_video":
                    return {"error":"没有匹配的可播视频，请告知没有找到。不要改播其他内容。"}
        if name in ("search_media","list_media"):
            return self.search(**args)
        if not (CANCEL.search(self.words) or QUESTION.search(self.text)):
            decision = self.effect(name,args)
            if decision:
                return decision
        return {"error":"未明确要求该动作、选择不清楚或目标不可用。请自然地追问，不要假装成功。"}

    def effect(self, name, args):
        words = self.words
        if name == "device_control":
            code = CONTROLS[args["operation"]]
            allowed = record_requested(self.text) if code == 5 else re.search(INTENT[code],words)
            return Action(code) if allowed else None
        if name == "open_menu":
            menu = args["menu"]
            if menu == "home":
                return Action(10) if re.search(INTENT[10],words) else None
            if re.search(MEDIA_INTENT[menu],words) and re.search("打开|进|看|听|菜单|列表|去|切换|相册",words):
                return Action(MENUS[menu])
        if name == "set_volume":
            value = args["value"]
            if volume_allowed(words, self.request["volume"], value):
                return Action(27, value)
        if name == "play_recording":
            ordinal = ORDINAL.search(words)
            if ordinal and number(ordinal[1] or ordinal[2]) != args["number"]:
                return None
            if args["number"] <= self.request["recordings"] and re.search(r"听|回放|播放|放一",words) and re.search(r"录音|语音|留言|录的",words):
                return Action(4,0x80000000+args["number"])
        if name == "play_media":
            return self.play(args["kind"],args["id"])

    def visible(self, kind):
        rows = self.library.sync_snapshot(fast=True,images=True)
        return {r["id"]:r for r in rows if r["kind"] == KINDS[kind]}

    def requested_video(self):
        intent = video_topic(self.words)
        if not intent or QUESTION.search(self.text):
            return False
        term, order = intent
        return order is None and bool(video_matches(self.visible("video"),term))

    def video(self, term, order):
        # The complete published device snapshot is authoritative. Never draw
        # from the five-item conversational preview or from stale model IDs.
        visible = self.visible("video")
        if order is not None and not term and self.offered:
            offered = list(self.offered)
            if not 1 <= order <= len(offered):
                return None
            ident = offered[order-1]
            item = visible.get(ident)
            if not item or ("video",item["asset"]) != self.offered[ident][:2]:
                return None
            return Action(KINDS["video"],ident)
        choices = video_matches(visible,term)
        if order is not None:
            if not 1 <= order <= len(choices):
                return None
            return Action(KINDS["video"],choices[order-1])
        if not choices:
            return None
        return Action(KINDS["video"],choices[0] if len(choices)==1 else random.choice(choices))

    def search(self, kind, query=""):
        if sensitive(query):
            return {"error":"不处理个人信息"}
        visible = self.visible(kind)
        found = self.library.search(query, limit=12, kind=kind) if query else visible.values()
        options = []
        for row in found:
            item = visible.get(row["id"])
            if not item or sensitive(item["name"]):
                continue
            options.append({"id":item["id"], "name":item["name"][:36]})
            if len(options) >= 5:
                break
        self.offered = {r["id"]:(kind,visible[r["id"]]["asset"],r["name"]) for r in options}
        return {"kind":kind, "items":options, "total_enabled":len(visible)}

    def play(self, kind, ident):
        item = self.visible(kind).get(ident)
        if item is None:
            return None
        words = self.words
        prior = self.offered.get(ident)
        chosen = prior and prior[:2] == (kind,item["asset"])
        named = compact(item["name"]) and compact(item["name"]) in words
        request = re.search("播放|放一|来一|想看|要看|给我看|给我听|想听|要听|看看|听听|^听|^看|^放", words)
        selected = chosen and (SELECT.fullmatch(words) or named)
        if (request and (named or chosen)) or selected:
            return Action(KINDS[kind],ident)
        return None
