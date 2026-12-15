# 后端

此目录为 Chatkrox 后端维护者的接续位置。当前仓库的固件首发不包含后端源码；旧归档仓库也不代表线上修订后的部署版本。

当前设备接口是 `POST /chatkrox/v1/device/bootstrap/`、`POST /chatkrox/v1/device/bootstrap/activate`、`GET/POST /chatkrox/bind` 和 `WS /chatkrox/v1/voice/`。设备通话为上行 16 kHz、下行 24 kHz、单声道、60 ms Opus；网页 `/voice` 继续用 PCM，网页 `/activate` 保持原接口。

待后端维护者补入完整部署源码、依赖、环境变量样例和部署说明。设备专用 VAD 默认 `VOICE_DEVICE_VAD_FLOOR=0.004`、`VOICE_DEVICE_VAD_MULT=1.5`，网页策略不变。生产凭证、设备注册数据库及生产日志在部署环境单独管理。
