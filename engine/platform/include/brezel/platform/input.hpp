#pragma once

#include "brezel/core/types.hpp"

#include <bitset>

namespace brezel {

enum class Key : u16 {
    Unknown,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Space, Enter, Escape, Tab, Backspace,
    Left, Right, Up, Down,
    LeftShift, RightShift, LeftCtrl, RightCtrl, LeftAlt, RightAlt,
    Count
};

enum class MouseButton : u8 { Left = 1, Middle = 2, Right = 3, X1 = 4, X2 = 5, Count = 6 };

// Polled input state, built from the event stream. Call begin_frame() once per frame *before* feeding that
// frame's events: it clears the per-frame edges (pressed, released) and accumulated motion.
class InputState {
public:
    void begin_frame();

    void on_key_down(Key key, bool repeat);
    void on_key_up(Key key);
    void on_mouse_move(float x, float y, float dx, float dy);
    void on_mouse_button(MouseButton button, bool pressed);
    void on_mouse_wheel(float x, float y);

    bool down(Key key) const { return keys_down_.test(index(key)); }
    bool pressed(Key key) const { return keys_pressed_.test(index(key)); }   // went down this frame
    bool released(Key key) const { return keys_released_.test(index(key)); } // went up this frame

    bool down(MouseButton b) const { return buttons_down_.test(index(b)); }
    bool pressed(MouseButton b) const { return buttons_pressed_.test(index(b)); }
    bool released(MouseButton b) const { return buttons_released_.test(index(b)); }

    float mouse_x() const { return mouse_x_; }
    float mouse_y() const { return mouse_y_; }
    float mouse_dx() const { return mouse_dx_; } // motion accumulated this frame
    float mouse_dy() const { return mouse_dy_; }
    float wheel_x() const { return wheel_x_; }
    float wheel_y() const { return wheel_y_; }

private:
    static constexpr usize kKeys = static_cast<usize>(Key::Count);
    static constexpr usize kButtons = static_cast<usize>(MouseButton::Count);
    static constexpr usize index(Key k) { return static_cast<usize>(k); }
    static constexpr usize index(MouseButton b) { return static_cast<usize>(b); }

    std::bitset<kKeys> keys_down_, keys_pressed_, keys_released_;
    std::bitset<kButtons> buttons_down_, buttons_pressed_, buttons_released_;
    float mouse_x_ = 0, mouse_y_ = 0, mouse_dx_ = 0, mouse_dy_ = 0;
    float wheel_x_ = 0, wheel_y_ = 0;
};

} // namespace brezel
