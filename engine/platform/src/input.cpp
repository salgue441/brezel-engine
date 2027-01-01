#include "brezel/platform/input.hpp"

namespace brezel {

void InputState::begin_frame() {
    keys_pressed_.reset();
    keys_released_.reset();
    buttons_pressed_.reset();
    buttons_released_.reset();
    mouse_dx_ = mouse_dy_ = 0;
    wheel_x_ = wheel_y_ = 0;
}

void InputState::on_key_down(Key key, bool repeat) {
    if (key == Key::Unknown || repeat) return; // OS key repeat is not a new press
    if (!keys_down_.test(index(key))) keys_pressed_.set(index(key));
    keys_down_.set(index(key));
}

void InputState::on_key_up(Key key) {
    if (key == Key::Unknown) return;
    if (keys_down_.test(index(key))) keys_released_.set(index(key));
    keys_down_.reset(index(key));
}

void InputState::on_mouse_move(float x, float y, float dx, float dy) {
    mouse_x_ = x;
    mouse_y_ = y;
    mouse_dx_ += dx;
    mouse_dy_ += dy;
}

void InputState::on_mouse_button(MouseButton button, bool pressed) {
    if (index(button) >= kButtons) return;
    if (pressed) {
        if (!buttons_down_.test(index(button))) buttons_pressed_.set(index(button));
        buttons_down_.set(index(button));
    } else {
        if (buttons_down_.test(index(button))) buttons_released_.set(index(button));
        buttons_down_.reset(index(button));
    }
}

void InputState::on_mouse_wheel(float x, float y) {
    wheel_x_ += x;
    wheel_y_ += y;
}

} // namespace brezel
