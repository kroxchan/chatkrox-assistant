# ESP Xiaozhi 安全覆盖层

[English](README.md)

本目录内置 Espressif `esp_xiaozhi` 0.1.1，并由
`components/XiaozhiApp/idf_component.yml` 通过 `override_path` 选用。

本地修改把 WebSocket 文本和二进制发送从无限等待改为两秒超时，拒绝超时及短写
结果，并把聊天事件投递等待限制为 100 ms。这样可以避免网络停滞或事件队列已满时，
永久占用 Xiaozhi 音频发送互斥锁以及共享的 ES8311/ES7210 音频会话。

Chatkrox 本地覆盖还包括：

- 在首个 OTA 前生成并持久化非空 `board/uuid` 与独立随机 `board/chatkrox_key`；
  读取/写入失败时阻止联网登记，不覆盖已有异常身份，也不擦除 NVS。
- OTA 携带 `X-Device-Secret`，只允许 HTTPS，并拒绝重定向，防止身份凭证跨源发送。
- 仅在 HTTP 200 时解析并持久化 OTA 配置；其他 HTTP 状态明确失败。
- `XiaozhiActivationClient` 兼容请求采用同一设备密钥。首轮后端不下发 challenge，
  采用显示六位码、轮询 OTA 的绑定流程。

设备身份和 BOOT 行为的主机回归用例位于工程 `tests/`。这些用例不替代真机语音验收。

通用组件 API 见内置的上游[英文 README](esp_xiaozhi/README.md)和
[中文 README](esp_xiaozhi/README_CN.md)。这些上游文档应与本产品专用的安全说明
分开维护。
