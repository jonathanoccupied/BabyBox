# Contributing to BabyBox · 一起做 BabyBox

Start with one small change, such as a character card, an experiment or a setup step. Describe what happens now, what a child could try, how to observe the result and how a parent could help. Use synthetic examples only.

从一张字卡、一个实验问题或一条安装说明开始。说清现状、孩子能做什么、如何观察结果，以及家长怎样参与。请用虚构示例，避免透露孩子的身份或家庭情况。

## Translations · 多语言指南

[README.md](README.md) is the English default. Follow the naming and language bar in [README.zh-CN.md](README.zh-CN.md). Translate the explanations and image descriptions. Keep commands, paths, Chinese menu labels and Mandarin examples intact, with translations alongside. For a new language, update every README language bar and `LANGUAGES` in [the documentation tests](tests/test_docs.py).

默认入口是英文 [README.md](README.md)。请参照[简体中文首页](README.zh-CN.md)的命名和语言栏，翻译说明和图片描述。保留命令、路径、中文菜单和普通话示例，在原文旁加译文。新增语言时，同步更新各语言首页的语言栏和[文档测试](tests/test_docs.py)中的 `LANGUAGES`。

## Checks · 验证改动

Reproduce the problem and write a failing test first. Run these checks from the application root.

先复现问题并写出失败的测试。在应用根目录执行以下命令。

```sh
python3 tests/test_docs.py
python3 tests/test_bootstrap.py
python3 tests/test_workspace.py
```

- **Studio** — See [CI](.github/workflows/checks.yml) for dependencies and commands. Optional browser tests use Playwright and Chromium.
- **Device** — Use a [separate SDK workspace](docs/BUILD.md). On macOS, install Xcode Command Line Tools and run `sh tests/run.sh`. For touch or graphics changes, also run the native simulator and follow the arguments in `tests/lab_touch.py` and `tests/reading_touch.py`. Say whether you tested on hardware.
- **Media** — Include sources, licenses and steps to regenerate new assets. See the [voice guide](tools/VOICES.md) for course changes. Review staged files, including binaries. Keep private firmware out of Git.

- **工作台** — 依赖和命令见 [CI](.github/workflows/checks.yml)。可选的浏览器测试需要 Playwright 和 Chromium。
- **设备** — 使用[独立 SDK 工作区](docs/BUILD.zh-CN.md)。在 macOS 安装 Xcode Command Line Tools 后执行 `sh tests/run.sh`。触控或图形改动还需运行原生模拟器，按 `tests/lab_touch.py` 和 `tests/reading_touch.py` 的参数验证。请注明是否测试过真机。
- **素材** — 注明来源、许可和再生成方法。维护课程前请阅读[声音指南](tools/VOICES.zh-CN.md)。提交前检查所有暂存文件，包括二进制文件。不要提交私有固件。

## Community · 交流与许可

Respect each child’s pace. Be kind and specific. Discrimination, harassment and sharing private information are prohibited. Follow the [security policy](SECURITY.md) for risks involving a child’s identity, voice or safety. Contributions follow the [project license](LICENSE) and [third-party terms](THIRD_PARTY.md).

请友善、具体地交流，尊重每个孩子的学习节奏。禁止歧视、骚扰和公开他人隐私。涉及儿童身份、语音或安全风险的问题按[安全政策](SECURITY.md)处理。贡献遵循[项目许可](LICENSE)及相关[第三方条款](THIRD_PARTY.zh-CN.md)。
