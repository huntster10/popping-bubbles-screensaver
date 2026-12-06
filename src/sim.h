/* Popping Bubbles v2 - bubble movement, bumping and popping (no drawing here).
   One "world" per monitor. Drawing is done on the graphics card. */
#ifndef PB_SIM_H
#define PB_SIM_H
#include <math.h>
#include <stdint.h>
#include <string.h>

#define PB_MAXB 64
#define PB_MAXDROP 1500
#define PB_MAXRING 64
#define PB_MAXSHARD 300
#define PB_TAU 6.28318530718f

typedef struct {
    float x, y, r, vx, vy, rot, spin, ph, wob, age, safe, seed;
    float sq, sqAng, sqT;      /* squish after a bump */
    float hue;                 /* this bubble's own colour (0..1) */
    int dead;
} PBBubble;
typedef struct { float x, y, r, t; } PBRing;
typedef struct { float x, y, vx, vy, life, age, size, hue; } PBDrop;
typedef struct { float x, y, r, a, span, vx, vy, grow, age, life, hue, spin; } PBShard;

typedef struct {
    float ox, oy;               /* where this monitor sits in the window */
    int W, H;
    float base, spd;
    int target; float popChance;
    int sizeMode;              /* 0 = all the same size, 1 = varied (bell curve) */
    float sizeAvg;             /* average radius, as a fraction of the screen height */
    float sizeSpread;          /* bell-curve spread, as a fraction of the average */
    int colorMode;             /* 0 = each bubble its own colour, 1 = rainbow film */
    PBBubble b[PB_MAXB]; int nb;
    PBRing rings[PB_MAXRING]; int nr;
    PBDrop drops[PB_MAXDROP]; int nd;
    PBShard shards[PB_MAXSHARD]; int ns;
    float spawnTimer;
    uint32_t rng;
    void (*onPop)(float radius);
} PBWorld;

#define PB_GROW_TIME 1.6f

static float pb_rand(PBWorld *w, float a, float b) {
    uint32_t x = w->rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; w->rng = x;
    return a + (b - a) * ((x >> 8) * (1.0f / 16777216.0f));
}
/* grow from a dot: quick swell with a tiny wobble past full size */
static float pb_growth(float age) {
    float t = age / PB_GROW_TIME; if (t >= 1) return 1; if (t <= 0) return 0;
    float c1 = 1.2f, c3 = c1 + 1, u = t - 1;
    return 1 + c3 * u * u * u + c1 * u * u;
}

static void pb_squish(PBWorld *w, PBBubble *b, float speed, float ang) {
    float s = speed / (w->spd * 900.f) * .55f; if (s > .11f) s = .11f;
    float cur = b->sq * expf(-3.5f * b->sqT);
    if (s > cur) { b->sq = s; b->sqAng = ang; b->sqT = 0; }
}
/* how stretched the bubble is right now: along = along the bump, across = sideways */
static void pb_shape(const PBBubble *b, float *along, float *across) {
    float s = b->sq * expf(-3.5f * b->sqT) * cosf(15.f * b->sqT);
    float breathe = .012f * sinf(b->ph);
    *along = (1 - s) * (1 + breathe); *across = (1 + s * .6f) * (1 - breathe);
}

static int pb_spawn(PBWorld *w) {
    if (w->nb >= PB_MAXB) return 0;
    float avg = w->sizeAvg > 0 ? w->sizeAvg : .0875f, r = avg;
    if (w->sizeMode) {                         /* bell curve (normal distribution) around the average */
        float u1 = pb_rand(w, 1e-6f, 1.f), u2 = pb_rand(w, 0, 1.f);
        float z = sqrtf(-2.f * logf(u1)) * cosf(PB_TAU * u2);
        r = avg * (1 + w->sizeSpread * z);
        if (r < avg * .3f) r = avg * .3f; if (r > avg * 2.2f) r = avg * 2.2f;
    }
    r *= w->base;
    if (r > .45f * w->base) r = .45f * w->base; if (r < 3) r = 3;
    float x = 0, y = 0; int ok = 0;
    for (int tries = 0; tries < 60 && !ok; tries++) {
        x = pb_rand(w, r, w->W - r); y = pb_rand(w, r, w->H - r); ok = 1;
        for (int i = 0; i < w->nb; i++) {
            PBBubble *o = &w->b[i];
            float dx = o->x - x, dy = o->y - y, m = o->r + r + 12;
            if (dx * dx + dy * dy < m * m) { ok = 0; break; }
        }
    }
    if (!ok) return 0; /* no room right now; try again soon */
    float ang = pb_rand(w, 0, PB_TAU), sp = pb_rand(w, 35, 90) * w->spd;
    PBBubble *b = &w->b[w->nb++];
    memset(b, 0, sizeof *b);
    b->x = x; b->y = y; b->r = r; b->vx = cosf(ang) * sp; b->vy = sinf(ang) * sp;
    b->rot = pb_rand(w, 0, PB_TAU); b->spin = pb_rand(w, -.35f, .35f);
    b->ph = pb_rand(w, 0, PB_TAU); b->wob = pb_rand(w, 1.4f, 2.6f);
    b->seed = pb_rand(w, 0, 100); b->safe = PB_GROW_TIME + .3f;
    b->sqAng = pb_rand(w, 0, PB_TAU); b->sqT = 10; b->hue = pb_rand(w, 0, 1);
    return 1;
}

static void pb_init(PBWorld *w, float ox, float oy, int W, int H, int target, float popChance, uint32_t seed) {
    memset(w, 0, sizeof *w);
    w->ox = ox; w->oy = oy; w->W = W; w->H = H; w->target = target; w->popChance = popChance;
    w->rng = seed ? seed : 0x9E3779B9u;
    w->base = (float)(W < H ? W : H); w->spd = w->base / 900.f;
    w->spawnTimer = .6f;   /* start on a blank screen */
}

static void pb_pop(PBWorld *w, PBBubble *b) {
    if (b->dead) return;
    b->dead = 1;
    float R = b->r * pb_growth(b->age);
    if (w->nr < PB_MAXRING) { PBRing *r = &w->rings[w->nr++]; r->x = b->x; r->y = b->y; r->r = R; r->t = 0; }
    float hue = w->colorMode ? b->seed * 37.f : b->hue * 360.f, hs = w->colorMode ? 180.f : 25.f;
    int n = 12 + (int)(R / (w->base * .006f + 1));
    if (n > 60) n = 60;
    for (int i = 0; i < n && w->nd < PB_MAXDROP; i++) {
        float a = pb_rand(w, 0, PB_TAU), s = pb_rand(w, .8f, 2.6f) * R, k = pb_rand(w, .7f, 1.f);
        PBDrop *d = &w->drops[w->nd++];
        d->x = b->x + cosf(a) * R * k; d->y = b->y + sinf(a) * R * k;
        d->vx = cosf(a) * s + b->vx * .5f; d->vy = sinf(a) * s + b->vy * .5f;
        d->life = pb_rand(w, .35f, .9f); d->age = 0;
        d->size = pb_rand(w, .9f, 2.4f) * (w->base / 900.f + .15f);
        d->hue = hue + pb_rand(w, -hs, hs);
    }
    int ns = 5 + (int)pb_rand(w, 0, 4);
    for (int i = 0; i < ns && w->ns < PB_MAXSHARD; i++) {
        float a = (float)i / ns * PB_TAU + pb_rand(w, -.3f, .3f), s = pb_rand(w, 1.2f, 2.2f) * R;
        PBShard *h = &w->shards[w->ns++];
        h->x = b->x; h->y = b->y; h->r = R; h->a = a; h->span = pb_rand(w, .25f, .6f);
        h->vx = cosf(a) * s * .25f; h->vy = sinf(a) * s * .25f; h->grow = s;
        h->age = 0; h->life = pb_rand(w, .22f, .38f); h->hue = hue + (w->colorMode ? i * 50.f : pb_rand(w, -20, 20)); h->spin = pb_rand(w, -3, 3);
    }
    if (w->onPop) w->onPop(R);
}

static void pb_step(PBWorld *w, float dt) {
    for (int i = 0; i < w->nb; i++) {
        PBBubble *b = &w->b[i];
        b->age += dt; b->sqT += dt; if (b->safe > 0) b->safe -= dt;
        b->x += b->vx * dt; b->y += b->vy * dt; b->rot += b->spin * dt; b->ph += b->wob * dt;
        float R = b->r * pb_growth(b->age);
        if (b->x - R < 0 && b->vx < 0) { b->x = R; pb_squish(w, b, -b->vx, 0); b->vx = -b->vx; }
        if (b->x + R > w->W && b->vx > 0) { b->x = w->W - R; pb_squish(w, b, b->vx, 0); b->vx = -b->vx; }
        if (b->y - R < 0 && b->vy < 0) { b->y = R; pb_squish(w, b, -b->vy, PB_TAU / 4); b->vy = -b->vy; }
        if (b->y + R > w->H && b->vy > 0) { b->y = w->H - R; pb_squish(w, b, b->vy, PB_TAU / 4); b->vy = -b->vy; }
    }
    for (int i = 0; i < w->nb; i++) {
        PBBubble *a = &w->b[i]; if (a->dead) continue;
        float ra = a->r * pb_growth(a->age);
        for (int j = i + 1; j < w->nb; j++) {
            PBBubble *b = &w->b[j]; if (b->dead) continue;
            float rb = b->r * pb_growth(b->age), rr = ra + rb;
            float dx = b->x - a->x, dy = b->y - a->y, d2 = dx * dx + dy * dy;
            if (d2 >= rr * rr || d2 <= 0) continue;
            float d = sqrtf(d2), nx = dx / d, ny = dy / d;
            float ma = ra * ra + 1e-3f, mb = rb * rb + 1e-3f, ov = rr - d;
            a->x -= nx * ov * mb / (ma + mb); a->y -= ny * ov * mb / (ma + mb);
            b->x += nx * ov * ma / (ma + mb); b->y += ny * ov * ma / (ma + mb);
            float vn = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
            if (vn >= 0) continue;
            if (a->safe <= 0 && b->safe <= 0 && pb_rand(w, 0, 1) < w->popChance) {
                float roll = pb_rand(w, 0, 1);
                if (roll < .2f) { pb_pop(w, a); pb_pop(w, b); }
                else if (roll < .6f) pb_pop(w, a); else pb_pop(w, b);
                if (a->dead) break; else continue;
            }
            float bang = atan2f(ny, nx);
            pb_squish(w, a, -vn, bang); pb_squish(w, b, -vn, bang);
            float jimp = -2 * vn / (1 / ma + 1 / mb);
            a->vx -= jimp * nx / ma; a->vy -= jimp * ny / ma;
            b->vx += jimp * nx / mb; b->vy += jimp * ny / mb;
        }
    }
    int k = 0;
    for (int i = 0; i < w->nb; i++) if (!w->b[i].dead) w->b[k++] = w->b[i];
    w->nb = k;

    /* bubbles appear one at a time until there are enough */
    w->spawnTimer -= dt;
    if (w->spawnTimer <= 0) {
        if (w->nb < w->target) w->spawnTimer = pb_spawn(w) ? pb_rand(w, .5f, 1.3f) : .2f;
        else if (w->nb > w->target) { pb_pop(w, &w->b[(int)pb_rand(w, 0, (float)w->nb - .01f)]); w->spawnTimer = .3f; }
    }

    float grav = 420 * w->spd;
    k = 0; for (int i = 0; i < w->nr; i++) { w->rings[i].t += dt / .28f; if (w->rings[i].t < 1) w->rings[k++] = w->rings[i]; } w->nr = k;
    k = 0; for (int i = 0; i < w->nd; i++) {
        PBDrop *d = &w->drops[i]; d->age += dt; d->vy += grav * dt; d->vx *= .985f; d->x += d->vx * dt; d->y += d->vy * dt;
        if (d->age < d->life) w->drops[k++] = *d;
    } w->nd = k;
    k = 0; for (int i = 0; i < w->ns; i++) {
        PBShard *s = &w->shards[i]; s->age += dt; s->x += s->vx * dt; s->y += s->vy * dt; s->r += s->grow * dt; s->a += s->spin * dt;
        if (s->age < s->life) w->shards[k++] = *s;
    } w->ns = k;
}
#endif
