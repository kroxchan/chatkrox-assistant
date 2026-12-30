# 参考来源与自主实现

Chatkrox 是在开源固件和官方板级驱动上完成的产品集成。第三方及派生代码保留原版权、许可及内部命名；Chatkrox 对外的登记、绑定和语音入口使用 `/chatkrox`。

| 来源 | Chatkrox 如何使用 |
| --- | --- |
| [Waveshare ESP32-S3-Touch-AMOLED-1.75 原厂示例](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/tree/54816190c194c3a9cf612f85063899c89b18a776/firmware/brookesia) | 直接取用并修改 `firmware/brookesia` 的应用结构、桌面与设置基础、音频外设辅助层及参考聊天应用。原厂仓库 [Apache-2.0 许可](licenses/Apache-2.0.txt)保留。 |
| [Waveshare 2.16 英寸 BSP 2.0.2](https://components.espressif.com/components/waveshare/esp32_s3_touch_amoled_2_16/versions/2.0.2) | 以同板屏幕、触摸等驱动为底座，适配原厂示例的 STD/TDM 音频、编解码器生命周期和板上扩展。保留 [BSP 许可](licenses/waveshare-bsp.txt)。 |
| [Espressif ESP-Brookesia](https://github.com/espressif/esp-brookesia) 与 [esp_xiaozhi](https://components.espressif.com/components/espressif/esp_xiaozhi/versions/0.1.1) | 直接使用并局部修改 Brookesia 生命周期、界面基础和 `esp_xiaozhi` 协议组件。源码中的版权和 SPDX 标注保留；这些组件不是 Chatkrox 自研。 |
| [78/xiaozhi-esp32（小智）](https://github.com/78/xiaozhi-esp32) | 直接引入 [OGG 解封装代码](https://github.com/78/xiaozhi-esp32/tree/0ec696f64f5843ca0f5fcf700ae45977d1dcd2e8)，并参考 [语音实现](https://github.com/78/xiaozhi-esp32/tree/1b48ebd7863695bf80d384c6c09af6299a6d7d0e) 适配 WebSocket、自动聆听、唤醒预卷、Opus 配置和 AFE 处理；没有整体照搬上游的板级与应用生命周期。保留 [MIT 许可](licenses/xiaozhi-esp32-MIT.txt)。可选的小智提示录音未打包。 |
| [chmorgan/esp-audio-player](https://github.com/chmorgan/esp-audio-player) | 保留原 [许可](licenses/esp-audio-player.txt)的本地组件副本，做了生命周期方面的适配。 |
| [ESP-IDF](https://github.com/espressif/esp-idf/tree/v5.5.5)、[LVGL](https://github.com/lvgl/lvgl)、[ESP-SR](https://github.com/espressif/esp-sr)、Espressif 音频编解码与 JPEG 组件、[xiaozhi-fonts](https://components.espressif.com/components/78/xiaozhi-fonts/versions/1.6.0) | 通过 ESP-IDF 和组件管理器使用。音频模型、Opus 编解码、JPEG 解码和中文字库为第三方能力。固件镜像含所需运行资源，包括从 `xiaozhi-fonts` 构建进 SPIFFS 的普惠字体；组件版本见固件依赖锁文件，第三方资源仍适用各自条款。 |

Chatkrox 自己实现或主导适配的是产品层：仅含两入口的桌面、通话与设置交互、Wi-Fi 扫描和重连协调、配置迁移与保配置刷写、Chatkrox 账号与设备绑定、安全设备身份、设备语音路径与既有网页通话的兼容、Krox 篮球动效及其状态接入，以及在目标板上做出的 TLS 内存、音频任务调度和端到端验证。设备专用 VAD 与服务端诊断由 Chatkrox 后端维护者完成。

## 后端与网页

后端依赖固定在 `backend/pyproject.toml`，实际版本以安装环境为准；各包版权与许可文本随包分发。

| 组件 | 用途 | 许可 / 说明 |
| --- | --- | --- |
| [tinyasr](https://github.com/dkaraush/tinyasr) 引擎 + [tinyasr-python](https://pypi.org/project/tinyasr/) 0.2.0 绑定 | 默认语音识别（INT4 Zipformer 语言包，自带 Silero VAD、标点与断句） | GPL-3.0-or-later（上游仓库与发行包 `LICENSE` / `NOTICE.md`）；Hugging Face 模型卡标 apache-2.0，口径不一致，按更保守的 GPL-3.0-or-later 处理。许可文本见 `licenses/tinyasr-*` |
| [TinyASR 中文语言包 `zh.tzf.gz` + Silero VAD](https://huggingface.co/TelegramMessenger/TinyASR) | 语音识别模型 / VAD（模型文件不随仓库分发） | 发行包 `NOTICE.md`：识别器按 GPL-3.0-or-later，训练数据主要为 [YODAS v3](https://huggingface.co/datasets/espnet/yodas3)（CC BY 3.0）；Hugging Face 模型卡另标 apache-2.0；Silero VAD 为 MIT（`licenses/tinyasr-LICENSE-SILERO.txt`） |
| [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) | SenseVoice 回退推理 | Apache-2.0 |
| SenseVoice-Small（ONNX 模型） | 可选回退语音识别模型 | 由 FunAudioLLM/SenseVoice 发布；模型文件不随仓库分发，需按上游模型许可单独获取 |
| [openai](https://github.com/openai/openai-python) | DeepSeek / OpenAI 兼容 API 客户端 | Apache-2.0 |
| [aiohttp](https://github.com/aio-libs/aiohttp) | HTTP / WebSocket 服务端 | Apache-2.0 AND MIT |
| [PyAV (`av`)](https://github.com/PyAV-Org/PyAV) / FFmpeg | 音频 Opus 编解码 | PyAV 为 BSD-3-Clause；PyPI wheel 内嵌 FFmpeg 的许可取决于构建配置（可能是 LGPL/GPL），分发前需核对所用 wheel 的声明 |
| [numpy](https://numpy.org/) | 音频数值处理 | BSD-3-Clause |
| [PyYAML](https://pyyaml.org/) | 健康日记 front matter 解析 | MIT |
| [edge-tts](https://github.com/rany2/edge-tts) | 可选 TTS 兜底 | LGPL-3.0-only；使用时还受其调用的微软在线语音服务条款约束 |
| [faster-whisper](https://github.com/SYSTRAN/faster-whisper) / huggingface-hub | 可选 Whisper 回退识别路径 | MIT / Apache-2.0 |
| livekit-agents、livekit、livekit-api、livekit-plugins-openai、livekit-plugins-silero | 可选旧 LiveKit 路径（`pip install -e ".[livekit]"`） | 以各包随发行版本附带的许可为准（当前为 Apache-2.0） |

外部托管服务：DeepSeek API、MiniMax API、Tavily Search API，以及 edge-tts 使用的微软语音服务。这些服务不随仓库分发，使用时遵循各自的服务条款和数据处理政策。

网页前端 `frontend/standalone/` 为自包含的 HTML/CSS/JS，无第三方前端库；图标与标志见 `frontend/standalone/assets/LOGO.md`（CC0 1.0）。

## 自研部分

除固件中列出的产品层工作外，`backend/` 的 VAD、TinyASR/SenseVoice/Whisper 接入与 DeepSeek/MiniMax 集成、账号/设备/记忆/会话/搜索，以及网页 PWA 的入口与设置界面由 Chatkrox 实现。
