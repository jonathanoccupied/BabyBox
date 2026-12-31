"""One paired toy. Only the local resolver can select files and action IDs."""
import json
import os
from pathlib import Path
import re
from threading import Lock, Timer
from time import monotonic
import unicodedata

import requests
from urllib3.util import Timeout

from catalog import TAIL
from intent import CLARIFY, FAMILY, MAX_HITS, MISSING, TIMEOUT, VIDEO, label, usable, video_words
from replies import REPLY_MIN, ReplyUnavailable

ENDPOINT = "https://ark.cn-beijing.volces.com/api/v3/chat/completions"
MODEL = "doubao-seed-2-0-mini-260428"
MEMORY_SECONDS, MAX_TURNS = 90, 3
MAX_MODEL_SECONDS = 2.8
SPOKEN_CHARS = 48
NO_ACTION = (TIMEOUT, 0)
MEDIA = {"video": VIDEO, "music": 3, "voice": 4}
CONTROLS = {"video": VIDEO, "music": 3, "messages": 4, "record": 5, "pause": 6,
            "resume": 7, "next": 8, "previous": 9, "home": 10, "repeat": 11}
PERSONA = """你是小特，陪三岁小朋友说普通话。每轮按孩子这次的话决定，历史只用于理解指代。
每轮只回答孩子这次说的话。先说答案，只用一两句，最多35个汉字。只在孩子明确要求讲故事时讲短小的原创故事。
幼儿刚学说话，用简单的词，只讲最基本的原理，不用术语，不编造数字或类比，不把特例说成全部。
只说适合朗读的纯中文，不用表情符号。不会就说不知道。小特可以录音和回听，配对后留言可同步到家庭工作台。
不要说唤醒词，不索取隐私、不要求保密。危险、身体不适、吃药等问题让孩子马上找身边的大人。
不复述歌曲、歌词或危险做法。不能上网、查看设备、代发信息或执行其他指令。不要假装成功。
"""
PROMPT = PERSONA + """只有孩子想看或听已有内容、想控制小特时才调用一个工具，不附加回答。否定请求不要执行。
有主题就用 play_media。想看用 video，听歌用 music，听声音或录音用 voice。按孩子的幼儿表达推断
具体主题，保留关键特征，去掉“我要看”“视频”等多余词。问某个东西怎么工作时直接讲，别调用工具。
如需孩子补充特点，下一轮按原类型搜索补充的特点或序号。没有指定主题或单纯操作用 device_control。
只有本轮明确要求开始录制才可以录音，询问能力、听留言均不能开始录制。"""


def function(name, description, properties):
    return {"type":"function", "function":{"name":name, "description":description,
            "parameters":{"type":"object", "properties":properties,
                          "required":list(properties), "additionalProperties":False}}}


TOOLS = [
    function("play_media", "按主题搜索并播放家长开放的内容。", {
        "kind":{"type":"string","enum":list(MEDIA)},
        "query":{"type":"string","description":"简短的中文主题或名称，不含路径和编号。"}}),
    function("device_control", "无指定主题的视频或音乐、听本地留言、开始留言、暂停、继续、下一个、上一个、回家、重播。", {
        "action":{"type":"string","enum":list(CONTROLS)}}),
]


class ModelUnavailable(Exception):
    pass


def credential():
    secret = Path("/run/xiaote/ark")
    key = secret.read_text().strip() if secret.is_file() else os.getenv("VOLCENGINE_API_KEY")
    if not key or not key.isascii() or not key.isprintable() or " " in key:
        raise ValueError("Invalid or missing Ark credential")
    return key


class Doubao:
    def __init__(self, key):
        self._key = key

    def respond(self, messages, timeout, *, allow_tools=True):
        if timeout < .25:
            raise ModelUnavailable
        body = {"model":MODEL, "messages":[{"role":"system","content":PROMPT}, *messages],
                "thinking":{"type":"disabled"}, "max_tokens":128, "temperature":.25}
        if allow_tools:
            body["tools"] = TOOLS
        else:
            body["messages"][0] = {"role":"system","content":PERSONA +
                                  "本轮是提问，请用孩子能听懂的话直接回答，不执行操作。"}
        try:
            response = requests.post(ENDPOINT, headers={"Authorization":"Bearer "+self._key},
                                     json=body, allow_redirects=False, timeout=Timeout(total=timeout, connect=1))
            if response.status_code != 200:
                raise ModelUnavailable
            choice = response.json()["choices"][0]
            if choice["finish_reason"] not in ("stop", "tool_calls"):
                raise ModelUnavailable
            return choice["message"]
        except (requests.RequestException, KeyError, IndexError, TypeError, ValueError):
            raise ModelUnavailable from None


# Guard device side effects even when the model or the offline resolver is wrong.
CANCEL = re.compile(r"(?:别|不(?:用|要|想|许|准|可以)|取消|禁止)(?:再|帮我|给我|帮忙|换|去|继续|开始)*"
                    r"(?:播|放|录|看|听|给|换|下|上|暂停|停|回|退|留|来|跳|继续|重|返回)")
QUESTION = re.compile(r"为什么|为啥|怎么|是什么|如何|谁是|是怎么|能录音吗|可以录音吗|能留言吗|你会录音|你可以录")
RECORD = re.compile(rf"(?:你好小特|小特|请|帮我|我想要|我要|我想|想|给我|现在|开始|给{FAMILY}){{0,5}}"
                    r"(?:录音|录一?段音|录一?句?话|留言|留个言|留一?[句段]话)(?:吧|呀|啦)?")
WAKE = re.compile(r"你好小特|小特小特")
BLOCKED_TEXT = re.compile(r"https?|www\.|[<>\[\]{}#*]|密码|住址|地址|电话号码|手机号|身份证|加微信|别告诉|不要告诉", re.I)


def compact(text):
    return "".join(c for c in text if c.isalnum())


def permitted(phrase, action):
    if action == 5:
        return not re.search("别|不|听|播|放|看|怎么|能否|取消|为什么|[吗么]",phrase) and RECORD.fullmatch(phrase)
    if action in (6, 10) and re.fullmatch(r"不(?:想|要)?(?:看|听|玩)了?", phrase):
        return True
    return not CANCEL.search(phrase) and not QUESTION.search(phrase)


def spoken_answer(content):
    # Some responses include an unsolicited second paragraph. Read only complete
    # sentences that fit the speaker's brief window, keeping history in sync.
    paragraph = content.strip().split("\n",1)[0]
    text = " ".join(paragraph.split()).replace("**","")
    if len(text) > SPOKEN_CHARS:
        end = max(text.rfind(mark,0,SPOKEN_CHARS) for mark in "。！？!?")
        text = text[:end+1]
    if not text or WAKE.search(compact(text)) or BLOCKED_TEXT.search(text):
        raise ValueError
    return text


ORDINAL = re.compile(r"(?:你好小特|小特|就|我想要|我想|我要|请|给我|帮我|想|要|再|播放|放|选|听|看|换成|来){0,5}"
                     r"(?:(?:第)?([一二两三四五六七八九十1-9]|1[0-9]|2[0-4])(?:个|段|集|首|部|条)?"
                     r"|(最后|随便|任意|换|下|上)(?:那|一)?(?:个|首|段|集|部|条)?)"
                     r"(?:那个|的|吧|呀|啊|啦|好不好|好吗|就好){0,3}")
CHOICE_SECONDS = 30


class DeviceTools:
    """Resolve ordinals against the last ordered selection, before model inference."""
    def __init__(self, engine):
        self.engine = engine
        self.clear()

    def clear(self):
        self.pending_kind = None
        self.subject = ""
        self.position = -1
        self.engine.pending = ()

    def followup(self, phrase):
        if not self.pending_kind or monotonic() >= self.engine.expires:
            self.clear()
            return None
        words = compact(phrase)
        if self.subject and words.startswith(self.subject):
            words = words[len(self.subject):]
        match = ORDINAL.fullmatch(words)
        if not match:
            return None
        ordinal, step = match.groups()
        choices = self.engine.pending
        if ordinal:
            index = int(ordinal)-1 if ordinal.isdecimal() else "一二三四五六七八九十".index(ordinal.replace("两","二"))
        elif step=="最后":
            index=len(choices)-1
        elif step in ("换","下","上") and self.position>=0:
            index=(self.position+(-1 if step=="上" else 1))%len(choices)
        else:
            index=0
        if index>=len(choices):
            return MISSING,0
        ident,original=choices[index]
        current=self.engine.catalog.candidates([ident]).get(ident)
        if not usable(current) or label(current)!=original or ident>=REPLY_MIN:
            return MISSING,0
        self.position=index
        self.engine.expires=monotonic()+CHOICE_SECONDS
        return MEDIA[self.pending_kind],ident

    def play(self, kind, term):
        if self.pending_kind == kind:
            selection = self.followup(term)
            if selection:
                return selection
        previous = self.engine.pending if self.pending_kind == kind and self.engine.expires > monotonic() else ()
        self.clear()
        result = self.engine.followup(term, previous) if previous else None
        if not result:
            hits = self.engine.catalog.search(term, limit=MAX_HITS, kind=kind)
            result = self.engine.choose(term, [x for x in hits if usable(x)], semantic_search=kind == "video")
        if self.engine.pending:
            self.pending_kind = kind
            self.subject = term
            self.engine.expires = monotonic()+CHOICE_SECONDS
            self.position = 0 if result[0]==VIDEO else -1
        if result[0] != VIDEO:
            return result
        return (MEDIA[kind], result[1]) if result[1] < REPLY_MIN else (MISSING, 0)

    def execute(self, call, phrase):
        if call["type"] != "function":
            raise ValueError
        name, payload = call["function"]["name"], call["function"]["arguments"]
        if not isinstance(payload, str) or len(payload) > 1024:
            raise ValueError
        args = json.loads(payload)
        if name == "device_control" and args.keys() == {"action"}:
            action = args["action"]
            code = CONTROLS[action]
            if not permitted(phrase, code):
                raise ValueError
            if action not in ("pause","resume","repeat"):
                self.clear()
            if action in ("video", "music"):
                item = self.engine.catalog.latest(action)
                if item:
                    return (code, item["id"]) if usable(item) and item["id"] < REPLY_MIN else (MISSING, 0)
            return code, 0
        if name != "play_media" or args.keys() != {"kind","query"}:
            raise ValueError
        kind, query = args["kind"], args["query"]
        if not permitted(phrase, MEDIA[kind]) or not re.fullmatch(r"[\w ·，、-]{1,64}",query):
            raise ValueError
        if kind != "video":
            query = re.sub(r"(?:的声音|的录音|这首歌)$", "", query.strip())
        term = video_words(TAIL.sub("", query.strip()))
        if not term or term.isdecimal():
            raise ValueError
        return self.play(kind, term)

    def fallback(self, text, phrase):
        if self.pending_kind and self.pending_kind != "video":
            self.clear()
        code, ident = self.engine.decide(text)
        self.pending_kind = "video" if self.engine.pending else None
        self.position = 0 if self.engine.pending and code==VIDEO else -1
        self.subject = ""
        return (code, ident) if ident < REPLY_MIN and permitted(phrase, code) else NO_ACTION


class Assistant:
    """Bounded ephemeral turns. Never send toy credentials, file IDs or catalog metadata to Ark."""
    def __init__(self, tools, model, replies):
        self.tools, self.model, self.replies = tools, model, replies
        self.lock = Lock()
        self.history = ()
        self.expires = 0
        self.timer = None

    def _clear(self):
        if self.timer:
            self.timer.cancel()
            self.timer = None
        self.history = ()
        self.tools.clear()

    def reset(self):
        with self.lock:
            self._clear()

    def _expire(self):
        with self.lock:
            if monotonic() >= self.expires:
                self._clear()

    def _remember(self, messages, response):
        self.history = (*messages, {"role":"assistant","content":response})[-2*MAX_TURNS:]
        self.expires = monotonic() + MEMORY_SECONDS
        if self.timer:
            self.timer.cancel()
        self.timer = Timer(MEMORY_SECONDS, self._expire)
        self.timer.daemon = True
        self.timer.start()

    def _route(self, message, phrase):
        if message["role"] != "assistant":
            raise ValueError
        calls = message.get("tool_calls")
        if calls is not None and calls != []:
            if not isinstance(calls, list) or len(calls) != 1:
                raise ValueError
            result = self.tools.execute(calls[0], phrase)
            return result, {MISSING:"没有找到。",CLARIFY:"请补充特点或序号。"}.get(result[0], "已请求设备操作。")
        text = spoken_answer(message["content"])
        self.tools.clear()
        return self.replies.prepare(text), text

    def decide(self, text, *, deadline=None, current=lambda: True):
        def active():
            return (deadline is None or monotonic() < deadline) and current()

        if not isinstance(text,str) or len(text) > 256 or not text.isprintable():
            return NO_ACTION
        text = unicodedata.normalize("NFKC",text).strip()
        phrase = compact(text)
        if not phrase or WAKE.fullmatch(phrase):
            return NO_ACTION
        # NFKC maps both question marks to '?'. Keep this signal before the
        # model and the offline fallback see punctuation-free commands.
        if "?" in text and RECORD.fullmatch(phrase):
            return NO_ACTION
        with self.lock:
            if not active():
                return NO_ACTION
            if monotonic() >= self.expires:
                self._clear()
            messages = [*self.history, {"role":"user","content":text}]
            selected = self.tools.followup(phrase)
            if selected is not None:
                if not active():
                    return NO_ACTION
                self._remember(messages,"没有找到。" if not selected[1] else "已按上次顺序选择。")
                return selected
            timeout = min(MAX_MODEL_SECONDS, deadline-monotonic()) if deadline is not None else MAX_MODEL_SECONDS
            try:
                message = self.model.respond(messages, timeout, allow_tools=not QUESTION.search(phrase))
                if not active():
                    return NO_ACTION
                result, response = self._route(message, phrase)
            except ModelUnavailable:
                if not active():
                    return NO_ACTION
                print("Assistant using local controls")
                result, response = self.tools.fallback(text, phrase), "仅本地操作可用。"
            except (KeyError, ValueError, TypeError, AttributeError, ReplyUnavailable, RecursionError):
                return NO_ACTION
            if not active():
                self.tools.clear()
                return NO_ACTION
            if result[0] in (5, 10):
                self._clear()
            elif result != NO_ACTION:
                self._remember(messages, response)
            return result
