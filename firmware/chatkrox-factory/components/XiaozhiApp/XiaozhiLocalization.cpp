/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "XiaozhiLocalization.hpp"

#include <stddef.h>

#include "sdkconfig.h"

namespace esp_brookesia::apps {

namespace {

#if defined(CONFIG_XIAOZHI_APP_UI_LANGUAGE_SIMPLIFIED_CHINESE)
constexpr const char *UI_TEXTS[] = {
    "请在设置中连接 Wi-Fi",
    "正在准备",
    "等待绑定",
    "正在连接",
    "按 BOOT 开始",
    "聆听中",
    "思考中",
    "正在说话",
    "服务异常",
    "打开绑定页\nchatkrox.top:34173/chatkrox/bind\n输入激活码与设备码",
};
#else
constexpr const char *UI_TEXTS[] = {
    "Network connection required",
    "Preparing Chatkrox",
    "Waiting for device binding",
    "Connecting",
    "Standby",
    "Listening",
    "Thinking",
    "Speaking",
    "Service unavailable",
    "Open the binding page\nchatkrox.top:34173/chatkrox/bind\nEnter the activation and device codes",
};
#endif

constexpr size_t UI_TEXT_COUNT =
    static_cast<size_t>(XiaozhiUiText::Count);
static_assert(
    sizeof(UI_TEXTS) / sizeof(UI_TEXTS[0]) == UI_TEXT_COUNT,
    "Chatkrox UI text catalog is incomplete"
);

} // namespace

const char *xiaozhiUiText(XiaozhiUiText text)
{
    size_t index = static_cast<size_t>(text);
    return index < UI_TEXT_COUNT ? UI_TEXTS[index] : "";
}

} // namespace esp_brookesia::apps
