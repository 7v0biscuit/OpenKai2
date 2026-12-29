// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

class PS2Runtime;

namespace openkai2 {

struct CameraTurn {
    float yaw = 0.0f, pitch = 0.0f, zoom = 1.0f;
    [[nodiscard]] bool still() const noexcept { return yaw == 0.0f && pitch == 0.0f && zoom == 1.0f; }
};

enum class CameraLayout { eye_then_target, two_focus_points };

namespace replay_camera {

constexpr float lowest_elevation = -0.15f, highest_elevation = 1.35f, nearest = 0.35f, farthest = 2.5f;

inline float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

inline bool is_camera(const float view[16], const float eye[4], const float target[4]) {
    for (int i = 0; i < 16; ++i)
        if (!std::isfinite(view[i])) return false;
    for (int i = 0; i < 4; ++i)
        if (!std::isfinite(eye[i]) || !std::isfinite(target[i])) return false;
    if (std::fabs(eye[3] - 1.0f) > 1e-4f || std::fabs(view[15] - 1.0f) > 1e-4f) return false;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(view[i * 4 + 3]) > 1e-4f || std::fabs(dot3(view + i * 4, view + i * 4) - 1.0f) > 2e-3f) return false;
        for (int j = i + 1; j < 3; ++j)
            if (std::fabs(dot3(view + i * 4, view + j * 4)) > 2e-3f) return false;
    }
    const float scale = std::max(1.0f, std::sqrt(dot3(eye, eye)));
    for (int i = 0; i < 3; ++i)
        if (std::fabs(-dot3(view + i * 4, view + 12) - eye[i]) > 0.02f * scale) return false;
    const float offset[3]{eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};
    return dot3(offset, offset) > 0.25f && offset[0] * offset[0] + offset[2] * offset[2] > 0.01f;
}

inline void eye_of(const float view[16], float eye[4]) {
    for (int i = 0; i < 3; ++i) eye[i] = -dot3(view + i * 4, view + 12);
    eye[3] = 1.0f;
}

inline bool ahead(const float view[16], const float point[4]) {
    float seen[3];
    for (int c = 0; c < 3; ++c) seen[c] = point[0] * view[c] + point[1] * view[4 + c] + point[2] * view[8 + c] + view[12 + c];
    const float depth = -seen[2];
    return depth > 1.0f && std::fabs(seen[0]) < 0.5f * depth && std::fabs(seen[1]) < 0.5f * depth;
}

inline bool find_focus(const float view[16], const float after[8], CameraLayout layout, float eye[4], float target[4]) {
    if (layout == CameraLayout::eye_then_target) {
        std::copy(after, after + 4, eye);
        std::copy(after + 4, after + 8, target);
    } else {
        if (std::fabs(after[3] - 1.0f) > 1e-4f || std::fabs(after[7] - 1.0f) > 1e-4f) return false;
        eye_of(view, eye);
        for (int i = 0; i < 3; ++i) target[i] = 0.5f * (after[i] + after[4 + i]);
        target[3] = 1.0f;
        if (!ahead(view, target)) return false;
    }
    return is_camera(view, eye, target);
}

inline void rotation(const float axis[3], float angle, float out[9]) {
    const float c = std::cos(angle), s = std::sin(angle), k = 1.0f - c;
    const float x = axis[0], y = axis[1], z = axis[2];
    const float m[9]{c + x * x * k, x * y * k - z * s, x * z * k + y * s,
                     y * x * k + z * s, c + y * y * k, y * z * k - x * s,
                     z * x * k - y * s, z * y * k + x * s, c + z * z * k};
    std::copy(m, m + 9, out);
}

inline void orbit(float view[16], const float eye[4], const float target[4], CameraTurn turn) {
    const float offset[3]{eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};
    const float flat = std::sqrt(offset[0] * offset[0] + offset[2] * offset[2]);
    const float elevation = std::atan2(offset[1], flat);
    const float lift = std::clamp(elevation + turn.pitch, std::min(elevation, lowest_elevation), std::max(elevation, highest_elevation)) - elevation;
    const float across[3]{-offset[2] / flat, 0.0f, offset[0] / flat}, up[3]{0.0f, 1.0f, 0.0f};
    float tilt[9], spin[9], q[9];
    rotation(across, lift, tilt);
    rotation(up, turn.yaw, spin);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            q[i * 3 + j] = spin[i * 3] * tilt[j] + spin[i * 3 + 1] * tilt[3 + j] + spin[i * 3 + 2] * tilt[6 + j];
    const float zoom = std::clamp(turn.zoom, nearest, farthest);
    float moved[3];
    for (int i = 0; i < 3; ++i)
        moved[i] = target[i] + zoom * (q[i * 3] * offset[0] + q[i * 3 + 1] * offset[1] + q[i * 3 + 2] * offset[2]);
    float rows[12];
    for (int i = 0; i < 3; ++i)
        for (int c = 0; c < 3; ++c)
            rows[i * 4 + c] = q[i * 3] * view[c] + q[i * 3 + 1] * view[4 + c] + q[i * 3 + 2] * view[8 + c];
    for (int i = 0; i < 3; ++i) {
        for (int c = 0; c < 3; ++c) view[i * 4 + c] = rows[i * 4 + c];
        view[i * 4 + 3] = 0.0f;
    }
    for (int c = 0; c < 3; ++c)
        view[12 + c] = -(moved[0] * rows[c] + moved[1] * rows[4 + c] + moved[2] * rows[8 + c]);
    view[15] = 1.0f;
}

}

void install_replay_camera(PS2Runtime &runtime, uint32_t set_view, uint32_t focus_offset, CameraLayout layout);
void update_replay_camera();

}
