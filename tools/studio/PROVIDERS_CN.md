# BabyBox · 对话和语音识别

[English](PROVIDERS.md) · [应用指南](../../README.zh-CN.md)

离线实验、媒体管理和内置语音无需申请 AI 密钥。要用普通话和小特对话，可以分别选择**语音识别、对话模型、语音合成**。识别负责听懂孩子说的话，模型生成回答，合成负责朗读。只启用本地朗读不会自动启用识别或聊天。

## 选择对话服务

在 Studio 容器环境中设置 `BABYBOX_AI_PROVIDER`，必要时用 `BABYBOX_AI_MODEL` 覆盖模型名。把密钥分别写入私有挂载目录内的单行文件，容器内路径为 `/run/xiaote/`。文件只含密钥，不带引号或 `Bearer` 前缀。不要将密钥写进仓库、固件、环境示例或问题报告。

| 选择 | 默认模型 | 密钥文件 | 适用场景 |
| --- | --- | --- | --- |
| `off` | 关闭 | 无 | 只用本地功能，不调用对话模型 |
| `ollama` | `qwen2.5:7b` | 本地可省略 `ollama` | [自托管模型](https://docs.ollama.com/api/openai-compatibility) |
| `deepseek` | `deepseek-flash` | `deepseek` | [DeepSeek](https://api-docs.deepseek.com/) |
| `openai` | `gpt-4.1-mini` | `openai` | [OpenAI Chat Completions](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create) |
| `qwen` | `qwen-plus` | `qwen` | [阿里云百炼北京地域](https://help.aliyun.com/zh/model-studio/compatibility-of-openai-with-dashscope/) |
| `compatible` | 必须指定 | `compatible`，本地可省略 | 自选支持 OpenAI Chat Completions 与工具调用的服务 |

新安装没有密钥时关闭云对话。兼容旧版时，未设置或留空的变量会根据已有 `deepseek` 和 `speech` 文件分别选择 DeepSeek 和豆包识别。要停用旧配置，明确设置两个开关为 `off` 并重建容器。`BABYBOX_AI_MODEL` 优先于旧版 `DEEPSEEK_MODEL`。环境变量变更后重新创建容器以应用选择。

## 示例 A · 在同一网络运行本地对话

在运行 [Ollama](https://ollama.com/library/qwen2.5) 的主机上安装所选模型，确认 Studio 可以访问该主机。若两个容器在同一个受信任的 Docker 网络，且模型服务名为 `ollama`，可使用下面的设置。

```dotenv
BABYBOX_AI_PROVIDER=ollama
BABYBOX_AI_MODEL=qwen2.5:7b
BABYBOX_AI_BASE_URL=http://ollama:11434/v1
BABYBOX_ASR=vosk
```

地址默认指向 Studio 自身的 `127.0.0.1:11434`。Docker Desktop 访问宿主机可用 `http://host.docker.internal:11434/v1`。本地示例还要安装下方的识别模型、使用本地朗读并配对支持 Studio 对话的固件。不要将模型端口直接公开到互联网。请先在本机预热模型，确保回复能在 12 秒模型调用时限内完成。

## 示例 B · 云模型和本地识别

```dotenv
BABYBOX_AI_PROVIDER=openai
BABYBOX_AI_MODEL=gpt-4.1-mini
BABYBOX_ASR=vosk
```

将 OpenAI 密钥单独写入 `openai` 文件。要改用百炼专属域名或其他兼容接口，设置 `BABYBOX_AI_PROVIDER=compatible`，把该供应商的密钥放入 `compatible`，并设置模型名及 `BABYBOX_AI_BASE_URL`。仅填写 API 根路径，例如 `https://models.example.org/v1`。Studio 会追加 `/chat/completions`。更换地址时同步更换密钥。远程地址必须使用 HTTPS。固定云选项忽略自定义基址，不跟随重定向，不使用其他提供商的密钥。

## 本地语音识别

1. 在 Studio 运行环境安装 [Vosk](https://pypi.org/project/vosk/0.3.45/)。Linux x86-64 或 ARM64 使用 `vosk==0.3.45`。在 macOS 本地开发可使用 `vosk==0.3.44`。
2. 在项目根目录运行 `python3 tools/models.py --dir build-local/private --asr`，即可下载或校验普通话模型。将 `build-local/private` 换成实际挂载到 `/run/xiaote` 的宿主机目录。加 `--piper` 可同时安装本地朗读模型，加 `--cache build-local/cache --offline` 可完全断网使用已备好的缓存。详见[语音指南](../VOICES.zh-CN.md)。
3. 确认容器能读到 `/run/xiaote/vosk-model/am/final.mdl`。设置 `BABYBOX_ASR=vosk`，重建 Studio 容器。服务只加载显式提供的本地目录。
4. 用测试语句验证识别，再检查意图与回放。关闭识别用 `BABYBOX_ASR=off`。豆包识别须明确选择 `doubao` 并提供 `speech` 密钥。豆包定制朗读另需私有的 `speaker` 文件，或供本地生成工具使用的 `BABYBOX_DOUBAO_SPEAKER`。

手动安装时，从 [Vosk 模型目录](https://alphacephei.com/vosk/models) 获取 [中文小模型 0.22](https://alphacephei.com/vosk/models/vosk-model-small-cn-0.22.zip)。模型约 42 MB，官方标注 Apache-2.0。本次测试包 SHA-256 为 `3af8b0e7e0f835ae9d414ce5df580237a3cfb08d586c9fbbb0f7ff29ad5b14ba`。解压至私有目录内的 `vosk-model`。

## 数据与故障边界

- Studio 的对话模型会收到本轮文本、最多三轮上下文及按需返回的工具结果。云端语音识别还会接收麦克风片段。请在启用前确认用户知情、服务条款、数据保留和计费。家庭留言转写单独受 `STUDIO_VOICE_TRANSCRIPTS` 控制。
- Studio 不会在服务失败时自动切换到其他提供商。旧固件可能含独立云端直连路径，离线部署还应核对固件设置。旧版兼容服务的模型配置独立于这里的 Studio 对话接口。
- 无法对话时，依次检查配对、服务模式、密钥文件可读性、模型是否支持工具、地址是否可达和响应时间。每轮最多四次模型调用。超时、格式错误或未授权的动作不会触发自动切换。请勿在工单附上儿童语音、原始日志或配置文件。
