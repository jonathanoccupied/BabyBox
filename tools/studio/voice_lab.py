"""Authenticated parent diagnostics. Only fixed fixtures, never real media or device actions."""
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import re
from tempfile import NamedTemporaryFile
from threading import Lock
from time import monotonic
import wave

from agent import MAX_SECONDS, Unavailable, safe_calls, unique
import offline_asr
from providers import asr_provider
import tts
from voice import FINAL_SECONDS

SAMPLES = {
    "ducks": "把两只小鸭送回家。",
    "numbers": "音量是30。我们来玩第12关。",
    "question": "小朋友，你看见天上的月亮了吗？",
    "tones": "长长的小路旁，小树长高了。",
}
SAMPLE_DIGEST = "1f26aaeed3e83eb597b782481721a4bc28ef9d749a0620bf1027877f1455f1f4"
PRESETS = ("gentle","bright","calm")


def sample():
    """Pinned local Piper rendition of 打开相册. The ASR check never calls TTS."""
    data = Path(__file__).with_name("album-sample.wav").read_bytes()
    if sha256(data).hexdigest() != SAMPLE_DIGEST:
        raise ValueError("Unexpected recognition sample")
    with wave.open(BytesIO(data)) as wav:
        if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) != (16000, 1, 2):
            raise ValueError("Expected mono 16 kHz PCM")
        return wav.readframes(wav.getnframes())


def _clip(text, preset, speaker=None):
    pcm = tts.synthesize(text, preset=preset, speaker=speaker)
    if len(pcm) < 3200 or not any(pcm):
        raise ValueError("Empty preview")
    return pcm


def _local_tool(model, deadline):
    """Validate an inert tool suggestion and a fresh short answer without invoking either."""
    command = [{"role":"system", "content":"请调用打开图片菜单的工具。"},
               {"role":"user", "content":"打开相册"}]
    calls = safe_calls(model.respond(command, deadline))
    fn = calls[0]["function"]
    if len(calls) != 1 or fn["name"] != "open_menu":
        return False
    if json.loads(fn["arguments"], object_pairs_hook=unique) != {"menu":"image"}:
        return False
    question = [{"role":"user","content":"一只小鸭又来一只，一共有几只？只回答“两只”。"}]
    result = model.respond(question, deadline)
    text = result.get("content")
    return (monotonic() < deadline and not result.get("tool_calls") and isinstance(text, str)
            and re.fullmatch(r"\s*[二两2]只[。!！]?\s*", text) is not None)


def _extra_voices(folder):
    """Only the administrator's explicitly enabled, checksum-pinned manifest is trusted."""
    from make_lessons import MODEL
    if folder.is_symlink():
        raise ValueError("Invalid voice directory")
    data = json.loads(tts.trusted_file(folder/"manifest.json",16384),object_pairs_hook=unique)
    if (not isinstance(data,dict) or set(data)!={"version","models"} or type(data["version"]) is not int
            or data["version"]!=1 or not isinstance(data["models"],list) or not 1<=len(data["models"])<=6):
        raise ValueError("Invalid voice manifest")
    names,digests,identifiers = {"超文"},{MODEL},set()
    options = {}
    for item in data["models"]:
        if set(item)!={"id","modelSha256","configSha256","speakers"}:
            raise ValueError("Invalid voice entry")
        ident = item["id"]
        if not re.fullmatch("[a-z][a-z0-9_]{0,15}",ident) or ident in identifiers:
            raise ValueError("Invalid model identifier")
        identifiers.add(ident)
        pack = tts.PiperPack(folder/(ident+".onnx"),item["modelSha256"],item["configSha256"])
        if (not all(re.fullmatch("[a-f0-9]{64}",sha) for sha in (pack.model_digest,pack.config_digest))
                or pack.model_digest in digests):
            raise ValueError("Duplicate or invalid model")
        digests.add(pack.model_digest)
        _,count,_ = tts.piper_info(pack)
        tts.trusted_file(pack.path,96_000_000,pack.model_digest)
        if not isinstance(item["speakers"],list) or not 1<=len(item["speakers"])<=12:
            raise ValueError("Invalid speaker list")
        for person in item["speakers"]:
            sid,name=person["id"],person["name"]
            key=f"{ident}-{sid}"
            if (set(person)!={"id","name"} or type(sid) is not int or not 0<=sid<count
                    or not re.fullmatch(r"[一-鿿a-zA-Z0-9_· -]{1,16}",name) or not name.strip()
                    or name in names or key in options):
                raise ValueError("Unknown speaker")
            names.add(name)
            options[key]=tts.Speaker(pack,sid,name)
    return options


class VoiceLab:
    """Per-installation preferences. No process-wide environment changes during requests."""

    def __init__(self, private, media, model):
        self.model = model
        self.voice = tts.provider()
        self.asr = asr_provider(private)
        self.directory = Path(os.getenv("BABYBOX_VOSK_MODEL",private/"vosk-model"))
        self.locked = os.getenv("BABYBOX_VOICE_PRESET") or ""
        if self.locked and self.locked not in PRESETS:
            raise ValueError("Unknown BABYBOX_VOICE_PRESET")
        self.path = media / (".voice-preset-" + self.voice)
        self.options = {}
        self.pack_error = False
        if self.voice=="piper" and os.getenv("BABYBOX_EXTRA_VOICES")=="1":
            try:
                self.options = _extra_voices(private/"voices")
            except (OSError,ValueError,KeyError,TypeError,RecursionError):
                self.pack_error = True
        self.guard = Lock()
        self.checking = Lock()

    @property
    def default_speaker(self):
        return "chaowen" if self.voice=="piper" else None

    def _speaker(self,ident):
        if ident==self.default_speaker:
            return None
        if not isinstance(ident,str) or ident not in self.options:
            raise ValueError("Unavailable local speaker")
        return self.options[ident]

    def settings(self):
        config = self.model.config
        local = bool(config and config.local and config.name in ("ollama","compatible"))
        cloud = self.asr=="doubao"
        status = dict(localChat=local, cloudPreviews=cloud and os.getenv("BABYBOX_CLOUD_PREVIEWS")=="1",
                      cloudMessages=cloud and os.getenv("STUDIO_VOICE_TRANSCRIPTS")=="1")
        if self.voice=="doubao":
            return dict(**status,preset=None, source="external")
        if self.voice=="piper":
            options=[dict(id="chaowen",name="超文"),*[dict(id=k,name=v.name) for k,v in self.options.items()]]
            status = dict(**status,speakers=options,packError=self.pack_error)
        base = self.default_speaker
        if self.locked:
            return dict(**status,preset=self.locked, source="locked", speaker=base)
        try:
            if self.path.is_symlink() or self.path.stat().st_size>64:
                raise ValueError("Invalid preset file")
            preset,_,key = self.path.read_text(encoding="ascii").strip().partition(" ")
            if preset not in PRESETS or (key and not re.fullmatch("[a-z][a-z0-9_]{0,15}-[0-9]{1,4}",key)):
                raise ValueError("Invalid saved preset")
        except FileNotFoundError:
            return dict(**status,preset="gentle", source="default", speaker=base)
        source="unavailable" if key and key not in self.options else "saved"
        return dict(**status,preset=preset, source=source, speaker=key or base)

    def save(self, expected, preset, old_speaker=None, speaker=None):
        """Validate before replacing the saved choice. Reject a stale browser tab."""
        if expected not in PRESETS or preset not in PRESETS:
            raise ValueError("Invalid voice preset")
        if self.locked or self.voice=="doubao":
            return False
        with self.guard:
            current = self.settings()
            previous = self.default_speaker if old_speaker is None else old_speaker
            if (current["preset"],current["speaker"]) != (expected,previous):
                return False
            key = self.default_speaker if speaker is None else speaker
            selected = self._speaker(key)
            _clip(SAMPLES["ducks"],preset,selected)
            with NamedTemporaryFile("w",dir=self.path.parent,encoding="ascii",delete=False) as dest:
                try:
                    dest.write(preset+(" "+key if selected else "")+"\n")
                    dest.flush()
                    os.fsync(dest.fileno())
                    os.replace(dest.name, self.path)
                finally:
                    Path(dest.name).unlink(missing_ok=True)
            return True

    def synthesize(self, text):
        settings = self.settings()
        if settings["source"] in ("saved","unavailable"):
            return tts.synthesize(text,preset=settings["preset"],speaker=self._speaker(settings["speaker"]))
        return tts.synthesize(text)

    def preview(self, preset, phrase, speaker=None):
        if self.voice == "doubao" or preset not in PRESETS or phrase not in SAMPLES:
            raise ValueError("Unknown local preview")
        key = self.default_speaker if speaker is None else speaker
        pcm = _clip(SAMPLES[phrase],preset,self._speaker(key))
        data = BytesIO()
        with wave.open(data, "wb") as wav:
            wav.setparams((1,2,16000,0,"NONE","NONE"))
            wav.writeframes(pcm)
        return data.getvalue()

    def _check_asr(self):
        if self.asr == "off":
            return "off", "未启用。启动时加 --asr vosk 可安装本地识别。"
        if self.asr != "vosk":
            return "skipped", "云端识别未测试，没有发送音频。"
        try:
            with (self.directory/"am/final.mdl").open("rb") as model:
                model.read(1)
        except PermissionError:
            return "error", "工作台没有读取 Vosk 模型的权限。请检查私有目录的挂载权限。"
        except FileNotFoundError:
            return "error", "缺少 Vosk 模型。请用 --asr vosk 重新启动。"
        try:
            pcm = sample()
        except (ValueError,OSError,wave.Error):
            return "error", "内置测试录音缺失或损坏。请重新构建离线镜像。"
        text = offline_asr.recognize(pcm,self.directory,monotonic()+FINAL_SECONDS)
        if text != "打开相册":
            return "error", "识别结果不匹配。请核对普通话模型并重试。"
        return "ok", "已识别“打开相册”，没有操作设备。"

    def _check_ai(self):
        if self.model.config is None:
            return "off", "未启用。可以继续用触摸和本机口令。"
        if not self.settings()["localChat"]:
            return "skipped", "外部对话服务未测试，没有发送文字。"
        if not _local_tool(self.model,monotonic()+MAX_SECONDS):
            return "error", "工具调用或简短回答不匹配。请更换支持工具调用的模型。"
        return "ok", "本地服务返回了图片菜单指令和正确短答，没有执行操作。"

    def _check_voice(self):
        if self.voice == "doubao":
            return "skipped", "云端朗读未测试，没有发送文字。"
        selected = self.settings()
        _clip(SAMPLES["ducks"],selected["preset"],self._speaker(selected["speaker"]))
        return "ok", "已按当前预设生成音频。请试听确认实际读音。"

    def check(self, stage):
        run = {"asr":self._check_asr,"ai":self._check_ai,"voice":self._check_voice}[stage]
        if not self.checking.acquire(blocking=False):
            return dict(state="error",message="工作台正在检查声音。请稍后再试。",ms=0)
        start = monotonic()
        try:
            state,message = run()
        except TimeoutError:
            state,message = "error","检查超时。请在工作台空闲时重试。"
        except (OSError,ValueError,RuntimeError,ImportError,Unavailable,LookupError,TypeError) as exc:
            state,message = "error", self._error(stage,exc)
        finally:
            self.checking.release()
        return dict(state=state,message=message,ms=round((monotonic()-start)*1000))

    def _error(self,stage,exc):
        if stage=="ai":
            return "本地对话未通过。请检查地址、工具调用支持及 12 秒时限。"
        if stage=="asr":
            if isinstance(exc.__cause__,(ImportError,OSError)):
                return "Vosk 运行库不可用。请重建包含 libatomic1 的离线镜像。"
            return "Vosk 模型无法载入或解码。请核对文件和读取权限。"
        if self.voice=="piper":
            return "Piper 无法合成。请用 --voice piper 校验模型并重建镜像。"
        return "无法合成。请检查 eSpeak NG 和 FFmpeg，稍后再试。"
