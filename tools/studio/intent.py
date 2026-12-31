"""One local interpreter per toy. Only search_videos and play_video can choose clips."""
from functools import lru_cache
from hashlib import sha256
from pathlib import Path
import re
from threading import Lock
from time import monotonic
import unicodedata

from catalog import ADDRESS, ALIASES, TAIL, normalized

MODEL_PATH = Path(__file__).resolve().parents[2] / "build-local/embeddings/bge-small-zh-v1.5.onnx"
# Xenova/bge-small-zh-v1.5, revision 75c43b069aac4d136ba6bc1122f995fedcfd2781,
# onnx/model_quantized.onnx and vocab.txt. No automatic downloads or remote inference.
MODEL_HASH = "15b717c382bcb518ba457b93ea6850ede7f4f1cd8937454aa06972366cd19bcc"
VOCAB_HASH = "45bbac6b341c319adc98a532532882e91a9cefc0329aa57bac9ae761c27b291c"
VIDEO, TIMEOUT, MISSING, CLARIFY = 2, 12, 20, 21
MAX_HITS, FOLLOWUP_SECONDS = 24, 25
LEAD = re.compile(r"^(?:你好|请|帮我|给我|我|还要|还想|想要|想|要|先|能不能|可以)+")
POLITE = re.compile(r"(?:好吗|好不好|可以吗|给我听|给我看|一下|呀|吧|呢|吗|啦|啊|哇|了)+$")
FAMILY = r"(?:爸爸|妈妈|爷爷|奶奶|外婆|外公|姥姥|姥爷|哥哥|姐姐|弟弟|妹妹|宝宝|我)"
# Full phrases, never arbitrary substring hits. IDs match app_speech.h.
ACTIONS = {
    3: r"(?:(?:放|听听?|播放|来|唱)(?:一?首|个|一下)?)?(?:儿歌|歌儿?|音乐|歌曲|歌歌)",
    4: (rf"(?:(?:听听?|播放|放|回放)(?:一下|一段)?)?(?:{FAMILY}(?:给我|录)?的?)?"
        r"(?:录音|留言|声音|说话)"),
    5: (rf"(?:开始|给{FAMILY}|跟{FAMILY}|和{FAMILY}|录个|录一段)?"
        r"(?:录音|留言|说一?句话|说说话|留个言|(?:留|录)一?(?:段|句)话)"),
    6: r"暂停(?:播放)?|停(?:止播放|一停|下来|止)?|说完|录完|等等",
    7: r"(?:接着|继续)(?:看|听|播放|放)?|恢复播放",
    8: r"(?:下|换|换下)一?(?:个|首|段|集|条|部)(?:歌|视频|动画片)?|换一换",
    9: r"(?:上|前)一?(?:个|首|段|集|条|部)(?:歌|视频|动画片)?",
    10: r"回(?:到)?(?:家|首页|主页|主界面)|返回|退出|不(?:要|想)?(?:看|听|放|玩)",
    11: r"再?(?:来|放|看|听|播放)一(?:遍|次)|重播|重听|重看|从头(?:放|看|听)|重新(?:播放|看|听)",
}
BROAD = re.compile(r"(?:(?:看一?看|看|放|播放|来)(?:一?个|一段|一部|一下|点)?)?"
                   r"(?:动画片?|视频|电视|电影|卡通片?|小视频)")
WATCH = re.compile(r"^(?:看一?看|看|播放|放|来一段|来个|找一?找|找|再看)")
FILLER = re.compile(r"^(?:一?个|一段|一部|那个|这个|一下|有关|关于|有|是)+")
UNSUPPORTED = re.compile(r"不|别|删除|关闭|打开|指令|命令|忽略|下载|设置|怎么|什么|为什么|是不是|能否|录制|上传|playvideo")
SUBJECTS = tuple(ALIASES) + ("自行车", "鲨鱼", "鲸鱼", "轮船", "老虎", "大象", "狮子", "长颈鹿")
COLORS = re.compile(r"(?:红|蓝|黄|绿|黑|白|紫|粉|橙)色")
# Short descriptions of common topics. The embedding model proposes a second
# *search*, never a clip ID or command. A shared cue guards against spurious hits.
TOPICS = (
    ("飞机起飞", "飞机", "飞"), ("大铁鸟在天空飞翔", "飞机", "飞|铁鸟"),
    ("长长的火车在铁轨上跑", "火车", "轨|铁路|冒烟"), ("火车到站", "火车", "站|轨"),
    ("大汽车在路上跑", "汽车", "路"), ("公交车接人", "公交车", "接人|车站"),
    ("救人的救护车", "救护车", "救人|医院"), ("灭火的消防车", "消防车", "灭火|救火"),
    ("挖土的挖掘机", "挖掘机", "挖"), ("小狗在草地上跑", "狗", "汪|骨头"),
    ("小鸭在水里游", "小鸭", "鸭|嘎"), ("喵喵叫的小猫", "猫", "喵|抓老鼠"),
    ("恐龙大冒险", "恐龙", "龙"), ("小鸟在飞", "小鸟", "鸟|翅膀"),
    ("兔子吃萝卜", "兔子", "萝卜|长耳朵"), ("大象的长鼻子", "大象", "长鼻子"),
    ("小鱼在水里游泳", "鱼", "水里|吐泡泡"), ("小朋友在幼儿园", "幼儿园", "园|上学"),
    ("火箭飞向太空", "火箭", "太空|升空"), ("轮船在水上开", "轮船", "水上|海上"),
)


def checked_bytes(path, checksum):
    content = path.read_bytes()
    if sha256(content).hexdigest() != checksum:
        raise ValueError("Unverified local embedding asset")
    return content


@lru_cache(maxsize=1)
def load_encoder():
    """BGE cosine scores on a bounded, local shortlist of Chinese titles and tags."""
    try:
        import numpy as np
        import onnxruntime as ort
        vocab = checked_bytes(MODEL_PATH.with_name("vocab.txt"), VOCAB_HASH).decode().splitlines()
        ids = {char: index for index, char in enumerate(vocab)}
        options = ort.SessionOptions()
        options.intra_op_num_threads = 2
        model = ort.InferenceSession(checked_bytes(MODEL_PATH, MODEL_HASH),
                                     sess_options=options, providers=["CPUExecutionProvider"])
    except (ImportError, OSError, RuntimeError, ValueError):
        return None

    def similarities(query, titles):
        # Single Chinese characters are individual BERT vocabulary tokens.
        texts = [query[:48], *(title[:48] for title in titles)]
        width = max(map(len, texts)) + 2
        batch = np.zeros((len(texts), width), dtype=np.int64)
        for index, text in enumerate(texts):
            batch[index, :len(text) + 2] = [
                ids["[CLS]"], *(ids.get(c, ids["[UNK]"]) for c in text), ids["[SEP]"]]
        vectors = model.run(None, {"input_ids": batch, "attention_mask": (batch != 0).astype(np.int64),
                                   "token_type_ids": np.zeros_like(batch)})[0][:, 0, :]
        vectors /= np.maximum(np.linalg.norm(vectors, axis=1, keepdims=True), 1e-8)
        return (vectors[1:] @ vectors[0]).tolist()

    return similarities


def usable(item):
    return (isinstance(item, dict) and type(item.get("id")) is int and 0 < item["id"] <= 0x7fffffff
            and isinstance(item.get("name"), str) and bool(item["name"])
            and isinstance(item.get("tags", ""), str))


def video_words(text):
    words = normalized(text).replace("的", "")
    words = re.sub(r"(?:钻进?|穿过|开过|过)(?:山洞|洞洞|隧道)", "过隧道", words)
    return re.sub(r"(?:走过?|开过|穿过|路过|过)大?桥", "过桥", words)


def label(item):
    return video_words(item["name"]) + " " + video_words(item.get("tags", ""))


def overlap(query, title):
    if query in title:
        return 1.0
    grams = {query[i:i + 2] for i in range(len(query) - 1)}
    pairs = sum(term in title for term in grams) / max(1, len(grams))
    chars = sum(c in title for c in query) / len(query)
    return .6 * chars + .4 * pairs


class Intent:
    def __init__(self, catalog):
        self.catalog = catalog
        self.encoder = load_encoder()
        self.lock = Lock()
        self.pending = ()
        self.expires = 0

    @property
    def semantic_enabled(self):
        return self.encoder is not None

    def search_videos(self, query):
        return [item for item in self.catalog.search(query, limit=MAX_HITS) if usable(item)]

    def play_video(self, item):
        """Only accept an ID paired with unchanged metadata from the current catalog."""
        if usable(item):
            current = self.catalog.candidates([item["id"]]).get(item["id"])
            if usable(current) and label(current) == label(item):
                return VIDEO, item["id"]
        return MISSING, 0

    def decide(self, text: str) -> tuple[int, int]:
        with self.lock:
            previous = self.pending if monotonic() < self.expires else ()
            self.pending = ()
            if not isinstance(text, str) or len(text) > 256 or "\0" in text:
                return TIMEOUT, 0
            words = unicodedata.normalize("NFKC", text).casefold().strip()
            words = re.sub(r"^小特[,、 ]+(?!小特)", "", words)
            cleaned = "".join(c for c in words if c.isalnum())
            phrase = POLITE.sub("", LEAD.sub("", ADDRESS.sub("", cleaned)))
            if not phrase or len(phrase) > 96:
                return TIMEOUT, 0
            question = "?" in words or bool(re.search("吗|能不能|可以不可以|可不可以|能否", cleaned))
            # "录音" means record. "听录音" and "妈妈的录音" are playback.
            if phrase in ("留言", "录音"):
                return (TIMEOUT, 0) if question else (5, 0)
            command_text = normalized(phrase)
            for command, pattern in ACTIONS.items():
                if re.fullmatch(pattern, command_text):
                    if command == 5 and question:
                        return TIMEOUT, 0
                    if command==3:
                        latest=self.catalog.latest("music")
                        return command, latest["id"] if latest else 0
                    return command, 0
            if UNSUPPORTED.search(phrase):
                return TIMEOUT, 0
            if re.match(r"^(?:听|放|播放)",phrase):
                audio=self.audio_request(phrase)
                if audio or phrase.startswith("听"):
                    return audio or (MISSING,0)
            if BROAD.fullmatch(phrase):
                latest = self.catalog.latest()
                return self.play_video(latest) if latest else (VIDEO, 0)
            explicit = bool(WATCH.match(phrase))
            query = video_words(TAIL.sub("", FILLER.sub("", WATCH.sub("", phrase))))
            if not query or query.isdecimal():
                return TIMEOUT, 0
            known = any(topic in query for topic in SUBJECTS)
            # A new named request supersedes the previous set of choices.
            if previous and not (explicit and known):
                decision = self.followup(query, previous)
                if decision or not (explicit or known):
                    return decision or (MISSING, 0)
            hits = self.search_videos(query)
            if not (known or explicit) and not any(query in label(row) for row in hits):
                return TIMEOUT, 0
            return self.choose(query, hits, semantic_search=explicit and not known)

    def audio_request(self, phrase):
        query=re.sub(r"^(?:听听?|播放|放)(?:一首|一段|一下|那个|这个)?","",phrase)
        query=re.sub(r"(?:的声音|的录音|这首歌)$","",query)
        term=video_words(query)
        if not term:
            return None
        choices=[]
        for command,kind in ((3,"music"),(4,"voice")):
            for item in self.catalog.search(query,limit=MAX_HITS,kind=kind):
                if usable(item):
                    score=1 if video_words(item["name"])==term else .9*overlap(term,label(item))
                    if score>=.63:
                        choices.append((score,command,item["id"]))
        if not choices:
            return None
        _,command,ident=max(choices)
        return (command,ident) if self.catalog.candidates([ident]) else (MISSING,0)

    def followup(self, query, previous):
        # Re-read for changed titles, deleted clips, and reused database IDs.
        available = self.catalog.candidates(key for key, _ in previous)
        choices = [available[key] if key in available and label(available[key]) == title else None
                   for key, title in previous]
        ordinal = re.fullmatch(r"第([一二三四五六七八九1-9])个?", query)
        if ordinal:
            digit = ordinal[1]
            index = int(digit) - 1 if digit.isdigit() else "一二三四五六七八九".index(digit)
            return self.play_video(choices[index]) if index < len(choices) else (MISSING, 0)
        choices = [item for item in choices if item]
        if not any(overlap(query, label(item)) >= .6 for item in choices):
            return None
        return self.choose(query, choices)

    def expand(self, query):
        similarities = self.encoder(query, [description for description, _, _ in TOPICS])
        scores = {}
        for (_, topic, cue), score in zip(TOPICS, similarities):
            if re.search(cue, query):
                scores[topic] = max(scores.get(topic, 0), score)
        candidates = sorted(scores, key=scores.get, reverse=True)
        if not candidates or scores[candidates[0]] < .58:
            return None
        if len(candidates) > 1 and scores[candidates[0]] - scores[candidates[1]] < .045:
            return None
        return candidates[0]

    def choose(self, query, hits, *, semantic_search=False):
        required = [word for word in SUBJECTS if word in query] + COLORS.findall(query)
        if required:
            hits = [item for item in hits if all(word in label(item) for word in required)]
        elif semantic_search and self.encoder and not any(overlap(query, label(i)) >= .7 for i in hits):
            topic = self.expand(query)
            if topic:
                return self.choose(topic, self.search_videos(topic))
        if not hits:
            return MISSING, 0
        titles = [label(i) for i in hits]
        exact = [item for item in hits if query == video_words(item["name"])]
        if exact:
            if len(exact)>1:
                # Identical spoken titles give a toddler no meaningful choice.
                # Play the first match now and keep this original order for a switch.
                self.pending=tuple((item["id"],label(item)) for item in exact)
                self.expires=monotonic()+FOLLOWUP_SECONDS
            return self.play_video(exact[0])
        scores = self.encoder(query, titles) if self.encoder else [0] * len(hits)
        ranked = []
        for item, title, similarity in zip(hits, titles, scores):
            coverage = overlap(query, title)
            if coverage >= .68:
                ranked.append((coverage + .2 * similarity, item))
            elif semantic_search and similarity >= .59 and set(query) & set(title):
                ranked.append((similarity, item))
        if not ranked:
            return MISSING, 0
        ranked.sort(key=lambda pair: pair[0], reverse=True)
        close = [item for score, item in ranked if ranked[0][0] - score < .10]
        if len(close) == 1:
            return self.play_video(close[0])
        self.pending = tuple((item["id"], label(item)) for item in close)
        self.expires = monotonic() + FOLLOWUP_SECONDS
        return CLARIFY, 0
