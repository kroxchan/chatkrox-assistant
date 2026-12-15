# Chatkrox

Chatkrox 是运行在 Waveshare ESP32-S3-Touch-AMOLED-2.16 上的语音通话终端。桌面只保留 Chatkrox 和设置：在设备上连 Wi-Fi、用六位码绑定，然后在通话页短按 BOOT 接通或挂断。屏幕显示通话状态、字幕和 Krox 篮球动画。

本仓库首发收录开发板实际使用的固件源码，及同一版本的固件发布包。服务端由后端维护者在 [`backend/`](backend/) 接续提交；当前线上设备路径已启用设备专用 VAD 修订。旧网页继续使用原 PCM 路径。

- [固件与部署](docs/deployment.md)：版本、编译、刷写和实机验证。
- [参考来源与自主实现](THIRD_PARTY_NOTICES.md)：说明哪些直接沿用、哪些参考后适配、哪些是 Chatkrox 自己实现的。
- [开发历程](docs/development-history.md)：从桌面和 Wi-Fi 到双向 Opus、TLS、调度和服务端 VAD。

Chatkrox 固件含不同许可的第三方组件，相关说明和许可在 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) 和 [`licenses/`](licenses/)。第三方许可不自动覆盖本项目其他文件。
