#include "mmx_metroid.h"
#include "snes_overlay_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Host-drawn overlay for Metroidvania mode. Pure presentation: reads the
 * snapshot-owned state and the renderer's latched RAM, never writes either. */

typedef struct Canvas { uint32_t *px; int w, h, extra; } Canvas;
static unsigned tick; /* presentation-only animation clock */

static unsigned word(const uint8_t *r, unsigned a) { return r[a] | r[a + 1] << 8; }
static uint32_t mix(uint32_t a, uint32_t b, unsigned alpha) {
  unsigned ia = 256 - alpha;
  unsigned r = (((a >> 16) & 255) * ia + ((b >> 16) & 255) * alpha) >> 8;
  unsigned g = (((a >> 8) & 255) * ia + ((b >> 8) & 255) * alpha) >> 8;
  unsigned bl = ((a & 255) * ia + (b & 255) * alpha) >> 8;
  return 0xFF000000u | r << 16 | g << 8 | bl;
}
static uint32_t shade(uint32_t c, unsigned scale) { return mix(0xFF000000u, c, scale); }
static int clip_x0, clip_y0, clip_x1 = 1 << 20, clip_y1 = 1 << 20; /* pset/line clip */
static void pset(Canvas *c, int x, int y, uint32_t col) {
  if (x >= 0 && y >= 0 && x < c->w && y < c->h && x >= clip_x0 && y >= clip_y0 && x < clip_x1 && y < clip_y1)
    c->px[y * c->w + x] = col;
}
static void rect(Canvas *c, int x, int y, int w, int h, uint32_t col) {
  snes_ovl_fill_rect(c->px, c->w, c->h, x, y, w, h, col);
}
static void blend(Canvas *c, int x, int y, int w, int h, uint32_t col, unsigned alpha) {
  for (int j = y; j < y + h; ++j) {
    if (j < 0 || j >= c->h) continue;
    for (int i = x; i < x + w; ++i)
      if (i >= 0 && i < c->w) c->px[j * c->w + i] = mix(c->px[j * c->w + i], col, alpha);
  }
}
static void text(Canvas *c, int x, int y, const char *s, uint32_t col) {
  snes_ovl_draw_text(c->px, c->w, c->h, x + 1, y + 1, s, 0xFF000000u, 1);
  snes_ovl_draw_text(c->px, c->w, c->h, x, y, s, col, 1);
}
static void text_center(Canvas *c, int cx, int y, const char *s, uint32_t col) {
  text(c, cx - (int)strlen(s) * 4, y, s, col);
}
static void line(Canvas *c, int x0, int y0, int x1, int y1, uint32_t col, bool dotted) {
  int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy, n = 0;
  for (;;) {
    if (!dotted || (n++ & 2) == 0) pset(c, x0, y0, col);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
static void disc(Canvas *c, int x, int y, int r, uint32_t col) { snes_ovl_fill_disc(c->px, c->w, c->h, x, y, r, col); }
/* A circle's outline, blended. */
static void ring(Canvas *c, int cx, int cy, int r, uint32_t col, unsigned alpha) {
  for (int x = r, y = 0, err = 1 - r; x >= y;) {
    const int p[8][2] = {{x, y}, {y, x}, {-y, x}, {-x, y}, {-x, -y}, {-y, -x}, {y, -x}, {x, -y}};
    for (int k = 0; k < 8; ++k) blend(c, cx + p[k][0], cy + p[k][1], 1, 1, col, alpha);
    ++y;
    if (err < 0) err += 2 * y + 1;
    else { --x; err += 2 * (y - x) + 1; }
  }
}

/* ---------------------------------------------------------------- seams -- */

static uint32_t lock_color(unsigned lock) {
  static const uint32_t colors[] = {0xFF60E8FFu, 0xFF8CA0B8u, 0xFFFF4060u, 0xFFA87848u, 0xFFB8E8FFu,
      0xFF9898A0u, 0xFFE8D040u, 0xFF48B048u, 0xFFFF8030u, 0xFFC060FFu};
  return lock < 10 ? colors[lock] : 0xFFFFFFFFu;
}
static void barrier(Canvas *c, int x, int y, unsigned lock, const uint8_t *ram, unsigned t) {
  const int w = 24, h = 40;
  clip_x0 = x; clip_y0 = y; clip_x1 = x + w; clip_y1 = y + h;
  switch (lock) {
  case 1: /* armored hatch */
    blend(c, x, y, w, h, 0xFF68788Cu, 230);
    blend(c, x, y + 17, w, 6, 0xFFE8C020u, 220);
    for (int i = 0; i < w; i += 6) blend(c, x + i, y + 17, 3, 6, 0xFF202020u, 220);
    for (int j = 3; j < h; j += 12) { rect(c, x + 3, y + j, 2, 2, 0xFF303844u); rect(c, x + w - 5, y + j, 2, 2, 0xFF303844u); }
    break;
  case 2: /* laser grid */
    for (int j = 2; j < h; j += 5) {
      unsigned a = ((j / 5 + t / 3) & 1) ? 210 : 140;
      blend(c, x, y + j, w, 1, 0xFFFF3050u, a);
      blend(c, x, y + j + 1, w, 1, 0xFFFFA0B0u, a / 2);
    }
    break;
  case 3: /* boulder */
    for (int j = 0; j < h; ++j) {
      int half = j < 8 ? 6 + j : j > h - 6 ? 12 + (h - j) / 2 : 12;
      if (half > 12) half = 12;
      blend(c, x + 12 - half, y + j, half * 2, 1, 0xFF8C6C48u, 240);
    }
    line(c, x + 6, y + 10, x + 12, y + 18, 0xFF503820u, false);
    line(c, x + 12, y + 18, x + 9, y + 28, 0xFF503820u, false);
    line(c, x + 15, y + 22, x + 20, y + 30, 0xFF503820u, false);
    blend(c, x + 6, y + 6, 6, 3, 0xFFC8A880u, 160);
    break;
  case 4: /* ice wall */
    blend(c, x, y, w, h, 0xFFB8ECFFu, 190);
    for (int k = -h; k < w; k += 10) line(c, x + k, y + h - 1, x + k + h / 2, y, 0xFFFFFFFFu, false);
    break;
  case 5: /* debris */
    blend(c, x, y + 22, 13, 18, 0xFF6C6C74u, 240); blend(c, x + 11, y + 26, 13, 14, 0xFF84848Cu, 240);
    blend(c, x + 3, y + 10, 16, 13, 0xFF5C5C64u, 240); blend(c, x + 8, y, 12, 11, 0xFF7C7C84u, 240);
    line(c, x, y + 22, x + 24, y + 22, 0xFF3C3C40u, false);
    break;
  case 6: /* dead power gate */
    blend(c, x, y, w, h, 0xFF283040u, 235);
    line(c, x + 14, y + 6, x + 8, y + 20, 0xFF706020u, false); line(c, x + 8, y + 20, x + 16, y + 20, 0xFF706020u, false);
    line(c, x + 16, y + 20, x + 10, y + 34, 0xFF706020u, false);
    if ((t / 8) % 9 == 0) pset(c, x + 4 + (int)(t % 16), y + 4 + (int)((t * 7) % 32), 0xFFFFF080u);
    break;
  case 7: /* thorn vines */
    for (int k = -h; k < w + h; k += 7) {
      line(c, x + k, y, x + k + h, y + h - 1, 0xFF2C7A30u, false);
      line(c, x + k + h, y, x + k, y + h - 1, 0xFF48B048u, false);
    }
    for (int j = 4; j < h; j += 9) pset(c, x + (j * 5) % w, y + j, 0xFFE04040u);
    break;
  case 8: /* fire barrier */
    for (int i = 0; i < w; ++i) {
      static const int8_t wave[16] = {0, 3, 5, 6, 5, 3, 0, -2, -4, -5, -4, -2, 1, 4, 2, -1};
      int top = 6 + wave[(i + t / 2) & 15] + wave[(i * 3 + t) & 15] / 2;
      for (int j = top; j < h; ++j) {
        uint32_t col = j < top + 5 ? 0xFFFFE070u : j < top + 14 ? 0xFFFF9030u : 0xFFE03818u;
        if (x + i >= 0 && x + i < c->w && y + j >= 0 && y + j < c->h)
          c->px[(y + j) * c->w + x + i] = mix(c->px[(y + j) * c->w + x + i], col, 220);
      }
    }
    break;
  case MMX_METROID_LOCK_ALL: { /* Sigma seal: one lamp per defeated Maverick */
    blend(c, x, y, w, h, 0xFF3A2450u, 235);
    for (unsigned b = 0; b < 8; ++b) {
      bool lit = (ram[0x1f86 + (b + 1) * 2] & 0x40) != 0;
      int lx = x + 5 + (int)(b & 1) * 10, ly = y + 5 + (int)(b / 2) * 9;
      rect(c, lx, ly, 5, 5, lit ? 0xFFFF70C0u : 0xFF201028u);
    }
    break;
  }
  default: break;
  }
  clip_x0 = clip_y0 = 0; clip_x1 = clip_y1 = 1 << 20;
}
static const MmxMetroidSide *side_at(unsigned index) { return &MmxMetroidSeamAt(index / 2)->side[index & 1]; }
static int barrier_x(const MmxMetroidSide *d) { return (int)d->x - d->dir * 20; }
/* A seam's barrier, standing a step inside the region it seals. */
static void seam_barrier(Canvas *c, const MmxMetroidState *s, const uint8_t *ram, unsigned index, int sx, int sy) {
  unsigned seam = index / 2, lock = MmxMetroidSeamAt(seam)->lock;
  bool open = MmxMetroidSeamOpen(s, ram, seam);
  bool breaking = s->break_seam == seam && s->break_timer;
  if (open && !breaking) return;
  int ix = sx - 12, iy = sy - 44;
  if (breaking) {
    unsigned age = 48 - s->break_timer;
    if (age < 8) { barrier(c, ix, iy, lock, ram, tick); blend(c, ix, iy, 24, 40, 0xFFFFFFFFu, 200 - age * 20); }
    else {
      uint32_t col = lock_color(lock);
      for (int k = 0; k < 14; ++k) {
        int vx = (k * 37) % 9 - 4, vy = -((k * 53) % 7) - 2, a = (int)age - 8;
        rect(c, sx - 2 + vx * a / 2, iy + 8 + (k % 5) * 7 + vy * a / 3 + a * a / 24, 3, 3, col);
      }
    }
    return;
  }
  barrier(c, ix, iy, lock, ram, tick);
  /* posts top and bottom */
  uint32_t steel = 0xFF566074u, light = 0xFF9EA8BCu;
  rect(c, ix - 2, iy - 4, 28, 4, steel); rect(c, ix - 2, iy - 4, 28, 1, light);
  rect(c, ix + 8, iy - 3, 8, 2, lock_color(lock));
}
static bool side_known(const MmxMetroidState *s, const MmxMetroidSide *d) {
  int x = (int)d->x - d->dir * 24;
  return MmxMetroidRevealMap() || MmxMetroidVisited(s, d->stage, (unsigned)x >> 8, (unsigned)(d->floor - 16) >> 8);
}
static const char *room_name(unsigned room, uint32_t *color) {
  const MmxMetroidRoom *m = MmxMetroidRoomAt(room);
  if (color) *color = m ? m->color : 0xFFFFFFFFu;
  return m ? m->name : "";
}
static void arrow(Canvas *c, int x, int y, int dir, uint32_t col) {
  for (int i = 0; i < 4; ++i) rect(c, dir > 0 ? x + i : x + 3 - i, y - 3 + i, 1, 7 - 2 * i, col);
}
/* A hint box's center near `want`, kept inside the 256-wide game view and
 * clear of the health bar at its left. */
static int hint_center(const Canvas *c, int want, int w) {
  int lo = c->extra + 34 + w / 2, hi = c->extra + 254 - w / 2;
  return want < lo ? lo : want > hi ? hi : want;
}
static void seam_hint(Canvas *c, const MmxMetroidState *s, const uint8_t *ram, unsigned index, int sx, int sy) {
  const MmxMetroidSide *here = side_at(index), *there = side_at(index ^ 1);
  unsigned seam = index / 2, lock = MmxMetroidSeamAt(seam)->lock;
  int y = sy - 76;
  if (y < 18) y = 18;
  if (MmxMetroidSeamOpen(s, ram, seam)) {
    uint32_t col = 0;
    const char *name = room_name(there->room, &col);
    if (!side_known(s, there)) { name = "UNKNOWN AREA"; col = 0xFFFFFFFFu; }
    int w = (int)strlen(name) * 8 + 18, cx = hint_center(c, sx - here->dir * 40, w);
    blend(c, cx - w / 2, y - 2, w, 12, 0xFF000000u, 150);
    text_center(c, cx + (here->dir > 0 ? -4 : 4), y, name, col);
    arrow(c, here->dir > 0 ? cx + w / 2 - 7 : cx - w / 2 + 2, y + 3, here->dir, 0xFF60FF80u);
    return;
  }
  char req[48];
  if (lock == MMX_METROID_LOCK_ALL) snprintf(req, sizeof(req), "MAVERICKS %u/8", MmxMetroidBossesDefeated(ram));
  else if (ram[0x1f86 + lock * 2] & 0x40) snprintf(req, sizeof(req), "USE %s", MmxMetroidWeaponName(lock));
  else snprintf(req, sizeof(req), "NEEDS A NEW POWER");
  const char *barrier_name = MmxMetroidBarrierName(lock);
  int w = (int)(strlen(req) > strlen(barrier_name) ? strlen(req) : strlen(barrier_name)) * 8 + 8;
  int cx = hint_center(c, sx - here->dir * 40, w);
  uint32_t back = s->deny_timer && (s->deny_timer & 8) ? 0xFF600010u : 0xFF000000u;
  blend(c, cx - w / 2, y - 2, w, 22, back, 170);
  text_center(c, cx, y, barrier_name, lock_color(lock));
  text_center(c, cx, y + 10, req, 0xFFE0E0E0u);
}

/* ------------------------------------------------------------ waypoints -- */

static const uint32_t WAYPOINT_GLOW = 0xFF60F0FFu;
/* A waypoint pad: a steel plinth set into the floor with a lens along its
 * top and a pylon at each end, just clear of X. A found pad's lens and
 * pylon lamps glow and motes rise through a faint column of light above
 * it. Every pad sits on floor that is flat for 20 px either side. */
static void waypoint_pad(Canvas *c, int sx, int sy, bool found, unsigned t) {
  uint32_t steel = 0xFF3C4660u, light = 0xFF8C98B4u, dark = 0xFF1C2230u;
  unsigned phase = t % 64, pulse = phase < 32 ? phase : 63 - phase;
  uint32_t lamp = found ? mix(WAYPOINT_GLOW, 0xFFFFFFFFu, pulse * 4) : 0xFF505868u;
  rect(c, sx - 16, sy, 32, 5, steel);
  rect(c, sx - 16, sy, 32, 1, light);
  rect(c, sx - 16, sy + 4, 32, 1, dark);
  for (int k = -12; k <= 12; k += 8) rect(c, sx + k - 1, sy + 2, 2, 1, dark);
  for (int side = -1; side <= 1; side += 2) {
    int px = side < 0 ? sx - 20 : sx + 17; /* 3 px wide, outermost column at +-20 */
    rect(c, px, sy - 18, 3, 18, steel);
    rect(c, px + (side < 0 ? 0 : 2), sy - 18, 1, 18, side < 0 ? light : dark);
    rect(c, px - 1, sy - 21, 5, 3, dark);
    rect(c, px, sy - 20, 3, 1, lamp);
    if (found) blend(c, px - 2, sy - 23, 7, 7, WAYPOINT_GLOW, 40 + pulse * 2);
  }
  if (!found) { rect(c, sx - 10, sy - 2, 20, 2, 0xFF505868u); return; }
  rect(c, sx - 10, sy - 2, 20, 2, lamp);
  for (int j = 3; j < 44; ++j) blend(c, sx - 9, sy - j, 18, 1, WAYPOINT_GLOW, (unsigned)(44 - j) * 2);
  for (unsigned k = 0; k < 4; ++k) {
    int h = (int)((t / 2 + k * 11) % 40);
    pset(c, sx - 7 + (int)(k * 5 % 15), sy - 4 - h, 0xFFD0FFFFu);
  }
}
static void waypoint_hint(Canvas *c, const MmxMetroidState *s, int sx, int sy) {
  const char *msg = s->warp_flash ? "WAYPOINT FOUND" : "UP: WARP";
  int y = sy - 76, w = (int)strlen(msg) * 8 + 10, cx = hint_center(c, sx, w);
  if (y < 18) y = 18;
  if (s->warp_flash && (s->warp_flash & 8)) return; /* the notice blinks */
  blend(c, cx - w / 2, y - 2, w, 12, 0xFF000000u, 160);
  text_center(c, cx, y, msg, WAYPOINT_GLOW);
}

/* ------------------------------------------------------------- upgrades -- */

static const uint32_t RADAR_RED = 0xFFFF4848u, SIGMA_PURPLE = 0xFFC060FFu, ITEM_GOLD = 0xFFFFC840u;
/* Items on the map: heart tanks pink, Sub Tanks green, armor cyan, the
 * Hadouken orange. */
static uint32_t item_color(unsigned kind) {
  return kind == 1 ? 0xFFFF6090u : kind == 2 ? 0xFF90FF60u : kind == 3 ? 0xFF60E8FFu : 0xFFFFA040u;
}
/* A pickup's own color, for its notice and its square on the map. */
static uint32_t upgrade_color(unsigned i) { return i == MMX_METROID_UPGRADE_ITEM_RADAR ? ITEM_GOLD : RADAR_RED; }
static const int8_t sine16[16] = {0, 24, 45, 59, 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24}; /* x64 */
/* The Maverick Radar: a scope bobbing over a steel plinth, its sweep turning
 * and lighting red blips as it passes them. */
static void radar_pickup(Canvas *c, int sx, int sy, unsigned t) {
  uint32_t steel = 0xFF3C4660u, light = 0xFF8C98B4u, dark = 0xFF1C2230u, screen = 0xFF0C2418u, grid = 0xFF1E5034u;
  unsigned phase = t % 64, pulse = phase < 32 ? phase : 63 - phase;
  int cy = sy - 21 + (int)(pulse / 11) - 1;
  rect(c, sx - 9, sy - 5, 18, 5, steel);
  rect(c, sx - 9, sy - 5, 18, 1, light);
  rect(c, sx - 9, sy - 1, 18, 1, dark);
  blend(c, sx - 7, sy - 7, 14, 2, RADAR_RED, 50 + pulse * 3);
  rect(c, sx - 1, cy - 13, 2, 4, steel);
  rect(c, sx - 1, cy - 15, 2, 2, (t & 16) ? RADAR_RED : 0xFF701818u);
  disc(c, sx, cy, 9, dark);
  disc(c, sx, cy, 8, light);
  disc(c, sx, cy, 7, screen);
  ring(c, sx, cy, 4, grid, 255);
  rect(c, sx - 6, cy, 13, 1, grid);
  rect(c, sx, cy - 6, 1, 13, grid);
  unsigned a = (t / 3) & 15;
  for (int k = 2; k >= 0; --k) {
    unsigned b = (a + 16 - (unsigned)k) & 15;
    line(c, sx, cy, sx + sine16[(b + 4) & 15] * 6 / 64, cy + sine16[b] * 6 / 64,
         k ? mix(screen, 0xFF70FFA0u, 120 - (unsigned)k * 40) : 0xFF90FFB8u, false);
  }
  static const int8_t blips[3][3] = {{3, -3, 14}, {-4, 1, 7}, {1, 4, 4}}; /* x, y, the sweep's step over them */
  for (unsigned k = 0; k < 3; ++k) {
    unsigned since = (a + 16 - (unsigned)blips[k][2]) & 15;
    if (since < 6) rect(c, sx + blips[k][0], cy + blips[k][1], 2, 2, mix(RADAR_RED, screen, since * 40));
  }
}
/* The Item Radar: a square scanner in a gold frame bobbing over a steel
 * plinth. A scan line runs down its screen, and the blips it passes light in
 * the colors the map gives the items. */
static void item_radar_pickup(Canvas *c, int sx, int sy, unsigned t) {
  uint32_t steel = 0xFF3C4660u, light = 0xFF8C98B4u, dark = 0xFF1C2230u, screen = 0xFF101828u, grid = 0xFF243858u;
  unsigned phase = t % 64, pulse = phase < 32 ? phase : 63 - phase;
  int cy = sy - 21 + (int)(pulse / 11) - 1;
  rect(c, sx - 9, sy - 5, 18, 5, steel);
  rect(c, sx - 9, sy - 5, 18, 1, light);
  rect(c, sx - 9, sy - 1, 18, 1, dark);
  blend(c, sx - 7, sy - 7, 14, 2, ITEM_GOLD, 50 + pulse * 3);
  rect(c, sx - 1, cy - 12, 2, 3, steel);
  rect(c, sx - 1, cy - 14, 2, 2, (t & 16) ? ITEM_GOLD : 0xFF705810u);
  rect(c, sx - 9, cy - 9, 19, 18, dark);
  rect(c, sx - 8, cy - 8, 17, 16, ITEM_GOLD);
  rect(c, sx - 7, cy - 7, 15, 14, screen);
  for (int k = -4; k <= 4; k += 4) {
    rect(c, sx - 7, cy + k, 15, 1, grid);
    rect(c, sx + k, cy - 7, 1, 14, grid);
  }
  int scan = (int)(t / 2 % 14); /* the screen's row the line is on */
  blend(c, sx - 7, cy - 7 + scan, 15, 1, 0xFFFFF0A0u, 200);
  if (scan) blend(c, sx - 7, cy - 8 + scan, 15, 1, ITEM_GOLD, 90);
  static const int8_t blips[4][3] = {{-4, -4, 1}, {3, -2, 2}, {-2, 3, 3}, {4, 4, 4}}; /* x, y, item kind */
  for (unsigned k = 0; k < 4; ++k) {
    unsigned since = (unsigned)(scan - (blips[k][1] + 7) + 14) % 14;
    if (since < 7) rect(c, sx + blips[k][0], cy + blips[k][1], 2, 2, mix(item_color((unsigned)blips[k][2]), screen, since * 32));
  }
}
static void upgrade_pickup(Canvas *c, unsigned i, int sx, int sy, unsigned t) {
  if (i == MMX_METROID_UPGRADE_ITEM_RADAR) item_radar_pickup(c, sx, sy, t);
  else radar_pickup(c, sx, sy, t);
}
/* The notice after a pickup: its name, then what it does. The pickup is the
 * one X just took: of those he owns, the one nearest him in this stage, or
 * failing that the last in the table. */
static void upgrade_notice(Canvas *c, const MmxMetroidState *s, const uint8_t *ram) {
  unsigned latest = MMX_METROID_NONE, best = ~0u, stage = ram[0x1f7a];
  int px = (int)word(ram, 0xbad);
  for (unsigned i = 0; i < MmxMetroidUpgradeCount(); ++i) {
    if (!MmxMetroidUpgradeOwned(s, i)) continue;
    const MmxMetroidUpgrade *o = MmxMetroidUpgradeAt(i);
    unsigned d = o->stage == stage ? (unsigned)abs(px - (int)o->x) : 1u << 20;
    if (d <= best) { best = d; latest = i; }
  }
  const MmxMetroidUpgrade *u = MmxMetroidUpgradeAt(latest);
  if (!u) return;
  uint32_t col = upgrade_color(latest);
  unsigned left = s->upgrade_flash;
  unsigned alpha = left > 168 ? (180 - left) * 14 : left < 16 ? left * 11 : 170;
  size_t chars = strlen(u->name) > strlen(u->effect) ? strlen(u->name) : strlen(u->effect);
  int w = (int)chars * 8 + 16, cx = c->extra + 128, y = 46;
  blend(c, cx - w / 2, y - 5, w, 27, 0xFF000000u, alpha);
  if (alpha < 100) return;
  rect(c, cx - w / 2, y - 5, w, 1, col);
  rect(c, cx - w / 2, y + 21, w, 1, col);
  text_center(c, cx, y, u->name, left > 120 && (left & 8) ? 0xFFFFFFFFu : col);
  text_center(c, cx, y + 11, u->effect, 0xFFE0E0E0u);
}

static void world_overlay(Canvas *c, const MmxMetroidState *s, const uint8_t *ram) {
  unsigned stage = ram[0x1f7a];
  int camx = (int)word(ram, 0x1e4d), camy = (int)word(ram, 0x1e50);
  for (unsigned i = 0; i < MmxMetroidSeamCount() * 2; ++i) {
    const MmxMetroidSide *d = side_at(i);
    if (d->stage != stage || d->room != s->room) continue;
    int sx = barrier_x(d) - camx + c->extra, sy = (int)d->floor - camy;
    if (sx < -40 || sx > c->w + 40 || sy < -8 || sy > c->h + 56) continue;
    seam_barrier(c, s, ram, i, sx, sy);
  }
  unsigned under = (ram[0xbcf] & 0x7f) ? MmxMetroidWaypointUnder(ram) : MMX_METROID_NONE;
  for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) {
    const MmxMetroidWaypoint *w = MmxMetroidWaypointAt(i);
    if (w->stage != stage) continue;
    int sx = (int)w->x - camx + c->extra, sy = (int)w->floor - camy;
    if (sx < -24 || sx > c->w + 24 || sy < -48 || sy > c->h + 8) continue;
    waypoint_pad(c, sx, sy, MmxMetroidWaypointFound(s, i), tick);
    /* From a Ride Armor, only the notice: Up there is for stepping out. */
    if (i == under && ram[0xd3] == 4 && (s->warp_flash || !MmxMetroidInRideArmor(ram))) waypoint_hint(c, s, sx, sy);
  }
  for (unsigned i = 0; i < MmxMetroidUpgradeCount(); ++i) {
    const MmxMetroidUpgrade *u = MmxMetroidUpgradeAt(i);
    if (u->stage != stage || MmxMetroidUpgradeOwned(s, i)) continue;
    int sx = (int)u->x - camx + c->extra, sy = (int)u->floor - camy;
    if (sx < -16 || sx > c->w + 16 || sy < -8 || sy > c->h + 40) continue;
    upgrade_pickup(c, i, sx, sy, tick);
  }
  if (s->upgrade_flash && ram[0xd3] == 4) upgrade_notice(c, s, ram);
  if (s->near_seam != MMX_METROID_NONE && ram[0xd3] == 4) {
    const MmxMetroidSide *d = side_at(s->near_seam);
    if (d->stage == stage && d->room == s->room) seam_hint(c, s, ram, s->near_seam, barrier_x(d) - camx + c->extra, (int)d->floor - camy);
  }
  if (s->banner && ram[0xd3] == 4) {
    uint32_t col = 0;
    const char *name = MmxMetroidRegionName(stage, word(ram, 0xbad) >> 8, word(ram, 0xbb0) >> 8, &col);
    unsigned alpha = s->banner > 134 ? (150 - s->banner) * 10 : s->banner < 16 ? s->banner * 10 : 160;
    blend(c, 0, 18, c->w, 16, 0xFF000000u, alpha);
    if (alpha >= 100) text_center(c, c->w / 2, 22, name, col);
  }
}
/* On the strip of background under the weapon menu's frame. */
static void pause_hint(Canvas *c) {
  const char *hint = "SELECT: MAP";
  int w = (int)strlen(hint) * 8 + 10, x = c->extra + 128 - w / 2, y = 214;
  blend(c, x, y - 2, w, 11, 0xFF000000u, 190);
  text_center(c, c->extra + 128, y, hint, 0xFFE0E8FFu);
}

/* ------------------------------------------------------------------ map -- */

static const uint8_t *rom; static size_t rom_size;
static uint32_t layout[MMX_METROID_STAGES][32]; /* map screens: non-void, less the hidden ones; row bitmasks */
static bool layout_ready[MMX_METROID_STAGES];
void MmxMetroidSetRom(const uint8_t *data, size_t size) {
  if ((size & 0x7fff) == 512) { data += 512; size -= 512; }
  if (data == rom && size == rom_size) return;
  rom = data; rom_size = size; memset(layout_ready, 0, sizeof(layout_ready));
}
const uint8_t *MmxMetroidRom(size_t *size) { if (size) *size = rom_size; return rom; }
static size_t lorom(uint32_t a) { return ((a >> 16) & 127) * 0x8000u + (a & 0x7fff); }
static const uint32_t *stage_layout(unsigned stage) {
  /* The ROM's screen directory ($86:8D24 + stage*3): W, H, ?, then RLE pairs
   * (count, first screen; bit 7 repeats) until $FF. Screen 0 is void. */
  if (stage >= MMX_METROID_STAGES || !rom) return NULL;
  if (layout_ready[stage]) return layout[stage];
  layout_ready[stage] = true; memset(layout[stage], 0, sizeof(layout[stage]));
  size_t d = 0x30d24 + stage * 3;
  if (d + 3 > rom_size) return layout[stage];
  size_t p = lorom(rom[d] | rom[d + 1] << 8 | (uint32_t)rom[d + 2] << 16);
  if (p + 3 > rom_size) return layout[stage];
  unsigned w = rom[p], h = rom[p + 1], n = 0;
  size_t q = p + 3;
  while (q + 1 < rom_size && rom[q] != 0xff && n < w * h) {
    unsigned count = rom[q] & 127, v = rom[q + 1];
    for (unsigned i = 0; i < count && n < w * h; ++i, ++n) {
      unsigned screen = (v + ((rom[q] & 128) ? 0 : i)) & 255, x = n % w, y = n / w;
      if (screen && x < 32 && y < 32) layout[stage][y] |= 1u << x;
    }
    q += 2;
  }
  for (unsigned y = 0; y < 32; ++y) layout[stage][y] &= ~MmxMetroidHiddenScreens(stage, y);
  return layout[stage];
}
bool MmxMetroidRoomScreen(unsigned room, unsigned x, unsigned y) {
  const MmxMetroidRoom *m = MmxMetroidRoomAt(room);
  if (!m || x < m->x0 / 256u || x >= m->x1 / 256u || y < m->y0 / 256u || y >= m->y1 / 256u) return false;
  if (m->kind == MMX_METROID_ROOM_SHAFT || m->kind == MMX_METROID_ROOM_BRIDGE) return true;
  const uint32_t *shape = stage_layout(m->stage);
  return shape && x < 32 && y < 32 && (shape[y] >> x & 1);
}
bool MmxMetroidScreenExists(unsigned stage, unsigned x, unsigned y) {
  for (unsigned i = 0; i < MmxMetroidRoomCount(); ++i)
    if (MmxMetroidRoomAt(i)->stage == stage && MmxMetroidRoomAt(i)->kind != MMX_METROID_ROOM_BRIDGE &&
        MmxMetroidRoomScreen(i, x, y)) return true;
  return false;
}
/* View in world pixels / 16; scale: map pixels per 16 world-16 units. */
typedef struct MapView { int x0, y0, w, h, scale, cx16, cy16; } MapView;
static int floordiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int map_px(const MapView *v, int world16) { return v->x0 + v->w / 2 + floordiv((world16 - v->cx16) * v->scale, 256); }
static int map_py(const MapView *v, int world16) { return v->y0 + v->h / 2 + floordiv((world16 - v->cy16) * v->scale, 256); }
/* The same for world pixels. */
static int map_wx(const MapView *v, int wx) { return v->x0 + v->w / 2 + floordiv((wx - v->cx16 * 16) * v->scale, 4096); }
static int map_wy(const MapView *v, int wy) { return v->y0 + v->h / 2 + floordiv((wy - v->cy16 * 16) * v->scale, 4096); }
static const uint32_t PATH_COLOR = 0xFFE8F0FFu; /* drops' and climbs' dashed lines */
/* A screen of a room is seen once X has been on it. A bridge, a door's
 * corridor drawn between a room and a tower, counts as seen with the tower
 * screen beside it. */
static bool screen_seen(const MmxMetroidState *s, const MmxMetroidRoom *m, int x, int y) {
  if (x < 0 || y < 0 || x >= 32 || y >= 32) return false;
  if (m->kind == MMX_METROID_ROOM_BRIDGE)
    return MmxMetroidVisited(s, m->stage, (unsigned)x + 1, (unsigned)y) || (x > 0 && MmxMetroidVisited(s, m->stage, (unsigned)x - 1, (unsigned)y));
  return MmxMetroidVisited(s, m->stage, (unsigned)x, (unsigned)y);
}
static bool room_entered(const MmxMetroidState *s, unsigned room) {
  if (MmxMetroidRevealMap()) return true;
  const MmxMetroidRoom *m = MmxMetroidRoomAt(room);
  for (unsigned y = m->y0 / 256u; y < m->y1 / 256u && y < 32; ++y)
    for (unsigned x = m->x0 / 256u; x < m->x1 / 256u && x < 32; ++x)
      if (MmxMetroidRoomScreen(room, x, y) && screen_seen(s, m, (int)x, (int)y)) return true;
  return false;
}
static bool room_cell_seen(const MmxMetroidState *s, unsigned room, int x, int y) {
  return x >= 0 && y >= 0 && MmxMetroidRoomScreen(room, (unsigned)x, (unsigned)y) && screen_seen(s, MmxMetroidRoomAt(room), x, y);
}
static void world_of(unsigned stage, unsigned x, unsigned y, unsigned fallback, int *wx, int *wy) {
  unsigned room = MmxMetroidRoomIndex(stage, x, y);
  const MmxMetroidRoom *m = MmxMetroidRoomAt(room == MMX_METROID_NONE ? fallback : room);
  if (m && m->stage != stage) m = NULL;
  *wx = (m ? m->ox : 0) + (int)x; *wy = (m ? m->oy : 0) + (int)y;
}
/* ---------------------------------------------------------------- paths -- */

/* The lowest screen row a room has in screen column x, or -1. */
static int bottom_row(unsigned room, unsigned x) {
  const MmxMetroidRoom *m = MmxMetroidRoomAt(room);
  for (int y = (int)(m->y1 / 256u) - 1; y >= (int)(m->y0 / 256u); --y)
    if (MmxMetroidRoomScreen(room, x, (unsigned)y)) return y;
  return -1;
}
/* A drop or a climb as the map draws it, in world pixels: a vertical line at
 * the spot X takes it, from where he leaves one room to the height of the
 * floor he lands on in the other. A drop runs down from the foot of its pit
 * (the bottom of the room's screens under the pit's middle), a climb up from
 * its top. used: X has been through it. */
typedef struct MapPath { int x, y0, y1; bool used; } MapPath;
static bool drop_path(const MmxMetroidState *s, unsigned i, MapPath *p) {
  const MmxMetroidDrop *d = MmxMetroidDropAt(i);
  const MmxMetroidRoom *a = d ? MmxMetroidRoomAt(d->room) : NULL, *b = d ? MmxMetroidRoomAt(d->to) : NULL;
  if (!a || !b) return false;
  int x = (d->x0 + d->x1) / 2, row = bottom_row(d->room, (unsigned)x >> 8);
  p->x = a->ox + x; p->y0 = a->oy + (row < 0 ? (int)a->y1 : (row + 1) * 256); p->y1 = b->oy + d->floor;
  p->used = (s->drops_used >> i) & 1;
  return true;
}
static bool climb_path(const MmxMetroidState *s, unsigned i, MapPath *p) {
  const MmxMetroidClimb *c = MmxMetroidClimbAt(i);
  const MmxMetroidRoom *a = c ? MmxMetroidRoomAt(c->room) : NULL, *b = c ? MmxMetroidRoomAt(c->to) : NULL;
  if (!a || !b) return false;
  p->x = a->ox + (c->x0 + c->x1) / 2; p->y0 = a->oy + c->top; p->y1 = b->oy + c->floor;
  p->used = (s->climbs_used >> i) & 1;
  return true;
}
bool MmxMetroidMapShowsDrop(const MmxMetroidState *s, unsigned index) {
  MapPath p;
  return drop_path(s, index, &p) && (p.used || MmxMetroidRevealMap());
}
bool MmxMetroidMapShowsClimb(const MmxMetroidState *s, unsigned index) {
  MapPath p;
  return climb_path(s, index, &p) && (p.used || MmxMetroidRevealMap());
}

typedef struct Label { int x, y, w; } Label;
static bool label_free(const Label *placed, unsigned n, int x, int y, int w) {
  for (unsigned k = 0; k < n; ++k)
    if (x < placed[k].x + placed[k].w + 4 && placed[k].x < x + w + 4 && y < placed[k].y + 10 && placed[k].y < y + 10)
      return false;
  return true;
}
/* With the radar, each boss left: a ringed red mark with a face, pinging;
 * Sigma's in purple. The ring tells it from an item's square. */
static bool radar_on(const MmxMetroidState *s) { return MmxMetroidUpgradeOwned(s, MMX_METROID_UPGRADE_RADAR); }
/* With the Item Radar, every item left shows, in rooms not yet entered too. */
static bool items_on(const MmxMetroidState *s) { return MmxMetroidUpgradeOwned(s, MMX_METROID_UPGRADE_ITEM_RADAR); }
bool MmxMetroidMapShowsPickup(const MmxMetroidState *s, unsigned stage, unsigned x, unsigned y) {
  return MmxMetroidRevealMap() || items_on(s) || MmxMetroidVisited(s, stage, x >> 8, y >> 8);
}
/* Grows the world view's frame (world pixels / 16) to take in a mark. */
static void frame_mark(int *minx, int *miny, int *maxx, int *maxy, int x, int y) {
  if (x - 16 < *minx) *minx = x - 16;
  if (y - 16 < *miny) *miny = y - 16;
  if (x + 16 > *maxx) *maxx = x + 16;
  if (y + 16 > *maxy) *maxy = y + 16;
}
static void boss_marker(Canvas *c, int x, int y, bool big, uint32_t col, unsigned t) {
  int r = big ? 3 : 2;
  unsigned ping = t % 40;
  ring(c, x, y, r + 2, 0xFF000000u, 160);
  ring(c, x, y, r + 3, col, 200);
  if (ping < 24) ring(c, x, y, r + 4 + (int)ping / (big ? 3 : 5), col, 230 - ping * 9);
  disc(c, x, y, r + 1, 0xFF000000u);
  disc(c, x, y, r, col);
  uint32_t face = mix(col, 0xFF000000u, 200);
  if (big) { pset(c, x - 1, y - 1, face); pset(c, x + 1, y - 1, face); rect(c, x - 1, y + 1, 3, 1, face); }
  else pset(c, x, y, 0xFFFFFFFFu);
}
/* The map, its header and its footer. map_h: the height of the map's area,
 * which starts at y 20, under the header. */
static void map_screen(Canvas *c, const MmxMetroidState *s, const uint8_t *ram, int map_h) {
  rect(c, 0, 0, c->w, c->h, 0xFF060A18u);
  enum { MAX_ROOMS = 64, MAX_BOSSES = 16 };
  bool entered[MAX_ROOMS];
  unsigned count = MmxMetroidRoomCount() < MAX_ROOMS ? MmxMetroidRoomCount() : MAX_ROOMS;
  int minx = 1 << 20, miny = 1 << 20, maxx = -(1 << 20), maxy = -(1 << 20);
  /* The world view frames the rooms entered so far; it grows as X
   * explores. With the radar it frames the bosses left too, and with the
   * Item Radar the items left. */
  for (unsigned i = 0; i < count; ++i) {
    const MmxMetroidRoom *m = MmxMetroidRoomAt(i);
    entered[i] = room_entered(s, i);
    if (!entered[i]) continue;
    for (unsigned y = m->y0 / 256u; y < m->y1 / 256u && y < 32; ++y)
      for (unsigned x = m->x0 / 256u; x < m->x1 / 256u && x < 32; ++x) {
        if (!MmxMetroidRoomScreen(i, x, y)) continue;
        int wx = (m->ox + (int)x * 256) / 16, wy = (m->oy + (int)y * 256) / 16;
        if (wx < minx) minx = wx;
        if (wy < miny) miny = wy;
        if (wx + 16 > maxx) maxx = wx + 16;
        if (wy + 16 > maxy) maxy = wy + 16;
      }
  }
  /* Bosses the radar marks, in world pixels / 16. */
  struct { int x, y; const MmxMetroidBoss *b; } marks[MAX_BOSSES];
  unsigned nmarks = 0;
  for (unsigned i = 0; radar_on(s) && i < MmxMetroidBossCount() && nmarks < MAX_BOSSES; ++i) {
    const MmxMetroidBoss *b = MmxMetroidBossAt(i);
    if (!MmxMetroidBossMarked(ram, b)) continue;
    int wx, wy;
    world_of(b->stage, b->x, b->y, MMX_METROID_NONE, &wx, &wy);
    marks[nmarks].x = wx / 16; marks[nmarks].y = wy / 16; marks[nmarks].b = b;
    frame_mark(&minx, &miny, &maxx, &maxy, marks[nmarks].x, marks[nmarks].y);
    ++nmarks;
  }
  for (unsigned i = 0; items_on(s) && i < MmxMetroidItemCount(); ++i) {
    const MmxMetroidItem *t = MmxMetroidItemAt(i);
    if (MmxMetroidItemOwned(ram, t)) continue;
    int wx, wy;
    world_of(t->stage, t->x, t->y, MMX_METROID_NONE, &wx, &wy);
    frame_mark(&minx, &miny, &maxx, &maxy, wx / 16, wy / 16);
  }
  for (unsigned i = 0; items_on(s) && i < MmxMetroidUpgradeCount(); ++i) {
    const MmxMetroidUpgrade *u = MmxMetroidUpgradeAt(i);
    if (MmxMetroidUpgradeOwned(s, i)) continue;
    int wx, wy;
    world_of(u->stage, u->x, u->floor - 16u, u->room, &wx, &wy);
    frame_mark(&minx, &miny, &maxx, &maxy, wx / 16, wy / 16);
  }
  if (minx > maxx) { minx = 96; maxx = 112; miny = 176; maxy = 512; }
  MapView v = {4, 20, c->w - 8, map_h, 0, s->map_x, s->map_y};
  if (s->map_zoom) v.scale = 12 * 16;
  else {
    /* Everything explored, at whatever fractional scale fits the canvas,
     * never closer than the zoomed view. */
    int fx = v.w * 256 / (maxx - minx + 32), fy = v.h * 256 / (maxy - miny + 32);
    v.scale = fx < fy ? fx : fy;
    if (v.scale > 8 * 16) v.scale = 8 * 16;
    v.cx16 = (minx + maxx) / 2; v.cy16 = (miny + maxy) / 2;
  }
  bool big = v.scale >= 6 * 16;
  unsigned stage = ram[0x1f7a];
  unsigned pcx = word(ram, 0xbad) >> 8, pcy = word(ram, 0xbb0) >> 8;
  int pwx, pwy;
  world_of(stage, word(ram, 0xbad), word(ram, 0xbb0), s->room, &pwx, &pwy);
  /* Rooms: entered ones show their silhouette, explored screens are lit
   * and outlined. Rooms not yet entered stay hidden. */
  for (unsigned i = 0; i < count; ++i) {
    if (!entered[i]) continue;
    const MmxMetroidRoom *m = MmxMetroidRoomAt(i);
    for (int y = m->y0 / 256; y < m->y1 / 256 && y < 32; ++y)
      for (int x = m->x0 / 256; x < m->x1 / 256 && x < 32; ++x) {
        if (!MmxMetroidRoomScreen(i, (unsigned)x, (unsigned)y)) continue;
        bool seen = room_cell_seen(s, i, x, y);
        uint32_t color = m->color;
        int wx = (m->ox + x * 256) / 16, wy = (m->oy + y * 256) / 16;
        int x0 = map_px(&v, wx), y0 = map_py(&v, wy), x1 = map_px(&v, wx + 16), y1 = map_py(&v, wy + 16);
        if (x1 <= v.x0 || x0 >= v.x0 + v.w || y1 <= v.y0 || y0 >= v.y0 + v.h) continue;
        int w = x1 - x0 - (big ? 1 : 0), h = y1 - y0 - (big ? 1 : 0);
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        if (!seen) { rect(c, x0, y0, w, h, shade(color, 34)); continue; }
        bool current = i == s->room && m->stage == stage && (unsigned)x == pcx && (unsigned)y == pcy;
        rect(c, x0, y0, w, h, shade(color, current && (tick & 16) ? 230 : 130));
        if (!big) continue;
        /* Outlines follow the room: a room's edge is drawn even where it
         * meets another room's screen. */
        if (!room_cell_seen(s, i, x, y - 1)) rect(c, x0, y0, w, 1, color);
        if (!room_cell_seen(s, i, x, y + 1)) rect(c, x0, y0 + h - 1, w, 1, color);
        if (!room_cell_seen(s, i, x - 1, y)) rect(c, x0, y0, 1, h, color);
        if (!room_cell_seen(s, i, x + 1, y)) rect(c, x0 + w - 1, y0, 1, h, color);
      }
  }
  /* Doors where a seam joins two rooms: a bar on the seam line from the
   * floor up the doorway's height, always taller than wide; sealed ones
   * show their barrier's color. */
  int dw = big ? 2 : 1;
  for (unsigned i = 0; i < MmxMetroidSeamCount(); ++i) {
    const MmxMetroidSeam *k = MmxMetroidSeamAt(i);
    if (!side_known(s, &k->side[0]) && !side_known(s, &k->side[1])) continue;
    const MmxMetroidRoom *m = MmxMetroidRoomAt(k->side[0].room);
    if (!m) continue;
    int fy = m->oy + (int)k->side[0].floor;
    uint32_t col = MmxMetroidSeamOpen(s, ram, i) ? 0xFFFFFFFFu : lock_color(k->lock);
    int bottom = map_py(&v, fy / 16), dh = bottom - map_py(&v, (fy - k->height) / 16);
    if (dh <= dw) dh = dw + 1;
    int mx = map_px(&v, (m->ox + (int)k->side[0].x) / 16) - dw / 2, my = bottom - dh;
    if (big) rect(c, mx - 1, my - 1, dw + 2, dh + 2, 0xFF000000u);
    rect(c, mx, my, dw, dh, col);
  }
  /* Drops and climbs X has been through: a dashed line from where X leaves
   * a room to the height of the floor he lands on, shadowed like the text,
   * and in the zoomed view a head at the landing end. The dashes keep to the
   * canvas's rows, so a pit and the ladder under it, both used, make one line
   * with a head at each end. */
  clip_x0 = v.x0; clip_y0 = v.y0; clip_x1 = v.x0 + v.w; clip_y1 = v.y0 + v.h;
  for (unsigned i = 0; i < MmxMetroidDropCount() + MmxMetroidClimbCount(); ++i) {
    MapPath p;
    bool drop = i < MmxMetroidDropCount();
    if (!(drop ? drop_path(s, i, &p) : climb_path(s, i - MmxMetroidDropCount(), &p)) || !(p.used || MmxMetroidRevealMap()))
      continue;
    int x = map_wx(&v, p.x), y0 = map_wy(&v, p.y0), y1 = map_wy(&v, p.y1);
    int back = y1 > y0 ? -1 : 1; /* from the head toward the start */
    for (int pass = 0; pass < 2; ++pass) {
      int o = pass ? 0 : 1;
      uint32_t col = pass ? PATH_COLOR : 0xFF000000u;
      for (int y = y0 < y1 ? y0 : y1; y <= (y0 < y1 ? y1 : y0); ++y)
        if (y % 5 < 3) pset(c, x + o, y + o, col);
      if (!big) continue;
      for (int k = 0; k <= 2; ++k) { pset(c, x - k + o, y1 + back * k + o, col); pset(c, x + k + o, y1 + back * k + o, col); }
    }
  }
  clip_x0 = clip_y0 = 0; clip_x1 = clip_y1 = 1 << 20;
  /* Waypoints: found ones lit, others once their screen has been seen; the
   * warp menu's choice blinks. */
  for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) {
    const MmxMetroidWaypoint *w = MmxMetroidWaypointAt(i);
    const MmxMetroidRoom *m = MmxMetroidRoomAt(w->room);
    bool found = MmxMetroidWaypointFound(s, i);
    if (!m || (!found && !MmxMetroidRevealMap() && !MmxMetroidVisited(s, w->stage, w->x >> 8, (unsigned)(w->floor - 8) >> 8)))
      continue;
    int x = map_px(&v, (m->ox + (int)w->x) / 16), y = map_py(&v, (m->oy + (int)w->floor - 12) / 16);
    int r = big ? 3 : 2;
    bool chosen = s->warp_menu == i + 1;
    uint32_t col = found ? (chosen && (tick & 8) ? 0xFFFFFFFFu : WAYPOINT_GLOW) : 0xFF3C6070u;
    for (int k = -r - 1; k <= r + 1; ++k) rect(c, x - (r + 1 - abs(k)), y + k, 2 * (r + 1 - abs(k)) + 1, 1, 0xFF000000u);
    for (int k = -r; k <= r; ++k) rect(c, x - (r - abs(k)), y + k, 2 * (r - abs(k)) + 1, 1, col);
    if (chosen) {
      int q = r + 3 + (int)(tick / 4 % 3);
      line(c, x - q, y, x, y - q, 0xFFFFFFFFu, false); line(c, x, y - q, x + q, y, 0xFFFFFFFFu, false);
      line(c, x + q, y, x, y + q, 0xFFFFFFFFu, false); line(c, x, y + q, x - q, y, 0xFFFFFFFFu, false);
    }
  }
  for (unsigned i = 0; i < MmxMetroidItemCount(); ++i) {
    const MmxMetroidItem *t = MmxMetroidItemAt(i);
    if (MmxMetroidItemOwned(ram, t)) continue;
    if (!MmxMetroidMapShowsPickup(s, t->stage, t->x, t->y)) continue;
    if (!(tick & 8)) continue;
    int wx, wy;
    world_of(t->stage, t->x, t->y, MMX_METROID_NONE, &wx, &wy);
    int x = map_px(&v, wx / 16), y = map_py(&v, wy / 16);
    int r = big ? 2 : 1;
    rect(c, x - r, y - r, 2 * r + (big ? 1 : 0), 2 * r + (big ? 1 : 0), item_color(t->kind));
  }
  /* The mod's pickups not yet taken, like the items: blinking, in their own
   * color. */
  for (unsigned i = 0; i < MmxMetroidUpgradeCount(); ++i) {
    const MmxMetroidUpgrade *u = MmxMetroidUpgradeAt(i);
    if (MmxMetroidUpgradeOwned(s, i) || !(tick & 8)) continue;
    if (!MmxMetroidMapShowsPickup(s, u->stage, u->x, u->floor - 16u)) continue;
    int wx, wy;
    world_of(u->stage, u->x, u->floor - 16u, u->room, &wx, &wy);
    int x = map_px(&v, wx / 16), y = map_py(&v, wy / 16), r = big ? 2 : 1;
    rect(c, x - r, y - r, 2 * r + (big ? 1 : 0), 2 * r + (big ? 1 : 0), upgrade_color(i));
    if (big) pset(c, x, y, 0xFFFFFFFFu);
  }
  /* The radar's marks, over unexplored rooms as much as explored ones. */
  for (unsigned i = 0; i < nmarks; ++i)
    boss_marker(c, map_px(&v, marks[i].x), map_py(&v, marks[i].y), big,
                marks[i].b->weapon == MMX_METROID_LOCK_ALL ? SIGMA_PURPLE : RADAR_RED, tick + i * 9);
  /* Names in the zoomed view: first the radar's bosses, beside their marks,
   * then the rooms, above each room's first explored screen in view, where
   * they do not run into one already written. */
  if (s->map_zoom) {
    Label placed[MAX_ROOMS + MAX_BOSSES];
    unsigned nplaced = 0;
    for (unsigned i = 0; i < nmarks; ++i) {
      const char *name = marks[i].b->name;
      int len = (int)strlen(name) * 8, mx = map_px(&v, marks[i].x), my = map_py(&v, marks[i].y);
      if (mx < v.x0 || mx >= v.x0 + v.w || my < v.y0 || my >= v.y0 + v.h) continue;
      const int tries[4][2] = {{mx + 10, my - 4}, {mx - 10 - len, my - 4}, {mx - len / 2, my - 18}, {mx - len / 2, my + 10}};
      for (unsigned k = 0; k < 4; ++k) {
        int x = tries[k][0], y = tries[k][1];
        if (x < v.x0 + 2 || x + len > v.x0 + v.w || y < v.y0 || y >= v.y0 + v.h - 8 || !label_free(placed, nplaced, x, y, len))
          continue;
        placed[nplaced++] = (Label){x, y, len};
        blend(c, x - 1, y - 1, len + 2, 10, 0xFF000000u, 160);
        text(c, x, y, name, marks[i].b->weapon == MMX_METROID_LOCK_ALL ? SIGMA_PURPLE : RADAR_RED);
        break;
      }
    }
    for (unsigned pass = 0; pass < 2; ++pass)
      for (unsigned i = 0; i < count; ++i) {
        const MmxMetroidRoom *m = MmxMetroidRoomAt(i);
        if ((pass == 0) != (i == s->room) || m->kind == MMX_METROID_ROOM_BRIDGE || m->stage > 9) continue;
        int left = 99, top = 99;
        for (int y = m->y0 / 256; y < m->y1 / 256 && y < 32; ++y)
          for (int x = m->x0 / 256; x < m->x1 / 256 && x < 32; ++x) {
            if (!MmxMetroidRoomScreen(i, (unsigned)x, (unsigned)y) || (!MmxMetroidRevealMap() && !room_cell_seen(s, i, x, y)))
              continue;
            int px = map_px(&v, (m->ox + x * 256) / 16), py = map_py(&v, (m->oy + y * 256) / 16);
            if (px < v.x0 || px >= v.x0 + v.w - 8 || py < v.y0 + 10 || py >= v.y0 + v.h - 8) continue;
            if (y < top || (y == top && x < left)) { top = y; left = x; }
          }
        if (top == 99) continue;
        const char *name = m->name;
        int len = (int)strlen(name) * 8;
        int x = map_px(&v, (m->ox + left * 256) / 16) + 1, y = map_py(&v, (m->oy + top * 256) / 16) - 10;
        if (m->kind == MMX_METROID_ROOM_SHAFT) x -= len / 2 - 6;
        if (x < v.x0 + 2) x = v.x0 + 2;
        if (x > v.x0 + v.w - len) x = v.x0 + v.w - len;
        if (y < v.y0 || y >= v.y0 + v.h - 8) continue;
        if (!label_free(placed, nplaced, x, y, len) || nplaced >= MAX_ROOMS + MAX_BOSSES) continue;
        placed[nplaced++] = (Label){x, y, len};
        blend(c, x - 1, y - 1, len + 2, 10, 0xFF000000u, 140);
        text(c, x, y, name, m->color);
      }
  }
  /* the player */
  if (s->room != MMX_METROID_NONE || MmxMetroidRoomIndex(stage, word(ram, 0xbad), word(ram, 0xbb0)) != MMX_METROID_NONE) {
    int x = map_px(&v, pwx / 16), y = map_py(&v, pwy / 16), r = big ? 2 : 1;
    snes_ovl_fill_disc(c->px, c->w, c->h, x, y, r + 1, 0xFF000000u);
    snes_ovl_fill_disc(c->px, c->w, c->h, x, y, r, (tick & 16) ? 0xFFFFFFFFu : 0xFFFF3030u);
  }
  /* header and footer */
  rect(c, 0, 0, c->w, 16, 0xFF101C38u); rect(c, 0, 16, c->w, 1, 0xFF3050A0u);
  rect(c, 0, 207, c->w, 17, 0xFF101C38u); rect(c, 0, 207, c->w, 1, 0xFF3050A0u);
  /* Header: where X is and the play time. Footer: progress and the zoom
   * key; on a wider canvas, the way out too. */
  int left = c->extra + 6, right = c->extra + 250;
  uint32_t hcol = 0xFFFFFFFFu;
  const char *hname = MmxMetroidRegionName(stage, pcx, pcy, &hcol);
  if (!*hname) hname = "MAP";
  text(c, left, 4, hname, hcol);
  char info[64];
  unsigned secs = s->frames / 60;
  snprintf(info, sizeof(info), "%u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60);
  text(c, right - (int)strlen(info) * 8, 4, info, 0xFFA0B0D0u);
  unsigned owned = 0;
  for (unsigned i = 0; i < MmxMetroidItemCount(); ++i) owned += MmxMetroidItemOwned(ram, MmxMetroidItemAt(i));
  snprintf(info, sizeof(info), "BOSS %u/8 ITEM %u/%u", MmxMetroidBossesDefeated(ram), owned, MmxMetroidItemCount());
  text(c, left, 212, info, 0xFFE0E8FFu);
  const char *keys = s->map_zoom ? "L/R:ALL" : "L/R:ZOOM";
  text(c, right - (int)strlen(keys) * 8, 212, keys, 0xFFA0B0D0u);
  if (c->w - c->extra - 256 >= 96) text(c, c->extra + 262, 212, "SELECT:EXIT", 0xFFA0B0D0u);
}

/* ------------------------------------------------------------ warp menu -- */

/* The whole explored map, as the map's own world view shows it, with the
 * chosen waypoint marked; the waypoints found are listed below it in two
 * columns. */
static void warp_menu(Canvas *c, const MmxMetroidState *s, const uint8_t *ram) {
  unsigned pick = s->warp_menu - 1u, here = MmxMetroidWaypointUnder(ram);
  unsigned found = 0, rows = MmxMetroidWarpRows(s);
  if (!MmxMetroidWaypointAt(pick) || !rows) return;
  for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) found += MmxMetroidWaypointFound(s, i);
  int top = 206 - (int)rows * 10 - 6; /* the list, down to the footer */
  MmxMetroidState view = *s;
  view.map_zoom = 0;
  map_screen(c, &view, ram, top - 22);
  rect(c, 0, 0, c->w, 16, 0xFF101C38u); rect(c, 0, 16, c->w, 1, 0xFF3050A0u);
  int left = c->extra + 6, right = c->extra + 250;
  text(c, left, 4, "WARP", WAYPOINT_GLOW);
  char info[32];
  snprintf(info, sizeof(info), "WAYPOINTS %u/%u", found, MmxMetroidWaypointCount());
  text(c, right - (int)strlen(info) * 8, 4, info, 0xFFA0B0D0u);
  /* Two columns centered on the canvas, each wide enough for a 15-letter
   * name after the dot that marks where X stands. */
  rect(c, 0, top, c->w, 207 - top, 0xFF101C38u); rect(c, 0, top, c->w, 1, 0xFF3050A0u);
  int colw = c->w / 2 < 160 ? c->w / 2 : 160, x0 = c->w / 2 - colw;
  unsigned k = 0;
  for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) {
    if (!MmxMetroidWaypointFound(s, i)) continue;
    const MmxMetroidRoom *r = MmxMetroidRoomAt(MmxMetroidWaypointAt(i)->room);
    int x = x0 + (int)(k / rows) * colw, y = top + 5 + (int)(k % rows) * 10;
    ++k;
    if (i == pick) blend(c, x, y - 1, colw - 1, 10, 0xFF2060A0u, 210);
    if (i == here) rect(c, x + 1, y + 2, 4, 4, 0xFF60FF80u);
    text(c, x + 6, y, r ? r->name : "", i == pick ? 0xFFFFFFFFu : (r ? r->color : 0xFFFFFFFFu));
  }
  rect(c, 0, 207, c->w, 17, 0xFF101C38u); rect(c, 0, 207, c->w, 1, 0xFF3050A0u);
  text(c, left, 212, "D-PAD:CHOOSE", 0xFFA0B0D0u);
  const char *keys = pick == here ? "A:STAY B:BACK" : "A:WARP B:BACK";
  text(c, right - (int)strlen(keys) * 8, 212, keys, 0xFFE0E8FFu);
}

/* --------------------------------------------------------------- prompt -- */

static void prompt(Canvas *c, const MmxMetroidState *s) {
  rect(c, 0, 0, c->w, c->h, 0xFF000000u);
  int cx = c->w / 2;
  snes_ovl_draw_text(c->px, c->w, c->h, cx - 96, 48, "METROIDVANIA", 0xFF2060A0u, 2);
  snes_ovl_draw_text(c->px, c->w, c->h, cx - 97, 47, "METROIDVANIA", 0xFF70D8FFu, 2);
  uint32_t frames = 0; unsigned bosses = 0, count = 0;
  MmxMetroidSaveAvailable(&frames, &bosses, &count);
  text(c, cx - 40, 108, "CONTINUE", s->choice == 0 ? 0xFFFFFFFFu : 0xFF707888u);
  char info[64]; unsigned secs = frames / 60;
  snprintf(info, sizeof(info), "BOSS %u/8 ITEM %u/%u %u:%02u:%02u", bosses, count, MmxMetroidItemCount(),
      secs / 3600, secs / 60 % 60, secs % 60);
  text_center(c, cx, 122, info, 0xFF8CA0C0u);
  text(c, cx - 40, 146, "NEW GAME", s->choice == 1 ? 0xFFFFFFFFu : 0xFF707888u);
  text(c, cx - 56, s->choice ? 146 : 108, ">", 0xFF60FF80u);
  if (s->choice) text_center(c, cx, 192, "THE OLD SAVE IS KEPT AS A BACKUP", 0xFF606878u);
}

void MmxMetroidDraw(uint32_t *out, int width, int extra, const uint8_t *ram, bool stage) {
  if (!out || !ram || !MmxMetroidActive()) return;
  MmxMetroidState s = MmxMetroidGetState();
  Canvas c = {out, width, 224, extra};
  ++tick;
  if (s.phase == MMX_METROID_CHOOSING) { prompt(&c, &s); return; }
  if (s.phase != MMX_METROID_PLAYING) return;
  if (s.map_open) { map_screen(&c, &s, ram, 184); return; }
  if (s.warp_menu) { warp_menu(&c, &s, ram); return; }
  if (ram[0xd1] != 2 || ram[0xd2] != 4 || ram[0x1f7f]) return;
  /* Over the pause menu ($1F24), which the renderer does not count as the
   * stage view: how to reach the map. Nothing over the ending's scripted
   * ride ($1F7F). */
  if (ram[0x1f24]) { if (ram[0xd3] == 4) pause_hint(&c); return; }
  if (stage && ram[0xd3] >= 2 && ram[0xd3] <= 6) world_overlay(&c, &s, ram);
}
