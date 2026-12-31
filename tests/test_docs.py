"""Check multilingual entry points and offline links with the standard library."""
import re
import subprocess
import unittest
from pathlib import Path
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = {
    "English": "README.md",
    "简体中文": "README.zh-CN.md",
    "繁體中文": "README.zh-TW.md",
    "日本語": "README.ja.md",
    "한국어": "README.ko.md",
    "Español": "README.es.md",
    "Français": "README.fr.md",
    "Deutsch": "README.de.md",
    "Português (Brasil)": "README.pt-BR.md",
}
GUIDES = (
    "docs/QUALITY", "docs/DEVICE", "docs/CLOUDFLARE", "docs/INSTALL", "docs/FEATURES", "docs/BUILD", "docs/LEARN", "docs/PRIVACY",
    "tools/VOICES", "tools/studio/LESSONS", "tools/lab/README",
    "tools/reading/README", "tools/studio/backup/README",
    "components/app_speech/README", "THIRD_PARTY",
)


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def links(markdown):
    for line in markdown.splitlines():
        yield from re.findall(r'\]\(([^ )]+)\)', line)
        yield from re.findall(r'<img [^>]*src="([^"]+)"', line)


class DocumentationTests(unittest.TestCase):
    def test_mandarin_wake_phrases(self):
        for guide in (*LANGUAGES.values(), "docs/community.md", "docs/FEATURES.md",
                      "docs/FEATURES.zh-CN.md", "components/app_hello/README.md"):
            with self.subTest(guide=guide):
                page = read(guide)
                self.assertIn("小特小特", page, guide)
                self.assertIn("你好小特", page, guide)

    def test_wake_models(self):
        for guide in ("components/app_speech/README.md", "components/app_speech/README.zh-CN.md"):
            with self.subTest(guide=guide):
                page = read(guide)
                self.assertRegex(page, r"WakeNet9[^\n]*小特小特")
                self.assertRegex(page, r"MultiNet7[^\n]*你好小特")
                for model in ("wn9_xiaotexiaote_tts2", "mn7_cn"):
                    self.assertIn(model, page, guide)

    def test_wake_instructions_distinguish_source_firmware(self):
        for guide in LANGUAGES.values():
            with self.subTest(guide=guide):
                wake = next((line for line in read(guide).splitlines() if "你好小特" in line), "")
                for phrase in ("`main`", "小特小特", "Xiǎotè Xiǎotè", "Nǐ hǎo Xiǎotè"):
                    self.assertIn(phrase, wake, guide)

    def test_boot_message_captions_and_greeting_name_xiaote(self):
        self.assertRegex(read("main/main.c"), r"小特|Xiaote")
        self.assertIn("小特：", read("components/app_hello/captions/caption.c"))
        self.assertIn("我是小特。叫叫我，或者点点小熊吧。", read("tools/studio/prompts.py"))

    def test_language_switcher(self):
        for name, filename in LANGUAGES.items():
            with self.subTest(filename=filename):
                nav = read(filename).splitlines()[0]
                expected = " · ".join(
                    f"**{label}**" if name == label else f"[{label}]({path})"
                    for label, path in LANGUAGES.items()
                )
                self.assertEqual(nav, expected)

    def test_getting_started(self):
        for filename in LANGUAGES.values():
            with self.subTest(filename=filename):
                page = read(filename)
                for token in ("python3 babybox.py", "py babybox.py",
                              "https://127.0.0.1:8845", "parent", "--offline-voice",
                              "LAN_IP", "135", "635", "Piper", "Vosk", "Ollama"):
                    self.assertIn(token, page, f"{filename} needs {token}")
                self.assertTrue(any("PRIVACY" in path for path in links(page)))
                self.assertTrue(any("BUILD" in path for path in links(page)))

    def test_feature_discovery(self):
        for filename in LANGUAGES.values():
            with self.subTest(filename=filename):
                page = read(filename)
                self.assertTrue(any("docs/FEATURES" in p for p in links(page)))
                for phrase in ("打开相册", "记住我最喜欢蓝色", "90", "20", "60"):
                    self.assertIn(phrase, page, f"{filename} needs {phrase}")
                targets = list(links(page))
                for stem in ("DEVICE", "CLOUDFLARE", "INSTALL"):
                    self.assertTrue(any(p.startswith("docs/" + stem) for p in targets))
                self.assertTrue(any(p.endswith("/BabyBox/releases/latest") for p in targets))
                self.assertTrue(any(p.endswith("/BabyBox/archive/refs/heads/main.zip") for p in targets))
                self.assertTrue(any(p.startswith("https://deploy.workers.cloudflare.com/?url=")
                                    and p.endswith("/BabyBox") for p in targets))
                for phrase in ("--local", "requirements-local.txt", "BabyBox-2.0.0.irisfw"):
                    self.assertIn(phrase, page, f"{filename} needs {phrase}")

    def test_child_starts_on_device(self):
        for suffix in ("", ".zh-CN"):
            page = read(f"README{suffix}.md")
            self.assertIn("docs/assets/device-story.png", links(page))
            self.assertLess(page.index("docs/assets/device-story-home.png"), page.index("BabyBox-Lite.html"))
            guide = read(f"docs/QUALITY{suffix}.md")
            self.assertIn("assets/device-story-ending.png", links(guide))
            self.assertIn("2.1.0-dev", guide)

    def test_tour_images(self):
        for filename in LANGUAGES.values():
            with self.subTest(filename=filename):
                page = read(filename)
                sources = list(links(page))
                for image in ("device", "reading", "ramp", "pond", "studio"):
                    self.assertEqual(sources.count(f"docs/assets/{image}.png"), 1)
                for attrs in re.findall(r"<img ([^>]+)>", page):
                    self.assertRegex(attrs, r'alt="[^"]+"')

    def test_install_options(self):
        for filename in ("docs/INSTALL.md", "docs/INSTALL.zh-CN.md"):
            with self.subTest(filename=filename):
                urls = list(links(read(filename)))
                self.assertTrue(any(url.endswith("/releases/latest") for url in urls))
                self.assertTrue(any(url.endswith(".zip") for url in urls))

    def test_default_and_legacy_english_entry(self):
        self.assertIn("### Try Studio", read("README.md"))
        self.assertIn("docs/assets/cover-global.png", read("README.md"))
        self.assertIn("README.md", links(read("README_EN.md")))

    def test_guide_switches(self):
        for stem in GUIDES:
            with self.subTest(stem=stem):
                english, chinese = stem + ".md", stem + ".zh-CN.md"
                self.assertIn(Path(chinese).name, links(read(english)[:600]))
                self.assertIn(Path(english).name, links(read(chinese)[:600]))

    def test_repository_links(self):
        names = subprocess.check_output(
            ["git", "ls-files", "-c", "-o", "--exclude-standard", "-z"], cwd=ROOT
        ).decode().split("\0")
        files = frozenset(filter(None, names))
        for name in sorted(files):
            if not name.endswith(".md"):
                continue
            for target in links(read(name)):
                url = urlsplit(target)
                if url.scheme or url.netloc:
                    continue
                dest = ROOT / name
                if url.path:
                    dest = (dest.parent / unquote(url.path)).resolve()
                relative = dest.relative_to(ROOT).as_posix()
                if not url.path or url.path.endswith("/"):
                    self.assertTrue(dest.exists(), f"{name} → {target}")
                else:
                    self.assertIn(relative, files, f"{name} → {target}")
                if url.fragment and relative.endswith(".md"):
                    anchors = [
                        re.sub(r"[^\w -]", "", title.lower()).replace(" ", "-")
                        for title in re.findall(r"^#+ +(.+)$", read(relative), re.M)
                    ]
                    self.assertIn(unquote(url.fragment), anchors, f"{name} → {target}")


if __name__ == "__main__":
    unittest.main()
