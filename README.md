# Chatkrox Assistant

**一台有屏幕、短按 BOOT 就能开聊的 AI 语音终端。** Chatkrox 运行在 Waveshare ESP32-S3-Touch-AMOLED-2.16 上：板端负责收音、播放和通话界面，服务端负责识别、理解和生成语音回复。设备通话用双向 Opus，原有网页通话继续用 PCM。

[下载固件 v1.0.0](https://github.com/kroxchan/chatkrox-assistant/releases/tag/device-v1.0.0) · [固件部署](docs/deployment.md) · [后端自建](backend/README.md) · [开发历程](docs/development-history.md)

## 能做什么

- **桌面与设置**：桌面只有 Chatkrox 和设置两个入口；在设置里连 Wi-Fi、调节音量和亮度。保存的 Wi-Fi 可在重启后自动连接。
- **配对与通话**：在网页用激活码关联开发板屏幕上的六位设备码。绑定后，通话页短按 BOOT 开始，再短按挂断。
- **多轮语音**：自动模式会在说完并停顿后提交语音，播放回复结束后继续聆听。屏幕显示通话状态、字幕和 Krox 篮球动画。
- **账号与兼容**：服务端按账号管理通话配额、记忆和音色。设备使用独立身份和令牌，原网页 `/voice` 和 `/activate` 接口保持兼容。

## 使用开发板

| 准备项 | 要求 |
| --- | --- |
| 开发板 | **Waveshare ESP32-S3-Touch-AMOLED-2.16**，480×480 AMOLED 触摸屏、16 MiB Flash、PSRAM。原厂 1.75 英寸工程是参考来源，发布镜像仅面向 2.16 英寸板。 |
| 刷写 | 可传数据的 USB 线和可访问开发板串口的电脑。已在使用的设备需先验证自己的 16 MiB 全量备份。 |
| 联网与绑定 | 可用的 Wi-Fi、能打开绑定页的手机或电脑，以及服务端签发的有效激活码。 |

1. 前往 [固件 Release](https://github.com/kroxchan/chatkrox-assistant/releases/tag/device-v1.0.0)，下载 `chatkrox-device-v1.0.0-esp32s3-amoled216.zip` 和 `SHA256SUMS`。把它们放在同一目录，macOS 可用 `shasum -a 256 -c SHA256SUMS` 校验。
2. 按[刷写说明](docs/deployment.md#在现有设备更新)更新已有设备。压缩包内的 bootloader、分区表、语音模型、应用和 SPIFFS 五个镜像配套使用。脚本会检查兼容分区和原配置保护区；刷写会替换 SPIFFS，如有自定义资源需单独备份。空白板的首次初始化尚未纳入该更新流程。
3. 开机进入「设置」连接 Wi-Fi，再打开 Chatkrox。如果屏幕显示六位设备码，在手机或电脑打开[绑定页](https://chatkrox.top:34173/chatkrox/bind)，同时填入**激活码**和**屏幕上的六位设备码**。已绑定的设备直接进入待拨打状态。
4. 看到「按 BOOT 开始」后短按 BOOT。说完一句停顿片刻，等回复播完可以继续下一轮。短按 BOOT 挂断。

## 系统如何配合

| 环节 | 开发板 | 服务端 |
| --- | --- | --- |
| 设备绑定 | 通过 HTTPS 登记，显示六位设备码；绑定后取得 WSS 地址和设备令牌 | 提供绑定页，把设备关联到账号，按设备签发语音令牌 |
| 发起通话 | 采集麦克风声音，经过板上音频前处理（AFE），编码为 **16 kHz、单声道、60 ms Opus** 上行 | 解码 Opus，检测语音结束，走语音识别、对话生成和语音合成流程 |
| 播放回复 | 接收字幕和播放状态，解码 **24 kHz、单声道、60 ms Opus**，播放结束后回到聆听 | 发送识别与回复事件，按帧节奏下发音频；网页客户端通过独立的 `/voice` 使用 PCM |

设备 WebSocket 走 `/chatkrox/v1/voice/`。板端采集与同步前处理运行在 CPU1，编码和播放留在 CPU0。服务器对设备采用独立的语音检测策略，避免开发板较低的收音电平被网页门限当成背景噪声。完整接口、鉴权和诊断字段见[后端说明](backend/README.md#接口)。

这套系统建立在成熟开源组件之上。桌面框架、板级驱动、Opus 编解码、语音前处理和中文字库复用上游能力；Chatkrox 的开发重点是将它们接入自己的账号与语音服务，并在目标板上解决配置、资源生命周期、内存和调度问题。

| 工程工作 | 解决的问题 |
| --- | --- |
| 产品交互与状态衔接 | 将配网、声音和显示统一到设置；用 BOOT 控制通话，字幕与 Krox 动画随状态切换 |
| 设备登记与绑定 | 用六位设备码关联账号，以持久化设备身份领取独立令牌；设备无需填写服务商密钥 |
| 配置迁移与更新 | 校验旧配置结构、保留已有设置，用五镜像定点刷写和回读校验保护配置区 |
| TLS 与双核音频调优 | 处理 TLS 验签内存分配失败，调整采集与 AFE 的任务核心，保留证书校验和看门狗 |
| 端云音频适配 | 设备使用双向 Opus 和独立语音检测，网页继续使用 PCM；结合两端日志定位切段与回复问题 |

## 从源码构建或自建服务

**固件。** 安装 [ESP-IDF v5.5.5](https://github.com/espressif/esp-idf/tree/v5.5.5) 的 ESP32-S3 工具链，在已加载 ESP-IDF 环境的终端运行：

```bash
git clone https://github.com/kroxchan/chatkrox-assistant.git
cd chatkrox-assistant/firmware/chatkrox-factory
bash build.sh
```

输出默认在 `build/`，构建不会刷写设备。用发布标签 `device-v1.0.0` 可以检出和现有发布包对应的固件源码。配置迁移规则见 [MIGRATION.md](firmware/chatkrox-factory/MIGRATION.md)。

**后端。** [`backend/`](backend/) 已包含 Python aiohttp 服务源码。按[安装与部署说明](backend/README.md#安装)准备 Python、语音识别模型和服务商凭证，然后配置反向代理，将 `/chatkrox/*` 和所需通话接口转发给后端。生产账号状态、激活码、模型文件、密钥和证书需要由部署者单独提供。

发布固件默认连接 Chatkrox 的生产服务。改用自建服务时，在固件的 [`sdkconfig.defaults`](firmware/chatkrox-factory/sdkconfig.defaults) 中更新 `CONFIG_XIAOZHI_OTA_URL`，同时修改[屏幕上的绑定页文案](firmware/chatkrox-factory/components/XiaozhiApp/XiaozhiLocalization.cpp)。使用新的构建目录（例如 `CHATKROX_BUILD_DIR="$(mktemp -d)" bash build.sh`），以便重新读取默认配置。部署地址应使用设备能够验证证书的 HTTPS/WSS。

## 仓库导览

| 位置 | 内容 |
| --- | --- |
| [`firmware/chatkrox-factory/`](firmware/chatkrox-factory/) | ESP32-S3 固件，包含桌面、设置、通话应用、板级驱动、动画资源、保配置刷写工具和主机测试 |
| [`backend/`](backend/) | 设备登记与绑定、网页及设备音频接口、设备专用语音检测、识别与合成流程、账号和配额 |
| [固件与部署](docs/deployment.md) | 镜像版本、编译、刷写与校验 |
| [开发历程](docs/development-history.md) | 从桌面重建、双向 Opus，到 TLS 内存、双核调度和低电平语音检测的修订 |
| [参考来源与自主实现](THIRD_PARTY_NOTICES.md) / [`licenses/`](licenses/) | 上游项目、引用方式和许可 |

## 实机验证与常见问题

**已验证**：目标板上的保配置升级、保存的 Wi-Fi 重连、六位码绑定、TLS 连接、双向 Opus 及真人多轮通话。已验证镜像对应 `device-v1.0.0`；长时间通话、不同底噪环境、通话中断网恢复及任意讲话打断仍需单独验收。

| 现象 | 先检查什么 |
| --- | --- |
| 进入 Chatkrox 后仍提示绑定 | 确认板子已联网；网页里填的是服务端激活码和板上当前六位码。若板上已显示新码，用最新的码提交。 |
| 卡在「正在连接」 | 确认固件版本、Wi-Fi、设备登记是否返回 WSS 地址，以及 TLS 握手是否通过。自建部署还需检查反向代理没有把设备路由转到静态首页。 |
| 已开始聆听，但说话没有回复 | 等一句话后的停顿。若可稳定复现，结合设备串口和[后端聚合日志](backend/README.md#诊断日志)，依次核对收包、Opus 解码、切段、识别和播报。 |

反馈问题时，提供硬件型号、固件版本、复现步骤和脱敏后的日志；不要附上激活码、设备密钥或整板备份。

## 参考来源与许可

固件以 Waveshare 原厂示例和 2.16 英寸 BSP 为基础，使用 Espressif Brookesia、ESP-IDF、LVGL 等组件，并参考小智 `xiaozhi-esp32` 的语音链路、引入其 OGG 解封装实现。Chatkrox 实现和适配了产品桌面与通话交互、设备绑定、服务端接入、动画、保配置升级及实机调优。准确的引用范围、上游版本和原许可见[第三方说明](THIRD_PARTY_NOTICES.md)；各组件保留自身条款。

对首发固件源码的逐行比对显示：排除生成的字体、图片数组和测试后，约 **96%** 的非空源码行可与所核对的原厂及板级参考副本匹配；再排除基本原样保留的 Brookesia 核心，匹配比例约 **92%**。这说明固件大量复用已有实现。该统计不包含独立下载的 SDK、模型及后端，也不是原创率或开发工作量评估；改动少量代码仍可能需要完整的端云排障和真机验证。统计口径及工程取舍见[开发历程](docs/development-history.md#源码复用与工程贡献)。

## 致谢

感谢 [Waveshare](https://github.com/waveshareteam) 提供开发板驱动、硬件资料和原厂 Brookesia 示例；感谢 [Espressif](https://github.com/espressif) 提供 ESP-IDF、ESP-Brookesia、ESP-SR、音频组件与协议实现；感谢 [小智 xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) 的作者和贡献者公开语音终端的实现与实践。

感谢 [LVGL](https://github.com/lvgl/lvgl)、[esp-audio-player](https://github.com/chmorgan/esp-audio-player)、[xiaozhi-fonts](https://components.espressif.com/components/78/xiaozhi-fonts)、[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx)、[PyAV](https://github.com/PyAV-Org/PyAV) 和 [aiohttp](https://github.com/aio-libs/aiohttp) 等项目的维护者，为界面、中文字库、音频处理和后端服务提供基础能力。也感谢参与后端适配、真机测试和问题反馈的协作者，让设备从能编译、能连接逐步走到可以完成真人对话。
