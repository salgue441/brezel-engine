#include "brezel/platform/input.hpp"
#include "brezel/platform/window.hpp"

#include <doctest/doctest.h>

using brezel::InputState;
using brezel::Key;
using brezel::MouseButton;

TEST_CASE("a key press is an edge for one frame and stays down") {
    InputState in;
    in.begin_frame();
    in.on_key_down(Key::W, false);
    CHECK(in.down(Key::W));
    CHECK(in.pressed(Key::W));

    in.begin_frame(); // next frame, no new events
    CHECK(in.down(Key::W));
    CHECK_FALSE(in.pressed(Key::W));
}

TEST_CASE("key release is an edge for one frame") {
    InputState in;
    in.on_key_down(Key::Space, false);
    in.begin_frame();
    in.on_key_up(Key::Space);
    CHECK_FALSE(in.down(Key::Space));
    CHECK(in.released(Key::Space));

    in.begin_frame();
    CHECK_FALSE(in.released(Key::Space));
}

TEST_CASE("OS key repeat does not count as a new press") {
    InputState in;
    in.on_key_down(Key::A, false);
    in.begin_frame();
    in.on_key_down(Key::A, true);
    CHECK(in.down(Key::A));
    CHECK_FALSE(in.pressed(Key::A));
}

TEST_CASE("a release without a prior press is ignored") {
    InputState in;
    in.on_key_up(Key::Q);
    CHECK_FALSE(in.released(Key::Q));
}

TEST_CASE("unknown keys are ignored") {
    InputState in;
    in.on_key_down(Key::Unknown, false);
    CHECK_FALSE(in.down(Key::Unknown));
}

TEST_CASE("mouse motion accumulates within a frame and resets on the next") {
    InputState in;
    in.begin_frame();
    in.on_mouse_move(10, 20, 3, -1);
    in.on_mouse_move(14, 19, 4, -1);
    CHECK(in.mouse_x() == doctest::Approx(14));
    CHECK(in.mouse_y() == doctest::Approx(19));
    CHECK(in.mouse_dx() == doctest::Approx(7));
    CHECK(in.mouse_dy() == doctest::Approx(-2));

    in.begin_frame();
    CHECK(in.mouse_dx() == doctest::Approx(0));
    CHECK(in.mouse_x() == doctest::Approx(14)); // position persists
}

TEST_CASE("mouse buttons track down, pressed and released") {
    InputState in;
    in.begin_frame();
    in.on_mouse_button(MouseButton::Left, true);
    CHECK(in.down(MouseButton::Left));
    CHECK(in.pressed(MouseButton::Left));
    CHECK_FALSE(in.down(MouseButton::Right));

    in.begin_frame();
    in.on_mouse_button(MouseButton::Left, false);
    CHECK_FALSE(in.down(MouseButton::Left));
    CHECK(in.released(MouseButton::Left));
}

TEST_CASE("out-of-range mouse buttons are ignored") {
    InputState in;
    in.on_mouse_button(MouseButton::Count, true);
    CHECK_FALSE(in.down(MouseButton::Left));
}

TEST_CASE("wheel motion accumulates per frame") {
    InputState in;
    in.begin_frame();
    in.on_mouse_wheel(0, 1);
    in.on_mouse_wheel(0, 2);
    CHECK(in.wheel_y() == doctest::Approx(3));
    in.begin_frame();
    CHECK(in.wheel_y() == doctest::Approx(0));
}

TEST_CASE("apply routes events into the input state") {
    InputState in;
    in.begin_frame();
    brezel::apply(in, brezel::event::KeyDown{Key::Left, false});
    brezel::apply(in, brezel::event::MouseButtonChange{MouseButton::Right, true});
    brezel::apply(in, brezel::event::Resized{800, 600}); // carries no input
    CHECK(in.pressed(Key::Left));
    CHECK(in.pressed(MouseButton::Right));
}
