# BabyBox · Chat and speech recognition

[简体中文](PROVIDERS_CN.md) · [Application guide](../../README.md)

The lab, media library and built-in voice prompts work without AI keys. For conversational use, configure speech recognition, chat and speech synthesis independently. Local speech synthesis alone does not enable recognition or chat.

## Choose a chat provider

Set `BABYBOX_AI_PROVIDER` in the Studio container. Override the model with `BABYBOX_AI_MODEL` when needed. Keep one credential per file under the private mount at `/run/xiaote/`. Use a single line without quotes or a Bearer prefix. Keep credentials out of repositories, firmware, examples and bug reports.

| Provider | Default model | Key file | Reference |
| --- | --- | --- | --- |
| `off` | Disabled | None | No model requests |
| `ollama` | `qwen2.5:7b` | `ollama`, optional locally | [Ollama](https://docs.ollama.com/api/openai-compatibility) |
| `deepseek` | `deepseek-flash` | `deepseek` | [DeepSeek](https://api-docs.deepseek.com/) |
| `openai` | `gpt-4.1-mini` | `openai` | [OpenAI Chat Completions](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create) |
| `qwen` | `qwen-plus` | `qwen` | [Alibaba Cloud Beijing](https://www.alibabacloud.com/help/en/model-studio/compatibility-of-openai-with-dashscope) |
| `compatible` | Required | `compatible`, optional locally | An OpenAI Chat Completions endpoint with tool support |

A fresh installation without keys leaves cloud chat and recognition off. When provider variables are unset or empty, existing `deepseek` and `speech` files retain DeepSeek chat and Doubao recognition respectively. Explicitly set both variables to `off` to disable them. `BABYBOX_AI_MODEL` takes precedence over the legacy `DEEPSEEK_MODEL`. Recreate the container after changing its environment.

## Run a local conversation

Install a [tool-capable model](https://ollama.com/library/qwen2.5) on an Ollama host reachable from Studio. For containers sharing a trusted Docker network with an Ollama service named `ollama`, use the following configuration.

```dotenv
BABYBOX_AI_PROVIDER=ollama
BABYBOX_AI_MODEL=qwen2.5:7b
BABYBOX_AI_BASE_URL=http://ollama:11434/v1
BABYBOX_ASR=vosk
```

The default address targets Studio's own `127.0.0.1:11434`. On Docker Desktop use `http://host.docker.internal:11434/v1` to reach a host model. Install the recognition model below, choose local speech synthesis and pair firmware with Studio chat support. Keep the model port private. Warm up the model before testing the eight-second conversation budget.

## Combine cloud chat with local recognition

```dotenv
BABYBOX_AI_PROVIDER=openai
BABYBOX_AI_MODEL=gpt-4.1-mini
BABYBOX_ASR=vosk
```

Save the OpenAI key in `openai`. For a different service or a dedicated Alibaba Cloud workspace, select `compatible`, place its key in `compatible` and set the model and `BABYBOX_AI_BASE_URL`. Enter the API root, such as `https://models.example.org/v1`. Studio appends `/chat/completions`. Replace the key whenever you change the endpoint. Remote endpoints require HTTPS. Named cloud providers ignore custom base URLs, do not follow redirects and only read their own credentials.

## Set up local speech recognition

1. Install [Vosk](https://pypi.org/project/vosk/0.3.45/) in Studio. Use `vosk==0.3.45` on Linux x86-64 or ARM64 and `vosk==0.3.44` for local development on macOS.
2. From the project root, run `python3 tools/models.py --dir build-local/private --asr` to download or verify the Mandarin model. Replace `build-local/private` with the host directory mounted at `/run/xiaote`. Add `--piper` to install local synthesis as well, or `--cache build-local/cache --offline` to use a prepared cache without network access. See [the voice guide](../VOICES.md).
3. Check that Studio can read `/run/xiaote/vosk-model/am/final.mdl`. Set `BABYBOX_ASR=vosk` and recreate Studio. Only the supplied local model directory is loaded.
4. Verify a test phrase before testing commands and playback. To disable recognition set `BABYBOX_ASR=off`. For Doubao recognition use `doubao` and supply the private `speech` file. Custom Doubao synthesis also needs a private `speaker` file or `BABYBOX_DOUBAO_SPEAKER` for local generation tools.

For manual installation, download the [small Chinese model 0.22](https://alphacephei.com/vosk/models/vosk-model-small-cn-0.22.zip) from the [Vosk catalogue](https://alphacephei.com/vosk/models). It is approximately 42 MB and listed under Apache-2.0. The tested archive has SHA-256 `3af8b0e7e0f835ae9d414ce5df580237a3cfb08d586c9fbbb0f7ff29ad5b14ba`. Extract into the private `vosk-model` directory.

## Data and troubleshooting

- The chat provider receives the current text, up to three recent exchanges and selected tool results. Cloud recognition also receives microphone clips. Review consent, retention policies and costs before enabling cloud services. Recording transcription has a separate `STUDIO_VOICE_TRANSCRIPTS` switch.
- Studio does not switch providers on failure. Older firmware may have direct cloud access. Check its settings before relying on an offline configuration. The legacy compatibility service has its own model settings.
- Check pairing, selected services, key file permissions, tool support, connectivity and latency. Studio permits up to four model requests per turn. Use synthetic samples in bug reports and keep raw logs, configuration files and children's voices private.
