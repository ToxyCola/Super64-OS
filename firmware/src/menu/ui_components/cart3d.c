/**
 * @file cart3d.c
 * @brief Turns a cartridge photo into a spinning 3D cartridge
 * @ingroup ui_components
 *
 * The photo's background is cleared, its outline traced, and that outline given
 * depth. Texture memory holds only 4 KiB, so the front is drawn as a grid of small
 * tiles. There is no Z-buffer: hidden walls are culled and the rest drawn back to
 * front, before the face, which is enough for shapes this close to convex.
 */

#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cart3d.h"
#include "constants.h"
#include "ipl.h"

#define CELL            (40)    /* 41 x 41 texels of RGBA16 fit in TMEM */
#define MAX_SIDE        (160)
#define MAX_CELLS       (MAX_SIDE / CELL)
#define MAX_POINTS      (48)
#define TOLERANCE       (1.3f)
#define TILT            (0.17f)
#define CAMERA          (4.6f)  /* distance, in cartridge widths */
#define REFLECTION      (0.24f)
#define REFLECTION_BANDS        (3)     /* fading out with depth */
#define REFLECTION_BAND_HEIGHT  (16)

#define OPAQUE(p)       ((p) & 1)

typedef struct { float x, y, z; } vec3_t;
typedef struct { float r, g, b; } rgb_t;

struct cart3d_s {
    surface_t photo;
    surface_t own;          /* set when the picture had to be built here */
    int width, height;
    float depth;
    rgb_t shell;
    int count;
    float outline[MAX_POINTS][2];   /* clockwise on screen, in photo pixels */
    cart3d_kind_t kind;
};

static struct {
    float s, c, ts, tc, x, y, scale, camera, aspect, alpha;
    bool mirror;
    float water;    /* row of the photo that is level with the water */
    float cx, cy;
} v;

static uint16_t *pixel (const surface_t *s, int x, int y) {
    return (uint16_t *) ((uint8_t *) s->buffer + y * s->stride) + x;
}

static uint16_t pack (float r, float g, float b) {
    int R = r * 31.0f + 0.5f, G = g * 31.0f + 0.5f, B = b * 31.0f + 0.5f;
    if (R > 31) R = 31;
    if (G > 31) G = 31;
    if (B > 31) B = 31;
    return (R << 11) | (G << 6) | (B << 1) | 1;
}

static rgb_t unpack (uint16_t p) {
    return (rgb_t) { ((p >> 11) & 31) / 31.0f, ((p >> 6) & 31) / 31.0f, ((p >> 1) & 31) / 31.0f };
}

/* Super64 Manager puts see-through photos on the menu's background colour; others come on white. */
static bool is_backdrop (uint16_t p) {
    return p == ((30 << 11) | (30 << 6) | (30 << 1) | 1) || p == 0xFFFF;
}

static bool clear_backdrop (surface_t *s) {
    const int w = s->width, h = s->height;
    uint16_t *stack = malloc(w * h * sizeof(uint16_t));
    if (!stack) return false;
    int top = 0;

    #define VISIT(X, Y) do { \
        uint16_t *q = pixel(s, (X), (Y)); \
        if (is_backdrop(*q)) { *q = 0; stack[top++] = (Y) * w + (X); } \
    } while (0)

    for (int x = 0; x < w; x++) { VISIT(x, 0); VISIT(x, h - 1); }
    for (int y = 0; y < h; y++) { VISIT(0, y); VISIT(w - 1, y); }
    while (top > 0) {
        int i = stack[--top], x = i % w, y = i / w;
        if (x > 0) VISIT(x - 1, y);
        if (x < w - 1) VISIT(x + 1, y);
        if (y > 0) VISIT(x, y - 1);
        if (y < h - 1) VISIT(x, y + 1);
    }
    #undef VISIT
    free(stack);
    return true;
}

/* Border pixels are half backdrop. Repaint them, twice over, with what lies further in. */
static void clean_border (surface_t *s) {
    static const int8_t around[8][2] = { {-1,0}, {1,0}, {0,-1}, {0,1}, {-1,-1}, {1,-1}, {-1,1}, {1,1} };
    const int w = s->width, h = s->height;
    uint8_t *distance = calloc(w, h);
    if (!distance) return;

    /* 1 and 2 = how many steps from the outside; 0 = further in, or outside itself. */
    for (int pass = 1; pass <= 2; pass++) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (!OPAQUE(*pixel(s, x, y)) || distance[y * w + x]) continue;
            for (int k = 0; k < 4; k++) {
                int i = x + around[k][0], j = y + around[k][1];
                bool outside = i < 0 || j < 0 || i >= w || j >= h;
                if (pass == 1 ? (!outside && !OPAQUE(*pixel(s, i, j))) : (!outside && distance[j * w + i] == 1)) {
                    distance[y * w + x] = pass;
                    break;
                }
            }
        }
    }
    for (int pass = 2; pass >= 1; pass--) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (distance[y * w + x] != pass) continue;
            for (int k = 0; k < 8; k++) {
                int i = x + around[k][0], j = y + around[k][1];
                if (i < 0 || j < 0 || i >= w || j >= h || !OPAQUE(*pixel(s, i, j))) continue;
                int d = distance[j * w + i];
                if (d == 0 || d > pass) { *pixel(s, x, y) = *pixel(s, i, j); break; }
            }
        }
    }
    free(distance);
}

/* The plastic shows near the left edge of all three kinds of cartridge. */
static rgb_t shell_colour (const surface_t *s) {
    rgb_t sum = { 0 };
    int n = 0;
    for (int y = s->height * 45 / 100; y < s->height * 75 / 100; y++) {
        int x = 0;
        while (x < s->width && !OPAQUE(*pixel(s, x, y))) x++;
        for (int i = x + 3; i < x + 10 && i < s->width; i++) {
            uint16_t p = *pixel(s, i, y);
            if (!OPAQUE(p)) continue;
            rgb_t c = unpack(p);
            sum.r += c.r; sum.g += c.g; sum.b += c.b;
            n++;
        }
    }
    if (n == 0) return (rgb_t) { 0.5f, 0.5f, 0.53f };
    return (rgb_t) { sum.r / n, sum.g / n, sum.b / n };
}

/* Douglas-Peucker, over one side's edge positions. Marks the rows worth keeping. */
static void simplify (const int16_t *edge, bool *keep, int from, int to) {
    float worst = TOLERANCE;
    int at = -1;
    float dx = edge[to] - edge[from], dy = to - from, length = sqrtf(dx * dx + dy * dy);
    for (int y = from + 1; y < to; y++) {
        float distance = fabsf(dx * (y - from) - dy * (edge[y] - edge[from])) / length;
        if (distance > worst) { worst = distance; at = y; }
    }
    if (at >= 0) {
        keep[at] = true;
        simplify(edge, keep, from, at);
        simplify(edge, keep, at, to);
    }
}

static void add_point (cart3d_t *c, float x, float y) {
    if (c->count > 0 && c->outline[c->count - 1][0] == x && c->outline[c->count - 1][1] == y) return;
    if (c->count < MAX_POINTS) {
        c->outline[c->count][0] = x;
        c->outline[c->count][1] = y;
        c->count++;
    }
}

static bool trace (cart3d_t *c) {
    int16_t left[MAX_SIDE], right[MAX_SIDE];
    bool keep_left[MAX_SIDE] = { 0 }, keep_right[MAX_SIDE] = { 0 };
    int first = -1, last = -1;

    for (int y = 0; y < c->height; y++) {
        int l = 0, r = c->width - 1;
        while (l < c->width && !OPAQUE(*pixel(&c->photo, l, y))) l++;
        while (r > l && !OPAQUE(*pixel(&c->photo, r, y))) r--;
        if (r - l < 4) {
            if (first < 0) continue;
            l = left[y - 1];
            r = right[y - 1] - 1;
        } else {
            if (first < 0) first = y;
            last = y;
        }
        left[y] = l;
        right[y] = r + 1;
    }
    if (first < 0 || last - first < 8) return false;

    keep_left[first] = keep_left[last] = keep_right[first] = keep_right[last] = true;
    simplify(left, keep_left, first, last);
    simplify(right, keep_right, first, last);

    /* Drawn slightly inside the picture's edge, so the face overlaps the walls and leaves no gaps. */
    const float in = 0.8f;
    #define ROW(Y) ((Y) == first ? (Y) + in : (Y) == last ? (Y) + 1 - in : (Y) + 0.5f)
    c->count = 0;
    for (int y = first; y <= last; y++) if (keep_right[y]) add_point(c, right[y] - in, ROW(y));
    for (int y = last; y >= first; y--) if (keep_left[y]) add_point(c, left[y] + in, ROW(y));
    #undef ROW
    return c->count >= 4;
}

/* Only a flat label scan was found: put it on a plain grey N64 shell. */
static bool build_n64_shell (cart3d_t *c) {
    enum { W = 160, H = 106, LW = 76, LH = 88, LX = (W - LW) / 2, LY = 9 };
    c->own = surface_alloc(FMT_RGBA16, W, H);
    if (!c->own.buffer) return false;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            float u = (x + 0.5f) / W * 2.0f - 1.0f;
            float top = 12.0f * u * u;
            uint16_t p = 0;
            if (y >= top) {
                float shade = 0.50f + 0.05f * (1.0f - y / (float) H);
                bool groove = (x == 30 || x == W - 31);
                bool rim = x >= LX - 3 && x < LX + LW + 3 && y >= LY - 3 && y < LY + LH + 3;
                if (groove) shade *= 0.72f;
                if (rim) shade *= 0.84f;
                if (y < top + 1.5f) shade *= 1.15f;
                p = pack(shade * 0.98f, shade * 0.98f, shade * 1.04f);
            }
            *pixel(&c->own, x, y) = p;
        }
    }
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            rgb_t sum = { 0 };
            for (int k = 0; k < 4; k++) {
                int sx = (x * 2 + (k & 1)) * c->photo.width / (LW * 2), sy = (y * 2 + (k >> 1)) * c->photo.height / (LH * 2);
                rgb_t s = unpack(*pixel(&c->photo, sx, sy));
                sum.r += s.r / 4; sum.g += s.g / 4; sum.b += s.b / 4;
            }
            bool corner = (x < 3 || x >= LW - 3) && (y < 3 || y >= LH - 3) &&
                          (x < 3 ? 3 - x : x - LW + 4) + (y < 3 ? 3 - y : y - LH + 4) > 4;
            if (!corner) *pixel(&c->own, LX + x, LY + y) = pack(sum.r, sum.g, sum.b);
        }
    }
    c->photo = c->own;
    return true;
}

cart3d_t *cart3d_create (surface_t *photo, cart3d_kind_t kind) {
    if (photo->width > MAX_SIDE || photo->height > MAX_SIDE) return NULL;
    cart3d_t *c = calloc(1, sizeof(cart3d_t));
    if (!c) return NULL;
    c->photo = surface_make(photo->buffer, FMT_RGBA16, photo->width, photo->height, photo->stride);
    c->kind = kind;

    bool label_only = kind == CART3D_N64 && photo->width < photo->height * 11 / 10;
    bool ok = label_only ? build_n64_shell(c) : clear_backdrop(&c->photo);
    c->width = c->photo.width;
    c->height = c->photo.height;
    if (!ok || !trace(c)) {
        cart3d_free(c);
        return NULL;
    }

    /* Real thickness against real width: 19 / 116 mm, 17 / 120 mm, 20 / 136 mm and 7.5 / 57 mm. */
    c->depth = c->width * (kind == CART3D_N64 ? 0.165f : kind == CART3D_NES ? 0.142f : kind == CART3D_GB ? 0.132f : 0.147f);
    c->shell = shell_colour(&c->photo);
    if (!label_only) clean_border(&c->photo);

    /* Cleared pixels get the shell's colour, or smoothing would drag in a dark fringe. */
    uint16_t fill = pack(c->shell.r, c->shell.g, c->shell.b) & ~1;
    for (int y = 0; y < c->height; y++) {
        for (int x = 0; x < c->width; x++) {
            uint16_t *p = pixel(&c->photo, x, y);
            if (!OPAQUE(*p)) *p = fill;
        }
    }
    data_cache_hit_writeback(c->photo.buffer, c->photo.stride * c->height);
    return c;
}

void cart3d_free (cart3d_t *c) {
    if (!c) return;
    rspq_wait();
    if (c->own.buffer) surface_free(&c->own);
    free(c);
}

int cart3d_height (const cart3d_t *c) {
    return c->height;
}

float cart3d_spin (float seconds) {
    float t = fmodf(seconds * 1.15f, 2.0f * (float) M_PI);
    return t - 0.62f * sinf(t);
}

static vec3_t rotate (vec3_t p) {
    float x = p.x * v.c + p.z * v.s;
    float z = -p.x * v.s + p.z * v.c;
    return (vec3_t) { x, p.y * v.tc - z * v.ts, p.y * v.ts + z * v.tc };
}

/* Photo pixels to screen: writes X, Y and returns 1/W. */
static float project (float px, float py, float z, float *out) {
    /* Mirrored in the water before tilting, so the reflection leans the way a real one does. */
    if (v.mirror) py = 2.0f * v.water - py;
    vec3_t p = rotate((vec3_t) { px - v.cx, v.cy - py, z });
    float k = v.camera / (v.camera - p.z);
    out[0] = v.x + p.x * k * v.scale * v.aspect;
    out[1] = v.y - p.y * k * v.scale;
    return k;
}

static float light (vec3_t normal) {
    vec3_t n = rotate(normal);
    float l = n.x * -0.30f + n.y * 0.45f + n.z * 0.84f;
    return 0.52f + 0.50f * (l > 0 ? l : 0);
}

static color_t lit (rgb_t c, float l) {
    float r = c.r * l, g = c.g * l, b = c.b * l;
    return RGBA32(
        (int) ((r > 1 ? 1 : r) * 255), (int) ((g > 1 ? 1 : g) * 255), (int) ((b > 1 ? 1 : b) * 255),
        (int) (v.alpha * 255)
    );
}

static void flat_quad (float corners[4][2], color_t colour) {
    rdpq_set_prim_color(colour);
    rdpq_triangle(&TRIFMT_FILL, corners[0], corners[1], corners[2]);
    rdpq_triangle(&TRIFMT_FILL, corners[0], corners[2], corners[3]);
}

static void flat_mode (void) {
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_mode_alphacompare(0);
    rdpq_mode_persp(false);
}

static void walls_draw (const cart3d_t *c) {
    struct { float corners[4][2]; float z; color_t colour; } walls[MAX_POINTS];
    int count = 0;
    const float half = c->depth / 2;

    for (int i = 0; i < c->count; i++) {
        float a[2], b[2];
        memcpy(a, c->outline[i], sizeof(a));
        memcpy(b, c->outline[(i + 1) % c->count], sizeof(b));
        /* Leave out whatever is under water. */
        if (a[1] >= v.water && b[1] >= v.water) continue;
        if (a[1] > v.water || b[1] > v.water) {
            float *under = a[1] > v.water ? a : b, *over = under == a ? b : a;
            under[0] = over[0] + (under[0] - over[0]) * (v.water - over[1]) / (under[1] - over[1]);
            under[1] = v.water;
        }
        float q[4][2];
        project(a[0], a[1], half, q[0]);
        project(b[0], b[1], half, q[1]);
        project(b[0], b[1], -half, q[2]);
        project(a[0], a[1], -half, q[3]);

        float area = 0;
        for (int k = 0; k < 4; k++) area += q[k][0] * q[(k + 1) % 4][1] - q[(k + 1) % 4][0] * q[k][1];
        if (v.mirror) area = -area;
        if (area >= 0) continue;

        float dx = b[0] - a[0], dy = b[1] - a[1], length = sqrtf(dx * dx + dy * dy);
        /* Outward for a clockwise outline with y down, then flipped to y up. */
        vec3_t normal = { dy / length, dx / length, 0 };
        float z = rotate((vec3_t) { (a[0] + b[0]) / 2 - v.cx, v.cy - (a[1] + b[1]) / 2, 0 }).z;

        int at = count++;
        while (at > 0 && walls[at - 1].z > z) { walls[at] = walls[at - 1]; at--; }
        memcpy(walls[at].corners, q, sizeof(q));
        walls[at].z = z;
        walls[at].colour = lit(c->shell, light(normal) * 0.94f);
    }

    flat_mode();
    for (int i = 0; i < count; i++) flat_quad(walls[i].corners, walls[i].colour);
}

static void face_draw (const cart3d_t *c, bool front) {
    const float z = (front ? 1 : -1) * c->depth / 2;
    const float l = light((vec3_t) { 0, 0, front ? 1 : -1 });
    const int columns = (c->width + CELL - 1) / CELL, rows = (c->height + CELL - 1) / CELL;
    float grid[MAX_CELLS + 1][MAX_CELLS + 1][5];

    for (int j = 0; j <= rows; j++) {
        for (int i = 0; i <= columns; i++) {
            float s = i * CELL < c->width ? i * CELL : c->width, t = j * CELL < c->height ? j * CELL : c->height;
            if (t > v.water) t = v.water;
            float *p = grid[j][i];
            p[4] = project(s, t, z, p);
            p[2] = s;
            p[3] = t;
        }
    }

    /* The back is the same outline in plain plastic. */
    rdpq_mode_combiner(front
        ? RDPQ_COMBINER1((TEX0, 0, PRIM, 0), (TEX0, 0, PRIM, 0))
        : RDPQ_COMBINER1((0, 0, 0, PRIM), (TEX0, 0, PRIM, 0)));
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_persp(true);
    rdpq_mode_alphacompare(v.alpha < 1.0f ? 12 : 90);
    rdpq_set_prim_color(front ? lit((rgb_t) { 1, 1, 1 }, l) : lit(c->shell, l * 0.96f));

    for (int j = 0; j < rows && j * CELL < v.water; j++) {
        for (int i = 0; i < columns; i++) {
            int s0 = i * CELL, t0 = j * CELL, s1 = s0 + CELL + 1, t1 = t0 + CELL + 1;
            if (s1 > c->width) s1 = c->width;
            if (t1 > c->height) t1 = c->height;
            rdpq_tex_upload_sub(TILE0, &c->photo, NULL, s0, t0, s1, t1);
            rdpq_triangle(&TRIFMT_TEX, grid[j][i], grid[j][i + 1], grid[j + 1][i + 1]);
            rdpq_triangle(&TRIFMT_TEX, grid[j][i], grid[j + 1][i + 1], grid[j + 1][i]);
        }
    }
}

static void back_panel (const cart3d_t *c, float x0, float y0, float x1, float y1, rgb_t colour, float l) {
    const float z = -c->depth / 2;
    const float w = c->width, h = c->height;
    float q[4][2];
    if (y0 * h >= v.water) return;
    if (y1 * h > v.water) y1 = v.water / h;
    project(x0 * w, y0 * h, z, q[0]);
    project(x1 * w, y0 * h, z, q[1]);
    project(x1 * w, y1 * h, z, q[2]);
    project(x0 * w, y1 * h, z, q[3]);
    flat_quad(q, lit(colour, l));
}

/* A plain sticker with ruled lines, and a groove, so the back does not look unfinished. */
static void back_details_draw (const cart3d_t *c) {
    const float l = light((vec3_t) { 0, 0, -1 });
    const rgb_t dark = { c->shell.r * 0.78f, c->shell.g * 0.78f, c->shell.b * 0.78f };
    const rgb_t sticker = { 0.80f, 0.80f, 0.78f }, ink = { 0.48f, 0.48f, 0.50f };
    float x0 = 0.30f, x1 = 0.70f, y0 = 0.26f, y1 = 0.66f;
    if (c->kind == CART3D_NES) { x0 = 0.24f; x1 = 0.76f; y0 = 0.38f; y1 = 0.68f; }
    if (c->kind == CART3D_SNES) { x0 = 0.28f; x1 = 0.72f; y0 = 0.30f; y1 = 0.68f; }

    flat_mode();
    if (c->kind == CART3D_GB) {
        /* These have no sticker: a screw near the top and a groove for the fingers. */
        back_panel(c, 0.45f, 0.17f, 0.55f, 0.255f, dark, l);
        back_panel(c, 0.475f, 0.205f, 0.525f, 0.22f, c->shell, l * 0.6f);
        for (int i = 0; i < 4; i++) back_panel(c, 0.12f, 0.56f + i * 0.06f, 0.88f, 0.575f + i * 0.06f, dark, l);
        return;
    }
    back_panel(c, 0.10f, 0.86f, 0.90f, 0.875f, dark, l);
    back_panel(c, x0 - 0.015f, y0 - 0.02f, x1 + 0.015f, y1 + 0.02f, dark, l);
    back_panel(c, x0, y0, x1, y1, sticker, l);
    for (int i = 0; i < 4; i++) {
        float y = y0 + (y1 - y0) * (0.20f + 0.18f * i);
        back_panel(c, x0 + 0.04f, y, x1 - (i == 3 ? 0.16f : 0.04f), y + 0.016f, ink, l);
    }
}

static void model_draw (const cart3d_t *c) {
    walls_draw(c);

    /* Which face is towards us, allowing for perspective. */
    float a[2], b[2], d[2];
    project(0, 0, c->depth / 2, a);
    project(c->width, 0, c->depth / 2, b);
    project(0, c->height, c->depth / 2, d);
    float front = (b[0] - a[0]) * (d[1] - a[1]) - (b[1] - a[1]) * (d[0] - a[0]);
    if (v.mirror) front = -front;
    if (front > 0) {
        face_draw(c, true);
        return;
    }
    project(0, 0, -c->depth / 2, a);
    project(c->width, 0, -c->depth / 2, b);
    project(0, c->height, -c->depth / 2, d);
    float back = (b[0] - a[0]) * (d[1] - a[1]) - (b[1] - a[1]) * (d[0] - a[0]);
    if (v.mirror) back = -back;
    if (back < 0) {
        face_draw(c, false);
        back_details_draw(c);
    }
}

void cart3d_draw (const cart3d_t *c, const cart3d_view_t *view) {
    v.s = sinf(view->angle);
    v.c = cosf(view->angle);
    v.ts = sinf(TILT);
    v.tc = cosf(TILT);
    v.x = view->x;
    v.y = view->y;
    v.scale = view->scale;
    v.camera = CAMERA * MAX_SIDE;
    v.aspect = ui_ipl_aspect();
    v.cx = c->width / 2.0f;
    v.cy = c->height / 2.0f;

    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);

    v.water = 10000.0f;
    if (view->waterline > 0) {
        float d = (view->y - view->waterline) / view->scale;
        v.water = v.cy - d * v.camera / (v.tc * v.camera + d * v.ts);
        v.mirror = true;
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        for (int band = 0; band < REFLECTION_BANDS; band++) {
            v.alpha = REFLECTION * (1.0f - band / (float) REFLECTION_BANDS);
            rdpq_set_scissor(0, band ? view->waterline + band * REFLECTION_BAND_HEIGHT : 0,
                DISPLAY_WIDTH, view->waterline + (band + 1) * REFLECTION_BAND_HEIGHT);
            model_draw(c);
        }
        rdpq_mode_blender(0);
    }

    v.mirror = false;
    v.alpha = 1.0f;
    rdpq_set_scissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    model_draw(c);

    rdpq_mode_pop();
}
