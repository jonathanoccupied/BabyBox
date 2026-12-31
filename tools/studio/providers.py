"""BabyBox Studio AI configuration. Credentials are scoped to a single provider."""
from dataclasses import dataclass
from ipaddress import ip_address, ip_network
import os
from pathlib import Path
import re
from urllib.parse import urlsplit


DEFAULTS = {
    "deepseek": ("https://api.deepseek.com", "deepseek-flash"),
    "openai": ("https://api.openai.com/v1", "gpt-4.1-mini"),
    "qwen": ("https://dashscope.aliyuncs.com/compatible-mode/v1", "qwen-plus"),
    "ollama": ("http://127.0.0.1:11434/v1", "qwen2.5:7b"),
    "compatible": ("", ""),
}

LAN = tuple(ip_network(cidr) for cidr in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "fc00::/7"))


def _selected(variable, names, legacy, secret):
    selection = os.environ.get(variable, "")
    if not selection:
        return legacy if secret.is_file() else "off"
    if selection != "off" and selection not in names:
        raise ValueError(f"Unsupported {variable}")
    return selection


def ai_provider(private):
    return _selected("BABYBOX_AI_PROVIDER", DEFAULTS, "deepseek", private/"deepseek")


def asr_provider(private):
    # A key may belong to the synthesis service only. Never infer microphone consent.
    name = os.environ.get("BABYBOX_ASR") or "off"
    if name not in ("off", "doubao", "vosk"):
        raise ValueError("Unsupported BABYBOX_ASR")
    return name


def _local(host):
    if host in ("localhost", "host.docker.internal", "ollama"):
        return True
    try:
        address = ip_address(host)
    except ValueError:
        return False
    return address.is_loopback or any(address in network for network in LAN)


def _endpoint(base):
    # Never let a model name, toy input or a redirect select a credential destination.
    if not re.fullmatch(r"[!-~]{1,1024}", base) or any(c in base for c in "\\?#%@"):
        raise ValueError("Invalid BABYBOX_AI_BASE_URL")
    parts = urlsplit(base)
    if (parts.scheme not in ("http", "https") or not parts.hostname
            or parts.netloc.endswith(":") or parts.port == 0
            or not re.fullmatch(r"[a-zA-Z0-9.:-]+", parts.hostname)
            or not re.fullmatch(r"(/[a-zA-Z0-9._~-]+)*/?", parts.path)
            or any(s in (".", "..") for s in parts.path.split("/"))
            or parts.path.rstrip("/").endswith("/chat/completions")):
        raise ValueError("Expected an API base URL, without /chat/completions")
    local = _local(parts.hostname)
    if parts.scheme != "https" and not local:
        raise ValueError("Remote AI endpoints require HTTPS")
    return base.rstrip("/") + "/chat/completions", local


@dataclass(frozen=True)
class ChatConfig:
    name: str
    endpoint: str
    model: str
    key_file: Path
    local: bool

    def headers(self):
        if self.local and not self.key_file.is_file():
            return {}
        with self.key_file.open(encoding="ascii") as source:
            key = source.read(514).rstrip("\r\n")
            if source.read(1) or not re.fullmatch(r"[!-~]{1,512}", key):
                raise ValueError("Invalid provider credential")
        return {"Authorization": "Bearer " + key}

    def payload(self, messages, tools):
        base = {"model": self.model, "messages": messages, "tools": tools}
        if self.name == "openai":
            return {**base, "max_completion_tokens": 256, "tool_choice": "auto", "store": False}
        options = {"max_tokens": 256, "temperature": .25}
        if self.name == "ollama":
            return {**base, **options}
        dialect = {"deepseek": {"thinking": {"type": "disabled"}},
                   "qwen": {"enable_thinking": False}}.get(self.name, {})
        return {**base, **options, **dialect, "tool_choice": "auto"}


def chat_config(private, *, provider=None):
    name = provider or ai_provider(private)
    if name == "off":
        return None
    base, model = DEFAULTS[name]
    if name in ("compatible", "ollama"):
        base = os.environ.get("BABYBOX_AI_BASE_URL") or base
    elif name == "deepseek":
        model = os.environ.get("DEEPSEEK_MODEL") or model
    model = os.environ.get("BABYBOX_AI_MODEL") or model
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._:/-]{0,159}", model):
        raise ValueError("Set a valid BABYBOX_AI_MODEL")
    endpoint, local = _endpoint(base)
    return ChatConfig(name, endpoint, model, private/name, local)
