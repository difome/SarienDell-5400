#pragma once
#include "types.h"
typedef struct { uint16_t x,y; uint8_t pressure; } Point;
typedef struct {
    Point slot[5];
    uint8_t active, landed, lifted, down, pressed, released, hover;
} Frame;

/* Serialized per device. Commit the proposal only after delivery. */
static inline int decode(const uint8_t *p, size_t n, uint8_t offset,
                         const Frame *old, Frame *out)
{
    Frame f = {0};
    if (!old || !out || old->down > 3 || old->active > 31) return 0;
    if (!p || !((n == 34 && p[2] == 0x5d) || (n == 39 && p[2] == 0x60))) return 0;
    f.active = p[3] >> 3;
    f.landed = (uint8_t)(f.active & ~old->active);
    f.lifted = (uint8_t)(old->active & ~f.active);
    f.down = p[3] & 3;
    f.pressed = (uint8_t)(f.down & ~old->down);
    f.released = (uint8_t)(old->down & ~f.down);
    f.hover = (p[30] >> 6) & 1;
    const uint8_t *b = p+4;
    for (unsigned i=0; i<5; ++i) {
        if (f.lifted & (1u<<i)) f.slot[i] = old->slot[i];
        if (!(f.active & (1u<<i))) continue;
        unsigned x, y, pressure = b[4]+offset;
        if (p[2] == 0x60) {
            x = b[0]*256u+b[1];
            y = b[2]*256u+b[3];
        } else {
            x = (b[0]&240u)*16+b[1];
            y = (b[0]&15u)*256+b[2];
        }
        if (x>3132 || y>1669) return 0;
        f.slot[i].x = (uint16_t)x;
        f.slot[i].y = (uint16_t)(1669-y);
        f.slot[i].pressure = (uint8_t)(pressure>255 ? 255 : pressure);
        b += 5;
    }
    *out = f;
    return 1;
}
