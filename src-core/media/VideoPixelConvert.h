#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// CPU pixel kernels shared by the video readers: BGRA -> RGB(A)/BGR(A) with the
// near-black snap, and the in-place snap. Near-black means R, G and B are ALL
// <= 4; such pixels become exact (0,0,0) so TransparentBlack treats H.264 dark
// artifacts like (2,0,2) as transparent, while deliberately dark single-channel
// content such as (0,0,10) survives. Alpha is always copied unchanged.

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "../utils/Parallel.h"

#if defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC))
#include <emmintrin.h>
#define XL_VIDEO_PIXEL_SSE2 1
#endif

namespace VideoPixelConvert {

// The word kernels read a B,G,R,A pixel as one uint32 with B in the low byte.
static_assert(std::endian::native == std::endian::little, "VideoPixelConvert assumes a little-endian target");

namespace detail {

template <bool BGROut, int DstPB>
inline void ConvertBGRARowScalar(const uint8_t* src, uint8_t* dst, uint32_t from, uint32_t w) {
    for (uint32_t x = from; x < w; ++x) {
        uint32_t v;
        std::memcpy(&v, src + (size_t)x * 4, 4);
        const uint32_t b = v & 0xFF;
        const uint32_t g = (v >> 8) & 0xFF;
        const uint32_t r = (v >> 16) & 0xFF;
        const uint32_t keep = 0u - (uint32_t)((b > 4) | (g > 4) | (r > 4));
        const uint32_t rgb = BGROut ? (v & 0x00FFFFFF) : (r | (g << 8) | (b << 16));
        const uint32_t out = (v & 0xFF000000) | (rgb & keep);
        if constexpr (DstPB == 4) {
            std::memcpy(dst + (size_t)x * 4, &out, 4);
        } else {
            uint8_t* p = dst + (size_t)x * 3;
            p[0] = (uint8_t)out;
            p[1] = (uint8_t)(out >> 8);
            p[2] = (uint8_t)(out >> 16);
        }
    }
}

template <bool BGROut, int DstPB>
inline void ConvertBGRARow(const uint8_t* src, uint8_t* dst, uint32_t w) {
    uint32_t x = 0;
#ifdef XL_VIDEO_PIXEL_SSE2
    if constexpr (DstPB == 4) {
        const __m128i rgbMask = _mm_set1_epi32(0x00FFFFFF);
        const __m128i alphaMask = _mm_set1_epi32((int)0xFF000000);
        const __m128i lowByte = _mm_set1_epi32(0x000000FF);
        const __m128i thirdByte = _mm_set1_epi32(0x00FF0000);
        const __m128i greenMask = _mm_set1_epi32(0x0000FF00);
        const __m128i four = _mm_set1_epi8(4);
        const __m128i zero = _mm_setzero_si128();
        for (; x + 4 <= w; x += 4) {
            const __m128i v = _mm_loadu_si128((const __m128i*)(src + (size_t)x * 4));
            // A byte is <= 4 exactly when its saturating subtract of 4 is 0.
            const __m128i over = _mm_and_si128(_mm_subs_epu8(v, four), rgbMask);
            const __m128i snap = _mm_cmpeq_epi32(over, zero);
            __m128i rgb;
            if constexpr (BGROut) {
                rgb = _mm_and_si128(v, rgbMask);
            } else {
                rgb = _mm_or_si128(_mm_or_si128(_mm_and_si128(_mm_srli_epi32(v, 16), lowByte),
                                                _mm_and_si128(v, greenMask)),
                                   _mm_and_si128(_mm_slli_epi32(v, 16), thirdByte));
            }
            const __m128i out = _mm_or_si128(_mm_and_si128(v, alphaMask), _mm_andnot_si128(snap, rgb));
            _mm_storeu_si128((__m128i*)(dst + (size_t)x * 4), out);
        }
    }
#endif
    ConvertBGRARowScalar<BGROut, DstPB>(src, dst, x, w);
}

// Small frames (the usual target-size Video frame) convert faster on the
// calling thread than a pool round trip costs; native-resolution frames are
// split into coarse row blocks rather than one task per row.
template <typename RowFn>
inline void ForEachRow(uint32_t w, uint32_t h, RowFn&& rowFn) {
    constexpr size_t kSerialPixels = 256 * 1024;
    constexpr size_t kBlockPixels = 64 * 1024;
    if ((size_t)w * h < kSerialPixels) {
        for (uint32_t y = 0; y < h; ++y) {
            rowFn(y);
        }
        return;
    }
    const uint32_t rowsPerBlock = (uint32_t)std::max<size_t>(1, kBlockPixels / w);
    const int blocks = (int)((h + rowsPerBlock - 1) / rowsPerBlock);
    parallel_for(0, blocks, [&rowFn, rowsPerBlock, h](int blk) {
        const uint32_t y0 = (uint32_t)blk * rowsPerBlock;
        const uint32_t y1 = std::min(h, y0 + rowsPerBlock);
        for (uint32_t y = y0; y < y1; ++y) {
            rowFn(y);
        }
    });
}

template <bool BGROut, int DstPB>
inline void ConvertBGRAImageT(const uint8_t* src, ptrdiff_t srcPitch, uint8_t* dst, ptrdiff_t dstPitch, uint32_t w, uint32_t h) {
    ForEachRow(w, h, [=](uint32_t y) {
        ConvertBGRARow<BGROut, DstPB>(src + (ptrdiff_t)y * srcPitch, dst + (ptrdiff_t)y * dstPitch, w);
    });
}

} // namespace detail

// Converts one row of w B,G,R,A source pixels to dst. dstPixelBytes is 3 or 4
// (4 copies alpha); bgrOut keeps B,G,R order, otherwise R,G,B. Writes exactly
// w * dstPixelBytes bytes. src and dst may be the same row.
inline void ConvertBGRARow(const uint8_t* src, uint8_t* dst, uint32_t w, int dstPixelBytes, bool bgrOut) {
    if (dstPixelBytes == 4) {
        bgrOut ? detail::ConvertBGRARow<true, 4>(src, dst, w) : detail::ConvertBGRARow<false, 4>(src, dst, w);
    } else {
        bgrOut ? detail::ConvertBGRARow<true, 3>(src, dst, w) : detail::ConvertBGRARow<false, 3>(src, dst, w);
    }
}

// Whole-frame ConvertBGRARow with independent source and destination row pitches.
inline void ConvertBGRAImage(const uint8_t* src, ptrdiff_t srcPitch, uint8_t* dst, ptrdiff_t dstPitch,
                             uint32_t w, uint32_t h, int dstPixelBytes, bool bgrOut) {
    if (dstPixelBytes == 4) {
        bgrOut ? detail::ConvertBGRAImageT<true, 4>(src, srcPitch, dst, dstPitch, w, h)
               : detail::ConvertBGRAImageT<false, 4>(src, srcPitch, dst, dstPitch, w, h);
    } else {
        bgrOut ? detail::ConvertBGRAImageT<true, 3>(src, srcPitch, dst, dstPitch, w, h)
               : detail::ConvertBGRAImageT<false, 3>(src, srcPitch, dst, dstPitch, w, h);
    }
}

// In-place near-black snap of a packed frame with `channels` bytes per pixel
// (the first three are the colour channels, in either order).
inline void SnapNearBlackImage(uint8_t* base, ptrdiff_t stride, uint32_t w, uint32_t h, int channels) {
    if (channels == 4) {
        // The snap test is symmetric in the three colour bytes, so a B,G,R-order
        // conversion onto itself snaps any 4-byte layout without reordering it.
        detail::ConvertBGRAImageT<true, 4>(base, stride, base, stride, w, h);
        return;
    }
    detail::ForEachRow(w, h, [=](uint32_t y) {
        uint8_t* row = base + (ptrdiff_t)y * stride;
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = row + (size_t)x * channels;
            if (p[0] <= 4 && p[1] <= 4 && p[2] <= 4) {
                p[0] = 0;
                p[1] = 0;
                p[2] = 0;
            }
        }
    });
}

} // namespace VideoPixelConvert
