#pragma once
#include <cstdint>

namespace esp_brookesia::apps {

// Active-low BOOT is sampled by its own task, never by the LVGL timer.
class ChatkroxButton {
public:
    bool sample(uint32_t now, bool down, bool visible)
    {
        if (!visible || !_initialized) {
            _initialized = true;
            _raw = _stable = down;
            _changed = now;
            _armed = false;
            _pressed = false;
            return false;
        }
        if (down != _raw) {
            // A 40ms tap may release exactly when the next sample would have
            // confirmed its 35ms debounce. Preserve that observed duration.
            if (_raw && !down && _armed && !_pressed && now - _changed >= 40) {
                _pressed = true;
                _pressed_at = _changed;
                _stable = true;
            }
            _raw = down;
            _changed = now;
        }
        if (now - _changed < 35) return false;
        if (!down && !_armed) {
            _armed = true;
            _stable = false;
            _pressed = false;
            return false;
        }
        if (_stable == down) return false;
        _stable = down;
        if (down) {
            _pressed = _armed;
            _pressed_at = _changed;
            return false;
        }
        const uint32_t held = _changed - _pressed_at;
        const bool clicked = _pressed && held >= 40 && held <= 800;
        _pressed = false;
        return clicked;
    }
private:
    bool _initialized = false, _raw = false, _stable = false;
    bool _armed = false, _pressed = false;
    uint32_t _changed = 0, _pressed_at = 0;
};

} // namespace esp_brookesia::apps
