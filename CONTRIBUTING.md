# 一起做 BabyBox · Contributing

第一次参与可以从一张字卡、一个实验问题或一条安装说明开始。为一种具体的学习场景提出修改，描述孩子能做什么、怎样观察结果、家长怎样参与。不要记录孩子的真实身份或家庭情况。

## 验证改动

1. 使用[独立 SDK 工作区](docs/BUILD.md)。复现问题，先写失败的测试。小而独立的变更更容易审查。
2. 在应用根目录执行 `python3 tests/test_bootstrap.py` 与 `python3 tests/test_workspace.py`。工作台依赖与命令见 [CI](.github/workflows/checks.yml)。安装 Playwright 与 Chromium 可运行可选浏览器用例。
3. macOS 安装 Xcode Command Line Tools 后运行 `sh tests/run.sh`。触控或图形变化还需运行原生模拟器，按 `tests/lab_touch.py`、`tests/reading_touch.py` 的参数验证。硬件行为请标明是否真机测试。
4. 新增素材应有来源、许可与再生成方法。维护课程时阅读[读音和素材](tools/VOICES.md)。提交前检查所有暂存内容与二进制文件。不要提交生成的私有固件。

请使用友善、具体的语言，尊重不同孩子的学习节奏。禁止歧视、骚扰和公开他人隐私。涉及儿童身份、语音或安全风险的问题按[安全政策](SECURITY.md)处理。

**English.** Start with one small, testable change. Describe the learning goal, the previous behavior and what you tried. Use synthetic fixtures only. Include provenance for new media. Run the relevant checks above and state which devices you tested. Keep discussions welcoming. Contributions follow the project license and any applicable third-party terms.
