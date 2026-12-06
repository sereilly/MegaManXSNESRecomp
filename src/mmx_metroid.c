#include "mmx_metroid.h"
#include "mmx_boss_rush.h"
#include "mmx_netplay.h"
#include "host_paths.h"
#include "cpu_state.h"
#include "snes/interp_bridge.h"
#include "diagnostics/replay_session.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t g_ram[0x20000];

enum {
  PAD_B = 1, PAD_Y = 2, PAD_SELECT = 4, PAD_START = 8, PAD_UP = 16, PAD_DOWN = 32,
  PAD_LEFT = 64, PAD_RIGHT = 128, PAD_A = 256, PAD_X = 512, PAD_L = 1024, PAD_R = 2048,
};

/* ---------------------------------------------------------------- world -- */

/* Stage numbers: 0 Highway, 1 Octopus, 2 Chameleon, 3 Armadillo, 4 Mammoth,
 * 5 Eagle, 6 Mandrill, 7 Kuwanger, 8 Penguin, 9..12 Sigma. Weapons share the
 * boss's stage number: 1 Homing Torpedo .. 8 Shotgun Ice.
 *
 * The world is a map of rooms. A native room is a rectangle of its stage's
 * own level, cut where the floor runs flat across a screen boundary, and has
 * a door on each side that X can walk out of. Rooms of every stage are laid
 * out on one map, and each door is joined by a seam to the door that meets
 * it there: another room's, or a tower's. Towers are new levels built into
 * stage 7's unused layout from Kuwanger's outer face. The Central Tower
 * continues the face itself downward, so it and Kuwanger's own tower (the
 * Sky Tower) are one structure; the other towers stand alone, each in its
 * own layout column. Crossing a seam is a masked reload of the next room's
 * stage at the checkpoint whose graphics and camera suit the door. */
typedef struct Tower { uint8_t room, col, top, bottom, phase, cap; } Tower;
typedef struct TowerExit { uint8_t tower, row, mrow, west; } TowerExit; /* mrow: the girder's metatile row */
typedef struct FaceExit { uint8_t row, mrow, ladder; } FaceExit; /* ladder: its metatile column, 0 for none */
typedef struct Passage { uint8_t stage; uint16_t x0, y0, x1, y1, cam_l, cam_r; } Passage;
/* A tower's backgrounds: bands of `rows` screens from its top, each a letter:
 * S the sky, E the green pipework, F the teal machinery; the last band runs on. */
typedef struct TowerLook { uint8_t rows; char bands[8]; } TowerLook;
/* A rectangle of metatiles written into a stage's level on every load
 * (stage pixels, metatile aligned; w and h in metatiles): `mt`
 * on even metatile rows, `alt` on odd ones (0: `mt`), and `top`, when not 0,
 * on the first row: a ladder's top. */
typedef struct LevelEdit { uint8_t stage; uint16_t x, y; uint8_t w, h; uint16_t mt, alt, top; } LevelEdit;
#include "mmx_metroid_world.inc"
_Static_assert(SEAM_COUNT <= 64, "unlocked is a 64-bit mask");
enum { WARP_DROP = 0x40, WARP_CLIMB = 0x80 };
_Static_assert(WAYPOINT_COUNT < WARP_DROP && DROP_COUNT <= 0x40 && CLIMB_COUNT <= 0x40,
               "warp_to holds 1 + a waypoint, $40 + a drop or $80 + a climb");
_Static_assert(WAYPOINT_COUNT <= 16, "waypoints is a 16-bit mask");
_Static_assert(UPGRADE_COUNT <= 8, "upgrades is an 8-bit mask");
_Static_assert(DROP_COUNT <= 32 && CLIMB_COUNT <= 32, "drops_used and climbs_used are 32-bit masks");
_Static_assert(offsetof(MmxMetroidState, drops_used) == 1752, "a version 3 state is the layout before drops_used");
_Static_assert(ROOM_COUNT < MMX_METROID_NONE && SIDE_COUNT < MMX_METROID_NONE, "room and side indices are bytes");

/* Native collectibles ($85:82C2 objects, $86:D33E capsules). */
static const MmxMetroidItem items[] = {
  {1, 1, 0x80, 6344, 1204},
  {2, 1, 0x08, 1647, 890}, {2, 3, 0x04, 1752, 496},
  {3, 1, 0x02, 1226, 2359}, {3, 2, 0x20, 2580, 880}, {3, 4, 0x80, 4844, 2371},
  {4, 1, 0x10, 4024, 983}, {4, 2, 0x80, 2874, 630}, {4, 3, 0x02, 2363, 659},
  {5, 1, 0x04, 32, 1392}, {5, 2, 0x10, 1872, 648}, {5, 3, 0x01, 4040, 721},
  {6, 1, 0x40, 5590, 828}, {6, 2, 0x40, 1072, 920},
  {7, 1, 0x20, 1618, 874},
  {8, 1, 0x01, 5260, 692}, {8, 3, 0x08, 2528, 624},
};
enum { ITEM_COUNT = sizeof(items) / sizeof(*items) };

/* A new game begins on a girder in the middle of the Central Tower. */
enum { START_STAGE = 7, START_CP = 1, START_X = 1624, START_FLOOR = 20 * 256 + 192 };
void MmxMetroidStartPoint(unsigned *stage, unsigned *x, unsigned *y) {
  if (stage) *stage = START_STAGE;
  if (x) *x = START_X;
  if (y) *y = START_FLOOR - 17;
}

unsigned MmxMetroidSeamCount(void) { return SEAM_COUNT; }
const MmxMetroidSeam *MmxMetroidSeamAt(unsigned i) { return i < SEAM_COUNT ? seams + i : NULL; }
static const MmxMetroidSide *side_at(unsigned index) { return &seams[index / 2].side[index & 1]; }
uint32_t MmxMetroidHiddenScreens(unsigned stage, unsigned row) {
  uint32_t columns = 0;
  for (unsigned i = 0; i < HIDDEN_ROWS; ++i)
    if (hidden_screens[i].stage == stage && hidden_screens[i].row == row) columns |= hidden_screens[i].columns;
  return columns;
}
unsigned MmxMetroidRoomCount(void) { return ROOM_COUNT; }
const MmxMetroidRoom *MmxMetroidRoomAt(unsigned i) { return i < ROOM_COUNT ? rooms + i : NULL; }
unsigned MmxMetroidRoomIndex(unsigned stage, unsigned x, unsigned y) {
  /* Towers come first in the table: the Central Tower lies inside the Sky
   * Tower's rectangle. */
  for (unsigned i = 0; i < ROOM_COUNT; ++i) {
    const MmxMetroidRoom *m = rooms + i;
    if (m->stage == stage && m->kind != MMX_METROID_ROOM_BRIDGE && x >= m->x0 && x < m->x1 && y >= m->y0 && y < m->y1)
      return i;
  }
  return MMX_METROID_NONE;
}
const char *MmxMetroidRegionName(unsigned stage, unsigned x, unsigned y, uint32_t *color) {
  unsigned room = MmxMetroidRoomIndex(stage, x * 256 + 128, y * 256 + 128);
  if (color) *color = room < ROOM_COUNT ? rooms[room].color : 0xFFFFFFFFu;
  return room < ROOM_COUNT ? rooms[room].name : "";
}
unsigned MmxMetroidItemCount(void) { return ITEM_COUNT; }
const MmxMetroidItem *MmxMetroidItemAt(unsigned i) { return i < ITEM_COUNT ? items + i : NULL; }
bool MmxMetroidItemOwned(const uint8_t *r, const MmxMetroidItem *t) {
  if (t->kind == 1) return (r[0x1f9c] & t->mask) != 0;
  if (t->kind == 4) return (r[0x1f7e] & 0x80) != 0;
  return (r[0x1f99] & t->mask) != 0; /* armor parts low nibble, Sub Tank pickups high */
}
const char *MmxMetroidWeaponName(unsigned w) {
  static const char *const names[] = {"X-BUSTER", "HOMING TORPEDO", "CHAMELEON STING", "ROLLING SHIELD",
      "FIRE WAVE", "STORM TORNADO", "ELECTRIC SPARK", "BOOMERANG CUTTER", "SHOTGUN ICE"};
  return w < 9 ? names[w] : "";
}
const char *MmxMetroidBarrierName(unsigned lock) {
  static const char *const names[] = {"", "ARMORED HATCH", "LASER GRID", "BOULDER", "ICE WALL",
      "DEBRIS", "DEAD POWER GATE", "THORN VINES", "FIRE BARRIER", "SIGMA SEAL"};
  return lock < 10 ? names[lock] : "";
}
static bool owns_weapon(const uint8_t *r, unsigned w) { return w >= 1 && w <= 8 && (r[0x1f86 + w * 2] & 0x40); }
unsigned MmxMetroidBossesDefeated(const uint8_t *r) {
  unsigned n = 0;
  for (unsigned w = 1; w <= 8; ++w) n += owns_weapon(r, w);
  return n;
}
unsigned MmxMetroidUpgradeCount(void) { return UPGRADE_COUNT; }
const MmxMetroidUpgrade *MmxMetroidUpgradeAt(unsigned i) { return i < UPGRADE_COUNT ? upgrades + i : NULL; }
bool MmxMetroidUpgradeOwned(const MmxMetroidState *s, unsigned i) { return i < UPGRADE_COUNT && (s->upgrades >> i & 1); }
unsigned MmxMetroidBossCount(void) { return BOSS_COUNT; }
const MmxMetroidBoss *MmxMetroidBossAt(unsigned i) { return i < BOSS_COUNT ? bosses + i : NULL; }
bool MmxMetroidBossMarked(const uint8_t *r, const MmxMetroidBoss *b) {
  if (b->weapon == MMX_METROID_LOCK_ALL) return MmxMetroidBossesDefeated(r) == 8;
  return !owns_weapon(r, b->weapon);
}
bool MmxMetroidSeamOpen(const MmxMetroidState *s, const uint8_t *r, unsigned seam) {
  if (seam >= SEAM_COUNT) return false;
  unsigned lock = seams[seam].lock;
  if (!lock) return true;
  if (lock == MMX_METROID_LOCK_ALL) return MmxMetroidBossesDefeated(r) == 8;
  return (s->unlocked >> seam) & 1;
}

/* --------------------------------------------------------------- towers -- */

/* Towers reuse the outer face's own screens: girders, ladders and the tower
 * wall against the sky, repeating every six screens. An exit runs a girder
 * out to the tower's east edge or opens the wall on its west side; every
 * ladder reaches the girder below; a base closes the bottom and a cap the
 * top. The Central Tower's top girder has a ladder up through the floor
 * under Kuwanger's face, and the face gets girders out to its edge for the
 * Jungle and, at its top beside Kuwanger's door, Sigma's fortress. The
 * fortress girder hangs in the sky above the doorway into the Sky Tower, out
 * of reach of the face's wall kicks, so a ladder climbs to it from the
 * girder below. The screens are built on the host, merged where identical
 * and written into stage 7's unused screen slots on every load of the
 * stage. */
enum {
  FACE_COL = 6, FACE_FLOOR_SCREEN = 0x14,
  MT_RAIL = 0x09a, MT_GIRDER_EVEN = 0x0af, MT_GIRDER_ODD = 0x099, MT_LADDER_TOP = 0x09d,
  MT_LADDER_L = 0x0a3, MT_LADDER = 0x0a4, MT_LADDER_R = 0x0a5, MT_RAIL_END = 0x0aa,
  MT_RAIL_GAP_L = 0x0a0, MT_RAIL_GAP_R = 0x0a1, /* the railing's ends beside a ladder top */
};
static const uint8_t face_pattern[6] = {0x0a, 0x0c, 0x0e, 0x0f, 0x10, 0x12}; /* face rows 4..9 */
/* The face's own screens by row, from its top (row 2) to the floor above the
 * Central Tower: rows 2 and 3 lead up to Kuwanger's door. */
static const uint8_t face_screens[10] = {0, 0, 0x06, 0x08, 0x0a, 0x0c, 0x0e, 0x0f, 0x10, 0x12};
/* Free screen slots: $2A..$42 ($7E:7400..A5FF) below the background screens
 * at $7E:A600, and $54..$63 ($7E:C800..E7FF) between those and the layout. */
enum { SLOTS_LOW = 0x43 - 0x2a, SLOT_COUNT = SLOTS_LOW + 0x64 - 0x54 };
static unsigned slot_id(unsigned i) { return i < SLOTS_LOW ? 0x2a + i : 0x54 + (i - SLOTS_LOW); }

enum { MAX_CELLS = 128 };
typedef struct Build {
  unsigned count, slots;
  uint8_t col[MAX_CELLS], row[MAX_CELLS], slot[MAX_CELLS];
  bool native_bg[MAX_CELLS]; /* keeps the layout's own background screen */
  uint16_t mt[MAX_CELLS][256];
} Build;
static Build build;
static bool build_failed;

static uint16_t *cell_at(unsigned col, unsigned row) {
  for (unsigned i = 0; i < build.count; ++i) if (build.col[i] == col && build.row[i] == row) return build.mt[i];
  return NULL;
}
static uint16_t *new_cell(unsigned col, unsigned row) {
  uint16_t *s = cell_at(col, row);
  if (s) return s;
  if (build.count >= MAX_CELLS) { build_failed = true; return build.mt[MAX_CELLS - 1]; }
  unsigned i = build.count++;
  build.col[i] = (uint8_t)col; build.row[i] = (uint8_t)row; build.native_bg[i] = false;
  memset(build.mt[i], 0, sizeof(build.mt[i]));
  return build.mt[i];
}
static void copy_native(uint16_t *s, const uint8_t *r, unsigned screen) {
  for (unsigned i = 0; i < 256; ++i) s[i] = (uint16_t)(r[0x2000 + screen * 512 + i * 2] | r[0x2001 + screen * 512 + i * 2] << 8);
}
static unsigned get(const uint16_t *s, unsigned row, unsigned col) { return s[row * 16 + col]; }
static void set(uint16_t *s, unsigned row, unsigned col, unsigned mt) { s[row * 16 + col] = (uint16_t)mt; }
static unsigned girder(unsigned col) { return (col & 1) ? MT_GIRDER_ODD : MT_GIRDER_EVEN; }
/* Run the girder on metatile row `mrow` out to the screen's east edge. */
static void extend_girder(uint16_t *s, unsigned mrow) {
  unsigned end = 15;
  while (end > 2 && !get(s, mrow, end)) --end;
  unsigned last = get(s, mrow, end);
  if (last != MT_LADDER_TOP && last != MT_GIRDER_EVEN && last != MT_GIRDER_ODD) set(s, mrow, end, girder(end));
  for (unsigned c = end + 1; c < 16; ++c) set(s, mrow, c, girder(c));
  for (unsigned c = end; c < 16; ++c) {
    unsigned above = get(s, mrow - 1, c);
    if (!above || above == MT_RAIL_END) set(s, mrow - 1, c, MT_RAIL);
  }
}
/* Open the tower wall above the girder on `mrow` and carry the girder west,
 * keeping any ladder that climbs through it. */
static void open_west(uint16_t *s, unsigned mrow) {
  for (unsigned c = 0; c < 4; ++c) {
    if (get(s, mrow, c) != MT_LADDER_TOP) set(s, mrow, c, girder(c));
    if (get(s, mrow - 1, c) != MT_LADDER) set(s, mrow - 1, c, MT_RAIL);
    if (c < 2) { set(s, mrow - 2, c, 0); set(s, mrow - 3, c, 0); }
  }
}
static void ladder(uint16_t *s, unsigned row0, unsigned row1, unsigned col) {
  for (unsigned m = row0; m <= row1; ++m) {
    set(s, m, col - 1, MT_LADDER_L); set(s, m, col, MT_LADDER); set(s, m, col + 1, MT_LADDER_R);
  }
}
/* Whether a stage 7 metatile is open to X: its collision class (low six
 * bits) from the stage's table, $86:8EE0 + stage*3 -> one byte per metatile.
 * Railings and the tower's panels are class 0. Without a ROM, only empty
 * space counts as open. */
static bool mt_open(unsigned mt) {
  if (!mt) return true;
  size_t n = 0;
  const uint8_t *rom = MmxMetroidRom(&n);
  size_t dir = 0x30000 + (0x8ee0 & 0x7fff) + 7 * 3;
  if (!rom || dir + 3 > n) return false;
  uint32_t table = rom[dir] | rom[dir + 1] << 8 | (uint32_t)rom[dir + 2] << 16;
  size_t at = ((table >> 16) & 0x7f) * 0x8000u + (table & 0x7fff) + mt;
  return at < n && (rom[at] & 63) == 0;
}
/* A tower's metatile at global metatile row `gy` (16 per screen row). */
static uint16_t *tower_mt(const Tower *t, unsigned gy, unsigned col) {
  uint16_t *s = cell_at(t->col, gy / 16);
  return s ? &s[(gy % 16) * 16 + col] : NULL;
}
/* The face's ladders hang short of the girder below and are reached by
 * wall kicks; in a tower every ladder runs down to the next girder, so each
 * girder is a climb from the one beneath and exit girders, which span the
 * tower's whole width, never cut the way up. */
static void extend_ladders(const Tower *t) {
  unsigned end = (t->bottom + 1u) * 16;
  for (unsigned gy = t->top * 16u; gy < end; ++gy)
    for (unsigned col = 1; col < 15; ++col) {
      uint16_t *m = tower_mt(t, gy, col);
      if (!m || *m != MT_LADDER_TOP) continue;
      unsigned y = gy + 1;
      while (y < end && *tower_mt(t, y, col) == MT_LADDER) ++y;
      for (; y < end && mt_open(*tower_mt(t, y, col)); ++y) {
        *tower_mt(t, y, col) = MT_LADDER;
        if (mt_open(*tower_mt(t, y, col - 1))) *tower_mt(t, y, col - 1) = MT_LADDER_L;
        if (mt_open(*tower_mt(t, y, col + 1))) *tower_mt(t, y, col + 1) = MT_LADDER_R;
      }
    }
}
/* The base: the face floor's railing, deck and frame across the bottom, the
 * deck on metatile row `deck` (the lowest door's girder), leaving the ladders
 * that come down to it. */
static void frame_row(uint16_t *s, unsigned m, bool first) {
  for (unsigned c = 0; c < 16; ++c) set(s, m, c, c == 0 ? 0x08a : c == 1 ? 0x08b : first ? 0x0e2 : 0x0e3);
}
static void base(uint16_t *s, unsigned deck) {
  for (unsigned c = 0; c < 16; ++c) {
    unsigned at = get(s, deck - 1, c);
    if (c >= 2 && at != MT_LADDER && at != MT_LADDER_L && at != MT_LADDER_R) set(s, deck - 1, c, MT_RAIL);
    set(s, deck, c, c == 0 ? 0x0d2 : c == 1 ? 0x0dd : MT_GIRDER_ODD);
  }
  for (unsigned m = deck + 1; m < 16; ++m) frame_row(s, m, m == deck + 1);
}
static void base_ladders(uint16_t *s, unsigned deck) {
  for (unsigned c = 2; c < 15; ++c) if (get(s, deck - 1, c) == MT_LADDER) set(s, deck, c, MT_LADDER_TOP);
}
/* A cap: solid frame above a tower's top row. */
static void cap(uint16_t *s) {
  for (unsigned m = 12; m < 16; ++m) frame_row(s, m, m == 12);
}
/* A roof over the top door, its girder on metatile row `m`: the cap's frame
 * carried down to 128 px over the girder (the doorway's full height), and
 * nothing between, so no ladder or girder above the door leads on to
 * nothing. */
static void roof(uint16_t *s, unsigned m) {
  for (unsigned r = 0; r + 1 < m; ++r)
    for (unsigned c = 2; c < 16; ++c) set(s, r, c, 0);
  for (unsigned r = 0; r + 8 < m; ++r) frame_row(s, r, false);
}
/* The girder row of a tower's door on screen row `row`: the lowest on that
 * row, or the highest; `none` without one. */
static unsigned door_mrow(unsigned tower, unsigned row, bool lowest, unsigned none) {
  unsigned best = none;
  for (unsigned i = 0; i < TOWER_EXITS; ++i) {
    const TowerExit *e = &tower_exits[i];
    if (e->tower != tower || e->row != row) continue;
    if (best == none || (lowest ? e->mrow > best : e->mrow < best)) best = e->mrow;
  }
  return best;
}

/* A face screen to edit, copied from the native one the first time; it keeps
 * the face's own background. */
static uint16_t *face_cell(const uint8_t *r, unsigned row) {
  uint16_t *s = cell_at(FACE_COL, row);
  if (s) return s;
  unsigned before = build.count;
  s = new_cell(FACE_COL, row);
  copy_native(s, r, face_screens[row]);
  if (build.count > before) build.native_bg[build.count - 1] = true;
  return s;
}
/* A ladder from an exit's girder down to the next girder below, which X
 * reaches on the face's own ladders and wall kicks. */
static void face_ladder(const uint8_t *r, const FaceExit *e) {
  unsigned col = e->ladder;
  uint16_t *s = cell_at(FACE_COL, e->row);
  if (!s || col < 1 || col > 14) return;
  set(s, e->mrow, col, MT_LADDER_TOP);
  set(s, e->mrow - 1, col - 1, MT_RAIL_GAP_L); set(s, e->mrow - 1, col, 0); set(s, e->mrow - 1, col + 1, MT_RAIL_GAP_R);
  for (unsigned gy = e->row * 16u + e->mrow + 1; gy < 10 * 16u; ++gy) {
    uint16_t *c = face_cell(r, gy / 16);
    unsigned m = gy % 16;
    if (!mt_open(get(c, m, col))) break;
    set(c, m, col, MT_LADDER);
    if (mt_open(get(c, m, col - 1))) set(c, m, col - 1, MT_LADDER_L);
    if (mt_open(get(c, m, col + 1))) set(c, m, col + 1, MT_LADDER_R);
  }
}

static void compose_towers(const uint8_t *r) {
  build.count = 0; build_failed = false;
  for (unsigned i = 0; i < TOWER_COUNT; ++i) {
    const Tower *t = &towers[i];
    for (unsigned row = t->top; row <= t->bottom; ++row)
      copy_native(new_cell(t->col, row), r, face_pattern[(row - t->top + t->phase) % 6]);
    if (t->cap) cap(new_cell(t->col, t->top - 1u));
    base(cell_at(t->col, t->bottom), door_mrow(i, t->bottom, true, 12));
    unsigned top_door = door_mrow(i, t->top, false, 0);
    if (t->cap && top_door) roof(cell_at(t->col, t->top), top_door);
  }
  for (unsigned i = 0; i < TOWER_EXITS; ++i) {
    const TowerExit *e = &tower_exits[i];
    uint16_t *s = cell_at(towers[e->tower].col, e->row);
    if (!s) continue;
    if (e->west) open_west(s, e->mrow); else extend_girder(s, e->mrow);
  }
  /* The Central Tower (the first) climbs out through the face floor. */
  ladder(cell_at(towers[0].col, towers[0].top), 0, 4, 10);
  for (unsigned i = 0; i < TOWER_COUNT; ++i) {
    extend_ladders(&towers[i]);
    base_ladders(cell_at(towers[i].col, towers[i].bottom), door_mrow(i, towers[i].bottom, true, 12));
  }
  for (unsigned i = 0; i < sizeof(face_exits) / sizeof(*face_exits); ++i) {
    unsigned row = face_exits[i].row;
    if (row < 2 || row > 9) continue;
    uint16_t *s = new_cell(FACE_COL, row);
    copy_native(s, r, face_screens[row]);
    extend_girder(s, face_exits[i].mrow);
  }
  for (unsigned i = 0; i < sizeof(face_exits) / sizeof(*face_exits); ++i)
    if (face_exits[i].row >= 2 && face_exits[i].row <= 9 && face_exits[i].ladder) face_ladder(r, &face_exits[i]);
}
/* Enemies for the towers, placed by rule on the built screens: a Ladder
 * Yadder ($3B) on the longest ladder of every other screen, riding it up and
 * down, and a Jamminger ($36) in the open east half of every fourth screen.
 * None on a screen with a waypoint pad, nor on the Central Tower's start. The
 * stage's sprite set 4, which its checkpoint loads, has both. */
enum { TOWER_ENEMY_MAX = 64, TOWER_ENEMY_FLAGS = 0xfd80, ID_LADDER_YADDER = 0x3b, ID_JAMMINGER = 0x36 };
static MmxMetroidTowerEnemy tower_enemies[TOWER_ENEMY_MAX];
static unsigned tower_enemy_count;
unsigned MmxMetroidTowerEnemyCount(void) { return tower_enemy_count; }
const MmxMetroidTowerEnemy *MmxMetroidTowerEnemyAt(unsigned i) { return i < tower_enemy_count ? tower_enemies + i : NULL; }
static bool pad_screen(unsigned col, unsigned row) {
  for (unsigned i = 0; i < WAYPOINT_COUNT; ++i)
    if (waypoints[i].stage == 7 && waypoints[i].x >> 8 == col && waypoints[i].floor >> 8 == row) return true;
  return col == START_X >> 8 && (row == START_FLOOR >> 8 || row + 1 == START_FLOOR >> 8);
}
static void add_tower_enemy(unsigned tower, unsigned x, unsigned y, unsigned id) {
  if (tower_enemy_count >= TOWER_ENEMY_MAX) return;
  MmxMetroidTowerEnemy *e = &tower_enemies[tower_enemy_count++];
  e->x = (uint16_t)x; e->y = (uint16_t)y; e->id = (uint8_t)id; e->tower = (uint8_t)tower;
}
static void place_tower_enemies(void) {
  tower_enemy_count = 0;
  for (unsigned i = 0; i < TOWER_COUNT; ++i) {
    const Tower *t = &towers[i];
    for (unsigned row = t->top; row <= t->bottom; ++row) {
      const uint16_t *s = cell_at(t->col, row);
      if (!s || pad_screen(t->col, row)) continue;
      if ((row + i) % 2 == 0) {
        unsigned best = 0, best_col = 0, best_mid = 0;
        for (unsigned c = 2; c < 15; ++c)
          for (unsigned m = 0; m < 16;) {
            unsigned n = 0;
            while (m + n < 16 && get(s, m + n, c) == MT_LADDER) ++n;
            if (n > best) { best = n; best_col = c; best_mid = m + n / 2; }
            m += n ? n : 1;
          }
        if (best >= 5) add_tower_enemy(i, t->col * 256u + best_col * 16 + 8, row * 256u + best_mid * 16 + 8, ID_LADDER_YADDER);
      }
      if ((row + 2 * i) % 4 == 1) add_tower_enemy(i, t->col * 256u + 176, row * 256u + 72, ID_JAMMINGER);
    }
  }
}
static bool screen_equal(unsigned a, unsigned b) { return !memcmp(build.mt[a], build.mt[b], sizeof(build.mt[a])); }
static void write_screen(uint8_t *r, unsigned slot, const uint16_t *s) {
  for (unsigned i = 0; i < 256; ++i) { r[0x2000 + slot * 512 + i * 2] = (uint8_t)s[i]; r[0x2001 + slot * 512 + i * 2] = (uint8_t)(s[i] >> 8); }
}
/* A tower screen's background: bands of the face's sky (its two screens in
 * turn) and of the Sky Tower's two inner walls, the green pipework ($0E) and
 * the teal machinery ($0F), by the tower's look in the world table. All three
 * repeat seamlessly down a column, as the stage itself uses them. */
static unsigned tower_background(unsigned col, unsigned row) {
  for (unsigned i = 0; i < TOWER_COUNT; ++i) {
    const Tower *t = &towers[i];
    if (t->col != col) continue;
    const TowerLook *k = &tower_looks[i];
    unsigned at = row < t->top ? 0 : row - t->top, band = at / (k->rows ? k->rows : 32), n = (unsigned)strlen(k->bands);
    char b = n ? k->bands[band < n ? band : n - 1] : 'S';
    if (b == 'E') return 0x0e;
    if (b == 'F') return 0x0f;
    break;
  }
  return (row & 1) ? 0x0a : 0x09;
}
/* Writes the composed screens and their layout cells. Identical screens
 * share a slot. */
static void place_towers(uint8_t *r) {
  build.slots = 0;
  for (unsigned i = 0; i < build.count; ++i) {
    unsigned j = 0;
    while (j < i && !screen_equal(i, j)) ++j;
    if (j < i) build.slot[i] = build.slot[j];
    else if (build.slots < SLOT_COUNT) build.slot[i] = (uint8_t)slot_id(build.slots++);
    else { build_failed = true; build.slot[i] = 0; continue; }
    if (j == i) write_screen(r, build.slot[i], build.mt[i]);
    r[0xe800 + build.row[i] * 32 + build.col[i]] = build.slot[i];
    if (!build.native_bg[i]) r[0xec00 + build.row[i] * 32 + build.col[i]] = (uint8_t)tower_background(build.col[i], build.row[i]);
  }
  /* The face floor, a native screen edited in place: the same ladder every
   * time. */
  unsigned a = 0x2000 + FACE_FLOOR_SCREEN * 512;
  uint16_t floor_screen[256];
  copy_native(floor_screen, r, FACE_FLOOR_SCREEN);
  set(floor_screen, 12, 10, MT_LADDER_TOP);
  ladder(floor_screen, 13, 15, 10);
  for (unsigned i = 0; i < 256; ++i) { r[a + i * 2] = (uint8_t)floor_screen[i]; r[a + i * 2 + 1] = (uint8_t)(floor_screen[i] >> 8); }
  static bool reported;
  if (build_failed && !reported) { fprintf(stderr, "[mmx-metroid] the towers do not fit stage 7's free screen slots\n"); reported = true; }
}
static void build_towers(uint8_t *r) { compose_towers(r); place_towers(r); place_tower_enemies(); }
/* The towers live in level RAM the stage never writes; check them anyway. */
static bool towers_present(const uint8_t *r) {
  for (unsigned i = 0; i < build.count; ++i) {
    unsigned slot = build.slot[i];
    if (r[0xe800 + build.row[i] * 32 + build.col[i]] != slot) return false;
    for (unsigned k = 0; k < 256; k += 17)
      if ((r[0x2000 + slot * 512 + k * 2] | r[0x2001 + slot * 512 + k * 2] << 8) != build.mt[i][k]) return false;
  }
  return build.count != 0;
}
unsigned MmxMetroidTowerSlots(void) { return build.slots; }

/* Native stage edits: Storm Eagle's start is walled on the west; open a
 * passage through the pillar at floor level. Copy-on-write into the stage's
 * first unused screen slot. */
enum { EAGLE_SLOT = 58 };
/* The level edits (level_edits in the world table) go copy-on-write into
 * screen slots the stage's layout never uses, from this one up: one slot per
 * layout cell they touch, in the order the table first touches it, so a load
 * and a respawn write the same slots. */
static const uint8_t edit_slots[9] = {0x24, 0x35, 0x3d, 0x39, 0x33, EAGLE_SLOT + 1, 0x30, 0, 0x37};
enum { EDIT_CELLS = 8 };
static MmxMetroidState state;
static void apply_level_edits(uint8_t *r, unsigned stage) {
  if (stage >= 9 || !edit_slots[stage]) return;
  uint16_t cells[EDIT_CELLS]; unsigned ncells = 0;
  for (unsigned i = 0; i < LEVEL_EDIT_COUNT; ++i) {
    const LevelEdit *e = &level_edits[i];
    if (e->stage != stage) continue;
    for (unsigned row = 0; row < e->h; ++row)
      for (unsigned col = 0; col < e->w; ++col) {
        unsigned x = e->x + col * 16u, y = e->y + row * 16u, cell = (y >> 8) * 32 + (x >> 8), k = 0;
        if (x >= 8192 || y >= 8192) continue;
        while (k < ncells && cells[k] != cell) ++k;
        if (k == ncells) { if (ncells == EDIT_CELLS) continue; cells[ncells++] = (uint16_t)cell; }
        unsigned slot = edit_slots[stage] + k;
        if (slot >= 0x43) continue;
        if (r[0xe800 + cell] != slot) {
          memmove(r + 0x2000 + slot * 512, r + 0x2000 + r[0xe800 + cell] * 512, 512);
          r[0xe800 + cell] = (uint8_t)slot;
        }
        unsigned mt = row == 0 && e->top ? e->top : ((y >> 4) & 1) && e->alt ? e->alt : e->mt;
        unsigned a = 0x2000 + slot * 512 + (((y & 255) >> 4) * 16 + ((x & 255) >> 4)) * 2;
        r[a] = (uint8_t)mt; r[a + 1] = (uint8_t)(mt >> 8);
      }
  }
}
static void edit_stage(uint8_t *r, unsigned stage) {
  apply_level_edits(r, stage);
  if (stage != 5) return;
  unsigned cell = 0xe800 + 6 * 32;
  if (r[cell] != EAGLE_SLOT) {
    memmove(r + 0x2000 + EAGLE_SLOT * 512, r + 0x2000 + r[cell] * 512, 512);
    r[cell] = EAGLE_SLOT;
  }
  for (unsigned m = 7; m <= 9; ++m)
    for (unsigned c = 0; c < 2; ++c) { unsigned a = 0x2000 + EAGLE_SLOT * 512 + (m * 16 + c) * 2; r[a] = r[a + 1] = 0; }
}

static void put(uint8_t *r, unsigned a, unsigned v) { r[a] = (uint8_t)v; r[a + 1] = (uint8_t)(v >> 8); }
static unsigned word(const uint8_t *r, unsigned a) { return r[a] | r[a + 1] << 8; }
/* Whether the level's metatile at (x, y) is solid: its collision class (the
 * stage's table, pointed to from $86:8EE0) is $30 or more. */
static bool solid_at(const uint8_t *r, unsigned stage, unsigned x, unsigned y) {
  size_t n = 0;
  const uint8_t *rom = MmxMetroidRom(&n);
  if (!rom || stage >= MMX_METROID_STAGES || x >= 8192 || y >= 8192 || 0x30ee0 + 39 > n) return false;
  size_t p = 0x30ee0 + stage * 3;
  unsigned long a = rom[p] | rom[p + 1] << 8 | (unsigned long)rom[p + 2] << 16;
  size_t table = ((a >> 16) & 0x7f) * 0x8000 + (a & 0x7fff);
  unsigned screen = r[0xe800 + (y >> 8) * 32 + (x >> 8)];
  unsigned mt = word(r, 0x2000 + screen * 512 + ((y & 255) >> 4) * 32 + ((x & 255) >> 4) * 2);
  return table + mt < n && (rom[table + mt] & 0x3f) >= 0x30;
}

static bool enabled, reveal;

/* Camera borders ($1E56.. current, $1E5E.. targets: left, right, top,
 * bottom). In a tower they are the tower's column over its full height; the
 * native ones are kept and put back when X climbs out of the Central Tower
 * onto Kuwanger's face, so the face scrolls as it always did. In a native
 * room, whatever the stage's camera zones ask for is kept inside the room,
 * so its edges are the screen's. */
static const uint16_t border_addr[8] = {0x1e56, 0x1e58, 0x1e5a, 0x1e5c, 0x1e5e, 0x1e60, 0x1e68, 0x1e6e};
static void set_borders(uint8_t *r, const uint16_t v[4]) {
  for (unsigned i = 0; i < 8; ++i) put(r, border_addr[i], v[i & 3]);
}
/* The tower whose column holds (x, y). The Central Tower reaches a little
 * into the face floor above it, where its ladder climbs out. */
static unsigned tower_at(unsigned x, unsigned y) {
  for (unsigned i = 0; i < TOWER_COUNT; ++i) {
    const Tower *t = &towers[i];
    unsigned top = t->top * 256u - (t->cap ? 0 : 56);
    if (x >= t->col * 256u && x < t->col * 256u + 256 && y >= top && y < (t->bottom + 1u) * 256) return i;
  }
  return MMX_METROID_NONE;
}
static void hold_tower_borders(uint8_t *r, unsigned tower) {
  const Tower *t = &towers[tower];
  if (!state.borders_held) {
    for (unsigned i = 0; i < 8; ++i) state.stock_borders[i] = (uint16_t)word(r, border_addr[i]);
    state.borders_held = 1;
  }
  const uint16_t v[4] = {(uint16_t)(t->col * 256), (uint16_t)(t->col * 256), (uint16_t)((t->top - (t->cap ? 0 : 1)) * 256),
                         (uint16_t)(t->bottom * 256)};
  set_borders(r, v);
}
static void release_borders(uint8_t *r) {
  if (!state.borders_held) return;
  for (unsigned i = 0; i < 8; ++i) put(r, border_addr[i], state.stock_borders[i]);
  state.borders_held = 0;
}
static unsigned clamp_to(unsigned v, unsigned lo, unsigned hi) { return v < lo ? lo : v > hi ? hi : v; }
/* The clamp works from the stage's own borders, not from what it wrote last
 * frame: a border that differs from our last write is the game's. Native
 * warps need this. The Mine drops X from the Minecart Run into the Armadillo
 * Depths 30 screens to the west, and the borders the game set for the drop
 * have to reach the new room even though the old room's clamp cut them. */
static uint16_t native_borders[8], written_borders[8];
static bool clamping; /* the clamp has run without a break, so written_borders is still in RAM */
static void clamp_borders(uint8_t *r, const MmxMetroidRoom *m) {
  for (unsigned i = 0; i < 8; ++i) {
    unsigned v = word(r, border_addr[i]);
    if (!clamping || v != written_borders[i]) native_borders[i] = (uint16_t)v;
  }
  clamping = true;
  unsigned lmax = m->x1 - 256u, bmax = m->y1 - 224u;
  for (unsigned set_ = 0; set_ < 2; ++set_) {
    const uint16_t *n = native_borders + set_ * 4;
    unsigned l = clamp_to(n[0], m->x0, lmax), rt = clamp_to(n[1], m->x0, lmax);
    unsigned t = clamp_to(n[2], m->y0, bmax), b = clamp_to(n[3], m->y0, bmax);
    if (l > rt) l = rt;
    if (t > b) t = b;
    const uint16_t v[4] = {(uint16_t)l, (uint16_t)rt, (uint16_t)t, (uint16_t)b};
    for (unsigned k = 0; k < 4; ++k) {
      put(r, border_addr[set_ * 4 + k], v[k]);
      written_borders[set_ * 4 + k] = v[k];
    }
  }
}
static const Passage *passage_at(unsigned stage, unsigned x, unsigned y) {
  for (unsigned i = 0; i < PASSAGE_COUNT; ++i) {
    const Passage *p = &passages[i];
    if (p->stage == stage && x >= p->x0 && x < p->x1 && y >= p->y0 && y < p->y1) return p;
  }
  return NULL;
}
/* In a passage no room's clamp applies, and the left and right borders are
 * widened to at least the passage's own (cam_l, cam_r): the room X came from
 * cut them at its own edge, and the stage would not set them again before X
 * walked into the next room. Widening leaves the stage's own borders where
 * they already reach, so its camera zones still act. What X walks out with
 * must be borders the stage could have set, and wide enough for the room he
 * walks into, whose clamp then cuts them to its own edges: a passage that
 * leads into both of its rooms widens to the stage's own borders there. That
 * needs nothing but the borders in RAM, so it holds across snapshots. */
static void widen_borders(uint8_t *r, const Passage *p) {
  for (unsigned set_ = 0; set_ < 2; ++set_) {
    unsigned l = border_addr[set_ * 4], rt = border_addr[set_ * 4 + 1];
    if (word(r, l) > p->cam_l) put(r, l, p->cam_l);
    if (word(r, rt) < p->cam_r) put(r, rt, p->cam_r);
  }
}
static void track_borders(uint8_t *r, unsigned x, unsigned y) {
  unsigned stage = r[0x1f7a];
  if (stage == 7) {
    clamping = false;
    unsigned t = tower_at(x, y);
    if (t != MMX_METROID_NONE) hold_tower_borders(r, t);
    else release_borders(r);
    return;
  }
  state.borders_held = 0;
  const Passage *passage = passage_at(stage, x, y);
  if (passage) {
    widen_borders(r, passage);
    clamping = false;
    return;
  }
  unsigned room = MmxMetroidRoomIndex(stage, x, y);
  if (room == MMX_METROID_NONE) room = state.room; /* X stepped just outside: the room he was in */
  if (room < ROOM_COUNT && rooms[room].stage == stage && rooms[room].kind == MMX_METROID_ROOM_NATIVE)
    clamp_borders(r, rooms + room);
  else
    clamping = false;
}

/* ---------------------------------------------------------------- state -- */

static void sound(uint8_t *r, unsigned command) {
  /* The native SFX ring ($80:888B), drained by the sound task. */
  unsigned i = r[0xba3] & 30;
  r[0xb72 + i] = (uint8_t)command; r[0xb73 + i] = 0; r[0xba3] = (uint8_t)((i + 2) & 30);
}
enum { SFX_MENU = 0x2c, SFX_DENY = 0x74, SFX_ARRIVE = 0x0e, SFX_ENERGY = 0x0d };

static void set_station_start(void) {
  state.station_stage = START_STAGE; state.station_cp = START_CP; state.station_side = MMX_METROID_NONE;
  state.station_x = START_X; state.station_y = START_FLOOR - 17;
}
static void clear_state(void) {
  memset(&state, 0, sizeof(state));
  state.version = MMX_METROID_STATE_VERSION;
  state.near_seam = state.break_seam = state.cross_side = state.arrive_side = state.room = MMX_METROID_NONE;
  state.map_zoom = 1;
  set_station_start();
  clamping = false;
}
void MmxMetroidSetEnabled(bool on) { enabled = on; clear_state(); }
void MmxMetroidConfigure(MmxMetroidMapButton button, bool reveal_map) { (void)button; reveal = reveal_map; }
bool MmxMetroidEnabled(void) { return enabled; }
bool MmxMetroidRevealMap(void) { return reveal; }
bool MmxMetroidActive(void) { return enabled && !MmxBossRushActive(); }
void MmxMetroidReset(void) { enabled = reveal = false; clear_state(); }
void MmxMetroidClearSession(void) { clear_state(); }

MmxMetroidState MmxMetroidGetState(void) { return state; }
static bool valid_station(unsigned stage, unsigned cp, unsigned side) {
  return stage < MMX_METROID_STAGES && cp < 8 &&
      (side == MMX_METROID_NONE || (side < SIDE_COUNT && side_at(side)->stage == stage));
}
static bool valid_side(unsigned side) { return side == MMX_METROID_NONE || side < SIDE_COUNT; }
static bool valid_warp(unsigned w) {
  return w <= WAYPOINT_COUNT || (w >= WARP_DROP && w < WARP_DROP + DROP_COUNT) || (w >= WARP_CLIMB && w < WARP_CLIMB + CLIMB_COUNT);
}
bool MmxMetroidValidState(const MmxMetroidState *s) {
  if (!s || s->version != MMX_METROID_STATE_VERSION || s->phase > MMX_METROID_PLAYING ||
      s->pending > MMX_METROID_LOADING || s->choice > 1 || s->new_game > 2 || s->map_open > 1 || s->map_zoom > 1 ||
      s->map_paused > 1 || s->target_stage >= MMX_METROID_STAGES || s->target_cp > 7 || s->arrive_facing > 2 ||
      s->cleared_stage > MMX_METROID_STAGES || s->fade_in > 1 || s->borders_held > 1 || s->beam_drops > 4 ||
      s->respawn > 2 || s->arrive_cp > 7 || !valid_station(s->station_stage, s->station_cp, s->station_side) ||
      s->warp_menu > WAYPOINT_COUNT || !valid_warp(s->warp_to) || (s->waypoints >> WAYPOINT_COUNT) ||
      (s->upgrades >> UPGRADE_COUNT) || (DROP_COUNT < 32 && (s->drops_used >> DROP_COUNT)) ||
      (CLIMB_COUNT < 32 && (s->climbs_used >> CLIMB_COUNT)))
    return false;
  if (!valid_side(s->near_seam) || !valid_side(s->cross_side) || !valid_side(s->arrive_side) ||
      (s->break_seam != MMX_METROID_NONE && s->break_seam >= SEAM_COUNT) ||
      (s->room != MMX_METROID_NONE && s->room >= ROOM_COUNT)) return false;
  if (SEAM_COUNT < 64 && (s->unlocked >> SEAM_COUNT)) return false;
  if (s->pending == MMX_METROID_REQUESTED && s->cross_side == MMX_METROID_NONE && !s->warp_to) return false;
  return true;
}
void MmxMetroidSetState(const MmxMetroidState *s) {
  if (s && MmxMetroidValidState(s)) state = *s; else clear_state();
  clamping = false;
}

/* ------------------------------------------------------------ save file -- */

/* Progress lives beside the executable and is written whenever it changes,
 * so collecting an item or reaching a new room is never lost. */
static const uint16_t progress_bytes[] = {0x1f7e, 0x1f83, 0x1f84, 0x1f85, 0x1f86, 0x1f87, 0x1f88, 0x1f89, 0x1f8a,
  0x1f8b, 0x1f8c, 0x1f8d, 0x1f8e, 0x1f8f, 0x1f90, 0x1f91, 0x1f92, 0x1f93, 0x1f94, 0x1f95, 0x1f96, 0x1f99, 0x1f9a, 0x1f9c};
enum { PROGRESS = sizeof(progress_bytes) / sizeof(*progress_bytes), SAVE_VERSION = 5 };
/* Version 4 added the waypoints. A version 3 save is the same image without
 * them, its checksum where they now begin; it still loads. The upgrades
 * word was reserved, and zero, in the first version 4 saves. Version 5 added
 * the drops and climbs used; a version 4 save, likewise without them, loads
 * with none used. */
typedef struct SaveImage {
  char magic[8];
  uint32_t version, frames;
  uint64_t unlocked;
  uint16_t station_x, station_y;
  uint8_t station_stage, station_cp, station_side, reserved;
  uint8_t progress[PROGRESS];
  uint8_t visited[MMX_METROID_STAGES][128];
  uint16_t waypoints, upgrades;
  uint32_t drops_used, climbs_used;
  uint32_t checksum;
} SaveImage;
enum { SAVE_V3_BYTES = offsetof(SaveImage, waypoints) + 4, SAVE_V4_BYTES = offsetof(SaveImage, drops_used) + 4 };
_Static_assert(offsetof(SaveImage, waypoints) % 4 == 0, "a version 3 save's checksum sits where waypoints begin");
_Static_assert(offsetof(SaveImage, drops_used) % 4 == 0, "a version 4 save's checksum sits where drops_used begins");
static SaveImage saved, written;
static bool saved_valid, save_checked, backup_pending, write_failed;
static unsigned write_cooldown;

static uint32_t checksum_of(const SaveImage *s, size_t bytes) {
  const uint8_t *p = (const uint8_t *)s;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < bytes; ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}
static uint32_t checksum(const SaveImage *s) { return checksum_of(s, offsetof(SaveImage, checksum)); }
static bool save_path(char *out, size_t max, const char *leaf) {
  const char *override = getenv("MMX_METROIDVANIA_SAVE_DIR"); /* tests */
  if (override && *override) return snprintf(out, max, "%s/%s", override, leaf) < (int)max;
  return snesrecomp_exe_dir_path(leaf, out, max) != 0;
}
static void read_save(void) {
  char path[4096];
  save_checked = true; saved_valid = false;
  if (!save_path(path, sizeof(path), "mmx-metroidvania.sav")) return;
  FILE *f = fopen(path, "rb");
  if (!f) return;
  SaveImage s;
  memset(&s, 0, sizeof(s));
  size_t got = fread(&s, 1, sizeof(s), f);
  fclose(f);
  if (got == SAVE_V3_BYTES && !memcmp(s.magic, "MMXMVSAV", 8) && s.version == 3) {
    uint32_t sum;
    memcpy(&sum, (const uint8_t *)&s + offsetof(SaveImage, waypoints), sizeof(sum));
    if (sum == checksum_of(&s, offsetof(SaveImage, waypoints))) {
      s.version = SAVE_VERSION; s.waypoints = 1; s.upgrades = 0; s.checksum = checksum(&s); got = sizeof(s);
    }
  }
  if (got == SAVE_V4_BYTES && !memcmp(s.magic, "MMXMVSAV", 8) && s.version == 4) {
    uint32_t sum;
    memcpy(&sum, (const uint8_t *)&s + offsetof(SaveImage, drops_used), sizeof(sum));
    if (sum == checksum_of(&s, offsetof(SaveImage, drops_used))) {
      s.version = SAVE_VERSION; s.drops_used = s.climbs_used = 0; s.checksum = checksum(&s); got = sizeof(s);
    }
  }
  if (got >= 12 && !memcmp(s.magic, "MMXMVSAV", 8) && s.version < 3) {
    fprintf(stderr, "[mmx-metroid] %s comes from an earlier layout of the world; starting a new game\n", path);
    return;
  }
  if (got != sizeof(s) || memcmp(s.magic, "MMXMVSAV", 8) || s.version != SAVE_VERSION || s.checksum != checksum(&s) ||
      !valid_station(s.station_stage, s.station_cp, s.station_side) || (SEAM_COUNT < 64 && (s.unlocked >> SEAM_COUNT)) ||
      (s.waypoints >> WAYPOINT_COUNT) || (s.upgrades >> UPGRADE_COUNT) ||
      (DROP_COUNT < 32 && (s.drops_used >> DROP_COUNT)) || (CLIMB_COUNT < 32 && (s.climbs_used >> CLIMB_COUNT))) {
    fprintf(stderr, "[mmx-metroid] ignoring unreadable save %s\n", path);
    return;
  }
  saved = written = s; saved_valid = true;
}
static void capture(SaveImage *s, const uint8_t *r) {
  memset(s, 0, sizeof(*s));
  memcpy(s->magic, "MMXMVSAV", 8);
  s->version = SAVE_VERSION; s->frames = state.frames; s->unlocked = state.unlocked;
  s->station_stage = state.station_stage; s->station_cp = state.station_cp; s->station_side = state.station_side;
  s->station_x = state.station_x; s->station_y = state.station_y;
  for (unsigned i = 0; i < PROGRESS; ++i) s->progress[i] = r[progress_bytes[i]];
  memcpy(s->visited, state.visited, sizeof(s->visited));
  s->waypoints = state.waypoints; s->upgrades = state.upgrades;
  s->drops_used = state.drops_used; s->climbs_used = state.climbs_used;
  s->checksum = checksum(s);
}
static void write_save(const SaveImage *s) {
  char path[4096], temp[4200];
  if (!save_path(path, sizeof(path), "mmx-metroidvania.sav")) return;
  snprintf(temp, sizeof(temp), "%s.tmp", path);
  FILE *f = fopen(temp, "wb");
  bool ok = f && fwrite(s, sizeof(*s), 1, f) == 1;
  if (f && fclose(f)) ok = false;
  if (ok) { remove(path); ok = rename(temp, path) == 0; }
  if (!ok) {
    if (!write_failed) fprintf(stderr, "[mmx-metroid] progress could not be saved to %s\n", path);
    write_failed = true; remove(temp); return;
  }
  write_failed = false; written = *s; saved = *s; saved_valid = true;
}
static void backup_save(void) {
  char path[4096], backup[4200];
  if (!save_path(path, sizeof(path), "mmx-metroidvania.sav")) return;
  snprintf(backup, sizeof(backup), "%s.bak", path);
  remove(backup);
  if (rename(path, backup) == 0) fprintf(stderr, "[mmx-metroid] previous save kept as %s\n", backup);
}
bool MmxMetroidSaveAvailable(uint32_t *frames, unsigned *bosses, unsigned *count) {
  if (!saved_valid) return false;
  static uint8_t r[0x2000];
  memset(r, 0, sizeof(r));
  for (unsigned i = 0; i < PROGRESS; ++i) r[progress_bytes[i]] = saved.progress[i];
  unsigned n = 0;
  for (unsigned i = 0; i < ITEM_COUNT; ++i) n += MmxMetroidItemOwned(r, items + i);
  if (frames) *frames = saved.frames;
  if (bosses) *bosses = MmxMetroidBossesDefeated(r);
  if (count) *count = n;
  return true;
}

/* ------------------------------------------------------------- sessions -- */

static void new_game(uint8_t *r) {
  for (unsigned a = 0x1f83; a <= 0x1f96; ++a) r[a] = 0;
  r[0x1f99] = 0; r[0x1f9a] = 16; r[0x1f9c] = 0; r[0x1f7e] &= 0x7f; r[0x1f80] = 2;
  r[0x1f7c] &= (uint8_t)~0x40;
  state.unlocked = 0; state.frames = 0; state.waypoints = 1; state.upgrades = 0;
  state.drops_used = state.climbs_used = 0;
  set_station_start();
  memset(state.visited, 0, sizeof(state.visited));
  if (saved_valid && !MmxNetplayActive()) backup_pending = true;
}
static void continue_game(uint8_t *r) {
  for (unsigned i = 0; i < PROGRESS; ++i) {
    unsigned a = progress_bytes[i];
    r[a] = a == 0x1f7e ? (uint8_t)((r[a] & 0x7f) | (saved.progress[i] & 0x80)) : saved.progress[i];
  }
  r[0x1f80] = 2;
  /* $1F7C bit 6: the fortress was revealed. The native password load sets it
   * the same way, so the reveal plays only once. */
  if (MmxMetroidBossesDefeated(r) == 8) r[0x1f7c] |= 0x40;
  state.unlocked = saved.unlocked; state.frames = saved.frames;
  state.station_stage = saved.station_stage; state.station_cp = saved.station_cp; state.station_side = saved.station_side;
  state.station_x = saved.station_x; state.station_y = saved.station_y;
  memcpy(state.visited, saved.visited, sizeof(state.visited));
  state.waypoints = saved.waypoints | 1;
  state.upgrades = (uint8_t)saved.upgrades;
  state.drops_used = saved.drops_used; state.climbs_used = saved.climbs_used;
}
/* x 0: the checkpoint's own spawn. facing: 0 native, 1 right, 2 left. */
static void begin_load(uint8_t *r, unsigned stage, unsigned cp, unsigned x, unsigned y, unsigned facing, unsigned side) {
  r[0x1f7a] = (uint8_t)stage; r[0x1f81] = (uint8_t)cp; r[0x1f82] = 0;
  state.target_stage = (uint8_t)stage; state.target_cp = (uint8_t)cp;
  state.arrive_x = (uint16_t)x; state.arrive_y = (uint16_t)y; state.arrive_facing = (uint8_t)facing;
  state.arrive_side = (uint8_t)side;
  state.pending = MMX_METROID_LOADING; state.fade_in = 0; state.cross_side = MMX_METROID_NONE; state.borders_held = 0;
  state.beam_drops = 0; state.respawn = 0; state.room = MMX_METROID_NONE;
  state.cleared_stage = 0; state.near_seam = MMX_METROID_NONE; state.map_open = 0; state.map_paused = 0;
  state.warp_to = 0; state.warp_menu = 0;
}
static unsigned side_facing(unsigned side) {
  return side < SIDE_COUNT ? (side_at(side)->dir < 0 ? 1u : 2u) : 0u;
}
/* Arriving through a seam side: a step inside its room, walking on in the
 * direction X was going. */
static void arrive_at_side(uint8_t *r, unsigned index) {
  const MmxMetroidSide *d = side_at(index);
  begin_load(r, d->stage, d->cp, (unsigned)((int)d->x - d->dir * 24), d->floor - 17u, side_facing(index), index);
}
static void load_station(uint8_t *r) {
  begin_load(r, state.station_stage, state.station_cp, state.station_x, state.station_y, side_facing(state.station_side),
             state.station_side);
}
/* After a Maverick or the Escape Unit: out of the boss room's entry, on the
 * far side. Kuwanger, whose tower is entered without a seam, returns X to
 * the station. */
static void return_home(uint8_t *r, unsigned stage) {
  if (stage < MMX_METROID_STAGES && boss_return[stage] < SIDE_COUNT) arrive_at_side(r, boss_return[stage]);
  else load_station(r);
}

/* ---------------------------------------------------------------- hooks -- */

/* $80:9562: every route to a stage passes here with the screen black: a new
 * game, a cleared boss, a defeated boss's room and the pause menu's EXIT.
 * Choose the destination instead of the intro or the stage select. */
static void flow_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu;
  if (!MmxMetroidActive()) return;
  if (state.phase == MMX_METROID_TITLE && !state.new_game) {
    if (!save_checked) read_save();
    /* The local save is not a match input: online, every session is new. */
    if (saved_valid && !MmxNetplayActive()) {
      /* Hold the black screen while the player decides. Returning with
       * $D3=0 repeats this native reset next frame, back into this hook. */
      state.phase = MMX_METROID_CHOOSING; state.choice = 0;
      g_ram[0xd3] = 0;
      interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9575);
      return;
    }
    state.new_game = 1;
  }
  if (state.phase == MMX_METROID_CHOOSING) {
    g_ram[0xd3] = 0;
    interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9575);
    return;
  }
  if (state.phase == MMX_METROID_PLAYING && state.cleared_stage == 13) return; /* Sigma's end: the native ending. */
  bool session = state.new_game != 0;
  if (state.new_game == 1) new_game(g_ram);
  else if (state.new_game == 2) continue_game(g_ram);
  state.new_game = 0; state.phase = MMX_METROID_PLAYING;
  unsigned cleared = state.cleared_stage ? state.cleared_stage - 1u : MMX_METROID_NONE;
  g_ram[0x1f9b] = 1; /* Past the intro: no intro-only behavior anywhere. */
  if (!session && cleared >= 9 && cleared <= 11) begin_load(g_ram, cleared + 1, 0, 0, 0, 0, MMX_METROID_NONE); /* the fortress goes on */
  else if (session || cleared == MMX_METROID_NONE) load_station(g_ram);
  else return_home(g_ram, cleared);
  g_ram[0xd2] = 2; g_ram[0xd3] = 0x16; g_ram[0xd4] = 0;
  interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9575);
}

/* $80:9A6A: the in-level gameplay state. A seam crossing or a warp leaves
 * through the native death exit ($9B4E: fade, retire tasks), into the plain
 * stage load ($D2=2, $D3=$16) that skips the Maverick introduction. */
static void gameplay_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu;
  if (!MmxMetroidActive() || state.pending != MMX_METROID_REQUESTED) return;
  unsigned warp = state.warp_to;
  if (warp && warp <= WAYPOINT_COUNT) {
    const MmxMetroidWaypoint *w = waypoints + warp - 1;
    begin_load(g_ram, w->stage, w->cp, w->x, w->floor - 17u, 0, MMX_METROID_NONE);
  } else if (warp >= WARP_DROP && warp < WARP_DROP + DROP_COUNT) {
    /* Straight below where X fell, on the map, kept to the landing strip;
     * still facing the way he was. */
    const MmxMetroidDrop *d = drops + (warp - WARP_DROP);
    state.drops_used |= 1u << (warp - WARP_DROP); /* the map draws it from now on */
    int x = (int)word(g_ram, 0xbad) + rooms[d->room].ox - rooms[d->to].ox;
    x = x < d->lx0 ? d->lx0 : x > d->lx1 ? d->lx1 : x;
    begin_load(g_ram, d->stage, d->cp, (unsigned)x, d->floor - 17u, (g_ram[0xc11] & 0x40) ? 1 : 2, MMX_METROID_NONE);
    state.warp_to = (uint8_t)warp; /* land() drops X into view */
  } else if (warp >= WARP_CLIMB && warp < WARP_CLIMB + CLIMB_COUNT) {
    const MmxMetroidClimb *c = climbs + (warp - WARP_CLIMB);
    state.climbs_used |= 1u << (warp - WARP_CLIMB);
    begin_load(g_ram, c->stage, c->cp, c->x, c->floor - 17u, c->facing, MMX_METROID_NONE);
  } else if (state.cross_side < SIDE_COUNT) {
    arrive_at_side(g_ram, state.cross_side);
  } else {
    return;
  }
  g_ram[0xd2] = 2; g_ram[0xd3] = 0x16; g_ram[0xd4] = 0;
  interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9b4e);
}

/* $80:9BE9, after a stage is left (boss beaten or the pause menu's ESCAPE.U):
 * the native password screen ($EFBE) waits for a button. Passwords mean
 * nothing here, so continue straight to the boss count check at $9BF3, which
 * shows the fortress reveal after the eighth Maverick and otherwise heads for
 * the stage select, where flow_hook takes over. */
static void password_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu;
  if (!MmxMetroidActive()) return;
  interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9bf3);
}

/* $80:E68E reads the checkpoint record. Stage initialization clears $1F81
 * first, so select the arrival checkpoint when the table is actually read. */
static void checkpoint_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  if (!MmxMetroidActive() || state.pending != MMX_METROID_LOADING) return;
  g_ram[0x1f81] = state.target_cp; g_ram[0x1f82] = 0;
}

/* $80:E673 reads X's position ($05/$08 off D = $0BA8) from the checkpoint's
 * record. It is called by the load ($80:99FC), a respawn ($80:9CE7) and X's
 * own start ($81:81F5), which then keeps it as his beam's target ($22/$24);
 * these run just after each call returns. With an arrival point X starts
 * there instead. The level's objects run a few frames before the beam is in
 * and land() takes over, and some look at X: Conduit Works' BG2 switch by
 * the ladder ($88:EBEE) deletes itself when X is east of the Thunder
 * Slimer's arena, as checkpoint 1's spawn is. */
static void spawn_point_hook(CpuState *cpu, uint32_t pc) {
  (void)pc;
  if (!MmxMetroidActive() || state.pending != MMX_METROID_LOADING || !state.arrive_x || cpu->D != 0x0ba8 ||
      g_ram[0x1f7a] != state.target_stage)
    return;
  put(g_ram, 0xbad, state.arrive_x); put(g_ram, 0xbb0, state.arrive_y);
}

/* The waypoint whose pad X stands on with his feet at `feet`, or
 * MMX_METROID_NONE. */
static unsigned waypoint_near(unsigned stage, int x, int feet) {
  for (unsigned i = 0; i < WAYPOINT_COUNT; ++i) {
    const MmxMetroidWaypoint *w = waypoints + i;
    if (w->stage == stage && abs(x - (int)w->x) <= 14 && abs(feet - (int)w->floor) <= 3) return i;
  }
  return MMX_METROID_NONE;
}

/* The camera borders of an arrival without a seam side, by where X arrives
 * (feet at `feet`): on a pad, on a pit's landing strip, at the top of a climb.
 * NULL: none of these. A death respawn at such a station finds them the same
 * way. */
static const uint16_t *arrival_cam(unsigned stage, unsigned x, unsigned feet) {
  unsigned pad = waypoint_near(stage, (int)x, (int)feet);
  if (pad < WAYPOINT_COUNT) return waypoints[pad].cam;
  for (unsigned i = 0; i < DROP_COUNT; ++i) {
    const MmxMetroidDrop *d = drops + i;
    if (d->stage == stage && x >= d->lx0 && x <= d->lx1 && feet == d->floor) return d->cam;
  }
  for (unsigned i = 0; i < CLIMB_COUNT; ++i) {
    const MmxMetroidClimb *c = climbs + i;
    if (c->stage == stage && x == c->x && feet == c->floor) return c->cam;
  }
  return NULL;
}

/* $80:9DF8, on every stage load and respawn, after the checkpoint camera and
 * before the first full screen draw: build the towers and the native stage
 * edits, then aim the camera at the arrival point so the draw shows it. A
 * checkpoint in checkpoint_cams takes its borders from there. An arrival
 * through a seam side, or on a pad (a warp, a death or CONTINUE there), then
 * takes that side's or pad's camera borders where it has them. */
static void camera_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  if (!MmxMetroidActive()) return;
  unsigned stage = g_ram[0x1f7a];
  /* A death respawn that returns to the station (see the death check in
   * AfterFrame, which already selected the station's checkpoint). */
  bool to_station = state.phase == MMX_METROID_PLAYING && state.pending == MMX_METROID_IDLE && state.respawn == 2 &&
      stage == state.station_stage;
  state.respawn = 0;
  state.borders_held = 0; /* the checkpoint just set the native borders */
  if (stage == 7) {
    build_towers(g_ram);
    memset(g_ram + TOWER_ENEMY_FLAGS, 0, TOWER_ENEMY_MAX);
  }
  edit_stage(g_ram, stage);
  for (unsigned i = 0; i < CHECKPOINT_CAMS; ++i)
    if (checkpoint_cams[i].stage == stage && checkpoint_cams[i].cp == g_ram[0x1f81]) set_borders(g_ram, checkpoint_cams[i].cam);
  if (to_station) {
    state.pending = MMX_METROID_LOADING; state.target_stage = (uint8_t)stage; state.target_cp = g_ram[0x1f81];
    state.arrive_x = state.station_x; state.arrive_y = state.station_y;
    state.arrive_facing = (uint8_t)side_facing(state.station_side); state.arrive_side = state.station_side;
    state.fade_in = 0; state.beam_drops = 0;
  }
  if (state.pending != MMX_METROID_LOADING || stage != state.target_stage || !state.arrive_x) return;
  if (state.arrive_side < SIDE_COUNT) {
    const MmxMetroidSide *d = side_at(state.arrive_side);
    if (d->stage == stage && (d->cam[0] | d->cam[1] | d->cam[2] | d->cam[3])) set_borders(g_ram, d->cam);
  } else {
    const uint16_t *cam = arrival_cam(stage, state.arrive_x, state.arrive_y + 17);
    if (cam && (cam[0] | cam[1] | cam[2] | cam[3])) set_borders(g_ram, cam);
  }
  state.room = (uint8_t)MmxMetroidRoomIndex(stage, state.arrive_x, state.arrive_y);
  clamping = false; /* the stage has just set its borders */
  track_borders(g_ram, state.arrive_x, state.arrive_y);
  int cx = (int)state.arrive_x - 128, cy = (int)state.arrive_y - 112;
  int l = (int)word(g_ram, 0x1e56), rr = (int)word(g_ram, 0x1e58), t = (int)word(g_ram, 0x1e5a), b = (int)word(g_ram, 0x1e5c);
  /* Out of a pit, the view is as high as it goes with the landing floor still
   * in it, so X can fall into view (see land()). */
  if (state.warp_to >= WARP_DROP && state.warp_to < WARP_DROP + DROP_COUNT) cy = (int)state.arrive_y + 17 - 200;
  if (cx > rr) cx = rr;
  if (cx < l) cx = l;
  if (cy > b) cy = b;
  if (cy < t) cy = t;
  put(g_ram, 0x1e4d, (unsigned)cx); put(g_ram, 0x1e6a, (unsigned)cx); put(g_ram, 0xb4, (unsigned)cx);
  put(g_ram, 0x1e50, (unsigned)cy); put(g_ram, 0x1e6c, (unsigned)cy); put(g_ram, 0xb6, (unsigned)cy);
}

/* A stage's sprite, background tile and palette sets ($1F08, $1F09, $1F0A)
 * follow X. A checkpoint record starts them, and type 2 objects $15..$1A
 * ($83:FD7B) change them: each is a line, upright for $15..$17 and level for
 * $18..$1A, that loads its subID's low nibble when X crosses it to the right
 * (or downward) and the high nibble when he crosses back. A line only acts on
 * a crossing; one that spawns with X already past it changes nothing. An
 * arrival past a line its checkpoint's camera never reached kept the
 * checkpoint's sets, and enemies there were drawn from tiles never loaded:
 * invisible, though they still hurt. So an arrival takes each set from the
 * line or checkpoint nearest to it, on X's side of a line. One more than
 * 400 px off along the other axis belongs to another floor of the stage. */
enum { GRAPHICS_REACH = 400 };
static unsigned rom_word(const uint8_t *rom, size_t at) { return rom[at] | rom[at + 1] << 8; }
/* The stage's objects, $85:82C2 (see $80:DB71): a column byte, then 7-byte
 * records (type, y, ID, subID, x); bit 15 of x ends a column, and a column
 * byte equal to the last ends the list. Type bits 3..7 above $1F20 * 16
 * are skipped as the spawner ($80:DD3C) skips them. */
typedef struct LevelObject { unsigned type, id, sub; int x, y; } LevelObject;
static void each_object(const uint8_t *r, unsigned stage, void (*fn)(void *ctx, const LevelObject *o), void *ctx) {
  size_t n = 0;
  const uint8_t *rom = MmxMetroidRom(&n);
  if (!rom || stage >= MMX_METROID_STAGES || 0x282c2 + 26 > n) return;
  size_t pos = 0x28000 + (rom_word(rom, 0x282c2 + stage * 2) & 0x7fff);
  unsigned column = pos < n ? rom[pos++] : 0xff;
  for (unsigned guard = 0; column != 0xff && guard < 4096 && pos + 7 <= n; ++guard) {
    unsigned type = rom[pos], xw = rom_word(rom, pos + 5);
    const LevelObject o = {type & 15, rom[pos + 3], rom[pos + 4], (int)(xw & 0x7fff), (int)(rom_word(rom, pos + 1) & 0x7fff)};
    pos += 7;
    if ((type & 0xf8) <= (uint8_t)(r[0x1f20] << 4)) fn(ctx, &o);
    if (xw & 0x8000) {
      if (pos >= n || rom[pos] == column) break;
      column = rom[pos++];
    }
  }
}
typedef struct GraphicsPick { int ax, ay, best[3]; uint8_t set[3]; } GraphicsPick;
static void graphics_line(void *ctx, const LevelObject *o) {
  GraphicsPick *g = ctx;
  if (o->type != 2 || o->id < 0x15 || o->id > 0x1a) return;
  bool upright = o->id < 0x18;
  if (abs(upright ? g->ay - o->y : g->ax - o->x) > GRAPHICS_REACH) return;
  unsigned c = (o->id - 0x15) % 3;
  int d = abs(g->ax - o->x) + abs(g->ay - o->y);
  bool past = upright ? g->ax >= o->x : g->ay >= o->y;
  if (d < g->best[c]) { g->best[c] = d; g->set[c] = (uint8_t)(past ? o->sub & 15 : o->sub >> 4); }
}
static void arrival_graphics(uint8_t *r, unsigned stage, int ax, int ay) {
  size_t n = 0;
  const uint8_t *rom = MmxMetroidRom(&n);
  if (!rom || stage >= 12) return;
  GraphicsPick g = {ax, ay, {1 << 30, 1 << 30, 1 << 30}, {r[0x1f08], r[0x1f09], r[0x1f0a]}};
  /* Checkpoints, $86:A780: per stage a list of record offsets; a record
   * begins sprite, tile and palette set, then X's x and y. */
  const size_t cps = 0x32780;
  if (cps + 26 > n) return;
  unsigned first = rom_word(rom, cps + stage * 2), last = rom_word(rom, cps + stage * 2 + 2);
  for (unsigned k = first; k + 1 < last && cps + k + 2 <= n; k += 2) {
    size_t rec = cps + rom_word(rom, cps + k);
    if (rec + 7 > n) continue;
    int x = (int)rom_word(rom, rec + 3), y = (int)rom_word(rom, rec + 5), d = abs(ax - x) + abs(ay - y);
    if (abs(ay - y) > GRAPHICS_REACH) continue;
    for (unsigned c = 0; c < 3; ++c)
      if (d < g.best[c]) { g.best[c] = d; g.set[c] = rom[rec + c]; }
  }
  each_object(r, stage, graphics_line, &g);
  r[0x1f08] = g.set[0]; r[0x1f09] = g.set[1]; r[0x1f0a] = g.set[2];
}
/* $80:9E20, on every load and respawn, after the checkpoint has chosen the
 * sets and before they load ($9E46, $9E51, $9E5C). It follows $9E08, which
 * shifts Storm Eagle's background by the checkpoint's own sprite set. The
 * towers keep their checkpoint's sets: they are built from Kuwanger's face,
 * whose sets those are. */
static void graphics_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  if (!MmxMetroidActive() || state.pending != MMX_METROID_LOADING || !state.arrive_x) return;
  unsigned stage = g_ram[0x1f7a];
  if (stage != state.target_stage) return;
  unsigned room = MmxMetroidRoomIndex(stage, state.arrive_x, state.arrive_y);
  if (room >= ROOM_COUNT || rooms[room].kind == MMX_METROID_ROOM_SHAFT) return;
  arrival_graphics(g_ram, stage, state.arrive_x, state.arrive_y);
}

/* Zone lines: type 2 objects $04 ($81:F92A), upright lines that bound a
 * stretch of a stage with objects or a screen effect of its own. Crossing one
 * runs an action chosen by its subID, one way for each direction ($81:F99E
 * eastward, $81:F986 westward), and as with the graphics lines, one that
 * spawns with X already past it does nothing. Storm Eagle's runway is bridged
 * by twelve hovering platforms, type 0 objects $0F, which the line at its
 * west end (x 1600) creates when X passes it eastward and the line at its east
 * end (x 3424) when he passes it westward; passing either the other way
 * removes them. The Airport Terminal's shaft (x 256..944) has ten type 0
 * objects $0E the same way, and in Chameleon's forest (x 5184..6976) BG3
 * leaves the main screen for color math ($C0 TM, $C1 TS, $C9 CGWSEL, $CA
 * CGADSUB). An arrival inside a stretch (its doors, a pad, a death there)
 * never crossed a line, so it does what passing the nearest line west of it
 * eastward would have done. A line more than 400 px above or below is on
 * another floor. SubID 0 is the Mine's drop, and 7..11 are the fortress's
 * lines, which only its native checkpoints reach. */
enum { ZONE_FOREST, ZONE_SHAFT, ZONE_RUNWAY, ZONE_KINDS };
/* By subID 1..6: the zone, and whether passing eastward enters it. */
static const struct { uint8_t zone, enters; } zone_lines[7] = {
  {0, 0}, {ZONE_FOREST, 0}, {ZONE_FOREST, 1}, {ZONE_SHAFT, 1}, {ZONE_SHAFT, 0}, {ZONE_RUNWAY, 1}, {ZONE_RUNWAY, 0},
};
typedef struct ZonePick { int ax, ay, x[ZONE_KINDS]; bool inside[ZONE_KINDS]; } ZonePick;
static void zone_line(void *ctx, const LevelObject *o) {
  ZonePick *z = ctx;
  if (o->type != 2 || o->id != 0x04 || o->sub < 1 || o->sub > 6) return;
  if (o->x > z->ax || abs(z->ay - o->y) > GRAPHICS_REACH) return;
  unsigned k = zone_lines[o->sub].zone;
  if (o->x >= z->x[k]) { z->x[k] = o->x; z->inside[k] = zone_lines[o->sub].enters; }
}
/* Type 0 objects ($1628, 16 slots of 0x30 bytes): `count` of `id`, as the
 * lines create them ($81:FAC5, $81:FB07), unless one is already there. Their
 * subIDs count down from count - 1 to 0, and those from `flagged_from` up get
 * bit 7 (the shaft's last four). */
static void spawn_zone_objects(uint8_t *r, unsigned id, unsigned count, unsigned flagged_from) {
  enum { FIRST = 0x1628, END = 0x1928, SIZE = 0x30 };
  for (unsigned e = FIRST; e < END; e += SIZE)
    if (r[e] && r[e + 10] == id) return;
  unsigned e = FIRST;
  for (unsigned k = count; k-- > 0;) {
    while (e < END && (r[e] | r[e + 1])) e += SIZE; /* a free slot ($82:82B9) */
    if (e >= END) return;
    r[e] = 1; r[e + 10] = (uint8_t)id; r[e + 11] = (uint8_t)(k >= flagged_from ? k | 0x80 : k);
  }
}
static void arrival_zones(uint8_t *r, unsigned stage, int ax, int ay) {
  ZonePick z = {ax, ay, {-1, -1, -1}, {false, false, false}};
  each_object(r, stage, zone_line, &z);
  if (z.inside[ZONE_FOREST]) { r[0xc0] = 0x13; r[0xc1] = 0x10; r[0xc9] = 0x02; r[0xca] = 0x4b; } /* $81:FA76 */
  if (z.inside[ZONE_SHAFT]) spawn_zone_objects(r, 0x0e, 10, 6);
  if (z.inside[ZONE_RUNWAY]) spawn_zone_objects(r, 0x0f, 12, 12);
}

/* Enemies live in 0x40-byte slots $0E68-$1227 (+0 active, +5 x, +8 y, +$0C
 * the entry of the spawn table at $7E:FA02 it came from, see $80:DB71). One
 * the load spawned on the arrival point is removed before it ever runs, with
 * its entry's flag cleared as the game clears it when an enemy leaves the
 * screen ($82:8387), so the spawner brings it back once the camera next
 * scrolls over its place. Only those there as X arrives go: the Sky Tower's
 * hovering platform glides over its pad during the beam-in, and removing it
 * then would take its turret too (X is invulnerable then, see land()). */
enum { ENEMY_SLOTS = 0xe68, ENEMY_SLOT_SIZE = 0x40, ENEMY_SLOT_COUNT = 15, SPAWN_TABLE = 0xfa02, SPAWN_TABLE_END = 0xfe02 };
static void clear_arrival(uint8_t *r) {
  for (unsigned k = 0; k < ENEMY_SLOT_COUNT; ++k) {
    unsigned e = ENEMY_SLOTS + k * ENEMY_SLOT_SIZE;
    if (!r[e]) continue;
    int dx = (int)word(r, e + 5) - (int)state.arrive_x, dy = (int)word(r, e + 8) - (int)state.arrive_y;
    if (dx <= -40 || dx >= 40 || dy <= -64 || dy >= 40) continue;
    unsigned entry = word(r, e + 0x0c);
    if (entry >= SPAWN_TABLE && entry < SPAWN_TABLE_END) r[entry] = 0;
    put(r, e, 0); put(r, e + 2, 0); put(r, e + 0x0e, 0); /* $82:8398 */
  }
}
/* The towers' enemies are spawned as the native spawner ($80:DD5D) spawns a
 * level's: into a free enemy slot, with the slot's +$0C pointing at a spawn
 * flag that is set while the enemy is in play. The enemy clears it when it
 * leaves the screen ($82:8387), and it comes back once the camera next
 * reaches its place. The flags sit past the spawn table stage 7 uses, and are
 * cleared on every load and respawn of the stage. An enemy comes in from just
 * out of view, or, on a load, wherever the view holds it, except beside the
 * arrival point. */
_Static_assert(TOWER_ENEMY_FLAGS + TOWER_ENEMY_MAX <= SPAWN_TABLE_END, "the tower enemies' flags stay in the cleared spawn table");
unsigned MmxMetroidTowerEnemyFlag(unsigned i) { return TOWER_ENEMY_FLAGS + i; }
static unsigned free_enemy_slot(const uint8_t *r) {
  for (unsigned k = 0; k < ENEMY_SLOT_COUNT; ++k) {
    unsigned e = ENEMY_SLOTS + k * ENEMY_SLOT_SIZE;
    if (!r[e] && !r[e + 1]) return e;
  }
  return 0;
}
static void spawn_tower_enemies(uint8_t *r, bool loading) {
  int cx = (int)word(r, 0x1e4d), cy = (int)word(r, 0x1e50);
  for (unsigned i = 0; i < tower_enemy_count; ++i) {
    const MmxMetroidTowerEnemy *t = &tower_enemies[i];
    unsigned flag = TOWER_ENEMY_FLAGS + i;
    if (r[flag]) continue;
    int dx = (int)t->x - cx, dy = (int)t->y - cy;
    if (dx < 0 || dx >= 256) continue;
    if (loading) {
      if (dy < -16 || dy >= 240) continue;
      if (abs((int)t->x - (int)state.arrive_x) < 64 && abs((int)t->y - (int)state.arrive_y) < 80) continue;
    } else if (!((dy >= -40 && dy < -8) || (dy >= 232 && dy < 264))) {
      continue;
    }
    unsigned e = free_enemy_slot(r);
    if (!e) return;
    put(r, e + 8, t->y); r[e + 0x0a] = t->id; r[e + 0x0b] = 0;
    put(r, e + 5, t->x); r[e + 6] &= 0x1f;
    r[e] = 1; put(r, e + 0x0c, flag); r[flag] = 1;
  }
}
/* $80:99ED: the load's scroll-in from above ($80:99C6) is over. It spawned
 * the enemies in view, and none of them has run yet. */
static void spawned_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  if (!MmxMetroidActive() || state.pending != MMX_METROID_LOADING || !state.arrive_x) return;
  unsigned stage = g_ram[0x1f7a];
  if (stage != state.target_stage) return;
  clear_arrival(g_ram);
  arrival_zones(g_ram, stage, state.arrive_x, state.arrive_y);
  if (stage == 7) spawn_tower_enemies(g_ram, true);
}

/* Short masked transitions. $80:899B fades out and $80:8979 fades in (X:
 * frames per step, Y: step). A seam fades out in four frames. With an
 * arrival point the fade-in is skipped, so the screen stays blank until X
 * stands at the arrival; AfterFrame then fades in. */
static void fade_out_hook(CpuState *cpu, uint32_t pc) {
  (void)pc;
  if (!MmxMetroidActive() || state.pending == MMX_METROID_IDLE) return;
  cpu->X = 1; cpu->Y = 4;
}
static void fade_in_hook(CpuState *cpu, uint32_t pc) {
  if (!MmxMetroidActive() || state.pending != MMX_METROID_LOADING) return;
  if (state.arrive_x) { interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x8994); return; }
  cpu->X = 1; cpu->Y = 4;
}
/* $80:9A4E: READY. (The camera's scroll-in from above, $80:99C6, stays: it
 * spawns the enemies as it passes, and the screen is still blank.) */
static void ready_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  if (MmxMetroidActive() && state.pending == MMX_METROID_LOADING) g_ram[0x1ce8] = 0;
}

static bool hooks_registered;
void MmxMetroidHostFrame(void) {
  if (!MmxMetroidActive()) return;
  /* Idempotent: mod activation may rebuild the shared hook table. */
  bool ok = interp_bridge_add_pre_opcode_hook(0x009562, flow_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009a6a, gameplay_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x00e68e, checkpoint_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009a00, spawn_point_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009ceb, spawn_point_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x0181f9, spawn_point_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009be9, password_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009df8, camera_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009e20, graphics_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x00899b, fade_out_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x008979, fade_in_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x009a4e, ready_hook);
  ok &= interp_bridge_add_pre_opcode_hook(0x0099ed, spawned_hook);
  if (!ok && !hooks_registered) fprintf(stderr, "[mmx-metroid] native hook registration failed\n");
  hooks_registered = true;
  if (!save_checked) read_save();
  if (backup_pending) { backup_pending = false; backup_save(); saved_valid = false; }
  /* Write after progress, unlocks or the station change; explored screens
   * alone are batched. Never mid-load, from a replay or online. */
  if (state.phase != MMX_METROID_PLAYING || state.pending != MMX_METROID_IDLE || SnesReplaySessionPlaying() ||
      MmxNetplayActive()) return;
  if (write_cooldown) --write_cooldown;
  SaveImage now;
  capture(&now, g_ram);
  bool progress = memcmp(now.progress, written.progress, sizeof(now.progress)) || now.unlocked != written.unlocked ||
      now.station_stage != written.station_stage || now.station_x != written.station_x ||
      now.station_y != written.station_y || now.station_side != written.station_side ||
      now.waypoints != written.waypoints || now.upgrades != written.upgrades ||
      now.drops_used != written.drops_used || now.climbs_used != written.climbs_used || !saved_valid;
  bool explored = memcmp(now.visited, written.visited, sizeof(now.visited)) != 0;
  if (progress || (explored && !write_cooldown)) { write_save(&now); write_cooldown = 600; }
}

/* ----------------------------------------------------------- per frame -- */

uint16_t MmxMetroidFilterInput(uint16_t input) {
  if (!MmxMetroidActive()) return input;
  state.raw_input = input;
  state.swallow &= input; /* A consumed button stays consumed until released. */
  return (uint16_t)(input & ~state.swallow & ~PAD_SELECT);
}

/* $1F24: the pause menu. $1F7F: a scripted sequence (the ending's ride
 * through the Highway) that stops reading the pad. */
static bool level_running(const uint8_t *r) {
  return r[0xd1] == 2 && r[0xd2] == 4 && r[0xd3] == 4 && r[0xba9] == 2 && !r[0x1f7f];
}
static bool in_gameplay(const uint8_t *r) { return level_running(r) && !r[0x1f24]; }
/* HP ($0BCF low bits) is 0 from the fatal hit on, through the death
 * animation, while the level still runs: X is gone and his position
 * means nothing. */
static bool x_alive(const uint8_t *r) { return (r[0xbcf] & 0x7f) != 0; }
static void world_point(unsigned stage, unsigned x, unsigned y, int *wx, int *wy) {
  unsigned room = MmxMetroidRoomIndex(stage, x, y);
  if (room == MMX_METROID_NONE) room = state.room;
  const MmxMetroidRoom *m = room < ROOM_COUNT && rooms[room].stage == stage ? rooms + room : NULL;
  *wx = (m ? m->ox : 0) + (int)x; *wy = (m ? m->oy : 0) + (int)y;
}
static void open_map(const uint8_t *r, bool paused) {
  state.map_open = 1; state.map_paused = paused;
  int wx, wy;
  world_point(r[0x1f7a], word(r, 0xbad), word(r, 0xbb0), &wx, &wy);
  state.map_x = (int16_t)(wx / 16); state.map_y = (int16_t)(wy / 16);
}
static void map_tick(uint16_t in, uint16_t pressed) {
  if (pressed & (PAD_SELECT | PAD_START | PAD_B)) {
    state.map_open = 0; state.map_paused = 0; state.swallow |= in; return;
  }
  if (pressed & (PAD_L | PAD_R | PAD_Y | PAD_A)) state.map_zoom ^= 1;
  int step = state.map_zoom ? 6 : 12;
  if (in & PAD_LEFT) state.map_x = (int16_t)(state.map_x - step);
  if (in & PAD_RIGHT) state.map_x = (int16_t)(state.map_x + step);
  if (in & PAD_UP) state.map_y = (int16_t)(state.map_y - step);
  if (in & PAD_DOWN) state.map_y = (int16_t)(state.map_y + step);
  if (state.map_x < -700) state.map_x = -700;
  if (state.map_x > 1100) state.map_x = 1100;
  if (state.map_y < -900) state.map_y = -900;
  if (state.map_y > 700) state.map_y = 700;
}
/* ------------------------------------------------------------ waypoints -- */

/* A waypoint is found by standing on its pad. On a found pad, Up opens the
 * warp menu: Up and Down choose among the found waypoints (Left and Right
 * across the list's two columns), A, Y or Start
 * warps there, B, X or Select goes back. A warp is a masked load like a
 * seam's, landing X on the far pad. */
enum { HOME_WAYPOINT = 0 };
unsigned MmxMetroidWaypointCount(void) { return WAYPOINT_COUNT; }
const MmxMetroidWaypoint *MmxMetroidWaypointAt(unsigned i) { return i < WAYPOINT_COUNT ? waypoints + i : NULL; }
bool MmxMetroidWaypointFound(const MmxMetroidState *s, unsigned i) {
  return i < WAYPOINT_COUNT && (i == HOME_WAYPOINT || (s->waypoints >> i & 1));
}
/* $0BAA $2C: X pilots a Ride Armor ($81:8E7F). His position is then the
 * armor's, which stands 34 px above its floor, not his own 17. */
enum { ACTION_RIDE_ARMOR = 0x2c, RIDE_ARMOR_FEET = 34 };
bool MmxMetroidInRideArmor(const uint8_t *r) { return r[0xbaa] == ACTION_RIDE_ARMOR; }
unsigned MmxMetroidWaypointUnder(const uint8_t *r) {
  int feet = (int)word(r, 0xbb0) + (MmxMetroidInRideArmor(r) ? RIDE_ARMOR_FEET : 17);
  return waypoint_near(r[0x1f7a], (int)word(r, 0xbad), feet);
}
static unsigned next_found(unsigned from, int step) {
  unsigned i = from;
  for (unsigned n = 0; n < WAYPOINT_COUNT; ++n) {
    i = (unsigned)((int)i + WAYPOINT_COUNT + step) % WAYPOINT_COUNT;
    if (MmxMetroidWaypointFound(&state, i)) return i;
  }
  return from;
}
unsigned MmxMetroidWarpRows(const MmxMetroidState *s) {
  unsigned found = 0;
  for (unsigned i = 0; i < WAYPOINT_COUNT; ++i) found += MmxMetroidWaypointFound(s, i);
  return (found + 1) / 2;
}
/* Left and Right move between the menu's two columns, to the same row or the
 * second column's last. */
static unsigned across_found(unsigned from, bool right) {
  unsigned rank = 0, found = 0;
  for (unsigned i = 0; i < WAYPOINT_COUNT; ++i)
    if (MmxMetroidWaypointFound(&state, i)) { rank += i < from; ++found; }
  unsigned rows = MmxMetroidWarpRows(&state), want = rank;
  if (right && rank < rows && found > rows) want = rank + rows < found ? rank + rows : found - 1;
  if (!right && rank >= rows) want = rank - rows;
  for (unsigned i = 0, k = 0; i < WAYPOINT_COUNT; ++i)
    if (MmxMetroidWaypointFound(&state, i) && k++ == want) return i;
  return from;
}
static void warp_tick(const uint8_t *r, uint16_t in, uint16_t pressed) {
  unsigned pick = state.warp_menu - 1u;
  if (pressed & (PAD_B | PAD_X | PAD_SELECT)) {
    state.warp_menu = 0; state.swallow |= in; sound(g_ram, SFX_MENU); return;
  }
  if (pressed & PAD_UP) { pick = next_found(pick, -1); sound(g_ram, SFX_MENU); }
  if (pressed & PAD_DOWN) { pick = next_found(pick, +1); sound(g_ram, SFX_MENU); }
  if (pressed & (PAD_LEFT | PAD_RIGHT)) {
    unsigned to = across_found(pick, (pressed & PAD_RIGHT) != 0);
    if (to != pick) { pick = to; sound(g_ram, SFX_MENU); }
  }
  state.warp_menu = (uint8_t)(pick + 1);
  if (pressed & (PAD_A | PAD_Y | PAD_START)) {
    state.warp_menu = 0; state.swallow |= in;
    if (pick == MmxMetroidWaypointUnder(r)) { sound(g_ram, SFX_MENU); return; }
    state.pending = MMX_METROID_REQUESTED; state.warp_to = (uint8_t)(pick + 1);
    state.cross_side = state.near_seam = MMX_METROID_NONE;
    sound(g_ram, SFX_ARRIVE);
  }
}
/* Standing on a pad, or driving a Ride Armor onto it, finds it; Up on a
 * found one opens the menu. Not from the armor: Up and Jump step out of it. */
static bool pad_tick(uint8_t *r, uint16_t in, uint16_t pressed) {
  unsigned pad = MmxMetroidWaypointUnder(r);
  if (pad == MMX_METROID_NONE) return false;
  if (!MmxMetroidWaypointFound(&state, pad)) {
    state.waypoints |= (uint16_t)(1u << pad); state.warp_flash = 120; sound(r, SFX_ENERGY);
  }
  if (!(pressed & PAD_UP) || MmxMetroidInRideArmor(r)) return false;
  state.warp_menu = (uint8_t)(pad + 1); state.swallow |= in; state.near_seam = MMX_METROID_NONE;
  sound(r, SFX_MENU);
  return true;
}

/* ------------------------------------------------------------- upgrades -- */

/* X takes a pickup by touching it: his body (16 wide, 32 tall above his
 * feet) over the pickup, which hovers up to 32 px above its floor. */
enum { UPGRADE_NOTICE = 180 };
static void upgrades_tick(uint8_t *r) {
  unsigned stage = r[0x1f7a];
  int px = (int)word(r, 0xbad), feet = (int)word(r, 0xbb0) + 17;
  for (unsigned i = 0; i < UPGRADE_COUNT; ++i) {
    const MmxMetroidUpgrade *u = upgrades + i;
    if (u->stage != stage || (state.upgrades >> i & 1)) continue;
    if (abs(px - (int)u->x) > 14 || feet < (int)u->floor - 36 || feet > (int)u->floor + 4) continue;
    state.upgrades |= (uint8_t)(1u << i); state.upgrade_flash = UPGRADE_NOTICE;
    sound(r, SFX_ENERGY);
  }
}

static void prompt_tick(uint16_t in, uint16_t pressed) {
  if (pressed & (PAD_UP | PAD_DOWN | PAD_SELECT)) { state.choice ^= 1; sound(g_ram, SFX_MENU); }
  if (pressed & (PAD_START | PAD_A | PAD_B | PAD_Y)) {
    state.new_game = state.choice ? 1 : 2; state.phase = MMX_METROID_TITLE;
    state.swallow |= in; sound(g_ram, SFX_ARRIVE);
  }
}

/* A shot of the matching weapon reaching a sealed seam breaks it. All eight
 * boss weapons' shots use player projectile slots $1228..$1427, kind 6+n.
 * The barrier stands a step inside the room the seam leads out of. */
static int barrier_x(const MmxMetroidSide *d) { return (int)d->x - d->dir * 20; }
static bool shot_hits(const uint8_t *r, const MmxMetroidSide *d, unsigned weapon) {
  for (unsigned o = 0x1228; o < 0x1428; o += 64) {
    if (!r[o] || r[o + 10] != 6 + weapon) continue;
    int x = (int)word(r, o + 5), y = (int)word(r, o + 8);
    if (abs(x - barrier_x(d)) <= 20 && y >= (int)d->floor - 56 && y <= (int)d->floor + 4) return true;
  }
  return false;
}
static void seams_tick(uint8_t *r, uint16_t in) {
  unsigned stage = r[0x1f7a];
  int px = (int)word(r, 0xbad), feet = (int)word(r, 0xbb0) + 17;
  bool still = px == state.last_x && word(r, 0xbb0) == state.last_y;
  state.last_x = (uint16_t)px; state.last_y = (uint16_t)word(r, 0xbb0);
  unsigned here = state.room;
  unsigned near = MMX_METROID_NONE; int best = 1 << 30;
  bool pushed = false;
  for (unsigned i = 0; i < SIDE_COUNT; ++i) {
    const MmxMetroidSide *d = side_at(i);
    /* Doors of the room X is in: rooms of one stage may share an edge. */
    if (d->stage != stage || d->room != here) continue;
    unsigned seam = i / 2, lock = seams[seam].lock;
    bool open = MmxMetroidSeamOpen(&state, r, seam);
    if (!open && lock <= 8 && shot_hits(r, d, lock)) {
      state.unlocked |= (uint64_t)1 << seam;
      state.break_seam = (uint8_t)seam; state.break_timer = 48;
      sound(r, SFX_ENERGY); open = true;
    }
    int dx = abs(px - (int)d->x), dy = feet - (int)d->floor;
    if (dy < -96 || dy > 32) continue;
    if (dx <= 72 && dx < best) { best = dx; near = i; }
    bool toward = d->dir < 0 ? (in & PAD_LEFT) != 0 : (in & PAD_RIGHT) != 0;
    if (!open) {
      /* The barrier is solid: hold X clear of it (it is 24 wide, X 16). */
      int stop = barrier_x(d) - d->dir * 24;
      if ((d->dir < 0 && px < stop) || (d->dir > 0 && px > stop)) {
        put(r, 0xbad, (unsigned)stop);
        if (toward && !state.deny_timer) { sound(r, SFX_DENY); state.deny_timer = 60; }
      }
      continue;
    }
    /* At the edge, or held short of it by the camera's border or a wall
     * (the Factory's view stops 24 short of its edge) for a few frames. */
    bool at_edge = d->dir < 0 ? px <= (int)d->x + 14 : px >= (int)d->x - 14;
    bool close = d->dir < 0 ? px <= (int)d->x + 40 : px >= (int)d->x - 40;
    if (close && toward && still && dy >= -2 && dy <= 2) {
      pushed = true;
      if (state.pushing < 255) ++state.pushing;
    }
    if ((at_edge || (close && state.pushing >= 4)) && toward && !state.seam_cooldown) {
      state.pending = MMX_METROID_REQUESTED; state.cross_side = (uint8_t)(i ^ 1);
      state.near_seam = MMX_METROID_NONE; state.pushing = 0;
      return;
    }
  }
  if (!pushed) state.pushing = 0;
  state.near_seam = (uint8_t)near;
}
/* --------------------------------------------------------- drops, climbs -- */

unsigned MmxMetroidDropCount(void) { return DROP_COUNT; }
const MmxMetroidDrop *MmxMetroidDropAt(unsigned i) { return i < DROP_COUNT ? drops + i : NULL; }
unsigned MmxMetroidClimbCount(void) { return CLIMB_COUNT; }
const MmxMetroidClimb *MmxMetroidClimbAt(unsigned i) { return i < CLIMB_COUNT ? climbs + i : NULL; }
/* X dies once he falls 256 px below the view's top (y, his middle); over a
 * drop's pit he leaves a little before. */
enum { PIT_LINE = 236 };
static bool drops_tick(const uint8_t *r) {
  int px = (int)word(r, 0xbad), below = (int)word(r, 0xbb0) - (int)word(r, 0x1e50);
  if (below < PIT_LINE) return false;
  for (unsigned i = 0; i < DROP_COUNT; ++i) {
    const MmxMetroidDrop *d = drops + i;
    if (d->room != state.room || rooms[d->room].stage != r[0x1f7a] || px < d->x0 || px > d->x1) continue;
    state.pending = MMX_METROID_REQUESTED; state.warp_to = (uint8_t)(WARP_DROP + i);
    state.cross_side = state.near_seam = MMX_METROID_NONE;
    return true;
  }
  return false;
}
static bool climbs_tick(const uint8_t *r) {
  int px = (int)word(r, 0xbad), feet = (int)word(r, 0xbb0) + 17;
  for (unsigned i = 0; i < CLIMB_COUNT; ++i) {
    const MmxMetroidClimb *c = climbs + i;
    if (c->room != state.room || rooms[c->room].stage != r[0x1f7a] || px < c->x0 || px > c->x1 || feet > c->top) continue;
    state.pending = MMX_METROID_REQUESTED; state.warp_to = (uint8_t)(WARP_CLIMB + i);
    state.cross_side = state.near_seam = MMX_METROID_NONE;
    sound(g_ram, SFX_ARRIVE);
    return true;
  }
  return false;
}

/* X's room, from his position; a change of room without a seam (climbing
 * into Kuwanger's tower, the Mine's drop to its depths) shows the new name. */
static void track_room(const uint8_t *r) {
  unsigned room = MmxMetroidRoomIndex(r[0x1f7a], word(r, 0xbad), word(r, 0xbb0));
  if (room == MMX_METROID_NONE || room == state.room) return;
  if (state.room < ROOM_COUNT && strcmp(rooms[room].name, rooms[state.room].name)) state.banner = 150;
  state.room = (uint8_t)room;
}

bool MmxMetroidFrame(uint8_t *r) {
  if (!MmxMetroidActive()) return false;
  uint16_t in = state.raw_input, pressed = (uint16_t)(in & ~state.previous_input);
  state.previous_input = in;
  if (state.phase == MMX_METROID_CHOOSING) {
    prompt_tick(in, pressed);
    return state.phase == MMX_METROID_CHOOSING;
  }
  if (state.phase != MMX_METROID_PLAYING) return false;
  if (state.map_open) {
    map_tick(in, pressed);
    return true; /* The closing frame stays frozen too; play resumes next frame. */
  }
  if (state.warp_menu) {
    warp_tick(r, in, pressed);
    return true;
  }
  /* Select on the pause menu opens the map over it. */
  if (level_running(r) && r[0x1f24]) {
    state.near_seam = MMX_METROID_NONE;
    if ((pressed & PAD_SELECT) && state.pending == MMX_METROID_IDLE) {
      open_map(r, true); state.swallow |= in; sound(r, SFX_MENU); return true;
    }
    return false;
  }
  if (state.pending != MMX_METROID_IDLE || !in_gameplay(r)) { state.near_seam = MMX_METROID_NONE; return false; }
  if (pressed & PAD_SELECT) { open_map(r, false); state.swallow |= in; return true; }
  if (!x_alive(r)) { state.near_seam = MMX_METROID_NONE; return false; }
  track_room(r);
  track_borders(r, word(r, 0xbad), word(r, 0xbb0));
  upgrades_tick(r);
  if (pad_tick(r, in, pressed)) return true;
  if (drops_tick(r) || climbs_tick(r)) return false;
  seams_tick(r, in);
  return false;
}

bool MmxMetroidVisited(const MmxMetroidState *s, unsigned stage, unsigned x, unsigned y) {
  return stage < MMX_METROID_STAGES && x < 32 && y < 32 && (s->visited[stage][y * 4 + x / 8] >> (x & 7) & 1);
}
/* X has stood in one of the room's screens. A screen two rooms share (cut
 * mid-screen) counts for both. */
bool MmxMetroidRoomVisited(const MmxMetroidState *s, unsigned room) {
  if (room >= ROOM_COUNT) return false;
  const MmxMetroidRoom *m = rooms + room;
  for (unsigned y = m->y0 >> 8; y < (m->y1 + 255u) >> 8; ++y)
    for (unsigned x = m->x0 >> 8; x < (m->x1 + 255u) >> 8; ++x)
      if (MmxMetroidVisited(s, m->stage, x, y)) return true;
  return false;
}
bool MmxMetroidStageVisited(const MmxMetroidState *s, unsigned stage) {
  if (stage >= MMX_METROID_STAGES) return false;
  for (unsigned i = 0; i < 128; ++i) if (s->visited[stage][i]) return true;
  return false;
}
static void visit(unsigned stage, unsigned x, unsigned y) {
  if (stage < MMX_METROID_STAGES && x < 32 && y < 32) state.visited[stage][y * 4 + x / 8] |= (uint8_t)(1u << (x & 7));
}
static void arrived(unsigned x, unsigned y) {
  state.pending = MMX_METROID_IDLE; state.seam_cooldown = 20; state.banner = 150;
  state.station_stage = state.target_stage; state.station_cp = state.target_cp; state.station_side = state.arrive_side;
  state.station_x = (uint16_t)x; state.station_y = (uint16_t)y;
  state.arrive_cp = state.target_cp; state.room = MMX_METROID_NONE; state.warp_to = 0;
  if (state.station_side < SIDE_COUNT && side_at(state.station_side)->stage != state.station_stage)
    state.station_side = MMX_METROID_NONE;
}

/* Bit 7 of $0BD8 makes X invulnerable (the game sets it for a charged
 * Storm Tornado). It covers the beam-in, which enemies can otherwise hit,
 * and a moment after it: a hit during the beam-in would leave X without
 * floor collision. (Enemies spawned on the arrival point were removed
 * before the beam-in, see clear_arrival.) */
enum { ARRIVAL_GRACE = 40, INVULNERABLE = 0x80 };
static void grace_tick(uint8_t *r) {
  if (!state.grace) return;
  if (--state.grace) r[0xbd8] |= INVULNERABLE;
  else if (r[0xbd8] == INVULNERABLE) r[0xbd8] = 0;
}

/* The load has finished and X's beam is in the level. Move the beam over
 * the arrival point so it lands there; once it has touched down, end the
 * beam-in at once ($0BAA/$0BAB state, $0BFD/$0BD7 its timers) and face the
 * way X was walking. Ending it before the first floor contact would leave
 * X without floor collision. The screen stays blank meanwhile. Where the
 * floor beside a door slopes away, X stays where the beam touched down. */
static void land(uint8_t *r) {
  r[0xb3] = 0x80;
  r[0xbd8] |= INVULNERABLE;
  if (r[0xbaa] == 0x22 && r[0xbab] < 4) {
    /* The beam does not always catch the floor on its first pass (the
     * Factory's start): lift it back over the floor a few times, then let
     * it land on whatever is below; X is put on the floor after. */
    int y = (int)word(r, 0xbb0), drop = (int)state.arrive_y - 40;
    put(r, 0xbad, state.arrive_x);
    bool below = y > (int)state.arrive_y && state.beam_drops < 4;
    if (y < drop - 8 || below) { put(r, 0xbb0, (unsigned)drop); state.beam_drops += below; }
    return;
  }
  unsigned y = state.arrive_y, beam_y = word(r, 0xbb0);
  if (r[0xbaa] == 0x22 && beam_y > y && beam_y <= y + 20) y = beam_y;
  put(r, 0xbad, state.arrive_x); put(r, 0xbb0, y);
  r[0xbaa] = 0; r[0xbab] = 0; r[0xbfd] = 0; r[0xbd7] = 0;
  /* Facing: $0C11 bit 6 (right), from which X's sprite flip in $0BB9 is
   * set every frame. */
  if (state.arrive_facing == 1) { r[0xc11] |= 0x40; r[0xbb9] |= 0x40; }
  if (state.arrive_facing == 2) { r[0xc11] &= (uint8_t)~0x40; r[0xbb9] &= (uint8_t)~0x40; }
  memset(r + 0xbde, 0, 6); /* the pad mirrors still hold the last input before the load */
  state.fade_in = 1; state.grace = ARRIVAL_GRACE;
  bool drop = state.warp_to >= WARP_DROP && state.warp_to < WARP_DROP + DROP_COUNT;
  arrived(state.arrive_x, y);
  /* Out of a pit: X falls in from the view's top, or from under the ceiling
   * over the landing floor, onto that floor, the station a death returns to. */
  if (drop) {
    unsigned top = word(r, 0x1e50) + 24u, lift = y;
    while (lift >= top + 16 && !solid_at(r, r[0x1f7a], state.arrive_x - 6, lift - 32) &&
           !solid_at(r, r[0x1f7a], state.arrive_x + 6, lift - 32))
      lift -= 16;
    if (lift + 24 < y) put(r, 0xbb0, lift);
  }
}

/* Conduit Works' hall under the platform and the Thunder Slimer's arena show
 * BG2 in a mode of their own ($1E89 = $0C), with the Slimer, which is drawn
 * on BG2 and places itself by its scroll. The stage's switch by the ladder
 * (type 2 object $0D, $88:EBEE) sets it up as X goes down past y 768: it
 * hides BG2 ($C0 bit 1), has the BG2 loader ($80:E01C: mode 6, busy while
 * $1F27 is set) draw two screens of it, shows BG2 again and enters the mode
 * ($80:E008). A checkpoint always starts mode 2 ($80:E5F7), and the switch
 * is not spawned with the camera down there (and deletes itself east of
 * x $0C20), so an arrival there, at a station by CONTINUE or a death or
 * through a pit, does the same during the load. In mode 2 the Slimer flew
 * far off screen when it leapt to the ceiling. */
enum { SLIMER_HALL_X0 = 0x0b00, SLIMER_HALL_X1 = 0x0d00, SLIMER_HALL_Y = 0x0300, SLIMER_BG2_DONE = 3 };
static uint8_t slimer_bg2_step;
static void bg2_load(uint8_t *r) { /* $80:E01C */
  if (r[0x1e89] != 6) r[0x1e8b] = r[0x1e89];
  r[0x1e89] = 6; r[0x1e8a] = 0; r[0x1f27] = 6;
}
static void slimer_bg2_tick(uint8_t *r) {
  if (slimer_bg2_step == SLIMER_BG2_DONE || r[0x1f27]) return;
  switch (slimer_bg2_step) {
  case 0:
    if (state.pending != MMX_METROID_LOADING || state.target_stage != 6 || !state.arrive_x) return;
    if (state.arrive_x < SLIMER_HALL_X0 || state.arrive_x >= SLIMER_HALL_X1 || state.arrive_y < SLIMER_HALL_Y) {
      slimer_bg2_step = SLIMER_BG2_DONE;
      return;
    }
    put(r, 0x1e8d, 0); put(r, 0x1e90, 0x400); r[0xc0] &= (uint8_t)~2; bg2_load(r);
    break;
  case 1:
    put(r, 0x1e8d, 0x100); bg2_load(r);
    break;
  case 2:
    r[0xc0] |= 2; r[0x1e89] = r[0x1e9a] = 0x0c; r[0x1e88] = 0;
    break;
  }
  ++slimer_bg2_step;
}

/* X has just been hit for the last time. Death returns to the station, the
 * door X last came in by, unless X has since passed one of the stage's own
 * checkpoints in the room he died in; then the native respawn at that
 * checkpoint stands. The station's checkpoint is selected now, before the
 * respawn reads it, so its graphics load. Sigma's fortress keeps the native
 * checkpoints throughout. */
static void on_death(uint8_t *r) {
  unsigned stage = r[0x1f7a], cp = r[0x1f81];
  if (stage >= 9 || stage != state.station_stage) { state.respawn = 1; return; }
  bool native = cp != state.arrive_cp && cp < 4 && state.room < ROOM_COUNT && checkpoint_room[stage][cp] == state.room;
  if (native) { state.respawn = 1; return; }
  r[0x1f81] = state.station_cp; r[0x1f82] = 0;
  state.respawn = 2;
}

void MmxMetroidAfterFrame(uint8_t *r) {
  if (!MmxMetroidActive()) return;
  if (r[0xd1] != 2) {
    /* Title, attract demo or ending: the session is over. */
    if (state.phase == MMX_METROID_PLAYING) {
      state.phase = MMX_METROID_TITLE; state.pending = MMX_METROID_IDLE; state.map_open = 0;
      state.near_seam = state.cross_side = MMX_METROID_NONE;
    }
    return;
  }
  if (state.phase != MMX_METROID_PLAYING) return;
  ++state.frames;
  if (r[0x1f80] < 2) r[0x1f80] = 2; /* Lives are kept topped up: no game over. */
  if (state.break_timer) --state.break_timer;
  if (state.deny_timer) --state.deny_timer;
  if (state.banner) --state.banner;
  if (state.warp_flash) --state.warp_flash;
  if (state.upgrade_flash) --state.upgrade_flash;
  if (state.seam_cooldown && in_gameplay(r)) --state.seam_cooldown;
  if (r[0xd2] != 4) return;
  unsigned stage = r[0x1f7a];
  /* $D3=8/$A: the boss's victory and the beam out, also used when a
   * defeated boss's room sends X out. The fortress advances on these.
   * Latched on the first such frame: after the eighth Maverick the native
   * fortress reveal runs in $D3=$A with $1F7A already switched to 9. */
  if ((r[0xd3] == 8 || r[0xd3] == 10) && !state.cleared_stage) state.cleared_stage = (uint8_t)(stage + 1);
  if (stage == 7 && level_running(r) && (state.frames & 31) == 0 && !towers_present(r)) build_towers(r);
  if (stage != 6 || (state.pending == MMX_METROID_LOADING && r[0xd3] != 4)) slimer_bg2_step = 0;
  else slimer_bg2_tick(r);
  if (state.pending == MMX_METROID_LOADING && stage == state.target_stage && r[0xd3] == 4 && r[0xba9] == 2) {
    if (state.arrive_x) land(r);
    else arrived(word(r, 0xbad), word(r, 0xbb0));
  }
  if (state.pending == MMX_METROID_IDLE && r[0xd3] == 4) grace_tick(r);
  if (state.fade_in && state.pending == MMX_METROID_IDLE) {
    unsigned level = (r[0xb3] & 0x80) ? 0 : (r[0xb3] & 15);
    level = level + 3 > 15 ? 15 : level + 3;
    r[0xb3] = (uint8_t)level;
    if (level == 15) state.fade_in = 0;
  }
  /* X died: the level moves to $D3=6 on the fatal hit's frame. */
  bool dying = r[0xd1] == 2 && (r[0xd3] == 4 || r[0xd3] == 6) && r[0xba9] == 2 && !r[0x1f7f];
  if (dying && state.pending == MMX_METROID_IDLE && !x_alive(r) && !state.respawn) on_death(r);
  if (in_gameplay(r) && x_alive(r)) {
    track_room(r); track_borders(r, word(r, 0xbad), word(r, 0xbb0));
    if (stage == 7 && state.pending == MMX_METROID_IDLE) spawn_tower_enemies(r, false);
  } else {
    clamping = false;
  }
  if (r[0xd3] == 4 && r[0xba9] == 2) visit(stage, word(r, 0xbad) >> 8, word(r, 0xbb0) >> 8);
}
