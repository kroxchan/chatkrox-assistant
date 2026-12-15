/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "XiaozhiUi.hpp"
#include "KroxAnimation.hpp"

#include "esp_lv_adapter.h"

#include <stdio.h>
#include <string.h>
#include <cmath>

#include "bsp/esp-bsp.h"
#include "cbin_font.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "font_awesome.h"

LV_FONT_DECLARE(font_puhui_basic_30_4);
LV_FONT_DECLARE(font_awesome_30_4);

namespace esp_brookesia::apps {

namespace {

constexpr char TAG[] = "XiaozhiUi";
constexpr char COMMON_FONT_PATH[] =
    BSP_SPIFFS_MOUNT_POINT "/xiaozhi/font.bin";
constexpr size_t MAX_COMMON_FONT_SIZE = 4 * 1024 * 1024;
constexpr int TOP_BAR_HEIGHT = 54;
constexpr int SUBTITLE_SINGLE_HEIGHT = 62;
constexpr int SUBTITLE_MULTILINE_HEIGHT = 132;
constexpr int ROUND_DISPLAY_MAX_SIZE = 480;
constexpr uint32_t DimMs = 60000;
constexpr uint32_t SleepMs = 120000;

void prepareTransparentObject(lv_obj_t *object)
{
    lv_obj_remove_style_all(object);
    lv_obj_set_style_bg_opa(object, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(object, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(object, 0, LV_PART_MAIN);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

void setLabelTextIfChanged(lv_obj_t *label, const char *text)
{
    if (!label) {
        return;
    }
    const char *value = text ? text : "";
    const char *current = lv_label_get_text(label);
    if (!current || strcmp(current, value) != 0) {
        lv_label_set_text(label, value);
    }
}

void setHidden(lv_obj_t *object, bool hidden)
{
    if (!object || lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) == hidden) {
        return;
    }

    if (hidden) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

} // namespace

XiaozhiUi::~XiaozhiUi()
{
    destroy();
    releaseTextFont();
    _text_font = &font_puhui_basic_30_4;
}

bool XiaozhiUi::preload()
{
    _text_font = &font_puhui_basic_30_4;
    if (_cbin_font) {
        _text_font = _cbin_font;
    } else {
        (void)loadTextFont();
    }
    return true;
}

bool XiaozhiUi::create(
    lv_obj_t *parent,
    ActionCallback action_callback,
    void *action_context,
    bool multiline_subtitle
)
{
    if (!parent) {
        return false;
    }

    destroyView();
    (void)action_callback;
    (void)action_context;
    _text_font = _cbin_font ? _cbin_font : &font_puhui_basic_30_4;

    lv_obj_update_layout(parent);
    const lv_coord_t parent_width = lv_obj_get_width(parent);
    const lv_coord_t parent_height = lv_obj_get_height(parent);
    const bool compact_round =
        parent_width > 0 && parent_height > 0 &&
        parent_width <= ROUND_DISPLAY_MAX_SIZE &&
        parent_height <= ROUND_DISPLAY_MAX_SIZE &&
        (parent_width > parent_height ? parent_width - parent_height :
                                        parent_height - parent_width) <= 8;
    // At y=40 the 466 px round panel exposes a chord from about x=123 to
    // x=343. Match the shell status bar so the network glyph and scrolling
    // status text stay inside that visible chord.
    const int top_bar_height = compact_round ? 64 : TOP_BAR_HEIGHT;
    const int subtitle_height = compact_round ?
        (multiline_subtitle ? 76 : 60) :
        (multiline_subtitle ? SUBTITLE_MULTILINE_HEIGHT :
                              SUBTITLE_SINGLE_HEIGHT);

    _root = lv_obj_create(parent);
    prepareTransparentObject(_root);
    lv_obj_set_size(_root, lv_pct(100), lv_pct(100));
    lv_obj_align(_root, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(_root, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(_root, lv_color_hex(0x24272C), LV_PART_MAIN);
    lv_obj_set_style_text_font(_root, _text_font, LV_PART_MAIN);

    _character = lv_image_create(_root);
    lv_obj_clear_flag(_character, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(_character, LV_ALIGN_CENTER, 0, compact_round ? -38 : -18);
    setHidden(_character, true);

    _top_bar = lv_obj_create(_root);
    prepareTransparentObject(_top_bar);
    lv_obj_set_size(_top_bar, lv_pct(100), top_bar_height);
    lv_obj_align(_top_bar, LV_ALIGN_TOP_MID, 0, 0);

    _network_label = lv_label_create(_top_bar);
    lv_obj_set_style_text_font(_network_label, &font_awesome_30_4, LV_PART_MAIN);
    lv_obj_set_style_text_color(_network_label, lv_color_hex(0x6B6B6B), LV_PART_MAIN);
    lv_obj_align(
        _network_label,
        LV_ALIGN_LEFT_MID,
        compact_round ? 96 : 16,
        0
    );

    _status_label = lv_label_create(_top_bar);
    lv_obj_set_width(_status_label, lv_pct(compact_round ? 44 : 74));
    lv_label_set_long_mode(_status_label, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(_status_label, _text_font, LV_PART_MAIN);
    lv_obj_align(_status_label, LV_ALIGN_CENTER, 0, 0);

    _emoji_box = lv_obj_create(_root);
    prepareTransparentObject(_emoji_box);
    lv_obj_set_size(_emoji_box, 220, 128);
    lv_obj_align(_emoji_box, LV_ALIGN_CENTER, 0, -20);
    for (auto &eye : _eyes) {
        eye = lv_obj_create(_emoji_box);
        prepareTransparentObject(eye);
        lv_obj_clear_flag(eye, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_opa(eye, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(eye, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    }
    _previous_tick = lv_tick_get();
    _eye_width = 26;
    _eye_height = 42;
    _width_velocity = _height_velocity = 0;

    _activation_box = lv_obj_create(_root);
    prepareTransparentObject(_activation_box);
    lv_obj_set_size(
        _activation_box,
        lv_pct(compact_round ? 78 : 88),
        compact_round ? 238 : 250
    );
    lv_obj_set_flex_flow(_activation_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        _activation_box,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );
    lv_obj_set_style_pad_row(_activation_box, compact_round ? 12 : 18, LV_PART_MAIN);
    lv_obj_align(_activation_box, LV_ALIGN_CENTER, 0, compact_round ? -4 : -18);
    lv_obj_add_flag(_activation_box, LV_OBJ_FLAG_HIDDEN);

    _activation_code_label = lv_label_create(_activation_box);
    lv_obj_set_width(_activation_code_label, lv_pct(100));
    lv_obj_set_style_text_align(_activation_code_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(_activation_code_label, &lv_font_montserrat_44, LV_PART_MAIN);
    lv_obj_set_style_text_color(_activation_code_label, lv_color_hex(0x076D62), LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(_activation_code_label, 5, LV_PART_MAIN);

    _activation_message_label = lv_label_create(_activation_box);
    lv_obj_set_width(_activation_message_label, lv_pct(100));
    lv_obj_set_height(_activation_message_label, compact_round ? 142 : 150);
    lv_label_set_long_mode(_activation_message_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(_activation_message_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(_activation_message_label, _text_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(
        _activation_message_label,
        lv_color_hex(0x394550),
        LV_PART_MAIN
    );

    _subtitle_bar = lv_obj_create(_root);
    prepareTransparentObject(_subtitle_bar);
    lv_obj_set_size(
        _subtitle_bar,
        lv_pct(compact_round ? 62 : 100),
        subtitle_height
    );
    lv_obj_align(
        _subtitle_bar,
        LV_ALIGN_BOTTOM_MID,
        0,
        compact_round ? -43 : 0
    );
    lv_obj_set_style_bg_color(_subtitle_bar, lv_color_hex(0x20242A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_subtitle_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(_subtitle_bar, compact_round ? 12 : 16, LV_PART_MAIN);
    lv_obj_set_style_radius(_subtitle_bar, compact_round ? 20 : 0, LV_PART_MAIN);
    lv_obj_add_flag(_subtitle_bar, LV_OBJ_FLAG_HIDDEN);

    _subtitle_label = lv_label_create(_subtitle_bar);
    lv_obj_set_width(_subtitle_label, lv_pct(100));
    if (multiline_subtitle) {
        lv_obj_set_height(_subtitle_label, subtitle_height - 6);
    }
    lv_label_set_long_mode(
        _subtitle_label,
        multiline_subtitle ? LV_LABEL_LONG_MODE_DOTS : LV_LABEL_LONG_MODE_SCROLL_CIRCULAR
    );
    lv_obj_set_style_text_align(_subtitle_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(_subtitle_label, _text_font, LV_PART_MAIN);
    lv_obj_set_style_text_color(_subtitle_label, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(_subtitle_label, LV_ALIGN_CENTER, 0, 0);

    setNetworkReady(false);
    setStatus("");
    setEmotion("neutral");
    clearChatMessages();
    _idle_since = lv_tick_get();
    _animation = krox::startAnimation();
    advance();
    return true;
}

void XiaozhiUi::destroy()
{
    destroyView();
}

void XiaozhiUi::destroyView()
{
    restoreBrightness();
    if (_root) {
        lv_obj_delete(_root);
    }
    krox::stopAnimation(_animation);
    _animation = nullptr;
    _character = nullptr;
    _has_character = false;
    _power_idle = false;
    _celebration = 0;

    _root = nullptr;
    _top_bar = nullptr;
    _network_label = nullptr;
    _status_label = nullptr;
    _emoji_box = nullptr;
    _eyes[0] = _eyes[1] = nullptr;
    _activation_box = nullptr;
    _activation_code_label = nullptr;
    _activation_message_label = nullptr;
    _subtitle_bar = nullptr;
    _subtitle_label = nullptr;
    _network_state_valid = false;
    _network_ready = false;
    _activation_state_valid = false;
    _activation_visible = false;
    _emotion_name[0] = '\0';
}

void XiaozhiUi::setNetworkReady(bool ready)
{
    if (!_network_label) {
        return;
    }
    if (_network_state_valid && _network_ready == ready) {
        return;
    }
    lv_label_set_text(
        _network_label,
        ready ? FONT_AWESOME_WIFI : FONT_AWESOME_WIFI_SLASH
    );
    lv_obj_set_style_text_color(
        _network_label,
        lv_color_hex(ready ? 0x076D62 : 0x666D75),
        LV_PART_MAIN
    );
    _network_ready = ready;
    _network_state_valid = true;
}

void XiaozhiUi::setStatus(const char *status)
{
    setLabelTextIfChanged(_status_label, status);
}

void XiaozhiUi::setChatMessage(const char *role, const char *text)
{
    (void)role;
    if (!_subtitle_label || !_subtitle_bar) {
        return;
    }

    const char *value = text ? text : "";
    setLabelTextIfChanged(_subtitle_label, value);
    setHidden(_subtitle_bar, _activation_visible || value[0] == '\0');
}

void XiaozhiUi::clearChatMessages()
{
    setChatMessage("system", "");
}

void XiaozhiUi::setEmotion(const char *emotion)
{
    const char *name = emotion && emotion[0] ? emotion : "neutral";
    snprintf(_emotion_name, sizeof(_emotion_name), "%s", name);
}

void XiaozhiUi::advance()
{
    if (!_root) return;
    const uint32_t now = lv_tick_get();
    advanceIdlePower(now);
    krox::Clip clip = krox::Clip::Still;
    if (!_activation_visible && _power_level == 0) {
        switch (_activity) {
        case Activity::Idle:
        case Activity::Listening: clip = krox::Clip::Idle; break;
        case Activity::Connecting:
        case Activity::Thinking: clip = krox::Clip::Thinking; break;
        case Activity::Speaking: clip = krox::Clip::Speaking; break;
        case Activity::Error: break;
        }
    }
    const bool audio_live = _activity == Activity::Listening || _activity == Activity::Thinking ||
                            _activity == Activity::Speaking;
    krox::setAnimation(_animation, clip, _celebration, audio_live);
    if (krox::presentAnimation(_animation, _character)) _has_character = true;
    setHidden(_character, !_has_character || _activation_visible);
    setHidden(_emoji_box, _has_character || _activation_visible);
    if (_has_character || !_eyes[0] || _activation_visible) {
        _previous_tick = now;
        return;
    }
    const float dt = fminf((now - _previous_tick) / 1000.0f, 0.05f);
    _previous_tick = now;
    const float seconds = now / 1000.0f;
    float width = 26, height = 42;
    uint32_t color = 0x414953;
    switch (_activity) {
    case Activity::Connecting: height = 32; color = 0x51606B; break;
    case Activity::Listening: width = 66; height = 11; color = 0x076D62; break;
    case Activity::Thinking: width = 38; height = 14; color = 0x975618; break;
    case Activity::Speaking:
        width = 22;
        height = 64 + 8 * sinf(seconds * 5.1f);
        color = 0x414953;
        break;
    case Activity::Error: width = 32; height = 14; color = 0xB54E48; break;
    case Activity::Idle:
        if (now % 4300 > 4030 && now % 4300 < 4180) height = 6;
        if (strcmp(_emotion_name, "happy") == 0) { width = 36; height = 14; }
        break;
    }
    auto spring = [dt](float &value, float &velocity, float target) {
        velocity += (180.0f * (target - value) - 26.83f * velocity) * dt;
        value += velocity * dt;
    };
    spring(_eye_width, _width_velocity, width);
    spring(_eye_height, _height_velocity, height);
    const int w = static_cast<int>(lroundf(_eye_width));
    const int h = static_cast<int>(lroundf(_eye_height));
    for (int i = 0; i < 2; ++i) {
        lv_obj_set_size(_eyes[i], w, h);
        lv_obj_set_pos(_eyes[i], (i == 0 ? 62 : 158) - w / 2, 64 - h / 2);
        lv_obj_set_style_bg_color(_eyes[i], lv_color_hex(color), LV_PART_MAIN);
    }
}

void XiaozhiUi::restoreBrightness()
{
    if (_normal_brightness >= 0) bsp_display_brightness_set(_normal_brightness);
    _normal_brightness = -1;
    _power_level = 0;
}

void XiaozhiUi::advanceIdlePower(uint32_t now)
{
    if (!_power_idle || _activation_visible) {
        _idle_since = now;
        if (_power_level) restoreBrightness();
        return;
    }
    const uint32_t inactive = lv_display_get_inactive_time(lv_obj_get_display(_root));
    const uint32_t idle_time = (now - _idle_since < inactive) ? now - _idle_since : inactive;
    const int level = idle_time >= SleepMs ? 2 : (idle_time >= DimMs ? 1 : 0);
    if (level == _power_level) return;
    if (level == 0) {
        restoreBrightness();
        return;
    }
    if (_normal_brightness < 0) _normal_brightness = bsp_display_brightness_get();
    if (_normal_brightness < 0) return;
    const int target = level == 2 ? 0 : (_normal_brightness > 15 ? 15 : _normal_brightness);
    if (bsp_display_brightness_set(target) == ESP_OK) _power_level = level;
}

void XiaozhiUi::setActivation(const char *code, const char *message, bool visible)
{
    if (!_activation_box || !_emoji_box) {
        return;
    }

    setLabelTextIfChanged(_activation_code_label, code);
    setLabelTextIfChanged(_activation_message_label, message);
    if (!_activation_state_valid || _activation_visible != visible) {
        setHidden(_activation_box, !visible);
        if (visible) setHidden(_subtitle_bar, true);
        _activation_visible = visible;
        _activation_state_valid = true;
    }
}

bool XiaozhiUi::loadTextFont()
{
    if (_cbin_font) {
        _text_font = _cbin_font;
        return true;
    }
    FILE *file = fopen(COMMON_FONT_PATH, "rb");
    if (!file) {
        ESP_LOGW(TAG, "Common font is unavailable: %s", COMMON_FONT_PATH);
        return false;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    long file_size = ftell(file);
    if (file_size <= 0 || static_cast<size_t>(file_size) > MAX_COMMON_FONT_SIZE ||
            fseek(file, 0, SEEK_SET) != 0) {
        ESP_LOGW(TAG, "Common font has an invalid size: %ld", file_size);
        fclose(file);
        return false;
    }

    size_t size = static_cast<size_t>(file_size);
    auto *data = static_cast<uint8_t *>(
                     heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
                 );
    if (!data) {
        ESP_LOGW(TAG, "No PSRAM for common font (%u bytes)", static_cast<unsigned>(size));
        fclose(file);
        return false;
    }

    size_t read_size = fread(data, 1, size, file);
    fclose(file);
    if (read_size != size) {
        ESP_LOGW(TAG, "Common font read was incomplete (%u/%u)",
                 static_cast<unsigned>(read_size), static_cast<unsigned>(size));
        heap_caps_free(data);
        return false;
    }

    if (esp_lv_adapter_lock(-1) != ESP_OK) {
        ESP_LOGW(TAG, "Unable to lock LVGL while decoding the common font");
        heap_caps_free(data);
        return false;
    }
    lv_font_t *font = cbin_font_create(data);
    esp_lv_adapter_unlock();

    if (!font) {
        ESP_LOGW(TAG, "Common font could not be decoded");
        heap_caps_free(data);
        return false;
    }

    _font_data = data;
    _cbin_font = font;
    _text_font = font;
    ESP_LOGI(TAG, "Loaded common font from PSRAM (%u bytes)", static_cast<unsigned>(size));
    return true;
}

void XiaozhiUi::releaseTextFont()
{
    if (_cbin_font && esp_lv_adapter_lock(-1) != ESP_OK) {
        ESP_LOGE(TAG, "Unable to lock LVGL while releasing the common font");
        return;
    }
    if (_cbin_font) {
        cbin_font_delete(_cbin_font);
        _cbin_font = nullptr;
        esp_lv_adapter_unlock();
    }
    if (_font_data) {
        heap_caps_free(_font_data);
        _font_data = nullptr;
    }
}

} // namespace esp_brookesia::apps
