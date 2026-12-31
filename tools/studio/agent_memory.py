"""Small per-device preferences. No transcript, raw key, speech or full user text is stored."""
from contextlib import closing
from hashlib import sha256
import os
import re
import sqlite3
import unicodedata

SLOTS = ("color", "animal", "food", "music", "interest")
PRIVATE = re.compile(
    r"密码|验证码|账号|帐号|身份证|电话号|手机号码?|家庭住址|住址|地址|联系我|我家在|我住|住在|学校名字|"
    r"幼儿园叫|我的学校|在哪上学|我叫|真名|姓名|我的名字是|我的小名|银行卡|微信|隐私|秘密|保密|病历|"
    r"门牌|家庭住处|居住地|出生日期|出生年月|班主任|班级|学号|就读|"
    r"(?:我|爸爸|妈妈|爷爷|奶奶|哥哥|姐姐|弟弟|妹妹|老师|同学|朋友)(?:的)?(?:生日|出生|大名|本名|名字|姓名|叫)|"
    r"我(?:家|们家).{0,16}(?:栋|单元|路|街|小区|弄|号|室|村|公寓)|"
    r"(?:我|我们|在|上|去|读).{0,18}(?:幼儿园|小学|中学|学校|托儿所|托班|大班|中班|小班)|"
    r"(?:幼儿园|小学|中学|学校).{0,8}(?:大班|中班|小班|年级)|"
    r"我(?:今年|现在)?[0-9零一二三四五六七八九十两]{1,3}岁|"
    r"钥匙|密钥|口令|[0-9零一二三四五六七八九十幺]{5}|https?://|www\.|@|"
    r"api[-_ ]?key|password|bearer|token|sk[-_]|[a-z0-9._-]{20}", re.I)
IDENTIFYING = re.compile(r"爸爸|妈妈|爷爷|奶奶|家人|老师|小名|名字|朋友|同学|[校院路街号室]|幼儿园|小区|叫|先生|女士")
REQUEST = re.compile(r"记住|记下|记好|保存|更新|修改|改成|改为|换成|换为|重新记|帮我记|请记|记一下")
LIKE = re.compile(r"喜欢|爱吃|爱听|爱看|爱玩|最爱|最想|偏好|爱好|最爱的")
FORGET = re.compile(r"忘记|忘了|忘掉|别再记|清空|删除|删掉|清除|抹掉")
DENY = re.compile(r"别忘|别删|别清|别抹|不要|别记|不准|不让|不必|没让|没说|假如|要是|[他她]说|不许|不想|不喜欢|不用|不能|禁止|取消|吗|怎么|为什么|如何|能否|如果|[?？]")
CATEGORY = {"color": "颜色|色彩", "animal": "动物", "food": "食物|吃", "music": "歌|音乐", "interest": "爱好|兴趣"}


def sensitive(text):
    normalized = unicodedata.normalize("NFKC", text)
    return bool(PRIVATE.search(re.sub(r"\s+", "", normalized)) or PRIVATE.search(
        "".join(c for c in normalized if c.isalnum())))


def permitted_value(value):
    return (isinstance(value, str) and re.fullmatch(r"[\u3400-\u9fffA-Za-z]{1,16}", value)
            and not sensitive(value) and not IDENTIFYING.search(value))


class Preferences:
    """A private snapshot for one turn. Only commit after a final, authorized reply."""

    def __init__(self, root, owner):
        self.path = root / "agent-memory.sqlite3"
        self.owner = sha256(b"xiaote-preferences-v1" + owner).digest()
        self.values = None
        self.changed = False

    def connect(self):
        fd = os.open(self.path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
        os.close(fd)
        db = sqlite3.connect(self.path, timeout=.1)
        db.execute("PRAGMA secure_delete=ON")
        db.execute("CREATE TABLE IF NOT EXISTS preferences (device BLOB,slot TEXT,value TEXT,"
                   "PRIMARY KEY(device,slot)) WITHOUT ROWID")
        return db

    def load(self):
        if self.values is None:
            with closing(self.connect()) as db:
                rows = db.execute("SELECT slot,value FROM preferences WHERE device=?", (self.owner,))
                self.values = {k: v for k, v in rows if k in SLOTS and permitted_value(v)}
        return self.values

    def invoke(self, operation, text, slot, value=""):
        prefs = self.load()
        if operation == "search_memory":
            if not re.search(r"我|喜欢|最爱|上次|记得|记住|记忆|偏好|爱好", text):
                return {"error": "仅在需要了解孩子偏好时查询"}
            return {"preferences": {k:v for k,v in prefs.items() if slot in ("all", k)}}
        if self.changed or DENY.search(text):
            return {"error": "没有明确授权"}
        if operation == "delete_memory":
            # Reject reports, negation and speculative questions. The request
            # itself must start with an explicit verb, optionally after politeness.
            command = "".join(c for c in text if c.isalnum())
            command = re.sub(r"^(?:你好小特|小特|请你|请|帮我|麻烦你|麻烦|给我|你|把|现在|我想让你){0,6}", "", command)
            if not FORGET.match(command) or not self.delete_allowed(slot, prefs, command):
                return {"error": "需要孩子明确说出要忘记的偏好"}
            self.values = {} if slot == "all" else {k:v for k,v in prefs.items() if k != slot}
        else:
            if not (REQUEST.search(text) and LIKE.search(text) and permitted_value(value) and
                    value in text and not FORGET.search(text) and not IDENTIFYING.search(text)):
                return {"error": "只可按孩子本轮明确要求保存原话里的普通喜好"}
            if (operation == "create_memory") == (slot in prefs):
                return {"error": "已存在，请更新" if slot in prefs else "不存在，请创建"}
            self.values = {**prefs, slot:value}
        self.changed = True
        return {"ok": True}

    @staticmethod
    def delete_allowed(slot, prefs, text):
        if slot == "all":
            return re.search(r"所有|全部|都忘|清空记忆|清除记忆", text)
        return slot in prefs and (prefs[slot] in text or re.search(CATEGORY[slot], text))

    def commit(self):
        if not self.changed:
            return
        with closing(self.connect()) as db, db:
            db.execute("DELETE FROM preferences WHERE device=?", (self.owner,))
            db.executemany("INSERT INTO preferences VALUES (?,?,?)",
                           ((self.owner,k,v) for k,v in self.values.items()))
