# BabyBox · 对话和语音识别

[English](PROVIDERS.md) · [应用指南](../../README.zh-CN.md)

离线实验、媒体管理和内置语音无需申请 AI 密钥。要用普通话和小特对话，可以分别选择**语音识别、对话模型、语音合成**。识别负责听懂孩子说的话，模型生成回答，合成负责朗读。只启用本地朗读不会自动启用识别或聊天。

## 三步检查，无需配对

在 Docker 工作台打开 **使用指南 → 检查本地服务**。上方列出当前配置，检查后才会显示每一步的实际结果和耗时。页面不会打开麦克风、读家庭素材、保存对话或对盒子发出指令。外部服务跳过。切换预设后可以单独[试听](../VOICES.zh-CN.md)。

| 步骤 | 实际验证 | 没通过时 |
| --- | --- | --- |
| 听懂 | Vosk 载入本地模型，识别固定合成录音“打开相册”，核对整句 | 先确认使用离线镜像并重建，再检查模型文件、读取权限和 ARM64 环境的 libatomic1 |
| 回答 | 仅对指向本机或局域网的 Ollama 或兼容端点检查图片菜单工具调用与独立短答，不执行工具 | 确认模型已加载，支持 Chat Completions 与工具调用，两次请求合计需在 12 秒内完成 |
| 朗读 | 用当前本地引擎、说话人和预设合成一句话，确认得到非静音音频 | 检查 FFmpeg、eSpeak NG 或 Piper 模型和依赖。再实际试听 |

请先确认配置的本地端点可信、不会把请求转发给外部。检测用固定的测试文字和工具定义，若为本地端点配置了密钥，会按正常请求认证。检查会显示每个环节的独立状态。耗时不含真机唤醒和扬声器播放。停止检查只停止浏览器继续等待与发送后续检查，无法撤回已发出的请求。Python `--local` 演示不提供语音自检。

## 云识别和费用

1. 默认关闭云语音。仅有 `speech` 文件不会启用识别。若选择豆包，先确认使用许可、数据保留和费用，再把密钥单独存放于家庭工作台私有目录的 `speech` 文件。保留原来的 `--lan` 和地址，显式选择 `--asr doubao` 或 `--voice doubao`。朗读还需授权的 `speaker`。仅直接部署容器时，用 `BABYBOX_ASR=doubao` 或 `BABYBOX_VOICE=doubao` 代替这两个选项。
2. 默认只把设备标为整句的指令交给豆包识别。配对设备可能仍向家庭工作台发送累计的语音片段，工作台不会将其继续转发。旧固件对整句没有 `X-Toy-Final: 1` 标记，建议先升级。确需兼容旧版或使用云端实时字幕时，显式设置 `BABYBOX_CLOUD_PREVIEWS=1` 并重新创建容器。同一句可能多次提交，增加音频披露和计费风险。
3. 家庭留言自动转写是另一项权限。选择云识别且设置 `STUDIO_VOICE_TRANSCRIPTS=1` 后，工作台可把待转写的留言分段发送给豆包。关闭该权限请设为 `0`。关闭识别用 `--asr off`，关闭云朗读可用 `--voice espeak`。同步备份、云识别、云朗读和模型对话各自控制。重新创建后，在 **使用指南 → 家庭隐私** 核对状态。关闭不能撤回此前已发送的请求。工作台没有自动费用上限。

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

新安装没有密钥时关闭云对话。直接运行旧版服务时，未设置或留空的对话变量仍可根据已有 `deepseek` 文件选择 DeepSeek。启动器和随附 Compose 默认显式关闭对话。要停用旧配置，明确设置两个开关为 `off` 并重建容器。`BABYBOX_AI_MODEL` 优先于旧版 `DEEPSEEK_MODEL`。环境变量变更后重新创建容器以应用选择。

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
