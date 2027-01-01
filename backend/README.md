# Chatkrox 后端

Python aiohttp 服务，一套进程同时提供：

- 网页 / 手机 **PCM WebSocket**：`/voice`（原网页路径）
- ESP32 设备 **Opus WebSocket**：`/chatkrox/v1/voice/`
- 设备注册、六位码绑定、网页提交激活码
- 账号、激活码、记忆、配额、联网搜索、用量统计

提示词层（`SANDBOX_NOTE` + `SYSTEM_PROMPT`）、多轮上下文（40 条）、跨会话记忆、搜索工具全部在
`src/voice_ws.py`。网页与设备共用同一个 `Session` 主链路，只是音频编码和事件格式不同。

## 目录

```
backend/
  pyproject.toml
  src/
    local_miaoda_bridge.py   入口：读环境变量、挂路由、启动（LiveKit 路径可选）
    voice_ws.py              主链路：VAD / TinyASR（SenseVoice/Whisper 回退）/ DeepSeek / MiniMax / 记忆 / 搜索 / 提示词
    device_api.py            设备 v1：bootstrap / bind 页 / activate 兼容 / Opus WS / 设备 VAD / 统计日志
    devices.py               设备注册表（devices.json：身份、六位码、设备 token）
    accounts.py              账号、激活、记忆、每日配额、指标
    bridge_config.py         环境变量解析
    bridge_security.py       Host / Origin / 访问口令 / 限流
    minimax_tts.py           MiniMax 适配（LiveKit 路径用）
    persona.py  agent.py  local_voice_test.py
    device_bind.html         网页绑定页
```

## 安装

Python 3.10–3.14（本项目在 3.12 上跑）。

```bash
cd backend
pip install -e .
```

核心依赖有 `openai`、`edge-tts`、`aiohttp`、`av`、`numpy`；默认识别后端 TinyASR 需要
`pip install -e ".[tinyasr]"`（`tinyasr>=0.2.0`，Python 3.12+）。`sherpa-onnx` 仍保留给
SenseVoice 回退路径；`local_miaoda_bridge.py` 在 import 阶段不强制依赖 LiveKit / faster-whisper；
需要旧的 `/token`（LiveKit 房间）时再装：

```bash
pip install -e ".[livekit,whisper]"
```

没有装 LiveKit 时 `/token` 返回 `503 {"error":"livekit_unavailable"}`，其余接口正常。

### 识别模型

默认 `ASR_BACKEND=tinyasr`，使用 [TinyASR](https://huggingface.co/TelegramMessenger/TinyASR)
（[dkaraush/tinyasr](https://github.com/dkaraush/tinyasr) 引擎）的简体中文 INT4 语言包：
`zh.tzf.gz`（35.5 MiB）+ `silero_vad.onnx.gz`（1.8 MiB）。模型文件不随仓库分发，放到本地后用
`TINYASR_MODEL` / `TINYASR_VAD` 指向；`TINYASR_LANGUAGE` 默认 `zh-Hans`（繁体包用 `zh-Hant`）。
Python 绑定来自 PyPI `tinyasr==0.2.0`（要求 Python 3.12+；官方 wheel 覆盖 Linux x86_64 与 macOS arm64，
Windows 需要用 Rust 工具链从源码构建，本项目 Windows 部署即如此安装）。

获取与校验（SHA-256）：

- `zh.tzf.gz`：37,248,441 字节，`5c381dab6ed388ac485c957835e3fe0d67edaebf00c98163b0666dabab478eea`
- `silero_vad.onnx.gz`：1,936,861 字节，`4f4fd094f7d05a852d037c5c190c91fd2c0b87047f4f788da63ad7322e7fbc13`

```bash
hf download TelegramMessenger/TinyASR models/zh.tzf.gz models/silero_vad.onnx.gz --local-dir ./tinyasr
```
（国内可把域名换成 `hf-mirror.com`；上游 `tinyasr` 的 `models.json` 指向
`raw.githubusercontent.com/dkaraush/tinyasr/<commit>/models/`，内容相同。）

#### 为什么换 TinyASR（与旧模型对比）

| 对比项 | TinyASR 中文包（新默认） | SenseVoice-Small int8 ONNX（旧默认） | Whisper-base（旧回退） |
| --- | --- | --- | --- |
| 体积 | 35.5 MiB 压缩包（INT4 Zipformer） | 228 MB ONNX + tokens | 138.5 MB（faster-whisper int8） |
| 官方中文基准 | 简中 FLEURS WER 10.0、Common Voice 17 WER 13.1；繁中 FLEURS WER 9.0 | 无同口径公开数字 | 无同口径公开数字 |
| 本机 TTS 小样（4 句，16k 单声道） | CER 4.65%，0.29 s/句 | CER 4.65%，0.29 s/句 | CER 10.16%，1.63 s/句 |
| 自带能力 | Silero VAD、标点、时间戳、断句、流式与二次完整上下文、tinylid 语种识别 | 标点、ITN、情感、50+ 语种 | 多语种；base 中文标点/数字不稳定 |
| 内存（上游标称） | 约 100–120 MiB | 未测（ONNX Runtime 加载 228 MB 权重） | 未测 |
| 许可 | 引擎/Python 绑定/模型按发行包 `NOTICE.md` 为 GPL-3.0-or-later（HF 模型卡标 apache-2.0，口径不一致，按更保守的 GPL-3.0-or-later 处理） | 上游模型许可单独获取 | MIT |

**选型理由**：相对旧 README 的 Whisper-base 路径，TinyASR 更准（小样 CER 4.65% 对 10.16%）、
平均快约 5.6 倍，且自带标点、VAD 和断句；相对线上原来的 SenseVoice-Small，本机小样准确率持平
（同文同错）、单句延迟相当，但模型体积小约 6.4 倍、内存更低，一个 35.5 MiB 中文包即可运行，
需要繁体或其它语种时换对应语言包即可（75 种语言 / 38 个包）。这也是把 TinyASR 设为默认、
SenseVoice 与 Whisper 保留为回退的原因。

> 说明：以上 TTS 小样只是部署机冒烟，不代表所有场景；公开基准里 TinyASR 的简体中文
> FLEURS WER 为 10.0（Apple Speech 9.2），并不是全面碾压大模型，嘈杂环境的真实准确率
> 仍需以实际录音评估为准。CER 计算未做数字/汉字数字归一，三个模型同样计入。

回退：`ASR_BACKEND=sensevoice` + `SENSEVOICE_ONNX_DIR`（`model.int8.onnx` + `tokens.txt`，约 228 MB，
来自 `csukuangfj/sherpa-onnx-sense-voice-zh-en-ja-ko-yue-2024-07-17`）；或 `ASR_BACKEND=whisper` +
`WHISPER_MODEL`。TinyASR 缺模型或转写失败时，代码会记录日志并回退到 Whisper。

## 运行

环境变量样例（`start-backend.ps1` 里的实际值不包含任何 Key）：

```bash
export VOICE_PUBLIC_MODE=1
export VOICE_TRANSPORT=ws                    # 不启用 LiveKit 路径
export VOICE_ACCESS_KEY=...                  # 48 位以上随机串
export VOICE_API_HOST=voice.example.com:8787
export VOICE_EXTRA_HOSTS=voice.example.com:8787,www.voice.example.com:8787
export VOICE_ALLOWED_ORIGINS=https://voice.example.com:8787
export VOICE_PRESET_FILE=$PWD/../deploy/preset.json
export VOICE_CODES_FILE=$PWD/../deploy/activation_codes.txt
export VOICE_STATE_DIR=$PWD/../deploy/state
export ASR_BACKEND=tinyasr
export TINYASR_MODEL=/path/to/tinyasr/zh.tzf.gz
export TINYASR_VAD=/path/to/tinyasr/silero_vad.onnx.gz
export TINYASR_LANGUAGE=zh-Hans
# 回退模式：ASR_BACKEND=sensevoice + SENSEVOICE_ONNX_DIR，或 ASR_BACKEND=whisper + WHISPER_MODEL
export DEEPSEEK_MODEL=deepseek-chat
export VOICE_DEVICE_VAD_FLOOR=0.004           # 设备专用 VAD
export VOICE_DEVICE_VAD_MULT=1.5
python src/local_miaoda_bridge.py
```

其它可选项：`VOICE_PRESET_FILE`、`DEEPSEEK_TOOL_MODEL`、`TTS_SPEED`、
`VOICE_DAILY_TURNS`（默认 200）、`VOICE_TRIAL_TURNS`（默认 30）、`VOICE_DEVICE_VAD_*`、
`VOICE_SILENCE_HANG_S`（VAD 判停静音阈值，默认 1.2 秒）、`VOICE_UTTERANCE_SETTLE_S`
（多段合并的静默窗口，默认 0.8 秒；期间再次开口会并回同一句）。

### 不进仓库的文件

以下文件放在部署机本地，**不要提交**：

- `preset.json`：`deepseekKey`、`minimaxKey`、`tavilyKey`（可选）、`voice`、`model`、`engine`
- `activation_codes.txt`：一行一个激活码
- `state/`：`accounts.json`、`devices.json`、`chat_history.json`、`history.db`、
  `metrics.jsonl`、`memory/*.json`
- 任何日志、TLS 证书与私钥

`preset.json` 示例：

```json
{
  "deepseekKey": "sk-...",
  "minimaxKey": "...",
  "tavilyKey": "tvly-...",
  "voice": "moss_audio_...",
  "model": "speech-2.8-turbo",
  "engine": "minimax"
}
```

## 接口

| 方法 | 路径 | 认证 | 说明 |
| --- | --- | --- | --- |
| GET | `/voice` | 首帧 `access` | 网页 PCM WS（16k 上行 / 24k 下行） |
| POST | `/activate` | 激活码 | 激活码换账号 ID，不返回 Key |
| GET/POST | `/memory` | Bearer | 记忆读写 |
| GET/POST | `/account` | Bearer | 身份、今日用量；POST 保存 persona |
| GET | `/stats` | Bearer | 延迟分位、错误统计 |
| GET | `/history` | Bearer | 账号共享聊天记录（网页 + ESP32） |
| POST | `/minimax/voices` | Bearer | 音色查询 |
| GET | `/health` | Bearer | 健康检查 |
| POST | `/chatkrox/v1/device/bootstrap/` | Device-Id/Client-Id/X-Device-Secret | 设备登记：返回六位码或 WS 配置 |
| POST | `/chatkrox/v1/device/bootstrap/activate` | 同上 | 旧固件兼容入口（202 waiting / 200 {}） |
| GET/POST | `/chatkrox/bind` | 无（页面） | 绑定页 / 提交激活码 + 六位码 |
| GET | `/chatkrox/v1/voice/` | `Authorization: Bearer <设备 token>` + Device-Id/Client-Id | ESP32 Opus WS |

### 设备协议要点

- 握手 `hello`，服务端回 `version:1`、非空 `session_id`、下行 `24 kHz / 60 ms / mono`
- 二进制 = 一个完整原始 Opus 包；上下行都是 60 ms
- `listen/start` (auto/manual) / `listen/stop` / `listen/detect` / `abort` / `goodbye`
- 事件：`stt` → `llm(emotion=thinking)` → `tts start` → 每句 `tts sentence_start` → 音频 → `tts stop`
- `X-Device-Secret` 只存哈希；设备 token 按设备签发；`/activate` 的全局口令不发给设备
- 设备不需要输入 Key、音色、模型；账号、配额、记忆、音色从服务端账号读取

设备路由跳过浏览器访问口令，但仍经过限流。网页 `/voice` 与 `/activate` 行为不变。

### VAD

网页 PCM：`SILENCE_HANG_S=1.0`、`MIN_SPEECH_S=0.3`、门限 `max(0.012, noise × 2.4)`，
先更新噪声再算门限（网页电平高，足够稳定）。

设备 Opus：`DeviceSession` 设为 `vad_device=True`，门限在更新噪声**之前**计算，
候选语音帧不再把噪声抬上去，门限 `max(VOICE_DEVICE_VAD_FLOOR, noise × VOICE_DEVICE_VAD_MULT)`。
默认 `0.004 / 1.5`。真机 AFE 输出电平比浏览器麦克风低，旧的先更新噪声逻辑会把
RMS 300–680 的语音吞掉（已复现）。环境变量可调，不需要改代码。

### 诊断日志

设备连接每秒输出一行聚合统计（不含音频、凭证、完整设备标识；`conn` 为 6 位随机）：

```
/device stat conn=982c12 t=01:21:46 recv=53 dec_ok=53 dec_fail=0 pcm_s=3.18 \
  rms=0.0009 rms_int=29 peak=978 noise=0.0060 gate=0.0090 \
  speaking=0 silence=0.00 seg=1 asr=1 stt=1 tts=0
```

`recv/dec_ok/dec_fail/pcm_s` 是累计值，`rms/rms_int/peak` 是过去 1 秒窗口，
`noise/gate/speaking/silence` 是当前状态，`seg/asr/stt/tts` 是累计次数。

## 部署注意

- 反代需把 `/chatkrox/*` 转给后端（否则会被静态首页兜底成 200 HTML）
- `/chatkrox/bind` 的 GET 是页面，POST 是 JSON 接口
- 建议 `VOICE_TRANSPORT=ws` 显式关闭 LiveKit 路径，除非真的用 `/token`
- 设备密钥、激活码、状态文件都只留在部署机
