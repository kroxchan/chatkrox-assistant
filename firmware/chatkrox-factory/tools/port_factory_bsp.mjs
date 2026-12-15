// One-time, mechanical port from the recorded factory source. Display/touch
// code remains from the local 2.16 BSP. Refuses to reapply to a patched BSP.
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const upstream = process.argv[2];
assert(upstream, 'Pass the factory 1.75 BSP directory');
const local = resolve(root, 'components/waveshare__esp32_s3_touch_amoled_2_16');
const read = path => readFileSync(path, 'utf8').replace(/\r\n/g, '\n');
const source = read(resolve(upstream, 'esp32_s3_touch_amoled_1_75.c'));
const header = read(resolve(upstream, 'include/bsp/esp32_s3_touch_amoled_1_75.h'));
const cpath = resolve(local, 'esp32_s3_touch_amoled_2_16.c');
const hpath = resolve(local, 'include/bsp/esp32_s3_touch_amoled_2_16.h');
let c = read(cpath);
let h = read(hpath);
assert(!c.includes('bsp_audio_update_result'), 'BSP already ported');
const block = (text, start, end) => {
    const a = text.indexOf(start);
    const b = text.indexOf(end, a + start.length);
    assert(a >= 0 && b > a, `Missing block: ${start}`);
    return text.slice(a, b);
};
const replace = (text, start, end, value) =>
    text.replace(block(text, start, end), value);
const panelBefore = block(c, 'static const co5300_lcd_init_cmd_t', '#define BSP_I2S_DUPLEX');
c = replace(c, 'static i2s_chan_handle_t', '#define BSP_ES7210_CODEC_ADDR',
    block(source, 'typedef enum {', '#define BSP_ES7210_CODEC_ADDR'));
c = c.replace('static bool i2c_initialized = false;',
    'static bool i2c_initialized = false;\nstatic esp_io_expander_handle_t io_expander = NULL;');
c = replace(c, 'esp_err_t bsp_i2c_init(void)', 'esp_err_t bsp_i2c_deinit(void)',
    block(source, 'static esp_err_t bsp_i2c_try_init(void)', 'esp_err_t bsp_i2c_deinit(void)'));
c = replace(c, 'esp_err_t bsp_audio_init(', 'esp_err_t bsp_display_brightness_init',
    block(source, 'static void bsp_audio_update_result', '#define LCD_CMD_BITS'));
c = c.replace('static lv_display_t *bsp_display_lcd_init',
    block(source, 'esp_err_t bsp_io_expander_try_init', 'static lv_display_t *bsp_display_lcd_init') +
    'static lv_display_t *bsp_display_lcd_init');
c = replace(c, 'esp_err_t bsp_sdcard_unmount(void)', 'esp_err_t bsp_audio_init',
    block(source, 'esp_err_t bsp_sdcard_unmount(void)', 'static void bsp_audio_update_result') +
    block(c, 'static void bsp_audio_update_result', 'esp_err_t bsp_audio_init'));
c = c.replace(/#ifdef CONFIG_BSP_(?:SPIFFS|SD)_FORMAT_ON_MOUNT_FAIL\n\s*\.format_if_mount_failed = true,\n#else\n(\s*\.format_if_mount_failed = false,)\n#endif/g, '$1');
c = c.replace('.max_files = 5,', '.max_files = 12,');
c = c.replace('bool bsp_display_lock(', 'esp_err_t bsp_display_lock(');
h = h.replace('#include "driver/i2s_std.h"',
    '#include "driver/i2s_std.h"\n#include "driver/i2s_tdm.h"\n#include "esp_io_expander_tca9554.h"');
h = h.replace('#define BSP_I2C_NUM     CONFIG_BSP_I2C_NUM',
    '#define BSP_I2C_NUM     CONFIG_BSP_I2C_NUM\n#define BSP_IO_EXPANDER_I2C_ADDRESS (ESP_IO_EXPANDER_I2C_TCA9554_ADDRESS_000)');
const section = name => '/**************************************************************************************************\n *\n * ' + name;
h = replace(h, section('I2S audio interface'), section('SPIFFS'),
    block(header, '/*\n * ES7210 physical-input masks.', section('SPIFFS')));
h = h.replace('esp_err_t bsp_sdcard_mount(void);', `esp_err_t bsp_sdcard_mount(void);
esp_err_t bsp_sdcard_unmount(void);
esp_io_expander_handle_t bsp_io_expander_init(void);
esp_err_t bsp_io_expander_try_init(esp_io_expander_handle_t *ret_expander);`);
h = h.replace('bool bsp_display_lock(', 'esp_err_t bsp_display_lock(');
assert.equal(block(c, 'static const co5300_lcd_init_cmd_t', '#define BSP_I2S_DUPLEX'), panelBefore);
assert(!c.includes('esp_lcd_panel_set_gap'));
assert(!c.includes('.format_if_mount_failed = true'));
writeFileSync(cpath, c);
writeFileSync(hpath, h);
console.log('Factory audio/TCA/SD APIs ported; target LCD init unchanged.');
