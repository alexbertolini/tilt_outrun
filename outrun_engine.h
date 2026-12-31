// Tilt Out Run - pseudo-3D road engine (hardware independent).
// Road = a ring of short segments with curves and hills, projected near to far.
// Original code and art; the style follows classic arcade road racers.
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "outrun_sprites.h"
#include "outrun_font.h"
#include "outrun_mountains.h"

namespace orun {

// ---------------------------------------------------------------- constants
static const int   W = 240, H = 240;
static const int   HC = 165;                // horizon row. The arcade original has a lot of sky; raise HC for less sky
static const float FEET_Y = 232.0f;         // screen row where the car's tyres touch the road
static const float SEGLEN = 200.0f;         // world units per road segment
static const float LANEW  = 420.0f;         // one lane, world units (a car is about two thirds of it)
static const float ROADW  = 2.0f * LANEW;   // half width of the full 4-lane road (lateral positions are in units of this)
static const float CAMH   = 300.0f;         // camera height: lower = flatter, more like the arcade; also makes hills steeper
static const float CAMD   = 1.0f;           // camera depth (90 degree fov)
static const float PLAYERZ = 700.0f;        // distance camera -> car. With ROADW this fixes the car's size on the road
static const float HS = (FEET_Y - HC) * PLAYERZ / (CAMH * CAMD);   // vertical scale, derived so the tyres land on FEET_Y
static const int   DRAW = 120;              // segments drawn
static inline float pxw(float px) { return px * PLAYERZ / (240 * 0.5f); }   // world width of a car that is px pixels wide at the player's distance
static const int   RUMBLE = 3;              // segments per stripe
static const float MAXSPEED = 12000.0f;     // units / s
static const int   STAGE_SEG = 1800;        // segments per stage
static const int   NCARS = 12;
static const int   NSEC = 96;

enum State { ST_COUNT, ST_RUN, ST_OVER };

// ---------------------------------------------------------------- helpers
static inline uint16_t rgb(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
static inline uint16_t mix(uint16_t fg, uint16_t bg, int a /*0..32 = weight of fg*/) {
  uint32_t b = bg, f = fg;
  b = (b | b << 16) & 0x07E0F81F; f = (f | f << 16) & 0x07E0F81F;
  f = (((f - b) * a) >> 5) + b; f &= 0x07E0F81F;
  return (uint16_t)(f | (f >> 16));
}
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static uint32_t rngState = 12345;
static inline uint32_t rnd() { rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5; return rngState; }
static inline float rndf() { return (rnd() & 0xFFFF) / 65535.0f; }
static inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

// ---------------------------------------------------------------- palettes (3 looks, one per stage in rotation)
struct Pal { uint16_t skyTop, skyBot, fog, gL, gD, rL, rD, rumA, rumB, lane, far1, far2, sea; };
static Pal PAL[3];
static uint16_t skyRow[HC + 1];
static void buildPalettes() {
  PAL[0] = { rgb(30, 110, 225), rgb(150, 214, 250), rgb(190, 228, 248), rgb(238, 216, 162), rgb(226, 202, 148),
             rgb(118, 118, 126), rgb(106, 106, 114), rgb(216, 50, 50), rgb(242, 242, 242), rgb(240, 240, 240),
             rgb(120, 170, 200), rgb(90, 150, 190), rgb(30, 160, 205) };
  PAL[1] = { rgb(40, 120, 230), rgb(170, 220, 250), rgb(200, 230, 244), rgb(84, 180, 88), rgb(70, 164, 78),
             rgb(116, 116, 122), rgb(104, 104, 110), rgb(216, 50, 50), rgb(242, 242, 242), rgb(240, 240, 240),
             rgb(110, 170, 150), rgb(70, 140, 110), rgb(60, 160, 200) };
  PAL[2] = { rgb(104, 60, 156), rgb(254, 176, 92), rgb(246, 196, 136), rgb(208, 134, 86), rgb(194, 122, 78),
             rgb(122, 106, 110), rgb(110, 96, 100), rgb(236, 120, 40), rgb(250, 232, 200), rgb(250, 236, 210),
             rgb(160, 78, 118), rgb(126, 60, 110), rgb(220, 140, 120) };
}
static int theme = 0, themeFrom = 0, kindShown = 0;
static float blendT = 1.0f;
static int mtnTint = 0;                  // how much of the palette's far colour is mixed into the mountains (sunset)
static inline float tintFor(int th) { return th == 2 ? 14.0f : 0.0f; }
static Pal CUR, FROM;                    // the palette on screen (it fades from one stage's look to the next)
static void buildSky() {
  const Pal &p = CUR;
  for (int y = 0; y <= HC; y++) skyRow[y] = mix(p.skyBot, p.skyTop, (y * 32) / HC);   // top -> bottom
}

// ---------------------------------------------------------------- track
struct Sec { int start, len; int8_t curve; int16_t y0, y1; };   // curve in half units
static Sec sec[NSEC];
static int trackLen = 1;

static void buildTrack(uint32_t seed) {
  rngState = seed ? seed : 1;
  static const int8_t cv[] = {0, 0, 0, 0, 0, -2, 2, -3, 3, -4, 4, -6, 6, -2, 2, -1, 1, -5, 5};
  int start = 0, y = 0;
  for (int s = 0; s < NSEC; s++) {
    int len = 60 + (int)(rnd() % 150);
    int c = cv[rnd() % (sizeof(cv))];
    int dy = ((rnd() % 10) < 3) ? 0 : (int)(rnd() % 2400) - 1200;
    if (y + dy > 1700 || y + dy < -600) dy = -dy;
    if (s == NSEC - 1) { dy = -y; len = 240; c = 0; }
    sec[s] = { start, len, (int8_t)c, (int16_t)y, (int16_t)(y + dy) };
    y += dy; start += len;
  }
  trackLen = start;
}
static inline int secFor(int i) {
  i %= trackLen; if (i < 0) i += trackLen;
  int lo = 0, hi = NSEC - 1;
  while (lo < hi) { int m = (lo + hi + 1) >> 1; if (sec[m].start <= i) lo = m; else hi = m - 1; }
  return lo;
}
static inline float curveAt(int i) {
  int s = secFor(i); int li = ((i % trackLen) + trackLen) % trackLen;
  float t = (float)(li - sec[s].start) / sec[s].len, c = sec[s].curve * 0.5f;
  if (t < 0.25f) { float p = t / 0.25f; return c * p * p; }
  if (t < 0.75f) return c;
  float p = (t - 0.75f) / 0.25f; return c * (1.0f - p * p * (3 - 2 * p));
}
static inline float elevAt(int i) {
  int s = secFor(i); int li = ((i % trackLen) + trackLen) % trackLen;
  float t = (float)(li - sec[s].start) / sec[s].len;
  return sec[s].y0 + (sec[s].y1 - sec[s].y0) * (0.5f - 0.5f * cosf(3.14159265f * t));
}

// ---------------------------------------------------------------- lanes: 4, narrowing to 3 just before each checkpoint gate
static inline float laneFAt(int a) {
  if (a < 0) return 4.0f;
  int s = a % STAGE_SEG;
  if (s < 40) { float t = s / 40.0f; return 3.0f + t * t * (3 - 2 * t); }        // gate is at s = 0: widening again after it
  const int N0 = STAGE_SEG - 420;
  if (s < N0) return 4.0f;
  if (s < N0 + 60) { float t = (s - N0) / 60.0f; return 4.0f - t * t * (3 - 2 * t); }
  return 3.0f;
}

// ---------------------------------------------------------------- roadside objects (deterministic per segment)
struct Obj { int8_t spr; float off; float w; };
static bool objAt4(int i, Obj &o) {
  if (i < 6) return false;
  int th = (i / STAGE_SEG) % 3;                       // the scenery belongs to the stretch of road, so it changes gradually
  uint32_t h = hash32((uint32_t)i * 2654435761u + th * 977u);
  float side = (h & 0x100) ? 1.0f : -1.0f;
  float r = ((h >> 12) & 0xFF) / 255.0f;
  if (th == 0) {
    if (i % 97 == 11) { o = { S_BILLBOARD, side * (2.3f + r * 0.3f), 800 }; return true; }
    if (i % 53 == 7)  { o = { (int8_t)(S_BLD0 + (h >> 20) % 3), side * (2.7f + r * 0.4f), 1100 }; return true; }
    if (i % 7 == 0)   { o = { (int8_t)(S_PALM0 + ((h >> 4) & 1)), side * (1.55f + r * 0.5f), 520 }; return true; }
  } else if (th == 1) {
    if (i % 83 == 5)  { o = { S_BILLBOARD, side * (2.3f + r * 0.3f), 800 }; return true; }
    if (i % 61 == 9)  { o = { (int8_t)(S_BLD0 + (h >> 20) % 3), side * (2.7f + r * 0.4f), 1100 }; return true; }
    if (i % 23 == 0)  { o = { (int8_t)(S_PALM0 + ((h >> 4) & 1)), side * (1.6f + r * 0.5f), 520 }; return true; }
    if (i % 5 == 0)   { o = { S_BUSH, side * (1.45f + r * 0.9f), 520 }; return true; }
  } else {
    if (i % 101 == 3) { o = { S_BILLBOARD, side * (2.3f + r * 0.3f), 800 }; return true; }
    if (i % 19 == 0)  { o = { (int8_t)(S_PALM0 + ((h >> 4) & 1)), side * (1.6f + r * 0.5f), 520 }; return true; }
    if (i % 9 == 0)   { o = { S_ROCK, side * (1.45f + r * 1.0f), 420 }; return true; }
  }
  return false;
}

static bool objAt(int i, Obj &o) {
  if (!objAt4(i, o)) return false;
  float half = laneFAt(i) * 0.25f;                    // the road edge is closer when the road has narrowed to 3 lanes
  float gap = (fabsf(o.off) - 1.0f) * 0.714f;         // distance from the edge, kept the same in world units when the lanes were widened
  o.off = (o.off > 0) ? half + gap : -(half + gap);
  return true;
}

// ---------------------------------------------------------------- traffic
struct Car { float dz, x, tx, speed; int8_t lane; uint8_t spr; bool active; bool ahead; };
static Car cars[NCARS];
// centre of a lane (0 = leftmost) when the road is f lanes wide (3..4); one lane is 0.5 units wide
static inline float laneX(int lane, float f) {
  float x = (lane + 0.5f - f * 0.5f) * 0.5f, lim = f * 0.25f - 0.25f;
  return x < -lim ? -lim : (x > lim ? lim : x);
}

// ---------------------------------------------------------------- game state
static uint16_t *fb = 0;
static State state = ST_COUNT;
static double distance = 0;
static float speed = 0, playerX = 0, steerView = 0, brakeView = 0;
static int stage = 1;
static float timeLeft = 75, countT = 3.2f, msgT = 0, crashT = 0, shakeT = 0, tAnim = 0;
static long score = 0, bestScore = 0;
static int bonusShown = 0;
static float skyOff = 0;
static bool gotBest = false;
static float overT = 0;
static long stageStartScore = 0;      // the score when the current stage began (a retry goes back to it)
static const char *noteTxt = ""; static float noteT = 0;
static void note(const char *s) { noteTxt = s; noteT = 1.3f; }       // a short message in the middle of the screen (literal strings only)

// look of the stage: fade from the old palette to the new one over about 3 seconds
static void applyBlend() {
  int t = (int)(blendT * 32.0f + 0.5f); if (t > 32) t = 32;
  const uint16_t *a = (const uint16_t *)&FROM, *b = (const uint16_t *)&PAL[theme]; uint16_t *o = (uint16_t *)&CUR;
  for (int k = 0; k < (int)(sizeof(Pal) / 2); k++) o[k] = mix(b[k], a[k], t);
  kindShown = (blendT < 0.5f) ? themeFrom : theme;
  mtnTint = (int)(tintFor(themeFrom) + (tintFor(theme) - tintFor(themeFrom)) * blendT + 0.5f);
  buildSky();
}
static void setTheme(int th, bool instant) {
  if (instant) { theme = themeFrom = kindShown = th; FROM = CUR = PAL[th]; blendT = 1.0f; mtnTint = (int)tintFor(th); buildSky(); }
  else { themeFrom = theme; FROM = CUR; theme = th; blendT = 0.0f; applyBlend(); }
}

// tyre smoke when cornering hard at speed
struct Puff { float x, y, vx, vy, r, age, life; };
static const int NPUFF = 120;
static Puff puffs[NPUFF];
static float skid = 0, smokeAcc = 0;
static void clearSmoke() { for (int k = 0; k < NPUFF; k++) puffs[k].age = puffs[k].life = 1; skid = 0; smokeAcc = 0; }
static void emitPuff(float x, float side) {
  for (int k = 0; k < NPUFF; k++) if (puffs[k].age >= puffs[k].life) {
    Puff &p = puffs[k];
    p.x = x + side * 2 + (rndf() - 0.5f) * 8; p.y = FEET_Y - 5 + (rndf() - 0.5f) * 6;
    p.vx = side * (10 + rndf() * 34); p.vy = 4 + rndf() * 26;
    p.r = 4.0f + rndf() * 3; p.age = 0; p.life = 0.5f + rndf() * 0.45f;
    return;
  }
}
static void smokeStep(float dt, bool emit) {
  for (int k = 0; k < NPUFF; k++) { Puff &p = puffs[k]; if (p.age >= p.life) continue; p.age += dt; p.x += p.vx * dt; p.y += p.vy * dt; p.r += dt * 20.0f; }
  if (emit) { smokeAcc += dt * 110.0f * skid; while (smokeAcc >= 1.0f) { smokeAcc -= 1.0f; emitPuff(120 - 17.5f, -1); emitPuff(120 + 17.5f, 1); } }
  else smokeAcc = 0;
}

static void spawnCar(int k, bool initial) {
  Car &c = cars[k];
  for (int tries = 0; tries < 12; tries++) {
    float dz = initial ? 3500 + rndf() * (DRAW * SEGLEN * 0.8f) : DRAW * SEGLEN * (0.7f + rndf() * 0.3f);
    float f = laneFAt((int)floor((distance + dz) / SEGLEN));
    int lane = rnd() % (f < 3.5f ? 3 : 4);
    bool ok = true;
    for (int j = 0; j < NCARS; j++) if (j != k && cars[j].active && cars[j].lane == lane && fabsf(cars[j].dz - dz) < 1800) ok = false;
    if (!ok && tries < 11) continue;
    c.dz = dz; c.lane = lane; c.x = c.tx = laneX(lane, f);
    break;
  }
  int kind = rnd() % 10;
  if (kind < 5) c.spr = S_HATCH0 + rnd() % 4;
  else if (kind < 8) c.spr = S_VAN0 + rnd() % 2;
  else c.spr = S_TRUCK0 + rnd() % 2;
  float base = (c.spr >= S_TRUCK0) ? 0.17f : (c.spr >= S_VAN0 ? 0.24f : 0.20f);
  c.speed = MAXSPEED * (base + rndf() * (0.12f + 0.02f * stage));
  c.active = true; c.ahead = true;
}

// widths follow from how wide each sprite is meant to look next to the 48 px Panda, so cars and Panda always agree
static void carWorldSize(int spr, float &w) {
  if (spr >= S_TRUCK0) w = pxw(58); else if (spr >= S_VAN0) w = pxw(50); else w = pxw(46);
}

static void resetGame() {
  state = ST_COUNT; countT = 3.2f; distance = 0; speed = 0; playerX = 0; stage = 1; setTheme(0, true); clearSmoke();
  timeLeft = 75; score = 0; stageStartScore = 0; msgT = 0; crashT = 0; shakeT = 0; skyOff = 0; gotBest = false; overT = 0; bonusShown = 0;
  for (int k = 0; k < NCARS; k++) cars[k].active = false;
  for (int k = 0; k < 6; k++) spawnCar(k, true);
}

// run out of time: start the CURRENT stage again (same road, same look, standing start, fresh clock)
static void retryStage() {
  state = ST_COUNT; countT = 3.2f; speed = 0; playerX = 0; crashT = 0; shakeT = 0; msgT = 0; overT = 0;
  gotBest = false; bonusShown = 0; setTheme((stage - 1) % 3, true); clearSmoke();
  distance = (double)((stage - 1) * STAGE_SEG) * SEGLEN;
  timeLeft = (stage == 1) ? 75.0f : fmaxf(24.0f, 46.0f - 3.0f * stage) + 15.0f;     // the checkpoint bonus plus time to get moving
  score = stageStartScore;
  for (int k = 0; k < NCARS; k++) cars[k].active = false;
  for (int k = 0; k < 6; k++) spawnCar(k, true);
}

static void init(uint16_t *framebuffer, uint32_t seed) {
  fb = framebuffer; buildPalettes(); buildTrack(seed); resetGame();
}

// ---------------------------------------------------------------- update
static const float ACCEL = MAXSPEED / 4.5f, DECEL = MAXSPEED / 7.0f, BRAKEF = MAXSPEED * 0.95f;

static void update(float dt, float steer, float thr, float brk) {
  if (dt > 0.05f) dt = 0.05f;
  tAnim += dt;
  if (msgT > 0) msgT -= dt;
  if (noteT > 0) noteT -= dt;
  steerView = steerView * 0.8f + steer * 0.2f;
  brakeView = brk;
  if (blendT < 1.0f) { blendT += dt / 3.0f; if (blendT > 1.0f) blendT = 1.0f; applyBlend(); }
  smokeStep(dt, state == ST_RUN && skid > 0.12f);

  if (state == ST_COUNT) {
    countT -= dt; speed = 0;
    if (countT <= 0) { state = ST_RUN; msgT = 0.9f; }
    return;
  }
  if (state == ST_OVER) { thr = 0; brk = 0.35f; steer = 0; overT += dt; }
  float sp = speed / MAXSPEED;
  int absSeg = (int)floor((distance + PLAYERZ) / SEGLEN);
  float curve = curveAt(absSeg);
  float half = laneFAt(absSeg) * 0.25f;                 // half width of the road here (1.0 = full 4 lanes)

  if (crashT > 0) {
    crashT -= dt; speed -= MAXSPEED * 2.5f * dt; if (speed < 0) speed = 0;
    steer = 0; thr = 0;
    if (crashT <= 0) { playerX = clampf(playerX, -0.55f, 0.55f); speed = 800; }
  } else {
    float acc = thr * ACCEL * (1.0f - 0.45f * sp) - (1.0f - thr) * DECEL - brk * BRAKEF;
    speed += acc * dt;
    if (fabsf(playerX) > half + 0.02f && speed > MAXSPEED * 0.22f) speed -= MAXSPEED * 0.7f * dt;       // grass slows you
    if (speed < 0) speed = 0; if (speed > MAXSPEED) speed = MAXSPEED;
    sp = speed / MAXSPEED;
    playerX += dt * 2.3f * fminf(1.0f, sp * 1.8f) * steer;
    playerX -= dt * sp * sp * curve * 0.5f * 1.0f;
    playerX = clampf(playerX, -3.2f, 3.2f);
  }

  // cornering hard at speed: the tyres break away and smoke
  {
    bool grip = crashT <= 0 && state == ST_RUN && sp > 0.35f && fabsf(playerX) <= half + 0.02f;
    float lat = fabsf(steer) * sp + fabsf(curve) * sp * sp * 0.10f;
    float tgt = grip ? clampf((lat - 0.42f) / 0.30f, 0.0f, 1.0f) : 0.0f;
    skid += (tgt - skid) * clampf((tgt > skid ? 10.0f : 5.0f) * dt, 0.0f, 1.0f);
  }

  // skies follow the bends
  float segsTravelled = speed * dt / SEGLEN;
  skyOff += curve * segsTravelled * 0.45f;

  float step = speed * dt;
  distance += step;

  // traffic
  int active = 5 + stage; if (active > NCARS) active = NCARS;
  for (int k = 0; k < NCARS; k++) {
    Car &c = cars[k];
    if (k >= active) { if (c.active && c.dz < -2600) c.active = false; if (!c.active && k < active) {} continue; }
    if (!c.active) { spawnCar(k, false); continue; }
    c.dz += (c.speed - speed) * dt;
    float lf = laneFAt((int)floor((distance + c.dz) / SEGLEN));
    c.tx = laneX(c.lane, lf);                                           // follows its lane, also where the road narrows
    if (fabsf(c.x - c.tx) > 0.003f) c.x += clampf(c.tx - c.x, -0.55f * dt, 0.55f * dt);
    else if ((rnd() & 0x7FF) == 0 && c.dz > 3000 && lf > 3.9f) {         // occasional lane change
      int nl = c.lane + ((rnd() & 1) ? 1 : -1); if (nl < 0 || nl > 3) nl = (c.lane < 2) ? c.lane + 1 : c.lane - 1;
      bool free_ = true;
      for (int j = 0; j < NCARS; j++) if (j != k && cars[j].active && cars[j].lane == nl && fabsf(cars[j].dz - c.dz) < 2400) free_ = false;
      if (free_) c.lane = nl;
    }
    if (c.ahead && c.dz <= 0) { c.ahead = false; if (state == ST_RUN && fabsf(c.x - playerX) > 0.35f) score += 50; }
    if (c.dz < -3500) { spawnCar(k, false); }
    if (c.dz > DRAW * SEGLEN * 1.6f) { spawnCar(k, false); }
    // collision
    float cw; carWorldSize(c.spr, cw);
    float lim = ((cw + pxw(48)) / ROADW) * 0.5f * 0.80f;           // touching mirrors and bumpers is allowed: some overlap is forgiven
    float dxc = fabsf(c.x - playerX);
    if (crashT <= 0 && fabsf(c.dz) < 330 && dxc < lim) {
      float sd = (playerX < c.x) ? -1.0f : 1.0f;
      float ov = 1.0f - dxc / lim;                                 // 0 = just touching, 1 = dead centre
      if (ov < 0.4f) {                                             // a scrape along the side: a nudge apart and a little speed lost
        speed *= 1.0f - 0.6f * (ov / 0.4f) * dt; playerX += sd * 1.5f * dt; if (shakeT < 0.25f) shakeT = 0.25f;
      } else {                                                     // a proper hit
        if (c.dz > 0) { speed = fminf(speed, c.speed * 0.7f); c.dz = 400; } else { c.speed += 400; }
        playerX += sd * 0.08f; shakeT = 0.45f;
      }
    }
  }
  if (shakeT > 0) shakeT -= dt;

  // roadside crash
  if (fabsf(playerX) > half + 0.12f && crashT <= 0 && speed > MAXSPEED * 0.12f) {
    for (int i = absSeg - 1; i <= absSeg + 1; i++) {
      Obj o; if (!objAt(i, o)) continue;
      if (fabsf(playerX - o.off) < (o.w * 0.5f / ROADW) * 0.7f + 0.2f) { crashT = 1.5f; shakeT = 1.0f; break; }
    }
  }

  // checkpoint / clock
  if (state == ST_RUN) {
    timeLeft -= dt;
    score += (long)(speed * dt * 0.02f);
    int cp = stage * STAGE_SEG;
    if (absSeg >= cp) {
      stage++; setTheme((stage - 1) % 3, false);
      bonusShown = (int)fmaxf(24.0f, 46.0f - 3.0f * stage);
      timeLeft += bonusShown; score += 1000; stageStartScore = score; msgT = 2.6f;
    }
    if (timeLeft <= 0) { timeLeft = 0; state = ST_OVER; overT = 0; if (score > bestScore) { bestScore = score; gotBest = true; } }
  }
}

// ---------------------------------------------------------------- drawing primitives
static inline void hspan(int y, int x0, int x1, uint16_t c) {   // inclusive x0..x1
  if ((unsigned)y >= (unsigned)H) return;
  if (x0 < 0) x0 = 0; if (x1 >= W) x1 = W - 1;
  uint16_t *p = fb + y * W;
  for (int x = x0; x <= x1; x++) p[x] = c;
}
static void blit(int id, int cx, int by, int dw, int dh, int clipY) {
  if (dw < 1 || dh < 1) return;
  const SprInfo &s = SPR[id];
  int x0 = cx - dw / 2, y0 = by - dh;
  int ylim = by < clipY ? by : clipY; if (ylim > H) ylim = H;
  int dyS = 0; if (y0 < 0) dyS = -y0;
  if (x0 >= W || x0 + dw <= 0) return;
  int xs0 = x0 < 0 ? -x0 : 0, xs1 = x0 + dw > W ? W - x0 : dw;
  uint32_t xstep = ((uint32_t)s.w << 16) / dw, ystep = ((uint32_t)s.h << 16) / dh;
  for (int dy = dyS; y0 + dy < ylim; dy++) {
    const uint16_t *row = s.px + (int)(((uint32_t)dy * ystep) >> 16) * s.w;
    uint16_t *dst = fb + (y0 + dy) * W + x0;
    uint32_t sx = (uint32_t)xs0 * xstep;
    for (int dx = xs0; dx < xs1; dx++, sx += xstep) {
      uint16_t c = row[sx >> 16];
      if (c != SPR_KEY) dst[dx] = c;
    }
  }
}
static void drawChar(int x, int y, char ch, int sc, uint16_t col) {
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  if (ch < 32 || ch > 90) return;
  uint16_t g = OR_FONT[ch - 32];
  for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++)
    if ((g >> (14 - (r * 3 + c))) & 1)
      for (int yy = 0; yy < sc; yy++) { int py = y + r * sc + yy; if ((unsigned)py >= (unsigned)H) continue;
        for (int xx = 0; xx < sc; xx++) { int px = x + c * sc + xx; if ((unsigned)px < (unsigned)W) fb[py * W + px] = col; } }
}
static int textW(const char *s, int sc) { return (int)strlen(s) * 4 * sc - sc; }
static void text(int x, int y, const char *s, int sc, uint16_t col, int shadow = -1) {   // shadow < 0: none
  for (int i = 0; s[i]; i++) {
    if (shadow >= 0) drawChar(x + i * 4 * sc + (sc > 1 ? 2 : 1), y + (sc > 1 ? 2 : 1), s[i], sc, (uint16_t)shadow);
    drawChar(x + i * 4 * sc, y, s[i], sc, col);
  }
}
static void textC(int cx, int y, const char *s, int sc, uint16_t col, int shadow = -1) { text(cx - textW(s, sc) / 2, y, s, sc, col, shadow); }

// ---------------------------------------------------------------- render
static float bx[DRAW + 2], by_[DRAW + 2], bsc[DRAW + 2], bw[DRAW + 2];
static int clipA[DRAW + 2];

// the mountain range: a wrap-around strip (see art_source/mountains), scrolling slowly with the bends
static void drawMountains() {
  const Pal &p = CUR;
  int ph = (int)(skyOff * 0.35f) % MTN_W; if (ph < 0) ph += MTN_W;
  int y0 = HC - MTN_H;
  for (int r = 0; r < MTN_H; r++) {
    int y = y0 + r; if (y < 0) continue;
    int hz = (r > MTN_H - 15) ? (r - (MTN_H - 15)) * 18 / 15 : 0;     // haze towards the foot of the range
    const uint16_t *row = MTN + r * MTN_W;
    uint16_t *dst = fb + y * W;
    for (int x = 0; x < W; x++) {
      int sx = x + ph; if (sx >= MTN_W) sx -= MTN_W;
      uint16_t c = row[sx]; if (c == MTN_KEY) continue;
      if (mtnTint) c = mix(p.far2, c, 32 - mtnTint);
      if (hz) c = mix(p.fog, c, 32 - hz);
      dst[x] = c;
    }
  }
}

static void drawSky(int absBase) {
  (void)absBase;
  const Pal &p = CUR;
  for (int y = 0; y < HC; y++) hspan(y, 0, W - 1, skyRow[y]);
  // clouds, behind the mountains
  static const int cx0[6] = { 20, 130, 250, 340, 60, 300 };
  static const int cy0[6] = { HC - 70, HC - 86, HC - 100, HC - 78, HC - 96, HC - 90 };   // above the summits, below the HUD
  static const int cid[6] = { S_CLOUD0, S_CLOUD1, S_CLOUD2, S_CLOUD0, S_CLOUD2, S_CLOUD1 };
  static const int cdw[6] = { 58, 74, 48, 62, 44, 54 };
  for (int k = 0; k < 6; k++) {
    float x = fmodf(cx0[k] - skyOff * 0.22f * (1.0f + (k & 1) * 0.5f), 420.0f); if (x < 0) x += 420.0f;
    int px = (int)x - 90;
    if (kindShown == 2 && (k & 1)) continue;
    blit(cid[k], px, cy0[k], cdw[k], cdw[k] * 34 / 96, H);
  }
  drawMountains();
  if (kindShown == 0) {                               // the beach stage has the lake / sea in front of the range
    for (int y = HC - 7; y < HC; y++) hspan(y, 0, W - 1, mix(p.sea, p.skyBot, 20 + (y - (HC - 7)) * 2));
    hspan(HC - 7, 0, W - 1, mix(rgb(255, 255, 255), p.skyBot, 18));
  }
}

static void drawSegmentRows(int yN, int yF, float xN, float wN, float xF, float wF, int maxy, uint16_t gc, uint16_t rc, uint16_t roc, uint16_t lc, uint16_t lcMid, float laneF, bool lanes) {
  int ys = yF < 0 ? 0 : yF, ye = yN < maxy ? yN : maxy; if (ye > H) ye = H;
  float inv = (yN > yF) ? 1.0f / (yN - yF) : 0;
  for (int y = ys; y < ye; y++) {
    float t = (y - yF) * inv;
    float cx = xF + (xN - xF) * t, w = wF + (wN - wF) * t;
    int l = (int)(cx - w), r = (int)(cx + w);
    int rw = (int)(w * 0.13f) + 1;
    hspan(y, 0, W - 1, gc);
    hspan(y, l - rw, l - 1, rc); hspan(y, r + 1, r + rw, rc);
    hspan(y, l, r, roc);
    if (lanes) {                                       // dashed dividers: 3 on a 4-lane road, 2 on a 3-lane road
      int lw = (int)(w * 0.022f) + (w > 14 ? 1 : 0);
      int d1 = (int)(w * (1.0f - 2.0f / laneF)), ic = (int)cx;
      hspan(y, ic - d1 - lw, ic - d1 + lw, lc); hspan(y, ic + d1 - lw, ic + d1 + lw, lc);
      hspan(y, ic - lw, ic + lw, lcMid);               // the middle one fades out as the road narrows
    }
  }
}

// smoke puffs, drawn over the car
static void drawSmoke() {
  for (int k = 0; k < NPUFF; k++) {
    const Puff &p = puffs[k]; if (p.age >= p.life) continue;
    int wgt = (int)((1.0f - p.age / p.life) * 26.0f) + 5;
    int cx = (int)p.x, cy = (int)p.y, r = (int)p.r, r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
      int py = cy + dy; if ((unsigned)py >= (unsigned)H) continue;
      for (int dx = -r; dx <= r; dx++) {
        int d2 = dx * dx + dy * dy; if (d2 > r2) continue;
        if (d2 > r2 * 6 / 10 && ((dx + dy + k) & 1)) continue;          // ragged edge
        int px = cx + dx; if ((unsigned)px >= (unsigned)W) continue;
        fb[py * W + px] = mix(rgb(244, 244, 248), fb[py * W + px], wgt);
      }
    }
  }
}

static void hud() {
  const uint16_t WHITE = 0xFFFF, BLK = 0x0000, YEL = rgb(255, 214, 40), ORG = rgb(255, 140, 30), RED = rgb(255, 60, 50);
  char buf[24];
  // time
  textC(120, 7, "TIME", 1, ORG, BLK);
  int t = (int)ceilf(timeLeft); if (t < 0) t = 0;
  snprintf(buf, sizeof buf, "%d", t);
  bool low = timeLeft < 10 && state == ST_RUN && ((int)(tAnim * 4) & 1);
  textC(120, 15, buf, 3, low ? RED : YEL, BLK);
  // score
  snprintf(buf, sizeof buf, "%06ld", score);
  textC(120, 36, buf, 2, WHITE, BLK);
  // speed
  int kmh = (int)(speed / MAXSPEED * 293.0f);
  snprintf(buf, sizeof buf, "%d", kmh);
  text(54, 198, buf, 3, WHITE, BLK);
  text(58, 216, "KMH", 1, ORG, BLK);
  // stage
  text(146, 200, "STAGE", 1, ORG, BLK);
  snprintf(buf, sizeof buf, "%d", stage);
  text(148, 208, buf, 2, YEL, BLK);
  // messages
  if (state == ST_COUNT) {
    int n = (int)ceilf(countT - 0.2f); if (n < 1) n = 1;
    snprintf(buf, sizeof buf, "%d", n);
    textC(120, 54, buf, 7, YEL, BLK);
    textC(120, 104, "HOLD THE WHEEL STRAIGHT", 1, WHITE, BLK);
  } else if (state == ST_RUN && msgT > 0 && bonusShown == 0) {
    textC(120, 56, "GO!", 6, rgb(80, 255, 90), BLK);
  } else if (state == ST_RUN && msgT > 0) {
    textC(120, 62, "CHECKPOINT", 2, WHITE, BLK);
    snprintf(buf, sizeof buf, "+%d SEC", bonusShown);
    textC(120, 82, buf, 3, YEL, BLK);
  } else if (state == ST_OVER) {
    textC(120, 60, "GAME OVER", 3, RED, BLK);
    snprintf(buf, sizeof buf, "SCORE %ld", score);
    textC(120, 88, buf, 1, WHITE, BLK);
    if (gotBest) textC(120, 98, "NEW BEST!", 2, YEL, BLK);
    else { snprintf(buf, sizeof buf, "BEST %ld", bestScore); textC(120, 98, buf, 1, ORG, BLK); }
    if (overT > 1.2f && ((int)(tAnim * 2) & 1)) { snprintf(buf, sizeof buf, "BOOT: RETRY STAGE %d", stage); textC(120, 122, buf, 1, WHITE, BLK); }
  }
}

static void render() {
  const Pal &P = CUR;
  int absBase = (int)floor(distance / SEGLEN);
  float bp = (float)(distance / SEGLEN - absBase);
  double pz = distance + PLAYERZ;
  int ps = (int)floor(pz / SEGLEN); float pp = (float)(pz / SEGLEN - ps);
  float playerY = lerpf(elevAt(ps), elevAt(ps + 1), pp);
  float camY = playerY + CAMH, camX = playerX * ROADW;

  drawSky(absBase);
  // ground base colour at the horizon
  uint16_t horizonG = mix(P.fog, P.gL, 20);
  for (int y = HC; y < H; y++) hspan(y, 0, W - 1, horizonG);

  // project boundaries
  float X = 0, dX = -curveAt(absBase) * bp;
  for (int n = 0; n <= DRAW; n++) {
    float z = (n - bp) * SEGLEN;
    if (z > 1.0f) {
      float sc = CAMD / z;
      bsc[n] = sc; bx[n] = W * 0.5f + sc * (X - camX) * (W * 0.5f);
      by_[n] = HC - sc * (elevAt(absBase + n) - camY) * HS; bw[n] = sc * ROADW * laneFAt(absBase + n) * 0.25f * (W * 0.5f);
    } else bsc[n] = 0;
    X += dX; dX += curveAt(absBase + n);
  }
  // road, near to far
  int maxy = H;
  for (int n = 1; n < DRAW; n++) {
    clipA[n] = maxy;
    if (bsc[n] <= 0 || bsc[n + 1] <= 0) continue;
    int yN = (int)by_[n], yF = (int)by_[n + 1];
    if (yF >= yN || yF >= maxy) continue;
    int fogT = (n * n * 26) / (DRAW * DRAW) + (n > 55 ? (n - 55) * 28 / (DRAW - 55) : 0);   // 0..~54
    int mixw = 32 - (fogT > 30 ? 30 : fogT);
    bool dark = ((absBase + n) / RUMBLE) & 1;
    uint16_t gc  = mix(dark ? P.gD : P.gL, P.fog, mixw);
    uint16_t rc  = mix(dark ? P.rumA : P.rumB, P.fog, mixw);
    uint16_t roc = mix(dark ? P.rD : P.rL, P.fog, mixw);
    uint16_t lc  = mix(P.lane, P.fog, mixw);
    float lf = laneFAt(absBase + n); int wm = (int)clampf((lf - 3.0f) * 32.0f, 0.0f, 32.0f);
    drawSegmentRows(yN, yF, bx[n], bw[n], bx[n + 1], bw[n + 1], maxy, gc, rc, roc, lc, mix(lc, roc, wm), lf, !dark);
    maxy = yF < 0 ? 0 : yF;
  }
  clipA[DRAW] = maxy;

  // sprites far to near
  int cpSeg = stage * STAGE_SEG;
  for (int n = DRAW - 1; n >= 1; n--) {
    if (bsc[n] <= 0) continue;
    int i = absBase + n;
    // checkpoint gate
    if (i == cpSeg) {
      int dw = (int)(bsc[n] * ROADW * 2.0f * (laneFAt(i) * 0.25f) * 1.22f * (W * 0.5f)), dh = dw * SPR[S_BANNER].h / SPR[S_BANNER].w;
      blit(S_BANNER, (int)bx[n], (int)by_[n], dw, dh, clipA[n]);
    }
    Obj o;
    if (objAt(i, o)) {
      int dw = (int)(bsc[n] * o.w * (W * 0.5f)); const SprInfo &s = SPR[o.spr]; int dh = dw * s.h / s.w;
      int sx = (int)(bx[n] + bsc[n] * o.off * ROADW * (W * 0.5f));
      if (dw >= 2) blit(o.spr, sx, (int)by_[n], dw, dh, clipA[n]);
    }
    for (int k = 0; k < NCARS; k++) {
      Car &c = cars[k]; if (!c.active) continue;
      float zc = (float)c.dz + PLAYERZ + bp * SEGLEN;
      int cn = (int)floorf(zc / SEGLEN);
      if (cn != n) continue;
      float pct = zc / SEGLEN - cn;
      float sc = lerpf(bsc[n], bsc[n + 1], pct);
      float cw; carWorldSize(c.spr, cw);
      int dw = (int)(sc * cw * (W * 0.5f)); const SprInfo &s = SPR[c.spr]; int dh = dw * s.h / s.w;
      int sx = (int)(lerpf(bx[n], bx[n + 1], pct) + sc * c.x * ROADW * (W * 0.5f));
      int sy = (int)lerpf(by_[n], by_[n + 1], pct);
      if (dw >= 2) blit(c.spr, sx, sy, dw, dh, clipA[n]);
    }
  }

  // player
  bool offroad = fabsf(playerX) > laneFAt(ps) * 0.25f + 0.02f;
  {
    bool blink = crashT > 0 && ((int)(tAnim * 12) & 1);
    if (!blink) {
      // sprite order: panda_L, pandab_L, panda_C, pandab_C, panda_R, pandab_R
      int lean = (steerView < -0.25f) ? 0 : (steerView > 0.25f ? 2 : 1);
      int id = S_PANDA_L + lean * 2 + (brakeView > 0.2f ? 1 : 0);
      int jx = 0, jy = 0;
      if (shakeT > 0 || (offroad && speed > 500)) { jx = (int)(rnd() % 3) - 1; jy = (int)(rnd() % 3) - 1; }
      if (speed > 800) jy += ((int)(distance / 90) & 1) ? 0 : 1;
      int by = (int)FEET_Y + 3 + jy;
      if (crashT > 0) by -= (int)(8 * sinf(fminf(crashT, 1.5f) * 3.14159f / 1.5f));
      blit(id, 120 + jx, by, 48, 46, H);
      if (offroad && speed > 1500) {                  // dust
        for (int k = 0; k < 14; k++) {
          int dx = (int)(rnd() % 70) - 35, dy = (int)(rnd() % 14);
          int px = 120 + dx, py = (int)FEET_Y - 10 - dy; if ((unsigned)px < (unsigned)W && (unsigned)py < (unsigned)H) fb[py * W + px] = mix(P.gL, rgb(255, 255, 255), 20);
        }
      }
    }
  }
  drawSmoke();
  hud();
  if (noteT > 0) textC(120, 128, noteTxt, 1, rgb(255, 255, 255), 0);
}

// start a fresh game on a new random road
static void newGame(uint32_t seed) { buildTrack(seed); resetGame(); }

}  // namespace orun