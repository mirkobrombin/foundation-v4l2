/* The parts of a V4L2 memory-to-memory codec that need C: requests whose
 * buffer points at an array of planes, waiting on the device, and the
 * conversion between 32-bit pixels and NV12. */

#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>

#include "foundation/library.h"

uint8_t *v4l2_buffer(uint64_t size) {
    return fdn_alloc(size > 0 ? (size_t)size : 1);
}

void v4l2_release(uint8_t *buffer) {
    fdn_dealloc(buffer);
}

/* Sends a request whose argument is `arg`. When `planes` is given, the
 * argument is a buffer whose field at byte 64 must point at them; the
 * pointer is set for the call and cleared after, so what comes back holds
 * no address. */
int32_t v4l2_control(int32_t descriptor, uint64_t request, uint8_t *arg,
                     uint8_t *planes, uint64_t planes_size) {
    uint64_t address = 0;
    int status;
    if (planes_size > 0) {
        address = (uint64_t)(uintptr_t)planes;
        memcpy(arg + 64, &address, sizeof(address));
    }
    do {
        status = ioctl(descriptor, (unsigned long)request, arg);
    } while (status < 0 && errno == EINTR);
    const int code = status < 0 ? errno : 0;
    if (planes_size > 0) {
        address = 0;
        memcpy(arg + 64, &address, sizeof(address));
    }
    return code;
}

/* Waits up to `milliseconds` for events on a descriptor and returns the
 * ones that came, or 0. */
int32_t v4l2_poll(int32_t descriptor, int32_t events, int32_t milliseconds) {
    struct pollfd watched;
    watched.fd = descriptor;
    watched.events = (short)events;
    watched.revents = 0;
    if (poll(&watched, 1, milliseconds) <= 0) {
        return 0;
    }
    return watched.revents;
}

static uint8_t byte_of(int value) {
    return (uint8_t)(value & 255);
}

/* Converts `width` by `height` pixels, blue first, rows `stride` bytes
 * apart, into the luma rows of `luma` (`luma_stride` apart) and the
 * interleaved chroma rows of `chroma` (`chroma_stride` apart), touching
 * nothing else. The sizes are checked by the caller. */
void v4l2_to_nv12(uint8_t *luma, uint64_t luma_stride, uint8_t *chroma,
                  uint64_t chroma_stride, const uint8_t *pix, uint64_t stride,
                  uint64_t width, uint64_t height) {
    for (uint64_t y = 0; y < height; y++) {
        const uint8_t *row = pix + y * stride;
        uint8_t *out = luma + y * luma_stride;
        for (uint64_t x = 0; x < width; x++) {
            int b = row[x * 4];
            int g = row[x * 4 + 1];
            int r = row[x * 4 + 2];
            out[x] = byte_of(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
        }
    }
    for (uint64_t y = 0; y < height; y += 2) {
        uint8_t *out = chroma + (y / 2) * chroma_stride;
        for (uint64_t x = 0; x < width; x += 2) {
            int r = 0;
            int g = 0;
            int b = 0;
            int n = 0;
            for (uint64_t dy = 0; dy < 2 && y + dy < height; dy++) {
                for (uint64_t dx = 0; dx < 2 && x + dx < width; dx++) {
                    const uint8_t *at = pix + (y + dy) * stride + (x + dx) * 4;
                    b += at[0];
                    g += at[1];
                    r += at[2];
                    n++;
                }
            }
            r /= n;
            g /= n;
            b /= n;
            out[x] = byte_of(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
            out[x + 1] = byte_of(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
        }
    }
}

static uint8_t clamped(int value) {
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return (uint8_t)value;
}

/* Converts NV12 planes into `width` by `height` pixels, blue first, rows
 * packed, the fourth byte 255. */
void v4l2_from_nv12(uint8_t *dst, const uint8_t *luma, uint64_t luma_stride,
                    const uint8_t *chroma, uint64_t chroma_stride,
                    uint64_t width, uint64_t height) {
    for (uint64_t y = 0; y < height; y++) {
        uint8_t *row = dst + y * width * 4;
        for (uint64_t x = 0; x < width; x++) {
            int c = (int)luma[y * luma_stride + x] - 16;
            uint64_t at = (y / 2) * chroma_stride + (x / 2) * 2;
            int u = (int)chroma[at] - 128;
            int v = (int)chroma[at + 1] - 128;
            row[x * 4] = clamped((298 * c + 516 * u + 128) >> 8);
            row[x * 4 + 1] = clamped((298 * c - 100 * u - 208 * v + 128) >> 8);
            row[x * 4 + 2] = clamped((298 * c + 409 * v + 128) >> 8);
            row[x * 4 + 3] = 255;
        }
    }
}

/* Copies `rows` rows of `row_bytes` bytes, `source_stride` bytes apart,
 * to rows `target_stride` bytes apart. */
void v4l2_copy_rows(uint8_t *target, uint64_t target_stride,
                    const uint8_t *source, uint64_t source_stride,
                    uint64_t row_bytes, uint64_t rows) {
    for (uint64_t y = 0; y < rows; y++) {
        memcpy(target + y * target_stride, source + y * source_stride, row_bytes);
    }
}
