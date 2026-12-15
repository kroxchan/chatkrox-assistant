/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"

namespace krox { struct Animation; }

namespace esp_brookesia::apps {

class XiaozhiUi {
public:
    using ActionCallback = void (*)(void *context);
    enum class Activity { Idle, Connecting, Listening, Thinking, Speaking, Error };

    XiaozhiUi() = default;
    ~XiaozhiUi();

    XiaozhiUi(const XiaozhiUi &) = delete;
    XiaozhiUi &operator=(const XiaozhiUi &) = delete;

    bool preload();
    bool create(
        lv_obj_t *parent,
        ActionCallback action_callback,
        void *action_context,
        bool multiline_subtitle = false
    );
    void destroy();

    void setNetworkReady(bool ready);
    void setStatus(const char *status);
    void setChatMessage(const char *role, const char *text);
    void clearChatMessages();
    void setEmotion(const char *emotion);
    void setActivation(const char *code, const char *message, bool visible);
    void setActivity(Activity activity) { _activity = activity; }
    void setPowerIdle(bool idle) { _power_idle = idle; }
    void celebrateBinding() { ++_celebration; }
    void advance();

    lv_obj_t *root() const
    {
        return _root;
    }

private:
    bool loadTextFont();
    void destroyView();
    void releaseTextFont();
    void restoreBrightness();
    void advanceIdlePower(uint32_t now);

    lv_obj_t *_root = nullptr;
    lv_obj_t *_top_bar = nullptr;
    lv_obj_t *_network_label = nullptr;
    lv_obj_t *_status_label = nullptr;
    lv_obj_t *_emoji_box = nullptr;
    lv_obj_t *_character = nullptr;
    lv_obj_t *_eyes[2] = {};
    lv_obj_t *_activation_box = nullptr;
    lv_obj_t *_activation_code_label = nullptr;
    lv_obj_t *_activation_message_label = nullptr;
    lv_obj_t *_subtitle_bar = nullptr;
    lv_obj_t *_subtitle_label = nullptr;

    uint8_t *_font_data = nullptr;
    lv_font_t *_cbin_font = nullptr;
    const lv_font_t *_text_font = nullptr;
    Activity _activity = Activity::Idle;
    krox::Animation *_animation = nullptr;
    bool _has_character = false;
    bool _power_idle = false;
    uint32_t _idle_since = 0;
    uint32_t _celebration = 0;
    int _normal_brightness = -1;
    int _power_level = 0;
    uint32_t _previous_tick = 0;
    float _eye_width = 26, _eye_height = 42;
    float _width_velocity = 0, _height_velocity = 0;

    bool _network_state_valid = false;
    bool _network_ready = false;
    bool _activation_state_valid = false;
    bool _activation_visible = false;
    char _emotion_name[32] = {};
};

} // namespace esp_brookesia::apps
