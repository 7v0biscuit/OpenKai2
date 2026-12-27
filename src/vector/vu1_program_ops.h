// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "runtime/ps2_vu1.h"
#include "vector/vu1_programs.h"
#include <cstring>
#include <smmintrin.h>
#if defined(__GNUC__) || defined(__clang__)
#define VU_RARE(x) __builtin_expect(!!(x), 0)
#define VU_INLINE static inline __attribute__((always_inline))
#else
#define VU_RARE(x) (x)
#define VU_INLINE static __forceinline
#endif
extern __m128 vuVf0, vuOne, vuMaximum, vuMinimum, vuAbsolute, vuSign, vuFixed[3], vuFloat[3];

VU_INLINE __m128 vuFill(uint32_t value) {
    return _mm_castsi128_ps(_mm_set1_epi32(int32_t(value)));
}
VU_INLINE __m128 vuFill1(__m128 value) { return _mm_shuffle_ps(value, value, 0); }
VU_INLINE __m128 vuClamp(__m128 value) {
    return _mm_max_ps(_mm_min_ps(value, vuMaximum), vuMinimum);
}
VU_INLINE __m128i vuOrder(__m128 value) {
    const __m128i raw = _mm_castps_si128(value);
    return _mm_xor_si128(raw, _mm_srli_epi32(_mm_srai_epi32(raw, 31), 1));
}
VU_INLINE __m128 vuMax(__m128 a, __m128 b) {
    return _mm_blendv_ps(b, a, _mm_castsi128_ps(_mm_cmpgt_epi32(vuOrder(a), vuOrder(b))));
}
VU_INLINE __m128 vuMin(__m128 a, __m128 b) {
    return _mm_blendv_ps(b, a, _mm_castsi128_ps(_mm_cmpgt_epi32(vuOrder(b), vuOrder(a))));
}
VU_INLINE uint32_t vuMac(__m128 value) {
    static constexpr uint8_t flip[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};
    return uint32_t(flip[_mm_movemask_ps(value)] << 4) |
           flip[_mm_movemask_ps(_mm_cmpeq_ps(value, _mm_setzero_ps()))];
}
VU_INLINE uint32_t vuClip(uint32_t flag, __m128 value, __m128 limit) {
    const __m128 high = _mm_and_ps(_mm_shuffle_ps(limit, limit, 0xFF), vuAbsolute);
    const __m128 low = _mm_or_ps(high, vuSign);
    const __m128 below = _mm_cmpnle_ps(low, value), above = _mm_cmplt_ps(high, value);
    const uint32_t xy = uint32_t(_mm_movemask_ps(_mm_unpacklo_ps(above, below)));
    const uint32_t z = uint32_t(_mm_movemask_ps(_mm_unpackhi_ps(above, below))) & 3u;
    return ((flag << 6) | (z << 4) | xy) & 0xffffffu;
}
VU_INLINE __m128 vuToFixed(__m128 source, __m128 scaled) {
    const __m128i value = _mm_cvttps_epi32(scaled);
    const __m128i positive = _mm_srai_epi32(_mm_castps_si128(_mm_xor_ps(source, vuSign)), 31);
    const __m128i saturated = _mm_cmpeq_epi32(value, _mm_castps_si128(vuSign));
    return _mm_castsi128_ps(_mm_add_epi32(value, _mm_and_si128(positive, saturated)));
}
VU_INLINE __m128 vuFTOI0(__m128 v) { return vuToFixed(v, v); }
VU_INLINE __m128 vuFTOI4(__m128 v) { return vuToFixed(v, _mm_mul_ps(v, vuFixed[0])); }
VU_INLINE __m128 vuFTOI12(__m128 v) { return vuToFixed(v, _mm_mul_ps(v, vuFixed[1])); }
VU_INLINE __m128 vuFTOI15(__m128 v) { return vuToFixed(v, _mm_mul_ps(v, vuFixed[2])); }
VU_INLINE __m128 vuITOF0(__m128 v) { return _mm_cvtepi32_ps(_mm_castps_si128(v)); }
VU_INLINE __m128 vuITOF4(__m128 v) { return _mm_mul_ps(vuITOF0(v), vuFloat[0]); }
VU_INLINE __m128 vuITOF12(__m128 v) { return _mm_mul_ps(vuITOF0(v), vuFloat[1]); }
VU_INLINE __m128 vuITOF15(__m128 v) { return _mm_mul_ps(vuITOF0(v), vuFloat[2]); }
VU_INLINE __m128 vuABS(__m128 v) { return _mm_and_ps(v, vuAbsolute); }

inline constexpr uint32_t vuInvalid = 0x410u, vuDivide = 0x820u;
VU_INLINE bool vuIsZero(__m128 v) { return _mm_comieq_ss(v, _mm_setzero_ps()) && _mm_comige_ss(v, v); }
VU_INLINE __m128 vuDiv(__m128 a, __m128 b, uint32_t &flag) {
    if (VU_RARE(vuIsZero(b))) {
        flag = vuIsZero(a) ? vuInvalid : vuDivide;
        return _mm_or_ps(_mm_and_ps(_mm_xor_ps(a, b), vuSign), vuMaximum);
    }
    flag = 0u;
    return vuClamp(_mm_div_ss(a, b));
}
VU_INLINE __m128 vuSqrt(__m128 value, uint32_t &flag) {
    flag = 0u;
    if (_mm_movemask_ps(value) & 1) {
        flag = vuInvalid;
        value = _mm_and_ps(value, vuAbsolute);
    }
    return _mm_sqrt_ss(_mm_min_ss(value, vuMaximum));
}
VU_INLINE __m128 vuRsqrt(__m128 a, __m128 b, uint32_t &flag) {
    flag = 0u;
    if (_mm_movemask_ps(b) & 1) {
        flag = vuInvalid;
        b = _mm_and_ps(b, vuAbsolute);
    }
    b = _mm_sqrt_ss(b);
    if (VU_RARE(vuIsZero(b))) {
        flag = vuIsZero(a) ? vuInvalid : vuDivide;
        return _mm_or_ps(_mm_and_ps(a, vuSign), vuMaximum);
    }
    return vuClamp(_mm_div_ss(a, b));
}
template <int mask> VU_INLINE void vuStore(uint8_t *place, __m128 value) {
    float *out = reinterpret_cast<float *>(place);
    if constexpr (mask == 15)
        _mm_storeu_ps(out, value);
    else if constexpr (mask != 0)
        _mm_storeu_ps(out, _mm_blend_ps(_mm_loadu_ps(out), value, mask));
}
template <int mask> VU_INLINE void vuStoreInt(uint8_t *place, uint32_t value) {
    for (int lane = 0; lane < 4; ++lane)
        if (mask >> lane & 1)
            std::memcpy(place + lane * 4, &value, 4);
}
VU_INLINE uint32_t vuHalf(const uint8_t *place) {
    uint16_t value;
    std::memcpy(&value, place, 2);
    return value;
}
VU_INLINE __m128 vuFlagVector(uint32_t mac) {
    alignas(16) uint32_t lanes[4];
    for (uint32_t lane = 0; lane < 4u; ++lane)
        lanes[lane] = (mac >> (3u - lane) & 1u ? 0u : 0x3f800000u) | (mac >> (7u - lane) & 1u) << 31;
    return _mm_castsi128_ps(_mm_load_si128(reinterpret_cast<const __m128i *>(lanes)));
}
VU_INLINE uint32_t vuStatus(uint32_t status, __m128 last, __m128 signs, __m128 zeros) {
    const uint32_t mac = vuMac(last);
    return status | (mac & 15u ? 1u : 0u) | (mac & 0xf0u ? 2u : 0u) | (_mm_movemask_ps(zeros) ? 0x40u : 0u) |
           (_mm_movemask_ps(signs) ? 0x80u : 0u);
}
#define VU_FLAGS(result) \
    lr = result; \
    sg = _mm_or_ps(sg, result); \
    ze = _mm_or_ps(ze, _mm_cmpeq_ps(result, _mm_setzero_ps()))
#define VU_EACH_VF(X) \
    X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) X(16) X(17) X(18) \
        X(19) X(20) X(21) X(22) X(23) X(24) X(25) X(26) X(27) X(28) X(29) X(30) X(31)
#define VU_EACH_VI(X) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15)
#define VU_LOAD_VF(n) __m128 f##n = _mm_loadu_ps(run.state.vf[n]);
#define VU_LOAD_VI(n) uint32_t v##n = uint16_t(run.state.vi[n]);
#define VU_STORE_VF(n) _mm_storeu_ps(run.state.vf[n], f##n);
#define VU_STORE_VI(n) run.state.vi[n] = int16_t(v##n);
#define VU_LOAD \
    uint8_t *const mem = run.memory; \
    int64_t cy = run.cycles; \
    const __m128 f0 = vuVf0; \
    VU_EACH_VF(VU_LOAD_VF) \
    VU_EACH_VI(VU_LOAD_VI) \
    __m128 ac = _mm_loadu_ps(run.state.acc), iv = vuFill1(_mm_load_ss(&run.state.i)); \
    __m128 q = _mm_load_ss(&run.state.q), qn = q; \
    __m128 lr = vuFlagVector(run.state.mac), sg = _mm_setzero_ps(), ze = sg; \
    uint32_t cl = run.state.clip, c0 = cl, c1 = cl, c2 = cl, c3 = cl; \
    uint32_t ma = run.state.mac, m0 = ma, m1 = ma, m2 = ma, m3 = ma; \
    uint32_t st = run.state.status & ~3u, dv = 0u, xk = 0u, vb = 0u, jt = 0u; \
    (void)f0, (void)c0, (void)c1, (void)c2, (void)c3, (void)ma, (void)m0, (void)m1, (void)m2, (void)m3; \
    (void)dv, (void)xk, (void)vb, (void)jt, (void)mem;
#define VU_STORE \
    VU_EACH_VF(VU_STORE_VF) \
    VU_EACH_VI(VU_STORE_VI) \
    _mm_storeu_ps(run.state.acc, ac); \
    _mm_store_ss(&run.state.i, iv); \
    _mm_store_ss(&run.state.q, q); \
    run.state.mac = vuMac(lr); \
    run.state.status = vuStatus(st, lr, sg, ze); \
    run.state.clip = cl; \
    run.cycles = cy;
