/* Mini moteur de sprites : pixels BGRA 32 bits, alpha premultiplie. Aucune dependance Windows. */
#ifndef BP_GFX_H
#define BP_GFX_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int w, h; uint32_t *px; } img;

/* "source par-dessus destination" */
static inline uint32_t px_over(uint32_t d, uint32_t s) {
    uint32_t ia = 255 - (s >> 24);
    uint32_t rb = (d & 0xff00ff) * ia + 0x800080, ag = ((d >> 8) & 0xff00ff) * ia + 0x800080;
    rb = ((rb + ((rb >> 8) & 0xff00ff)) >> 8) & 0xff00ff;
    ag = (ag + ((ag >> 8) & 0xff00ff)) & 0xff00ff00;
    return s + (rb | ag);
}

/* multiplie les 4 canaux par k/255 (fondu) */
static inline uint32_t px_fade(uint32_t p, uint32_t k) {
    uint32_t rb = (p & 0xff00ff) * k + 0x800080, ag = ((p >> 8) & 0xff00ff) * k + 0x800080;
    rb = ((rb + ((rb >> 8) & 0xff00ff)) >> 8) & 0xff00ff;
    ag = (ag + ((ag >> 8) & 0xff00ff)) & 0xff00ff00;
    return rb | ag;
}

/* redimensionne par moyenne de surface (propre en reduction) */
static img img_resize(const uint32_t *src, int sw, int sh, int dw, int dh) {
    img o = { dw, dh, (uint32_t *)malloc((size_t)dw * dh * 4) };
    if (!o.px) { o.w = o.h = 0; return o; }
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
        double x0 = (double)x * sw / dw, x1 = (double)(x + 1) * sw / dw;
        double y0 = (double)y * sh / dh, y1 = (double)(y + 1) * sh / dh;
        double acc[4] = {0}, tot = 0;
        for (int j = (int)y0; j < sh && j < y1; j++) {
            double wy = fmin(y1, j + 1) - fmax(y0, j);
            for (int i = (int)x0; i < sw && i < x1; i++) {
                double w = wy * (fmin(x1, i + 1) - fmax(x0, i));
                uint32_t p = src[j * sw + i];
                for (int k = 0; k < 4; k++) acc[k] += w * ((p >> (8 * k)) & 255);
                tot += w;
            }
        }
        uint32_t p = 0;
        for (int k = 0; k < 4; k++) p |= (uint32_t)(acc[k] / tot + 0.5) << (8 * k);
        o.px[y * dw + x] = p;
    }
    return o;
}

static uint32_t img_sample(const img *s, float x, float y) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    int fx = (int)((x - xi) * 256), fy = (int)((y - yi) * 256);
    uint32_t w[4] = { (uint32_t)((256 - fx) * (256 - fy)), (uint32_t)(fx * (256 - fy)),
                      (uint32_t)((256 - fx) * fy), (uint32_t)(fx * fy) }, r = 0, p[4];
    for (int k = 0; k < 4; k++) {
        int px = xi + (k & 1), py = yi + (k >> 1);
        p[k] = (px < 0 || py < 0 || px >= s->w || py >= s->h) ? 0 : s->px[py * s->w + px];
    }
    for (int c = 0; c < 32; c += 8) {
        uint32_t v = 0;
        for (int k = 0; k < 4; k++) v += ((p[k] >> c) & 255) * w[k];
        r |= (v >> 16) << c;
    }
    return r;
}

/* dessine s centre en (cx,cy), tourne de a radians, opacite k (0..255) */
static void img_draw_rot(img *d, const img *s, float cx, float cy, float a, uint32_t k) {
    float ca = cosf(a), sa = sinf(a), r = 0.5f * sqrtf((float)(s->w * s->w + s->h * s->h)) + 1;
    int x0 = (int)fmaxf(0, cx - r), x1 = (int)fminf((float)d->w, cx + r + 1);
    int y0 = (int)fmaxf(0, cy - r), y1 = (int)fminf((float)d->h, cy + r + 1);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        float u = ca * dx + sa * dy + s->w * 0.5f - 0.5f, v = -sa * dx + ca * dy + s->h * 0.5f - 0.5f;
        if (u <= -1 || v <= -1 || u >= s->w || v >= s->h) continue;
        uint32_t p = img_sample(s, u, v);
        if (k < 255) p = px_fade(p, k);
        if (p >> 24) d->px[y * d->w + x] = px_over(d->px[y * d->w + x], p);
    }
}

#endif
