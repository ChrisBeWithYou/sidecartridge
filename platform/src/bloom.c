/* BLOOM state and drawing. See bloom.h. */
#include "bloom.h"
#include "motion.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_D 3.14159265358979

#define PETAL_BASE   34.0f  /* clear of the disc and its keyline */
#define DISC_R       24.0f
#define DISC_PULSE   6.0f
#define SLOT_R       176.0f
#define RING_END_R   232.0f
#define GROUP_MS     30.0   /* notes this close together form one chord */
#define STAGGER_MS   30.0
#define FLARE_FADE   0.04

int bloom_fifths_step(int pc, int key_root)
{
    int d = ((pc - key_root) % 12 + 12) % 12;
    return (d * 7) % 12;
}

void bloom_init(bloom *b, int family)
{
    memset(b, 0, sizeof *b);
    b->family = b->prev_family = family;
    b->t_family = -1e9;
    b->t_disc = b->t_ring = b->t_group = -1e9;
    for (int i = 0; i < 12; ++i)
        b->petal[i].t_pulse = -1e9;
    for (int i = 0; i < BLOOM_FLARES; ++i)
        b->flare[i].t = -1e9;
}

void bloom_set_family(bloom *b, int family, double now)
{
    if (family == b->family)
        return;
    b->prev_family = b->family;
    b->family = family;
    b->t_family = now;
}

static double petal_growth(const bloom_petal *p, double now)
{
    if (p->state == 1)
        return now < p->t_on ? 0.0 : ease_out(motion_progress(now, p->t_on, T_L));
    if (p->state == 2)
        return p->fold_from * (1.0 - ease_in(motion_progress(now, p->t_off, T_S)));
    return 0.0;
}

static void close_group(bloom *b, double now)
{
    for (int i = 0; i < 12; ++i) {
        bloom_petal *p = &b->petal[i];
        if (p->pending) {
            p->pending = 0;
            p->fold_from = petal_growth(p, now);
            p->state = 2;
            p->t_off = now;
        }
    }
}

void bloom_event(bloom *b, const sc_ui_event *ev, double now)
{
    if (now - b->t_group > GROUP_MS)
        close_group(b, now);
    switch (ev->type) {
    case SC_UI_NOTE_ON: {
        int pc = ev->pitch % 12;
        if (ev->part == 0) { /* chords */
            if (now - b->t_group > GROUP_MS) {
                b->t_group = now;
                b->group_new = 0;
                for (int i = 0; i < 12; ++i)
                    if (b->petal[i].state == 1)
                        b->petal[i].pending = 1;
            }
            bloom_petal *p = &b->petal[pc];
            float len = ev->pitch < 60 ? 64.0f : ev->pitch < 72 ? 96.0f : 128.0f;
            if (p->state == 1) {
                p->pending = 0;
                p->t_pulse = now;
                if (len > p->len) p->len = len;
            } else {
                p->state = 1;
                p->pending = 0;
                p->len = len;
                p->t_on = now + STAGGER_MS * b->group_new++;
                p->t_pulse = -1e9;
            }
        } else if (ev->part == 1) { /* bass */
            b->t_disc = now;
        } else { /* arp and lead: flares */
            bloom_flare *f = &b->flare[b->flare_next];
            b->flare_next = (b->flare_next + 1) % BLOOM_FLARES;
            f->t = now;
            f->size = 8.0f + 8.0f * (float)ev->velocity / 65535.0f;
            f->pc = (uint8_t)pc;
            f->part = ev->part;
            f->on_petal = b->petal[pc].state == 1;
            f->used = 1;
        }
        break;
    }
    case SC_UI_BEAT:
        b->slot = (int)((ev->bar * 4u + ev->beat) % 16u);
        b->beats++;
        if (ev->beat == 0)
            b->t_ring = now;
        break;
    default:
        break;
    }
}

/* ---- Drawing ------------------------------------------------------------------ */

static void dir_of(int step, float *dx, float *dy)
{
    double a = step * PI_D / 6.0;
    *dx = (float)sin(a);
    *dy = (float)-cos(a);
}

/* Teardrop: point at the base, round head at the tip. Convex. Returns points. */
static int teardrop(float cx, float cy, float dx, float dy, float r0, float len, float *p)
{
    float hr = len * 0.24f;
    if (hr > 22.0f) hr = 22.0f;
    if (hr < 3.0f) hr = 3.0f;
    if (len < hr * 2.0f + 2.0f) len = hr * 2.0f + 2.0f;
    float bx = cx + dx * r0, by = cy + dy * r0;
    float hx = cx + dx * (r0 + len - hr), hy = cy + dy * (r0 + len - hr);
    float d = len - hr;
    float beta = acosf(hr / d); /* angle between head->base and head->tangent point */
    float base_a = atan2f(-dy, -dx);
    int n = 0;
    p[n++] = bx;
    p[n++] = by;
    const int segs = 12;
    for (int i = 0; i <= segs; ++i) {
        float a = base_a + beta + (2.0f * (float)PI_D - 2.0f * beta) * (float)i / (float)segs;
        p[n++] = hx + hr * cosf(a);
        p[n++] = hy + hr * sinf(a);
    }
    return n / 2;
}

static void poly_outline(gfx *g, const float *p, int n, float thick, uint32_t c)
{
    for (int i = 0, j = n - 1; i < n; j = i++)
        gfx_line(g, p[2 * j], p[2 * j + 1], p[2 * i], p[2 * i + 1], thick, c);
}

static void draw_petal(gfx *g, int family, float cx, float cy, int step, float len, int hollow,
                       uint32_t ink, uint32_t ground)
{
    float dx, dy, p[64];
    dir_of(step, &dx, &dy);
    if (len < 4.0f)
        return;
    if (family == FAMILY_FM) {
        /* a chain of three rings, radii 1 : 2 : 3, small at the base */
        float r1 = len / 12.0f, pos = PETAL_BASE;
        for (int k = 1; k <= 3; ++k) {
            float r = r1 * (float)k;
            float c = pos + r;
            float rin = r - 3.0f > 0.5f ? r - 3.0f : 0.5f;
            gfx_ring(g, cx + dx * c, cy + dy * c, rin, r, r > 12.0f ? 24 : 16, ink);
            pos += 2.0f * r;
        }
        return;
    }
    int n = teardrop(cx, cy, dx, dy, PETAL_BASE, len, p);
    if (hollow) {
        poly_outline(g, p, n, 3.0f, ink);
        return;
    }
    if (family == FAMILY_CHIP) {
        /* staircase petal: 8-px blocks on a 4-px grid, never rotated */
        float minx = p[0], maxx = p[0], miny = p[1], maxy = p[1];
        for (int i = 1; i < n; ++i) {
            if (p[2 * i] < minx) minx = p[2 * i];
            if (p[2 * i] > maxx) maxx = p[2 * i];
            if (p[2 * i + 1] < miny) miny = p[2 * i + 1];
            if (p[2 * i + 1] > maxy) maxy = p[2 * i + 1];
        }
        /* One rectangle per 4-px row: the span of 8-px blocks whose centres are
         * inside the petal. Rows overlap by 4 px, so edges step in 4-px stairs. */
        int ox = ((int)cx / 4) * 4, oy = ((int)cy / 4) * 4;
        int x0 = ox + (int)floorf((minx - (float)ox) / 4.0f) * 4 - 4;
        int y0 = oy + (int)floorf((miny - (float)oy) / 4.0f) * 4 - 4;
        for (int y = y0; (float)y < maxy; y += 4) {
            int a = 1 << 30, b = -(1 << 30);
            for (int x = x0; (float)x < maxx; x += 4)
                if (atlas_point_in_poly(p, n, (float)x + 4.0f, (float)y + 4.0f)) {
                    if (x < a) a = x;
                    if (x > b) b = x;
                }
            if (b >= a)
                gfx_rect(g, a, y, b - a + 8, 8, ink);
        }
        return;
    }
    if (family == FAMILY_SAMPLE) {
        /* grain: a soft body and a firm edge */
        gfx_poly(g, p, n, SC_ALPHA(ink, 110));
        poly_outline(g, p, n, 3.0f, ink);
        (void)ground;
        return;
    }
    gfx_poly(g, p, n, ink);
}

static void draw_shape(gfx *g, int part, float x, float y, float s, int hollow, uint32_t c)
{
    float h = s / 2.0f;
    if (part == 0) {
        if (hollow) gfx_rect_outline(g, (int)(x - h), (int)(y - h), (int)s, (int)s, 3, c);
        else gfx_rect(g, (int)(x - h), (int)(y - h), (int)s, (int)s, c);
    } else if (part == 1) {
        if (hollow) gfx_ring(g, x, y, h - 3.0f, h, 20, c);
        else gfx_disc(g, x, y, h, 20, c);
    } else if (part == 2) {
        float p[6] = { x, y - h, x + h, y + h, x - h, y + h };
        if (hollow) poly_outline(g, p, 3, 3.0f, c);
        else gfx_poly(g, p, 3, c);
    } else {
        float p[8] = { x, y - h, x + h, y, x, y + h, x - h, y };
        if (hollow) poly_outline(g, p, 4, 3.0f, c);
        else gfx_poly(g, p, 4, c);
    }
}

void bloom_draw(bloom *b, gfx *g, const cart_art *art, const bloom_view *v, double now)
{
    const theme *th = &theme_dark; /* Stage is always dark */
    int band = v->band >= 0 && v->band < BAND_COUNT ? v->band : BAND_CLEAN;
    uint32_t ground = stage_ground[band];
    uint32_t ink = th->ink;
    int dx0 = v->x0 + (v->w - 640) / 2, dy0 = v->y0 + (v->h - 480) / 2;
    float cx = (float)(dx0 + 320), cy = (float)(dy0 + 224);

    if (now - b->t_group > GROUP_MS)
        close_group(b, now);
    gfx_clear(g, ground);

    /* era border bands, top and bottom edges, one pattern unit per beat */
    {
        int unit = 8, off = (b->beats * unit) % STRIP_W;
        uint32_t bi = SC_ALPHA(th->sec, 200), bc = th->shell[b->family];
        for (int x = v->x0 - off; x < v->x0 + v->w; x += STRIP_W) {
            gfx_sprite(g, &art->strip_ink[band], x, v->y0, bi);
            gfx_sprite(g, &art->strip_col[band], x, v->y0, bc);
            gfx_sprite(g, &art->strip_ink[band], x, v->y0 + v->h - STRIP_H, bi);
            gfx_sprite(g, &art->strip_col[band], x, v->y0 + v->h - STRIP_H, bc);
        }
    }

    /* slot marks */
    for (int i = 0; i < 16; ++i) {
        double a = i * PI_D / 8.0;
        int x = (int)floor(cx + SLOT_R * sin(a) + 0.5) - 4, y = (int)floor(cy - SLOT_R * cos(a) + 0.5) - 4;
        gfx_rect(g, x, y, 8, 8, i == b->slot ? ink : SC_ALPHA(th->sec, 102));
    }

    /* bar ring */
    {
        double u = (now - b->t_ring) / v->beat_ms;
        if (u >= 0.0 && u < 1.0) {
            float r = DISC_R + (RING_END_R - DISC_R) * (float)ease_out(u);
            gfx_ring(g, cx, cy, r - 4.0f, r, v->degrade ? 32 : 64,
                     SC_ALPHA(ink, (uint32_t)(170.0 * (1.0 - u))));
        }
    }

    /* petals: fold out of the old family's material, bloom into the new one */
    double fam_u = now - b->t_family;
    int fam = b->family;
    double fam_scale = 1.0;
    if (fam_u >= 0.0 && fam_u < T_S) {
        fam = b->prev_family;
        fam_scale = 1.0 - ease_in(fam_u / T_S);
    } else if (fam_u >= T_S && fam_u < T_S + T_L) {
        fam_scale = ease_out((fam_u - T_S) / T_L);
    }
    for (int pc = 0; pc < 12; ++pc) {
        bloom_petal *p = &b->petal[pc];
        double gr = petal_growth(p, now);
        if (p->state == 2 && gr <= 0.0) {
            p->state = 0;
            continue;
        }
        if (gr <= 0.0)
            continue;
        float len = (float)(p->len * gr * fam_scale + 8.0 * ease_decay(now - p->t_pulse, v->beat_ms) * fam_scale);
        draw_petal(g, fam, cx, cy, bloom_fifths_step(pc, b->key_root), len, v->muted[0], ink, ground);
    }

    /* flares at petal tips (arp triangles, lead diamonds), keylined */
    for (int i = 0; i < BLOOM_FLARES; ++i) {
        bloom_flare *f = &b->flare[i];
        if (!f->used)
            continue;
        double d = ease_decay(now - f->t, v->beat_ms);
        if (d < FLARE_FADE || v->muted[f->part > 3 ? 3 : f->part]) {
            f->used = d >= FLARE_FADE;
            continue;
        }
        float dx, dy;
        int step = bloom_fifths_step(f->pc, b->key_root);
        dir_of(step, &dx, &dy);
        const bloom_petal *p = &b->petal[f->pc];
        float r = f->on_petal && p->state == 1
                      ? PETAL_BASE + p->len * (float)petal_growth(p, now) + 6.0f
                      : 118.0f;
        float s = f->size * (float)(0.6 + 0.4 * d);
        float x = cx + dx * r, y = cy + dy * r;
        uint32_t col = f->part == 3 ? th->lead : th->arp;
        uint32_t a = (uint32_t)(255.0 * (d > 1.0 ? 1.0 : d));
        int passing = !f->on_petal;
        if (f->part == 3) {
            float q[8] = { x + dx * s, y + dy * s, x - dy * s * 0.6f, y + dx * s * 0.6f,
                           x - dx * s, y - dy * s, x + dy * s * 0.6f, y - dx * s * 0.6f };
            if (!v->degrade) {
                float k[8] = { x + dx * (s + 3), y + dy * (s + 3), x - dy * (s * 0.6f + 3),
                               y + dx * (s * 0.6f + 3), x - dx * (s + 3), y - dy * (s + 3),
                               x + dy * (s * 0.6f + 3), y - dx * (s * 0.6f + 3) };
                gfx_poly(g, k, 4, SC_ALPHA(ground, a));
            }
            gfx_poly(g, q, 4, SC_ALPHA(col, a));
        } else {
            /* triangle pointing outward */
            float t[6] = { x + dx * s, y + dy * s, x - dx * s * 0.6f - dy * s * 0.8f,
                           y - dy * s * 0.6f + dx * s * 0.8f, x - dx * s * 0.6f + dy * s * 0.8f,
                           y - dy * s * 0.6f - dx * s * 0.8f };
            if (passing) {
                poly_outline(g, t, 3, 3.0f, SC_ALPHA(col, a));
            } else {
                if (!v->degrade) {
                    float k[6] = { x + dx * (s + 3), y + dy * (s + 3),
                                   x - dx * (s * 0.6f + 2) - dy * (s * 0.8f + 3),
                                   y - dy * (s * 0.6f + 2) + dx * (s * 0.8f + 3),
                                   x - dx * (s * 0.6f + 2) + dy * (s * 0.8f + 3),
                                   y - dy * (s * 0.6f + 2) - dx * (s * 0.8f + 3) };
                    gfx_poly(g, k, 3, SC_ALPHA(ground, a));
                }
                gfx_poly(g, t, 3, SC_ALPHA(col, a));
            }
        }
    }

    /* bass disc with keyline */
    {
        float r = DISC_R + DISC_PULSE * (float)ease_decay(now - b->t_disc, v->beat_ms);
        gfx_disc(g, cx, cy, r + 3.0f, 32, ground);
        if (v->muted[1])
            gfx_ring(g, cx, cy, r - 3.0f, r, 32, th->bass);
        else
            gfx_disc(g, cx, cy, r, 32, th->bass);
    }

    /* HUD: part chips, tempo, chord names */
    static const char *const nums[4] = { "1", "2", "3", "4" };
    uint32_t pcol[4] = { th->ink, th->bass, th->arp, th->lead };
    for (int p = 0; p < 4; ++p) {
        int x = dx0 + 32 + p * 64, y = dy0 + 32;
        int m = v->muted[p];
        draw_shape(g, p, (float)(x + 8), (float)(y + 16), 16.0f, m, m ? th->sec : pcol[p]);
        gfx_text(g, FONT_UI_M, x + 20, y + 8, m ? th->sec : pcol[p], nums[p]);
    }
    {
        char t[16];
        snprintf(t, sizeof t, "%d", v->tempo);
        int rx = dx0 + 608;
        if (v->playing) {
            gfx_tri(g, (float)(rx - 12), (float)(dy0 + 42), (float)rx, (float)(dy0 + 48),
                    (float)(rx - 12), (float)(dy0 + 54), ink);
        } else {
            gfx_rect(g, rx - 12, dy0 + 42, 12, 12, th->sec);
        }
        gfx_text_right(g, FONT_UI_M, rx - 20, dy0 + 40, ink, t);
    }
    if (v->chord && *v->chord)
        gfx_text(g, FONT_XL, dx0 + 32, dy0 + 384, ink, v->chord);
    if (v->next && *v->next) {
        char t[32];
        snprintf(t, sizeof t, "NEXT %s", v->next);
        gfx_text_right(g, FONT_UI_L, dx0 + 608, dy0 + 412, th->sec, t);
    }
}
