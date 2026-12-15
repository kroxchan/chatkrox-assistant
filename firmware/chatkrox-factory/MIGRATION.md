# Chatkrox Factory Scaffold

Source provenance is recorded in `../../THIRD_PARTY_NOTICES.md`. No serial,
flash, or backend commands are part of the build or tests.

## Storage Contract

- The legacy blob is `chatkrox/device`, exactly 2545 bytes (the sum of the eleven
  char arrays in the old `device_config_t`). Reject other sizes and any field
  without a NUL inside its own capacity. No truncation, erase, or source rewrite.
- Copy absent keys only into `chatkrox_v2`: `access`, `account`, `deepseek`,
  `minimax`, `voice`, `model`, `persona`, `engine`, and `legacy_ws`. Existing
  values, including empty strings and keys with unexpected types, win.
- `legacy_ws` is archival configuration, NOT a factory WebSocket endpoint.
  Access/account/provider credentials remain distinct; this component does not
  reinterpret them as factory authentication. The parent-owned runtime decides
  how these fields participate in later activation.
- Preserve `board/uuid` and the parent runtime's identity keys. Migration never
  opens that namespace for writing.
- Migrate valid i32 `chatkrox/volume` (0..100) and `chatkrox/brightness` (10..100)
  into missing `storage` keys of the same names. Zero volume is not missing.
  Restore these after display/audio initialization. Settings previews on slider
  movement and persists on release, with these same ranges.
- Read errors are not treated as absent values. Corrupt blobs cause migration
  to return an error without writes. Missing blobs still permit independent
  volume/brightness migration. Partial successful per-key writes survive and
  retries do not overwrite them.

## Wi-Fi Ownership

Settings already initializes the ESP-IDF STA driver. Main runs the one-shot
migration after installing Settings and before starting `system_status`.
Migration adds no task, event handler, connect call, reconnect loop, or voice
engine. `system_status` continues to own network activation/reconnection.

On the first migration, a valid legacy SSID takes precedence over the driver's
potentially stale FLASH config because the old firmware used RAM storage.
Credentials are saved with `WIFI_STORAGE_FLASH`. A missing `storage/wifi_en`
is enabled only when there is a saved network; every existing flag, including
zero, is preserved. `chatkrox_v2/wifi_migrated` is written last and prevents
re-import after the user changes or forgets a network. A failure before that
marker is durable may repeat the same credential write on retry.

SSID supports 1..32 bytes; password supports open networks, 8..63-byte
passphrases, and 64 hexadecimal PSKs. Credentials are not printed. If the
legacy blob is absent or its SSID is empty, a saved driver network is retained.

## Board and Build

- Local Waveshare 2.16 BSP, 480x480, touch `(swap_xy, mirror_x, mirror_y)=(1,0,1)`.
- Original 2.16 CO5300 initialization retained: MADCTL `0xA0`, no 6-pixel gap.
- Factory STD-TX/TDM-RX audio, codec caching/teardown, TCA9554 APIs and safe SD
  unmount are ported from the recorded 1.75 factory source. Charging policy is
  unchanged. `tools/port_factory_bsp.mjs` records the one-time mechanical port.
- Main uses a single internal 480x12 RGB565 draw buffer (11520 bytes).
- Only Settings and the full parent-owned XiaozhiApp/Chatkrox are installed.
- USB Serial/JTAG console, 115200 defaults, Simplified Chinese app UI, WebSocket,
  and device bootstrap `https://chatkrox.top:34173/chatkrox/v1/device/bootstrap/`.
  Project version is `1`.
- `bash build.sh` uses the activated IDF 5.5.5 toolchain and outputs to `build/`
  by default, plus local ignored managed dependencies. Set `CHATKROX_BUILD_DIR`
  to change the build directory. `build.log` contains stdout and stderr.
- `bash tests/run_host_tests.sh` builds the real portable migration code with
  ASan/UBSan. Logs: `/tmp/chatkrox-factory-host-tests/test.log`.
- `bash tests/run_runtime_tests.sh` runs the parent-owned identity/BOOT tests.
- If Wi-Fi migration fails, the desktop still opens and Settings remains
  available to reconnect. The migration marker is not set on failure.

## Release Concerns

Do not assume a successful build is board validation. No hardware test is
performed here. Legacy `littlefs_data` and factory SPIFFS use the same 0xA00000
region but different filesystems. Mount errors never autoformat, and the SPIFFS
image is not included in the generic project flash target. A release must
explicitly handle existing filesystem contents and required factory assets.
The whole font is loaded into PSRAM by the upstream UI font loader; staging a
font in SPIFFS does not implement demand paging.

The BSP unconditionally disables SD/SPIFFS mount-time formatting; main never
erases NVS on initialization errors. The unused Brookesia storage service
contains upstream erase recovery but is disabled by
`CONFIG_ESP_BROOKESIA_ENABLE_SERVICES=n`.
