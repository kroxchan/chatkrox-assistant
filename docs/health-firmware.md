# 健康提醒：固件联调

实现范围为[健康助手方案](health-assistant-plan.md)第 8 节。
固件在 `firmware/chatkrox-factory`，健康存储、工具、调度及健康页由 App/后端负责。

## 连接与消息

- 进入 Chatkrox 且联网后建立 WSS，发送 hello；不需要先按 BOOT。
- 一次连接只握手一次，按键开始/结束通话复用连接；断线后重连并重新 hello。
- 上行 Opus 单声道 16 kHz，下行 24 kHz，均为 60 ms；心跳 25 秒。
- 普通挂断发送 listen/stop，必要时 abort，不发送 goodbye。
- 退出或切换应用会发送 goodbye 并销毁连接。没有新增桌面后台保活；息屏沿用现有电源策略。

空闲提醒按以下顺序发送：

```text
tts/start (source=reminder)
tts/sentence_start (text=提醒文案)
binary Opus frames
tts/stop
```

设备显示“提醒”和句子字幕。后端继续按 60 ms 绝对节奏发送音频。
stop 表示音频发送结束，设备等播放队列和在途任务排空后回 Ready，不自动开启麦克风。
提醒中 BOOT 发送 abort，失效旧播放代次并回 Ready；再次 BOOT 开始聆听。
普通自动通话的回复仍按原流程恢复聆听。

## 后端配合

同一连接必须串行发送整批 TTS，通话时延后提醒。收到 abort 后取消旧批次，
包括旧音频和旧 stop。协议没有批次 ID，设备无法识别 abort 后重新发来的旧 start。
账号在线设备注册、稳定 session_id、提醒调度与未送达补发均由后端负责。

## 验证边界

主机检查及板上模拟测试、保配置刷写已完成，详见[验收记录](health-firmware-validation.md)。
真实定时推送、中文字幕及听感、实体 BOOT、至少一小时空闲、断网与服务端重启、
稳定 session_id 恢复、息屏与切应用策略仍需端云联测。
