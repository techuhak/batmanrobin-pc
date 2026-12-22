/* touch.cpp - the on-screen controls (touch.h).
 *
 * Every size is a share of the window's height, so the layout is the same on a phone and a tablet:
 *   left:  a D-pad. Where the finger is, seen from the centre, gives one of 8 directions, so sliding
 *          the thumb changes direction without lifting it.
 *   right: A, B and C in the Genesis pad's rising row, START above them.
 *   top:   REWIND (hold), SAVE and LOAD.
 * A finger belongs to the control it landed on: a thumb that slides off the D-pad still steers. On the
 * A B C row a finger may slide from one button to the next.
 *
 * SDL reports a finger as 0..1 across the window; the layout is worked out in pixels, so the fingers are
 * kept as 0..1 and scaled when they are looked at (the window can change size under them).
 */
#include "touch.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

extern "C" {
#include "video/genesis_bus.h"
}
#include "osd_font.h"

namespace {

enum Control { NOTHING, DPAD, FACE, START, REWIND, SAVE, LOAD };

struct Finger { SDL_TouchID touch; SDL_FingerID id; float x, y; Control on; };
struct Circle { float x, y, r; };
struct Box { float x, y, w, h; };
struct Layout { Circle dpad, face[3]; Box start, rewind, save, load; float unit; };

const uint16_t k_face_bits[3] = { GPAD_A, GPAD_B, GPAD_C };
const char *const k_face_names[3] = { "A", "B", "C" };

std::vector<Finger> s_fingers;
bool s_shown, s_tools = true, s_save, s_load;
int s_w = 1920, s_h = 1080;   /* the window's size, as last drawn */

Layout layout(int w, int h)
{
    Layout l;
    const float W = (float)w, u = (float)(h < w ? h : w) / 100.0f;
    l.unit = u;
    l.dpad = { 27 * u, 70 * u, 20 * u };
    l.face[0] = { W - 50 * u, 82 * u, 9.5f * u };
    l.face[1] = { W - 30 * u, 74 * u, 9.5f * u };
    l.face[2] = { W - 12 * u, 62 * u, 9.5f * u };
    l.start = { W - 27 * u, 36 * u, 20 * u, 9 * u };
    l.rewind = { 6 * u, 5 * u, 22 * u, 8 * u };
    l.save = { W - 38 * u, 5 * u, 15 * u, 8 * u };
    l.load = { W - 21 * u, 5 * u, 15 * u, 8 * u };
    return l;
}

float distance(const Circle &c, float x, float y) { return hypotf(x - c.x, y - c.y); }

/* a fingertip is bigger than the point SDL gives: every box takes a margin around it */
bool inside(const Box &b, float x, float y, float margin)
{
    return x >= b.x - margin && x <= b.x + b.w + margin && y >= b.y - margin && y <= b.y + b.h + margin;
}

/* the A B C button nearest the point, or -1 when none is close */
int nearest_face(const Layout &l, float x, float y)
{
    int best = -1;
    float best_d = 1e9f;
    for (int i = 0; i < 3; i++) {
        float d = distance(l.face[i], x, y);
        if (d < best_d) { best_d = d; best = i; }
    }
    return best >= 0 && best_d <= l.face[best].r * 1.45f ? best : -1;
}

Control control_at(const Layout &l, float x, float y)
{
    if (inside(l.start, x, y, 1.5f * l.unit)) return START;
    if (s_tools) {
        if (inside(l.rewind, x, y, 1.0f * l.unit)) return REWIND;
        if (inside(l.save, x, y, 1.0f * l.unit)) return SAVE;
        if (inside(l.load, x, y, 1.0f * l.unit)) return LOAD;
    }
    if (nearest_face(l, x, y) >= 0) return FACE;
    if (distance(l.dpad, x, y) <= l.dpad.r * 1.5f) return DPAD;
    return NOTHING;
}

/* 8 directions: an axis counts when the finger is far enough along it. 0.383 is sin(22.5 degrees), which
   makes the 8 slices equal. */
uint16_t dpad_bits(const Layout &l, float x, float y)
{
    float dx = x - l.dpad.x, dy = y - l.dpad.y, d = hypotf(dx, dy);
    if (d < l.dpad.r * 0.22f) return 0;   /* the middle: no direction */
    uint16_t m = 0;
    if (dx < -0.383f * d) m |= GPAD_LEFT;
    if (dx > 0.383f * d) m |= GPAD_RIGHT;
    if (dy < -0.383f * d) m |= GPAD_UP;
    if (dy > 0.383f * d) m |= GPAD_DOWN;
    return m;
}

/* ---- drawing ------------------------------------------------------------------------------------ */

const SDL_Color k_idle = { 255, 255, 255, 60 }, k_held = { 255, 255, 255, 150 }, k_text = { 255, 255, 255, 200 };

void fill_circle(SDL_Renderer *r, const Circle &c, SDL_Color col)
{
    enum { N = 40 };
    SDL_Vertex v[N + 1];
    int idx[N * 3];
    memset(v, 0, sizeof v);
    v[0].position = { c.x, c.y };
    v[0].color = col;
    for (int i = 0; i < N; i++) {
        float a = (float)i * 6.2831853f / N;
        v[i + 1].position = { c.x + c.r * cosf(a), c.y + c.r * sinf(a) };
        v[i + 1].color = col;
        idx[i * 3] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = (i + 1) % N + 1;
    }
    SDL_RenderGeometry(r, nullptr, v, N + 1, idx, N * 3);
}

void fill_box(SDL_Renderer *r, const Box &b, SDL_Color col)
{
    SDL_SetRenderDrawColor(r, col.r, col.g, col.b, col.a);
    SDL_FRect f = { b.x, b.y, b.w, b.h };
    SDL_RenderFillRectF(r, &f);
}

/* the runner's own 8x8 font, each of its pixels a square of px screen pixels */
void text(SDL_Renderer *r, const char *s, float cx, float cy, float px)
{
    px = floorf(px + 0.5f);   /* whole screen pixels: no hairlines between the dots */
    if (px < 1) px = 1;
    int n = (int)strlen(s);
    float x0 = floorf(cx - (float)n * 4 * px), y0 = floorf(cy - 4 * px);
    std::vector<SDL_FRect> dots;
    for (int i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c > 0x7E) continue;
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                if (k_osd_font[c - 0x20][y] >> x & 1)
                    dots.push_back({ x0 + (float)(i * 8 + x) * px, y0 + (float)y * px, px, px });
    }
    if (dots.empty()) return;
    SDL_SetRenderDrawColor(r, k_text.r, k_text.g, k_text.b, k_text.a);
    SDL_RenderFillRectsF(r, dots.data(), (int)dots.size());
}

void labelled_box(SDL_Renderer *r, const Box &b, const char *name, bool held, float px)
{
    fill_box(r, b, held ? k_held : k_idle);
    text(r, name, b.x + b.w / 2, b.y + b.h / 2, px);
}

bool held(Control c)
{
    for (const Finger &f : s_fingers)
        if (f.on == c) return true;
    return false;
}

}   // namespace

void touch_init(void)
{
    s_fingers.clear();
    const char *t = getenv("BR_TOUCH");   /* testing on a PC: 1 shows them, 0 never does */
    s_shown = false;                      /* a PC with a touchscreen plays as it always has */
#ifdef __ANDROID__
    s_shown = !SDL_IsAndroidTV();         /* a TV has nothing to touch */
#endif
    if (t && *t) s_shown = strcmp(t, "0") != 0;
}

void touch_set_tools(bool on) { s_tools = on; }

void touch_event(const SDL_Event &e)
{
    /* a controller in use: the picture is all theirs until the screen is touched again */
    if (e.type == SDL_CONTROLLERBUTTONDOWN ||
        (e.type == SDL_CONTROLLERAXISMOTION && (e.caxis.value > 16000 || e.caxis.value < -16000))) {
        s_shown = false;
        s_fingers.clear();
        return;
    }
    /* Android takes the screen away (a call, the Home button): the finger-up may never come */
    if (e.type == SDL_APP_WILLENTERBACKGROUND || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST)) {
        s_fingers.clear();
        return;
    }
    if (e.type != SDL_FINGERDOWN && e.type != SDL_FINGERMOTION && e.type != SDL_FINGERUP) return;
#ifndef __ANDROID__
    if (!s_shown) return;
#endif
    const SDL_TouchFingerEvent &t = e.tfinger;
    size_t i = 0;
    while (i < s_fingers.size() && !(s_fingers[i].touch == t.touchId && s_fingers[i].id == t.fingerId)) i++;
    if (e.type == SDL_FINGERUP) {
        if (i < s_fingers.size()) s_fingers.erase(s_fingers.begin() + (long)i);
        return;
    }
    if (e.type == SDL_FINGERMOTION) {
        if (i < s_fingers.size()) s_fingers[i].x = t.x, s_fingers[i].y = t.y;
        return;
    }
    if (i < s_fingers.size()) s_fingers.erase(s_fingers.begin() + (long)i);
    bool was_hidden = !s_shown;
    s_shown = true;
    if (was_hidden) return;   /* this touch only brings the buttons back: nobody could see what it hit */
    Control on = control_at(layout(s_w, s_h), t.x * (float)s_w, t.y * (float)s_h);
    s_fingers.push_back({ t.touchId, t.fingerId, t.x, t.y, on });
    if (on == SAVE) s_save = true;
    if (on == LOAD) s_load = true;
}

uint16_t touch_mask(void)
{
    uint16_t m = 0;
    const Layout l = layout(s_w, s_h);
    for (const Finger &f : s_fingers) {
        float x = f.x * (float)s_w, y = f.y * (float)s_h;
        if (f.on == START) m |= GPAD_START;
        if (f.on == DPAD) m |= dpad_bits(l, x, y);
        if (f.on == FACE) {
            int b = nearest_face(l, x, y);
            if (b >= 0) m |= k_face_bits[b];
        }
    }
    return m;
}

bool touch_rewind_held(void) { return s_tools && held(REWIND); }
bool touch_take_save(void) { bool v = s_save; s_save = false; return v; }
bool touch_take_load(void) { bool v = s_load; s_load = false; return v; }

void touch_draw(SDL_Renderer *r, int w, int h)
{
    s_w = w;
    s_h = h;
    if (!s_shown) return;
    const Layout l = layout(w, h);
    const uint16_t m = touch_mask();
    const float u = l.unit;
    SDL_BlendMode before;
    SDL_GetRenderDrawBlendMode(r, &before);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);   /* see-through: the game shows behind them */

    fill_circle(r, l.dpad, { 255, 255, 255, 30 });
    const float a = l.dpad.r * 0.34f, len = l.dpad.r * 0.60f;   /* half an arm's width, an arm's length */
    fill_box(r, { l.dpad.x - a, l.dpad.y - a - len, 2 * a, len }, m & GPAD_UP ? k_held : k_idle);
    fill_box(r, { l.dpad.x - a, l.dpad.y + a, 2 * a, len }, m & GPAD_DOWN ? k_held : k_idle);
    fill_box(r, { l.dpad.x - a - len, l.dpad.y - a, len, 2 * a }, m & GPAD_LEFT ? k_held : k_idle);
    fill_box(r, { l.dpad.x + a, l.dpad.y - a, len, 2 * a }, m & GPAD_RIGHT ? k_held : k_idle);
    fill_box(r, { l.dpad.x - a, l.dpad.y - a, 2 * a, 2 * a }, k_idle);

    for (int i = 0; i < 3; i++) {
        fill_circle(r, l.face[i], m & k_face_bits[i] ? k_held : k_idle);
        text(r, k_face_names[i], l.face[i].x, l.face[i].y, 0.9f * u);
    }
    labelled_box(r, l.start, "START", m & GPAD_START, 0.4f * u);
    if (s_tools) {
        labelled_box(r, l.rewind, "REWIND", held(REWIND), 0.35f * u);
        labelled_box(r, l.save, "SAVE", held(SAVE), 0.35f * u);
        labelled_box(r, l.load, "LOAD", held(LOAD), 0.35f * u);
    }
    SDL_SetRenderDrawBlendMode(r, before);
}

/* ---- the check without a phone ------------------------------------------------------------------- */

int touch_selftest(void)
{
    int steps = 0, good = 0;
    auto check = [&](const char *what, int got, int want) {
        steps++;
        good += got == want;
        fprintf(stderr, "[native] touch selftest: %s: %04x (want %04x) %s\n", what, (unsigned)got, (unsigned)want,
                got == want ? "ok" : "WRONG");
    };
    auto finger = [](Uint32 type, int id, float px, float py) {
        SDL_Event e;
        SDL_zero(e);
        e.type = type;
        e.tfinger.touchId = 1;
        e.tfinger.fingerId = id;
        e.tfinger.x = px / (float)s_w;
        e.tfinger.y = py / (float)s_h;
        touch_event(e);
    };
    static const int sizes[][2] = { { 2400, 1080 }, { 1920, 1080 }, { 1280, 720 }, { 2048, 1536 }, { 1600, 1200 } };
    for (const auto &sz : sizes) {
        s_w = sz[0], s_h = sz[1];
        s_fingers.clear();
        s_shown = s_tools = true;
        s_save = s_load = false;
        const Layout l = layout(s_w, s_h);
        const Circle &d = l.dpad;
        fprintf(stderr, "[native] touch selftest: %dx%d\n", s_w, s_h);
        finger(SDL_FINGERDOWN, 1, d.x, d.y);
        check("the D-pad's middle", touch_mask(), 0);
        static const uint16_t dirs[8] = { GPAD_RIGHT, GPAD_RIGHT | GPAD_DOWN, GPAD_DOWN, GPAD_DOWN | GPAD_LEFT,
                                          GPAD_LEFT, GPAD_LEFT | GPAD_UP, GPAD_UP, GPAD_UP | GPAD_RIGHT };
        for (int i = 0; i < 8; i++) {
            float t = (float)i * 0.78539816f;
            finger(SDL_FINGERMOTION, 1, d.x + d.r * 0.8f * cosf(t), d.y + d.r * 0.8f * sinf(t));
            check("a direction, sliding", touch_mask(), dirs[i]);
        }
        finger(SDL_FINGERMOTION, 1, d.x + d.r * 2.5f, d.y);
        check("slid off the D-pad, still right", touch_mask(), GPAD_RIGHT);
        for (int i = 0; i < 3; i++) {
            finger(SDL_FINGERDOWN, 2, l.face[i].x, l.face[i].y);
            check("a second finger on A, B or C", touch_mask(), GPAD_RIGHT | k_face_bits[i]);
            finger(SDL_FINGERUP, 2, 0, 0);
        }
        finger(SDL_FINGERDOWN, 2, l.face[0].x, l.face[0].y);
        finger(SDL_FINGERMOTION, 2, l.face[1].x, l.face[1].y);
        check("slid from A to B", touch_mask(), GPAD_RIGHT | GPAD_B);
        finger(SDL_FINGERUP, 1, 0, 0);
        finger(SDL_FINGERUP, 2, 0, 0);
        check("both lifted", touch_mask(), 0);
        finger(SDL_FINGERDOWN, 3, l.start.x + l.start.w / 2, l.start.y + l.start.h / 2);
        check("START", touch_mask(), GPAD_START);
        finger(SDL_FINGERUP, 3, 0, 0);
        finger(SDL_FINGERDOWN, 4, l.rewind.x + 1, l.rewind.y + 1);
        check("REWIND held, no game button", touch_rewind_held() && !touch_mask(), 1);
        finger(SDL_FINGERUP, 4, 0, 0);
        finger(SDL_FINGERDOWN, 5, l.save.x + 1, l.save.y + 1);
        finger(SDL_FINGERUP, 5, 0, 0);
        bool once = touch_take_save(), twice = touch_take_save();
        check("SAVE, once a tap", once && !twice && !touch_take_load(), 1);
        finger(SDL_FINGERDOWN, 6, (float)s_w / 2, (float)s_h / 2);
        check("the middle of the picture: nothing", touch_mask(), 0);
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_CONTROLLERBUTTONDOWN;
        finger(SDL_FINGERDOWN, 7, l.face[0].x, l.face[0].y);
        touch_event(e);
        check("a controller used: hidden, let go", s_shown || touch_mask(), 0);
    }
    fprintf(stderr, "[native] touch selftest: %d of %d\n", good, steps);
    return good == steps ? 0 : 1;
}
