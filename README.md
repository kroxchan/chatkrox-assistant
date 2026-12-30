# Chatkrox Assistant

Chatkrox 是一个实时语音助手：网页/安卓 App 和 ESP32 桌面设备用**同一个账号**聊天，共享会话上下文、记忆、人设和用量。

<p align="center">
  <img src="docs/images/chatkrox-devices.jpg" alt="两台 Chatkrox ESP32-S3 开发板实机" width="620">
</p>

[ESP32 固件 v1.0.0](https://github.com/kroxchan/chatkrox-assistant/releases/tag/device-v1.0.0) · [后端文档](backend/README.md) · [部署与刷写](docs/deployment.md) · [健康提醒固件](docs/health-firmware.md) · [开发记录](docs/development-history.md)

## 架构

```text
网页 / 手机 App                       ESP32-S3 开发板
  PCM 16k 上行、24k 下行                Opus 16k 上行、24k 下行（60 ms）
            │                                   │
            └──────────────┬────────────────────┘
                           ▼
              local_miaoda_bridge.py（aiohttp）
                VAD → TinyASR ASR → DeepSeek
                     （可切回 SenseVoice / Whisper）
                     ├─ web_search（Tavily）
                     ├─ search_history（SQLite）
                     └─ MiniMax TTS（流式）
                           │
                账号 / 设备 / 记忆 / 会话 / 配额
                 state/*.json · history.db · memory/
```

## 仓库组成

| 目录 | 内容 |
| --- | --- |
| [`backend/`](backend/) | Python aiohttp 服务：网页 `/voice`、设备 `/chatkrox/v1/voice/`、注册绑定、账号、记忆、搜索、TTS |
| [`frontend/standalone/`](frontend/standalone/) | PWA 网页（同时被安卓 WebView 壳加载）：入口流程、聊天、人设、设置 |
| [`firmware/chatkrox-factory/`](firmware/chatkrox-factory/) | ESP32-S3 固件：桌面、设置、通话、板级驱动、动画资源、保配置刷写工具 |
| [`docs/`](docs/) | [固件部署](docs/deployment.md)、[开发记录](docs/development-history.md) |
| [`licenses/`](licenses/) | 第三方组件许可，汇总见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) |

## 能做什么

- **同一账号，多端互通**：一个激活码对应一个账号。网页、App、ESP32 看到同一份会话历史，共享人设、长期记忆、摘要和配额。
- **共享会话**：设备端和网页端使用同一个 `session`；网页右上角「新会话」会同时刷新两端上下文。
- **设备绑定**：开发板屏幕显示六位码，在网页绑定页输入激活码和六位码即可绑定；支持查看已绑定设备、解绑换绑。
- **实时语音**：TinyASR（简体中文 INT4 语言包，约 35.5 MiB，自带 VAD / 标点 / 断句）识别，DeepSeek 生成，MiniMax 流式语音合成；支持打断、语气词和声音情绪。SenseVoice-Small 与 Whisper-base 保留为可选/回退后端。
- **记忆**：账号级事实与摘要、每轮对话记录、按关键词检索历史记录（`search_history`）。
- **联网搜索**：Tavily，带当前时间、`time_range`、日期和来源信息；结果按相关度过滤。
- **模型可选**：默认 `deepseek-chat`；在「设置 → 自定义设置 → DeepSeek 模型」可填 `deepseek-v4-pro`（自动关闭思考以适配语音链路）。
- **健康提醒**：源码包含健康记录、分析、健康页和提醒调度；最新固件在 Chatkrox 可见期间常连，空闲接收提醒，BOOT 中止提醒后再按一次开始聆听。完整端云提醒仍需联测，见[实施方案](docs/health-assistant-plan.md)和[固件验收范围](docs/health-firmware-validation.md)。

## 快速开始

这一节只讲部署方式；下面用 `voice.example.com:8787` 表示你自己的 HTTPS 入口，换成实际域名和端口即可。

### 1. 部署后端

```bash
cd backend
pip install -e ".[tinyasr]"
python src/local_miaoda_bridge.py
```

要求 Python 3.12–3.14（默认的 TinyASR Python 绑定要求 3.12+；仅用 SenseVoice/Whisper 回退时 3.10+ 也可）。ASR 默认使用 TinyASR 简体中文包（`zh.tzf.gz` + `silero_vad.onnx.gz`，由 `TINYASR_MODEL` / `TINYASR_VAD` 指定，约 36.5 MiB）；`ASR_BACKEND` 可切换为 `sensevoice`（228 MB ONNX）或 `whisper`（faster-whisper base）。核心依赖为 `openai`、`edge-tts`、`aiohttp`、`av`、`numpy`，默认识别需额外安装 `tinyasr>=0.2.0`。选型对比见 [backend/README.md 的「识别模型」](backend/README.md#识别模型)。

最小环境变量：

```bash
export VOICE_PUBLIC_MODE=1
export VOICE_TRANSPORT=ws
export VOICE_ACCESS_KEY=...                 # 自己生成的高熵随机串
export VOICE_API_HOST=voice.example.com:8787
export VOICE_EXTRA_HOSTS=voice.example.com:8787
export VOICE_ALLOWED_ORIGINS=https://voice.example.com:8787
export VOICE_PRESET_FILE=/path/to/preset.json
export VOICE_STATE_DIR=/path/to/state
export TINYASR_MODEL=/path/to/tinyasr/zh.tzf.gz
export TINYASR_VAD=/path/to/tinyasr/silero_vad.onnx.gz
export TINYASR_LANGUAGE=zh-Hans        # 可选：zh-Hans（默认）/ zh-Hant
export DEEPSEEK_MODEL=deepseek-chat
```

完整变量、接口表和状态文件说明见 [backend/README.md](backend/README.md)。

### 2. 部署网页前端

`frontend/standalone/` 是纯静态文件，用任意静态服务器托管即可。反向代理把以下路径转到后端：

`/activate`、`/voice`（WebSocket）、`/account`、`/memory`、`/history`、`/stats`、`/chatkrox/*`、`/health`、`/health/*`

网页使用相对路径请求 API，不需要改构建配置；请配置有效的 HTTPS 证书并允许 WebSocket Upgrade。

### 3. 刷写 ESP32 开发板（可选）

准备：**Waveshare ESP32-S3-Touch-AMOLED-2.16**（480×480 AMOLED、16 MiB Flash、PSRAM）、能传数据的 USB 线、Wi-Fi、有效激活码。

1. 从 [固件 Release device-v1.0.0](https://github.com/kroxchan/chatkrox-assistant/releases/tag/device-v1.0.0) 下载 `chatkrox-device-v1.0.0-esp32s3-amoled216.zip` 和 `SHA256SUMS`。
2. 按 [刷写与更新说明](docs/deployment.md) 刷入；已有设备注意保留自己的 16 MiB 全量备份。
3. 把固件 `sdkconfig.defaults` 里的服务端地址改成你自己的地址（例如 `CONFIG_XIAOZHI_OTA_URL`），并修改绑定页文案里的地址，再按部署文档构建、刷写。
4. 开机 → 设置 Wi-Fi → 打开 Chatkrox。屏幕显示六位设备码时，打开 `https://voice.example.com:8787/chatkrox/bind`，输入**激活码 + 六位设备码**。绑定完成后看到「按 BOOT 开始」，短按 BOOT 开始通话，再短按挂断。

设备 WebSocket 路径 `/chatkrox/v1/voice/`；协议、鉴权和诊断日志见 [backend/README.md](backend/README.md)。

### 4. 安卓 APK（可选）

安卓壳只是一个 WebView：本仓库不包含安卓壳工程；如果自行打包或使用现有壳，把加载地址改成你自己的网页地址即可。

## 主要接口

| 方法 | 路径 | 说明 |
| --- | --- | --- |
| GET | `/health` | 健康检查 |
| POST | `/activate` | 激活码换取账号、访问口令、音色、模型和人设 |
| GET / POST | `/account` | 账号信息、记忆统计、绑定设备；POST 保存人设、`new_session`、`unbind_device` |
| GET | `/memory` | 事实、摘要和历史片段 |
| GET | `/history` | 当前共享会话的聊天记录 |
| GET | `/stats` | 延迟分位与错误统计 |
| WS | `/voice` | 网页/手机 PCM 语音连接 |
| POST | `/chatkrox/bind` | 提交激活码 + 六位设备码 |
| POST | `/chatkrox/v1/device/bootstrap/` | 设备首次登记，返回 WSS 地址与激活码 |
| WS | `/chatkrox/v1/voice/` | ESP32 Opus 语音连接 |

除 `/activate` 和 `/chatkrox/*` 设备路由外，接口需要 `Authorization: Bearer <access key>`；网页 `/voice` WebSocket 在首条消息里用访问口令认证，设备连接使用设备独立令牌。

## 状态文件

运行状态默认在 `VOICE_STATE_DIR`：

| 文件 | 内容 |
| --- | --- |
| `accounts.json` | 账号、音色、人设、配额、当前 `session` |
| `devices.json` | 设备身份、六位绑定码、设备令牌、所属账号 |
| `chat_history.json` | 每个 `session` 的最近 40 条上下文 |
| `history.db` | 账号级完整对话记录（SQLite，供关键词搜索） |
| `memory/<account>.json` | 长期事实与摘要 |
| `metrics.jsonl` | 指标与延迟 |

不要把 `state/`、`preset.json`、`access_key.txt` 和任何 API Key 提交到仓库。

## 当前状态

- 已实机验证：ESP32 保配置刷写、Wi-Fi 重连、六位码绑定、TLS 连接、双向 Opus 及真人多轮通话（固件 `device-v1.0.0`）。
- 最新固件源码另包含正式 Logo、中文 Wi-Fi、通话音量增益、单页桌面和健康提醒常连。健康提醒候选已保配置刷板，板上模拟事件测试通过；真实定时推送、实体 BOOT 与一小时空闲尚待验收。已有 `device-v1.0.0` Release 不包含这些后续改动，应[从源码构建](docs/deployment.md)。
- 网页端：入口激活 → 绑定设备 → 人设 → 聊天；设置页包含自定义设置、切换激活码、设备绑定、恢复出厂设置。
- 仍建议单独验收：长时间通话、不同底噪环境、断网恢复、任意时刻插话打断。

## 许可与来源

固件基于 Waveshare 原厂示例和 2.16 英寸 BSP，使用 Espressif Brookesia、ESP-IDF、LVGL 等组件，并参考了小智 `xiaozhi-esp32` 的语音链路与 OGG 解封装实现。具体引用范围、版本和许可文本见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) 与 [`licenses/`](licenses/)。
