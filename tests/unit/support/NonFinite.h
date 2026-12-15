#pragma once

#include <cstdint>
#include <cstring>

// Real NaN / Inf test inputs. Release builds use -ffast-math, under which clang treats
// std::numeric_limits<T>::quiet_NaN() / infinity() as values that cannot occur and folds
// them to an arbitrary constant (Apple clang 21 turns quiet_NaN() into 32.0 and
// infinity() into 0.0), so a test passing them checks nothing. These build the value
// from its bit pattern and read it back through a volatile so it can't be folded.
namespace testsupport {
template <typename T>
inline T Opaque(T v) {
    volatile T x = v;
    return x;
}
inline float NanF() { const uint32_t b = 0x7FC00000U; float f; std::memcpy(&f, &b, sizeof f); return Opaque(f); }
inline double NanD() { const uint64_t b = 0x7FF8000000000000ULL; double d; std::memcpy(&d, &b, sizeof d); return Opaque(d); }
inline float InfF() { const uint32_t b = 0x7F800000U; float f; std::memcpy(&f, &b, sizeof f); return Opaque(f); }
inline double InfD() { const uint64_t b = 0x7FF0000000000000ULL; double d; std::memcpy(&d, &b, sizeof d); return Opaque(d); }
inline float Nan(float) { return NanF(); }
inline double Nan(double) { return NanD(); }
inline float Inf(float) { return InfF(); }
inline double Inf(double) { return InfD(); }
} // namespace testsupport
