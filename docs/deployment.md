# 固件与部署

| 项目 | 首发发布版本 |
| --- | --- |
| 目标板 | Waveshare ESP32-S3-Touch-AMOLED-2.16（480×480，16 MiB Flash，PSRAM） |
| 固件 | 首发标签 `device-v1.0.0`，ESP-IDF `v5.5.5`，固件内项目版本 `1` |
| 实机镜像 | ELF SHA-256 前缀 `f09f602fb`；应用镜像 SHA-256 `f059cd5e42f650f873f230ee8f6e4eff44b57ca173719ca74a8da4ae9076b591` |
| 固件包 | `chatkrox-device-v1.0.0-esp32s3-amoled216.zip`，在首发 GitHub Release 提供 |
| 生产后端 | 设备专用 VAD 已于 2026-12-16 上线；服务源码和自建说明见 [`backend/`](../backend/) |

发布包包含 bootloader、分区表、语音模型、应用和配套 SPIFFS，一共五个镜像。它以实际刷过的镜像为准；重新构建的二进制可能因构建时间或环境不同而出现不同摘要。

## 最新源码与首发包的区别

`main` 的固件源码已合入正式 Logo、中文 Wi-Fi、通话音量增益、单页桌面，
以及健康提醒所需的应用内常连、空闲 TTS 和 BOOT 中止。
首发 `device-v1.0.0` Release 保持原样，不包含这些后续改动。
使用新功能请从 `firmware/chatkrox-factory` 构建，并与对应后端联调。
候选镜像和真机证据见[健康提醒固件验收](health-firmware-validation.md)，
协议见[固件联调说明](health-firmware.md)。

## 构建源码

安装 ESP-IDF `v5.5.5` 的 ESP32-S3 工具链后，在已激活 ESP-IDF 环境的 shell 运行：

```bash
cd firmware/chatkrox-factory
bash build.sh
```

构建只生成镜像；不会打开串口或刷板。依赖和 SPIFFS 字库由 ESP-IDF 组件管理器准备，动画资源随源码提供。固件源码中的 `MIGRATION.md` 记录旧配置向当前布局的迁移规则。

## 在现有设备更新

先按本地保密规则保存并校验该设备自己的 16 MiB 全量备份。备份元数据为 JSON，包含 `file`（同目录备份文件名）、`sha256` 和 `verified: true`。现有设备使用带保护检查的脚本，先预检，确认是预期分区布局后才刷写：

```bash
# 在上面的 firmware/chatkrox-factory 目录下、ESP-IDF 环境已激活时
python tools/flash_preserving_config.py \
  --build /path/to/extracted-release \
  --backup-metadata /path/to/verified-backup.json

python tools/flash_preserving_config.py \
  --build /path/to/extracted-release \
  --backup-metadata /path/to/verified-backup.json \
  --port /dev/your-serial-port --write
```

脚本专用于兼容布局的已有设备，读回校验五个镜像并确认保护区摘要不变。SPIFFS 位于保护区之外，会更新为包内资源；如板上该分区有自定义文件，先另行备份。空白板的首次写入应由设备维护者单独确认分区初始化流程。刷写后在真机确认配置保留、仅两个桌面入口、已保存 Wi-Fi 能重连，并完成真人通话复测。
