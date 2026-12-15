#pragma once

#include "KroxAnimationModel.hpp"
#include "lvgl.h"

namespace krox {

// The view owns one session reference and the FreeRTOS worker owns another.
// Only the view touches LVGL. Closing the view never waits for flash or JPEG.
struct Animation;
Animation *startAnimation();
void stopAnimation(Animation *animation);
void setAnimation(Animation *animation, Clip clip, uint32_t celebration, bool deferPreload);
bool presentAnimation(Animation *animation, lv_obj_t *image);

} // namespace krox
