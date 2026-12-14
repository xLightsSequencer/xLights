export struct VideoData {
    uint16 width;
    uint16 height;
    uint16 buffer_width;
    uint16 buffer_height;
    int16 yoffset;
    int16 xoffset;
    int16 ytail;
    int16 xtail;
    bool transparentBlack;
    int16 transparentBlackLevel;
    int16 image_width;
    int16 image_height;
    int32 startx;
    int32 starty;
    int32 sampleSpacing;

    int8 ch;
    uint8* image;
    void* bufferData;
};

// With clip false this is the draw from before VideoEffectProcessRows, which
// bounded destinations by buffer_width * buffer_height only, writing before the
// buffer and past a smaller allocation; the unit tests use it as the reference.
// With clip, only destinations in [0, dstEnd) are written.
static void VideoEffectProcessIndices(const uniform VideoData &data,
                                      uniform int startIdx, uniform int endIdx,
                                      uniform bool clip, uniform int dstEnd,
                                      uniform uint8<4> result[])
{
    if (data.buffer_width <= 0 || data.buffer_height <= 0 || data.image_width <= 0 || data.image_height <= 0) {
        return;
    }
    if (data.ch != 3 && data.ch != 4) {
        return;
    }
    if (startIdx < 0 || endIdx < startIdx) {
        return;
    }

    uniform int ch = data.ch;
    uniform int maxidx = ((int)data.buffer_width) * ((int)data.buffer_height);

    foreach (index = startIdx...endIdx) {
        float fidx = index;
        float y = (floor)(fidx / data.buffer_width);
        float x = fidx - (y * data.buffer_width);

        if (x < 0 || x >= data.buffer_width || y < 0 || y >= data.buffer_height) {
            continue;
        }

        int newIndex = x + data.startx + ((y + data.starty) * data.buffer_width);

        int row = (int)(data.image_height - 1 - y - data.yoffset);
        if (row < 0 || row >= data.image_height) {
            continue;
        }
        
        int col = (int)(data.xoffset + x) * ch;
        if (col < 0 || col >= (data.image_width * ch)) {
            continue;
        }
        
        if (newIndex >= maxidx || (clip && (newIndex < 0 || newIndex >= dstEnd))) {
            continue;
        }

        uint8* ptr = data.image + (data.image_height - 1 - y - data.yoffset) * (data.image_width * ch) + (data.xoffset * ch) + (x * ch);
        uint8<4> c;
        c.x = *(ptr);
        c.y = *(ptr + 1);
        c.z = *(ptr + 2);
        c.w = ch == 3 ? 255 : *(ptr + 3);
        if (data.transparentBlack) {
            uint16 level = (uint16)c[0] + (uint16)c[1] + (uint16)c[2];
            if (level > data.transparentBlackLevel) {
                result[newIndex] = c;
            }
        } else {
            result[newIndex] = c;
        }
    }
}

export void VideoEffectProcess(const uniform VideoData &data,
                               uniform int startIdx, uniform int endIdx,
                               uniform uint8<4> result[])
{
    VideoEffectProcessIndices(data, startIdx, endIdx, false, 0, result);
}

static inline uniform int64 VideoAbs64(uniform int64 v) {
    return v < 0 ? -v : v;
}

// VideoEffectProcessIndices does its index, destination and source offset maths
// in float. The row path below does it in int, which gives the same pixels only
// while every float intermediate is an exact integer: below 2^24, or for the
// 4-byte source offsets, a multiple of 4 below 2^26. Anything larger keeps the
// float path so its rounding is reproduced exactly. The destination bound covers
// the whole sum, so every partial sum is exact in whatever order it is added.
static uniform bool VideoRowPathIsExact(const uniform VideoData &data, uniform int maxPixels) {
    uniform int64 lim = 1 << 24;
    uniform int64 bw = data.buffer_width;
    uniform int64 bh = data.buffer_height;
    uniform int64 ch = data.ch;
    if (bw * bh > lim || maxPixels > lim) {
        return false;
    }
    if (VideoAbs64(data.startx) + bw + (VideoAbs64(data.starty) + bh) * bw > lim) {
        return false;
    }
    uniform int64 srcLimit = ch == 4 ? lim * 4 : lim;
    uniform int64 srcSpan = (uniform int64)data.image_width * (uniform int64)data.image_height + VideoAbs64(data.xoffset) + bw;
    return srcSpan * ch < srcLimit;
}

// Whether VideoEffectProcessRows draws with its int row spans (true) or falls
// back to the per-index float maths (false).
export uniform bool VideoEffectRowsUseIntPath(const uniform VideoData &data, uniform int maxPixels) {
    return VideoRowPathIsExact(data, maxPixels);
}

// Same output as VideoEffectProcess over the indices [yStart * buffer_width,
// min(yEnd * buffer_width, maxPixels)), with the per-pixel bounds tests done
// once per buffer row. maxPixels is the real allocation, which a variable
// sub-buffer can make smaller than buffer_width * buffer_height. Destinations
// below 0 or at maxPixels and past are skipped, on the int path and the
// per-index fallback alike; the old draw wrote them outside the buffer.
export void VideoEffectProcessRows(const uniform VideoData &data,
                                   uniform int yStart, uniform int yEnd, uniform int maxPixels,
                                   uniform uint8<4> result[])
{
    if (data.buffer_width <= 0 || data.buffer_height <= 0 || data.image_width <= 0 || data.image_height <= 0) {
        return;
    }
    if (data.ch != 3 && data.ch != 4) {
        return;
    }
    if (yStart < 0 || yEnd <= yStart) {
        return;
    }

    uniform int bw = data.buffer_width;
    if (!VideoRowPathIsExact(data, maxPixels)) {
        uniform int64 startIdx = (uniform int64)yStart * bw;
        uniform int64 endIdx = min((uniform int64)yEnd * bw, (uniform int64)maxPixels);
        if (endIdx > startIdx) {
            VideoEffectProcessIndices(data, (uniform int)startIdx, (uniform int)endIdx, true, maxPixels, result);
        }
        return;
    }

    uniform int bh = data.buffer_height;
    uniform int ch = data.ch;
    uniform int iw = data.image_width;
    uniform int ih = data.image_height;
    uniform int xoffset = data.xoffset;
    uniform int dstEnd = min(bw * bh, maxPixels);
    uniform int yLast = min(yEnd, bh);

    for (uniform int y = yStart; y < yLast; ++y) {
        uniform int row = ih - 1 - y - data.yoffset;
        if (row < 0 || row >= ih) {
            continue;
        }
        uniform int dstRow = (y + data.starty) * bw + data.startx;
        uniform int x0 = max(max(0, -xoffset), -dstRow);
        uniform int x1 = min(min(bw, iw - xoffset), min(maxPixels - y * bw, dstEnd - dstRow));
        if (x1 <= x0) {
            continue;
        }
        uniform int n = x1 - x0;
        uniform uint8 * uniform src = data.image + row * (iw * ch) + (xoffset + x0) * ch;
        uniform uint8<4> * uniform dst = &result[dstRow + x0];

        if (ch == 4) {
            if (!data.transparentBlack) {
                memcpy(dst, src, n * 4);
            } else {
                uniform uint32 * uniform src32 = (uniform uint32 * uniform)src;
                uniform uint32 * uniform dst32 = (uniform uint32 * uniform)dst;
                foreach (x = 0 ... n) {
                    uint32 v = src32[x];
                    uint16 level = (uint16)(v & 0xFF) + (uint16)((v >> 8) & 0xFF) + (uint16)((v >> 16) & 0xFF);
                    if (level > data.transparentBlackLevel) {
                        dst32[x] = v;
                    }
                }
            }
        } else {
            foreach (x = 0 ... n) {
                uint8<4> c;
                c.x = src[x * 3];
                c.y = src[x * 3 + 1];
                c.z = src[x * 3 + 2];
                c.w = 255;
                if (data.transparentBlack) {
                    uint16 level = (uint16)c[0] + (uint16)c[1] + (uint16)c[2];
                    if (level > data.transparentBlackLevel) {
                        dst[x] = c;
                    }
                } else {
                    dst[x] = c;
                }
            }
        }
    }
}

export void VideoEffectProcessSample(const uniform VideoData &data,
                                        uniform int startIdx, uniform int endIdx, 
                                        uniform uint8<4> result[]) {
    uniform float width = data.width;
    uniform float rszw = 1.0 / width;
    uniform float height = data.height;
    uniform int ch = data.ch;

    foreach (index = startIdx ... endIdx) {
        float fidx = index;
        float y = (floor)(fidx * rszw + 0.00001);
        float x = fidx - (y * width);
        float newIndex = (y * width) + x;

        int curx = data.startx + x * data.sampleSpacing;
        int cury = data.starty + y * data.sampleSpacing;

        if (curx >= 0 && curx < data.image_width && cury >= 0 && cury < data.image_height) {

            uint8* ptr = data.image + (data.image_height - 1 - cury) * data.image_width * ch + curx * ch;
            uint8<4> c;
            c.x = *(ptr);
            c.y = *(ptr + 1);
            c.z = *(ptr + 2);
            c.w = ch == 3 ? 255 : *(ptr + 3);
            if (data.transparentBlack) {
                uint16 level = (uint16)c[0] + (uint16)c[1] + (uint16)c[2];
                if (level > data.transparentBlackLevel) {
                    result[newIndex] = c;
                }
            } else {
                result[newIndex] = c;
            }
        }
    }
}
