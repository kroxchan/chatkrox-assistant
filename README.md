# Chatkrox Assistant

Chatkrox 是一个实时语音助手：网页、安卓 App 和 ESP32 桌面设备用**同一个账号**聊天，共享会话上下文、记忆、人设和用量。

<p>
  <a href="https://chatkrox.top:34173/">网页版</a> ·
  <a href="https://github.com/kroxchan/chatkrox-assistant/releases/tag/apk-v1.2">安卓 APK v1.2</a> ·
  <a href="https://github.com/kroxchan/chatkrox-assistant/releases/tag/device-v1.0.0">ESP32 固件 v1.0.0</a> ·
  <a href="backend/README.md">后端文档</a> ·
  <a href="docs/deployment.md">部署与刷写</a>
</p>

## 架构

```text
网页 / 手机 App                       ESP32-S3 开发板
  PCM 16k 上行、24k 下行                Opus 16k 上行、24k 下行（60 ms）
            │                                   │
            └──────────────┬────────────────────┘
                           ▼
              local_miaoda_bridge.py（aiohttp）
                VAD → SenseVoice ASR → DeepSeek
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
- **实时语音**：SenseVoice-Small 识别，DeepSeek 生成，MiniMax 流式语音合成；支持打断、语气词和声音情绪。
- **记忆**：账号级事实与摘要、每轮对话记录、按关键词检索历史记录（`search_history`）。
- **联网搜索**：Tavily，带当前时间、`time_range`、日期和来源信息；结果按相关度过滤。
- **模型可选**：默认 `deepseek-chat`；在「设置 → 自定义设置 → DeepSeek 模型」可填 `deepseek-v4-pro`（自动关闭思考以适配语音链路）。

## 快速开始

### 网页 / 安卓 App

1. 打开 <https://chatkrox.top:34173/>。
2. 新用户输入邀请码进入；随后可绑定 ESP32、填写人设，再开始聊天。
3. 安卓可安装 [APK v1.2](https://github.com/kroxchan/chatkrox-assistant/releases/tag/apk-v1.2)，它只是一个 WebView 壳，网页更新会自动生效。

### ESP32 开发板

准备：**Waveshare ESP32-S3-Touch-AMOLED-2.16**（480×480 AMOLED、16 MiB Flash、PSRAM）、能传数据的 USB 线、Wi-Fi、有效激活码。

1. 从 [固件 Release device-v1.0.0](https://github.com/kroxchan/chatkrox-assistant/releases/tag/device-v1.0.0) 下载 `chatkrox-device-v1.0.0-esp32s3-amoled216.zip` 和 `SHA256SUMS`。
2. 按 [刷写与更新说明](docs/deployment.md) 刷入；已有设备注意保留自己的 16 MiB 全量备份。
3. 开机 → 设置 Wi-Fi → 打开 Chatkrox。屏幕显示六位设备码时，到 [绑定页](https://chatkrox.top:34173/chatkrox/bind) 输入**激活码 + 六位设备码**。
4. 绑定完成后看到「按 BOOT 开始」，短按 BOOT 开始通话，再短按挂断。

设备 WebSocket 路径 `/chatkrox/v1/voice/`；协议、鉴权和诊断日志见 [backend/README.md](backend/README.md)。

### 自建后端

```bash
cd backend
pip install -e .
python src/local_miaoda_bridge.py
```

要求 Python 3.10–3.14。ASR 使用 SenseVoice-Small int8 ONNX（`model.int8.onnx` + `tokens.txt`，由 `SENSEVOICE_ONNX_DIR` 指定）；核心依赖为 `sherpa-onnx`、`openai`、`edge-tts`、`aiohttp`、`av`、`numpy`。

最小环境变量：

```bash
export VOICE_PUBLIC_MODE=1
export VOICE_TRANSPORT=ws
export VOICE_ACCESS_KEY=...                 # 访问口令，自己生成
export VOICE_API_HOST=chatkrox.top:34173
export VOICE_ALLOWED_ORIGINS=https://chatkrox.top:34173
export VOICE_PRESET_FILE=../deploy/preset.json
export VOICE_STATE_DIR=../deploy/state
export SENSEVOICE_ONNX_DIR=/path/to/sensevoice-onnx
export DEEPSEEK_MODEL=deepseek-chat
```

完整变量、接口表和状态文件说明见 [backend/README.md](backend/README.md)。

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
- 网页端：入口激活 → 绑定设备 → 人设 → 聊天；设置页包含自定义设置、切换激活码、设备绑定、恢复出厂设置。
- 仍建议单独验收：长时间通话、不同底噪环境、断网恢复、任意时刻插话打断。

## 许可与来源

固件基于 Waveshare 原厂示例和 2.16 英寸 BSP，使用 Espressif Brookesia、ESP-IDF、LVGL 等组件，并参考了小智 `xiaozhi-esp32` 的语音链路与 OGG 解封装实现。具体引用范围、版本和许可文本见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) 与 [`licenses/`](licenses/)。

Chatkrox 的开发重点是将已有组件接入自己的账号与语音服务，并在目标板上解决配置、资源生命周期、内存和调度问题。

| 工程工作 | 解决的问题 |
| --- | --- |
| 产品交互与状态衔接 | 将配网、声音和显示统一到设置；用 BOOT 控制通话，字幕与 Krox 动画随状态切换 |
| 设备登记与绑定 | 用六位设备码关联账号，以持久化设备身份领取独立令牌；设备无需填写服务商密钥 |
| 配置迁移与更新 | 校验旧配置结构、保留已有设置，用五镜像定点刷写和回读校验保护配置区 |
| TLS 与双核音频调优 | 处理 TLS 验签内存分配失败，调整采集与 AFE 的任务核心，保留证书校验和看门狗 |
| 端云音频适配 | 设备使用双向 Opus 和独立语音检测，网页继续使用 PCM；结合两端日志定位切段与回复问题 |

对首发固件源码的逐行比对显示：排除生成的字体、图片数组和测试后，约 **96%** 的非空源码行可与所核对的原厂及板级参考副本匹配；再排除基本原样保留的 Brookesia 核心，匹配比例约 **92%**。该统计只针对首发固件，不包含网页、安卓 App、后端、独立下载的 SDK 和模型，也不是原创率或开发工作量评估。完整的阶段问题、工程取舍、统计口径和验证边界见[开发历程](docs/development-history.md)。

## 致谢

感谢 [Waveshare](https://github.com/waveshareteam) 提供开发板驱动、硬件资料和原厂 Brookesia 示例；感谢 [Espressif](https://github.com/espressif) 提供 ESP-IDF、ESP-Brookesia、ESP-SR、音频组件与协议实现；感谢 [小智 xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) 的作者和贡献者公开语音终端的实现与实践。

感谢 [LVGL](https://github.com/lvgl/lvgl)、[esp-audio-player](https://github.com/chmorgan/esp-audio-player)、[xiaozhi-fonts](https://components.espressif.com/components/78/xiaozhi-fonts)、[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx)、[PyAV](https://github.com/PyAV-Org/PyAV) 和 [aiohttp](https://github.com/aio-libs/aiohttp) 等项目的维护者，为界面、中文字库、音频处理和后端服务提供基础能力。也感谢参与后端适配、真机测试和问题反馈的协作者，让设备从能编译、能连接逐步走到可以完成真人对话。
