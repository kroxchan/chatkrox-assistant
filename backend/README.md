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
    voice_ws.py              主链路：VAD / SenseVoice / DeepSeek / MiniMax / 记忆 / 搜索 / 提示词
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

核心依赖只有 `sherpa-onnx`、`openai`、`edge-tts`、`aiohttp`、`av`、`numpy`。
`local_miaoda_bridge.py` 在 import 阶段不再强制依赖 LiveKit / faster-whisper；
需要旧的 `/token`（LiveKit 房间）时再装：

```bash
pip install -e ".[livekit,whisper]"
```

没有装 LiveKit 时 `/token` 返回 `503 {"error":"livekit_unavailable"}`，其余接口正常。

### 识别模型

`sherpa-onnx` 的 SenseVoice int8 ONNX（`model.int8.onnx` + `tokens.txt`，约 228 MB），
从 `csukuangfj/sherpa-onnx-sense-voice-zh-en-ja-ko-yue-2024-07-17` 取。目录由
`SENSEVOICE_ONNX_DIR` 指定。默认 `ASR_BACKEND=sensevoice`。

## 运行

环境变量样例（`start-backend.ps1` 里的实际值不包含任何 Key）：

```bash
export VOICE_PUBLIC_MODE=1
export VOICE_TRANSPORT=ws                    # 不启用 LiveKit 路径
export VOICE_ACCESS_KEY=...                  # 48 位以上随机串
export VOICE_API_HOST=chatkrox.top:34173
export VOICE_EXTRA_HOSTS=chatkrox.top:34173,www.chatkrox.top:34173,voice.chatkrox.top:34173
export VOICE_ALLOWED_ORIGINS=https://chatkrox.top:34173
export VOICE_PRESET_FILE=$PWD/../deploy/preset.json
export VOICE_CODES_FILE=$PWD/../deploy/activation_codes.txt
export VOICE_STATE_DIR=$PWD/../deploy/state
export SENSEVOICE_ONNX_DIR=/path/to/sensevoice-onnx
export ASR_BACKEND=sensevoice
export DEEPSEEK_MODEL=deepseek-chat
export VOICE_DEVICE_VAD_FLOOR=0.004           # 设备专用 VAD
export VOICE_DEVICE_VAD_MULT=1.5
python src/local_miaoda_bridge.py
```

其它可选项：`VOICE_PRESET_FILE`、`DEEPSEEK_TOOL_MODEL`、`TTS_SPEED`、
`VOICE_DAILY_TURNS`（默认 200）、`VOICE_TRIAL_TURNS`（默认 30）、`VOICE_DEVICE_VAD_*`。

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
