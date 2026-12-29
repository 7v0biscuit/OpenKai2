// SPDX-License-Identifier: GPL-3.0-only
#include "../src/replay_camera.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
int failures = 0;

void expect(bool condition, const char *what) {
    if (!condition) {
        std::printf("FAILED: %s\n", what);
        ++failures;
    }
}

void normalise(float v[3]) {
    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i) v[i] /= length;
}

void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

void look(const float eye[4], const float target[4], float view[16]) {
    float forward[3]{target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    normalise(forward);
    const float up[3]{0.0f, 1.0f, 0.0f};
    float right[3], above[3];
    cross(forward, up, right);
    normalise(right);
    cross(right, forward, above);
    for (int i = 0; i < 3; ++i) {
        view[i * 4 + 0] = right[i];
        view[i * 4 + 1] = above[i];
        view[i * 4 + 2] = -forward[i];
        view[i * 4 + 3] = 0.0f;
    }
    for (int c = 0; c < 3; ++c)
        view[12 + c] = -(eye[0] * view[c] + eye[1] * view[4 + c] + eye[2] * view[8 + c]);
    view[15] = 1.0f;
}

void place(const float view[16], const float point[3], float out[3]) {
    for (int c = 0; c < 3; ++c)
        out[c] = point[0] * view[c] + point[1] * view[4 + c] + point[2] * view[8 + c] + view[12 + c];
}

void eyeOf(const float view[16], float out[3]) {
    for (int i = 0; i < 3; ++i)
        out[i] = -(view[i * 4] * view[12] + view[i * 4 + 1] * view[13] + view[i * 4 + 2] * view[14]);
}

bool near(float a, float b, float room = 1e-3f) { return std::fabs(a - b) <= room; }

void orbit_keeps_the_fight_in_place() {
    const float eye[4]{-4.765f, 12.0f, 43.197f, 1.0f}, target[4]{-4.889f, 12.0f, 0.341f, 1.0f};
    float view[16];
    look(eye, target, view);
    expect(openkai2::replay_camera::is_camera(view, eye, target), "a look-at view is recognised as the fight camera");
    float before[3];
    place(view, target, before);
    openkai2::replay_camera::orbit(view, eye, target, {1.0f, 0.5f, 0.6f});
    float after[3];
    place(view, target, after);
    expect(near(before[0], after[0]) && near(before[1], after[1]) && near(before[2] * 0.6f, after[2], 2e-3f),
           "the target stays centred and moves closer by the zoom");
    for (int i = 0; i < 3; ++i) {
        const float *row = view + i * 4;
        expect(near(row[0] * row[0] + row[1] * row[1] + row[2] * row[2], 1.0f), "rows stay unit length");
    }
    float moved[3];
    eyeOf(view, moved);
    const float offset[3]{moved[0] - target[0], moved[1] - target[1], moved[2] - target[2]};
    const float distance = std::sqrt(offset[0] * offset[0] + offset[1] * offset[1] + offset[2] * offset[2]);
    const float original = std::sqrt(0.124f * 0.124f + 42.856f * 42.856f);
    expect(near(distance, original * 0.6f, 0.01f), "the eye moves to the zoomed distance");
    expect(near(std::atan2(offset[1], std::sqrt(offset[0] * offset[0] + offset[2] * offset[2])), 0.5f, 1e-3f), "the eye rises by the pitch");
    const float before_yaw = std::atan2(eye[0] - target[0], eye[2] - target[2]);
    expect(near(std::remainder(std::atan2(offset[0], offset[2]) - before_yaw, 6.2831853f), 1.0f, 1e-3f), "the eye turns by the yaw");
    float again[3];
    place(view, moved, again);
    expect(near(again[0], 0.0f) && near(again[1], 0.0f) && near(again[2], 0.0f), "the moved eye sits at the camera origin");
}

void orbit_limits_the_height() {
    const float eye[4]{0.0f, 10.0f, 40.0f, 1.0f}, target[4]{0.0f, 10.0f, 0.0f, 1.0f};
    float view[16];
    look(eye, target, view);
    openkai2::replay_camera::orbit(view, eye, target, {0.0f, 3.0f, 1.0f});
    float moved[3];
    eyeOf(view, moved);
    const float rise = std::atan2(moved[1] - target[1], std::fabs(moved[2] - target[2]));
    expect(near(rise, openkai2::replay_camera::highest_elevation, 1e-3f), "the camera stops before passing over the top");
}

void other_matrices_are_left_alone() {
    const float eye[4]{1.0f, 2.0f, 30.0f, 1.0f}, target[4]{0.0f, 2.0f, 0.0f, 1.0f};
    float view[16];
    look(eye, target, view);
    const float wrong_eye[4]{9.0f, 2.0f, 30.0f, 1.0f};
    expect(!openkai2::replay_camera::is_camera(view, wrong_eye, target), "an eye that does not match the matrix is not the camera");
    float scaled[16];
    for (int i = 0; i < 16; ++i) scaled[i] = view[i] * (i < 12 ? 2.0f : 1.0f);
    expect(!openkai2::replay_camera::is_camera(scaled, eye, target), "a scaled matrix is not the camera");
    const float above[4]{1.0f, 40.0f, 30.0f, 1.0f}, straight_below[4]{1.0f, 2.0f, 30.0f, 1.0f};
    look(above, target, view);
    expect(!openkai2::replay_camera::is_camera(view, above, straight_below), "a target on top of the eye is not the camera");
    expect(openkai2::CameraTurn{}.still(), "the default turn leaves the view alone");
}
}

void both_layouts_find_the_fight() {
    const float view[16]{-0.10214f, 0.0f, -0.99477f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.99477f, 0.0f, -0.10214f, 0.0f, -70.848f, -12.992f, -83.764f, 1.0f};
    const float fighters[8]{14.602f, 13.001f, 120.636f, 1.0f, 23.969f, 13.001f, 38.569f, 1.0f};
    float eye[4], target[4];
    expect(openkai2::replay_camera::find_focus(view, fighters, openkai2::CameraLayout::two_focus_points, eye, target),
           "two fighters in front of the camera give the fight centre");
    expect(near(eye[0], -90.537f, 0.05f) && near(eye[1], 12.992f, 0.05f) && near(eye[2], 61.959f, 0.05f), "the eye comes from the matrix");
    expect(near(target[0], 19.286f, 0.01f) && near(target[2], 79.602f, 0.01f), "the target is halfway between the fighters");
    const float behind[8]{-200.0f, 13.0f, 50.0f, 1.0f, -190.0f, 13.0f, 70.0f, 1.0f};
    expect(!openkai2::replay_camera::find_focus(view, behind, openkai2::CameraLayout::two_focus_points, eye, target),
           "points behind the camera are not the fight");
    const float unset[8]{14.602f, 13.001f, 120.636f, 0.0f, 23.969f, 13.001f, 38.569f, 0.0f};
    expect(!openkai2::replay_camera::find_focus(view, unset, openkai2::CameraLayout::two_focus_points, eye, target),
           "points without a w of one are not the fight");
    const float camera_eye[4]{-4.765f, 12.0f, 43.197f, 1.0f}, camera_target[4]{-4.889f, 12.0f, 0.341f, 1.0f};
    float looking[16];
    look(camera_eye, camera_target, looking);
    float stored[8];
    std::copy(camera_eye, camera_eye + 4, stored);
    std::copy(camera_target, camera_target + 4, stored + 4);
    expect(openkai2::replay_camera::find_focus(looking, stored, openkai2::CameraLayout::eye_then_target, eye, target),
           "a stored eye and target are used as they are");
}

int main() {
    both_layouts_find_the_fight();
    orbit_keeps_the_fight_in_place();
    orbit_limits_the_height();
    other_matrices_are_left_alone();
    if (failures) return EXIT_FAILURE;
    std::puts("replay camera checks passed");
    return EXIT_SUCCESS;
}
