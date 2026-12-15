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
