#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Metroidvania mode: one connected world, a labyrinth of rooms. Every native
 * stage is cut into rooms, and the rooms of all stages are rearranged on one
 * map, joined at seams: walking off a room's edge carries X into the room
 * that adjoins it on the map, already walking. Towers built from Boomer
 * Kuwanger's outer face join the rooms vertically; the Central Tower, below
 * the face, is where a new game begins. Boss weapons break the barriers that
 * seal seams. Waypoint pads, one in each tower and one in each region, warp
 * X between those he has found. A host-drawn map records explored screens;
 * the Maverick Radar, a pickup at the foot of the Far West Tower, marks the
 * bosses left on it, and the Item Radar, at the west end of the Sunken Wreck,
 * the items left. All state that affects the guest lives in MmxMetroidState, which snapshots
 * carry. */

enum {
  MMX_METROID_STAGES = 13,
  MMX_METROID_STATE_VERSION = 4,
  MMX_METROID_NONE = 0xff,
};

typedef enum MmxMetroidPhase {
  MMX_METROID_TITLE = 0,    /* outside a session (boot, title, ending) */
  MMX_METROID_CHOOSING = 1, /* continue / new game prompt, guest frozen */
  MMX_METROID_PLAYING = 2,
} MmxMetroidPhase;

typedef enum MmxMetroidPending {
  MMX_METROID_IDLE = 0,
  MMX_METROID_REQUESTED = 1, /* a seam was crossed or a warp chosen; the next gameplay tick leaves */
  MMX_METROID_LOADING = 2,   /* the next region is loading */
} MmxMetroidPending;

typedef struct MmxMetroidState {
  uint8_t version, phase, pending, choice;           /* choice: prompt cursor, 0 continue */
  uint8_t target_stage, target_cp, arrive_facing, cleared_stage; /* facing: 0 native, 1 right, 2 left; cleared: stage+1 */
  uint8_t map_open, map_zoom, near_seam, break_seam; /* seam sides: seam*2+side */
  uint8_t break_timer, deny_timer, new_game, banner; /* banner: room title timer */
  uint8_t map_paused, fade_in, station_stage, station_cp; /* map_paused: opened from the pause menu */
  uint8_t seam_cooldown, cross_side, borders_held, pushing; /* cross_side: the side a crossing arrives at;
                                                     pushing: frames X has pushed, blocked, toward a seam */
  uint8_t station_side, arrive_side, respawn, room;  /* sides as above or NONE; respawn: 2 after a death that
                                                     returns to the station; room: X's room or NONE */
  uint8_t beam_drops, arrive_cp, grace, warp_menu;   /* beam_drops: times the arrival beam was lifted back
                                                     over the floor; arrive_cp: the checkpoint X arrived with;
                                                     grace: frames X stays invulnerable after an arrival;
                                                     warp_menu: 0 closed, else 1 + the chosen waypoint */
  uint64_t unlocked;                                 /* broken barriers, one bit per seam */
  uint16_t stock_borders[8];                         /* the native camera borders, kept while a tower's apply */
  uint16_t raw_input, previous_input, swallow;
  uint16_t arrive_x, arrive_y;                       /* where X lands after the load; 0: native spawn */
  uint16_t station_x, station_y;                     /* continue and respawn point: the last arrival */
  uint16_t last_x, last_y;                           /* X's position at the previous tick */
  int16_t map_x, map_y;                              /* map view center, world px / 16 */
  uint16_t waypoints;                                /* waypoints found, one bit each */
  uint32_t frames;
  uint8_t visited[MMX_METROID_STAGES][128];          /* 32x32 screens per stage */
  uint8_t warp_to, warp_flash, upgrades, upgrade_flash; /* warp_to: 1 + the waypoint a requested warp goes
                                                     to, 0 none, or $40 + a drop, $80 + a climb (a drop's
                                                     stays set while it loads); warp_flash: frames of the
                                                     "found" notice;
                                                     upgrades: the mod's own pickups owned, one bit each;
                                                     upgrade_flash: frames of a pickup's notice */
  uint32_t drops_used, climbs_used;                  /* the drops and climbs X has been through, one bit each;
                                                     the map draws only these. Version 4 added them: a
                                                     version 3 state is the same layout without them. */
} MmxMetroidState;

/* Session configuration (manifest options); not part of the snapshot. */
typedef enum MmxMetroidMapButton { MMX_METROID_MAP_SELECT = 0, MMX_METROID_MAP_LR = 1 } MmxMetroidMapButton;
void MmxMetroidSetEnabled(bool enabled);
void MmxMetroidConfigure(MmxMetroidMapButton button, bool reveal_map);
bool MmxMetroidEnabled(void);
bool MmxMetroidActive(void);
void MmxMetroidReset(void);
/* Console reset: back to the title, keeping the mod's configuration. */
void MmxMetroidClearSession(void);

/* Frame integration. FilterInput runs before NMI polls the pad; Frame runs
 * before the guest frame and returns true while the guest must stay frozen
 * (map, prompt); AfterFrame runs after it. */
uint16_t MmxMetroidFilterInput(uint16_t input);
bool MmxMetroidFrame(uint8_t *ram);
void MmxMetroidAfterFrame(uint8_t *ram);
/* Host side, before each simulated frame: registers native hooks and writes
 * the save file when progress changed. */
void MmxMetroidHostFrame(void);

MmxMetroidState MmxMetroidGetState(void);
bool MmxMetroidValidState(const MmxMetroidState *state);
void MmxMetroidSetState(const MmxMetroidState *state);

/* Overlay: barriers, waypoints, hints, the map, the warp menu and the
 * continue prompt. `ram` is the renderer's latched copy, matching the frame
 * being drawn. */
void MmxMetroidDraw(uint32_t *out, int width, int extra, const uint8_t *ram, bool stage);

/* World description, shared by the logic and the drawing. */
typedef enum MmxMetroidRoomKind {
  MMX_METROID_ROOM_NATIVE = 0, /* part of a native stage; the camera stays inside it */
  MMX_METROID_ROOM_SHAFT = 1,  /* a tower built in stage 7 */
  MMX_METROID_ROOM_BRIDGE = 2, /* a door's corridor to a tower; drawn on the map only */
  MMX_METROID_ROOM_FREE = 3,   /* a whole native area with its own camera: Kuwanger's tower, the fortress */
} MmxMetroidRoomKind;
typedef struct MmxMetroidRoom {
  uint8_t stage, kind;
  uint16_t x0, y0, x1, y1;  /* the rectangle in stage pixels, on screen boundaries */
  int32_t ox, oy;           /* world position of the stage's origin, pixels */
  uint32_t color;
  const char *name, *region;
} MmxMetroidRoom;
typedef struct MmxMetroidSide {
  uint8_t stage, cp, room; /* cp: the checkpoint whose graphics an arrival uses */
  int8_t dir;              /* the way X walks to leave: -1 west, +1 east */
  uint16_t x, floor;       /* the seam line and the floor surface beside it */
  uint16_t cam[4];         /* arrival camera borders: left, right, top, bottom; all 0: as loaded */
} MmxMetroidSide;
typedef struct MmxMetroidSeam {
  MmxMetroidSide side[2];
  uint8_t lock;            /* 0 open, 1..8 boss weapon, 9 all eight bosses */
  uint8_t height;          /* the doorway above the floor, pixels: the lower side's opening up to its first solid
                              metatile, at most 128 (a crossing reaches X's feet 96 above the floor, plus X) */
} MmxMetroidSeam;
/* A waypoint pad, standing on the floor at x. A warp there loads its stage at
 * the checkpoint whose camera suits the spot. */
typedef struct MmxMetroidWaypoint {
  uint8_t stage, cp, room;
  uint16_t x, floor;
  uint16_t cam[4]; /* arrival camera borders, as a seam side's; all 0: the checkpoint's */
} MmxMetroidWaypoint;
/* A pit that leads down into a room beneath it on the map. When X falls out of
 * the view's bottom over the pit, he drops into that room instead of dying,
 * landing straight below where he fell, kept to the landing strip. */
typedef struct MmxMetroidDrop {
  uint8_t room;             /* the room the pit is in */
  uint16_t x0, x1;          /* the pit's span in stage pixels */
  uint8_t stage, cp, to;    /* where X lands: stage, the checkpoint whose graphics suit, room */
  uint16_t lx0, lx1, floor; /* the landing strip: floor at `floor` from lx0 to lx1 */
  uint16_t cam[4];          /* arrival camera borders, as a seam side's; all 0: the checkpoint's */
} MmxMetroidDrop;
/* A way back up out of the top of a room that a pit drops into: a ladder or a
 * wall to kick up. When X's feet climb to `top` within x0..x1 he arrives in the
 * room above, beside its pit. */
typedef struct MmxMetroidClimb {
  uint8_t room;             /* the room climbed out of */
  uint16_t x0, x1, top;     /* the climb's columns, and the height X's feet reach to leave */
  uint8_t stage, cp, to;    /* the room above */
  uint8_t facing;           /* 1 right, 2 left */
  uint16_t x, floor;        /* where X arrives there */
  uint16_t cam[4];          /* arrival camera borders; all 0: the checkpoint's */
  uint8_t ladder;           /* 1 a ladder, 0 a wall to kick up */
} MmxMetroidClimb;
unsigned MmxMetroidDropCount(void);
const MmxMetroidDrop *MmxMetroidDropAt(unsigned index);
unsigned MmxMetroidClimbCount(void);
const MmxMetroidClimb *MmxMetroidClimbAt(unsigned index);
/* Whether X has stood on any screen of a room. */
bool MmxMetroidRoomVisited(const MmxMetroidState *s, unsigned room);
typedef struct MmxMetroidItem {
  uint8_t stage, kind, mask; /* kind: 1 heart, 2 sub tank, 3 armor, 4 secret */
  uint16_t x, y;
} MmxMetroidItem;
/* A pickup of the mod's own, standing on the floor at x; X owns it once he
 * touches it. */
typedef struct MmxMetroidUpgrade {
  uint8_t stage, room;
  uint16_t x, floor;
  const char *name, *effect; /* the notice shown on pickup */
} MmxMetroidUpgrade;
enum {
  MMX_METROID_UPGRADE_RADAR = 0,      /* the Maverick Radar: the map marks the bosses left */
  MMX_METROID_UPGRADE_ITEM_RADAR = 1, /* the Item Radar: the map shows every item left, seen or not */
};
/* A boss the radar marks on the map, at its boss room (stage pixels).
 * weapon: the Maverick's weapon number, which defeating it awards; for
 * Sigma, MMX_METROID_LOCK_ALL: marked at the fortress door once all eight
 * Mavericks are down. */
typedef struct MmxMetroidBoss {
  uint8_t weapon, stage;
  uint16_t x, y;
  const char *name;
} MmxMetroidBoss;
enum { MMX_METROID_LOCK_ALL = 9 };
unsigned MmxMetroidSeamCount(void);
const MmxMetroidSeam *MmxMetroidSeamAt(unsigned index);
bool MmxMetroidSeamOpen(const MmxMetroidState *s, const uint8_t *ram, unsigned seam);
unsigned MmxMetroidRoomCount(void);
const MmxMetroidRoom *MmxMetroidRoomAt(unsigned index);
/* The room holding a stage position, or MMX_METROID_NONE. */
unsigned MmxMetroidRoomIndex(unsigned stage, unsigned x, unsigned y);
/* Whether screen (x, y) of the room's stage is part of the room on the map. */
bool MmxMetroidRoomScreen(unsigned room, unsigned x, unsigned y);
/* Screens of a stage's layout row that X can never stand on, which the map
 * leaves out: bit x for layout column x. */
uint32_t MmxMetroidHiddenScreens(unsigned stage, unsigned row);
/* The name and color of the room holding a stage position. */
const char *MmxMetroidRegionName(unsigned stage, unsigned x, unsigned y, uint32_t *color);
unsigned MmxMetroidWaypointCount(void);
const MmxMetroidWaypoint *MmxMetroidWaypointAt(unsigned index);
/* The Central Tower's waypoint counts as found from the start. */
bool MmxMetroidWaypointFound(const MmxMetroidState *s, unsigned index);
/* The waypoint X stands on, or MMX_METROID_NONE. Driving a Ride Armor onto
 * a pad counts. */
unsigned MmxMetroidWaypointUnder(const uint8_t *ram);
/* X pilots a Ride Armor. Pads are found from it, but the warp menu waits
 * until he steps out (Up and Jump leave the armor). */
bool MmxMetroidInRideArmor(const uint8_t *ram);
/* The warp menu lists the waypoints found in two columns, down the first
 * column and then the second: the rows in a column. */
unsigned MmxMetroidWarpRows(const MmxMetroidState *s);
unsigned MmxMetroidItemCount(void);
const MmxMetroidItem *MmxMetroidItemAt(unsigned index);
bool MmxMetroidItemOwned(const uint8_t *ram, const MmxMetroidItem *item);
unsigned MmxMetroidUpgradeCount(void);
const MmxMetroidUpgrade *MmxMetroidUpgradeAt(unsigned index);
bool MmxMetroidUpgradeOwned(const MmxMetroidState *s, unsigned index);
/* Whether the map shows a pickup at a stage position (an item, or a pickup of
 * the mod's own): with the Reveal option or the Item Radar always, otherwise
 * once X has seen its screen. */
bool MmxMetroidMapShowsPickup(const MmxMetroidState *s, unsigned stage, unsigned x, unsigned y);
/* Whether the map draws a drop's or a climb's dashed line: with the Reveal
 * option always, otherwise once X has been through it. */
bool MmxMetroidMapShowsDrop(const MmxMetroidState *s, unsigned index);
bool MmxMetroidMapShowsClimb(const MmxMetroidState *s, unsigned index);
unsigned MmxMetroidBossCount(void);
const MmxMetroidBoss *MmxMetroidBossAt(unsigned index);
/* Whether the radar marks the boss now: a Maverick not yet defeated, or
 * Sigma once all eight are. */
bool MmxMetroidBossMarked(const uint8_t *ram, const MmxMetroidBoss *boss);
const char *MmxMetroidWeaponName(unsigned weapon);
const char *MmxMetroidBarrierName(unsigned lock);
unsigned MmxMetroidBossesDefeated(const uint8_t *ram);
bool MmxMetroidRevealMap(void);
bool MmxMetroidSaveAvailable(uint32_t *frames, unsigned *bosses, unsigned *items);
bool MmxMetroidVisited(const MmxMetroidState *s, unsigned stage, unsigned x, unsigned y);
bool MmxMetroidStageVisited(const MmxMetroidState *s, unsigned stage);
/* The ROM supplies stage layouts for the map. */
void MmxMetroidSetRom(const uint8_t *rom, size_t size);
const uint8_t *MmxMetroidRom(size_t *size); /* without a copier header; NULL before SetRom */
bool MmxMetroidScreenExists(unsigned stage, unsigned x, unsigned y);
/* Where a new game begins, for tests. */
void MmxMetroidStartPoint(unsigned *stage, unsigned *x, unsigned *y);
/* Tests: the screen slots the towers took at the last build of stage 7. */
unsigned MmxMetroidTowerSlots(void);
/* The enemies the mod places in the towers (Ladder Yadders on their ladders,
 * Jammingers in the open), from the last build of stage 7. */
typedef struct MmxMetroidTowerEnemy { uint16_t x, y; uint8_t id, tower; } MmxMetroidTowerEnemy;
unsigned MmxMetroidTowerEnemyCount(void);
const MmxMetroidTowerEnemy *MmxMetroidTowerEnemyAt(unsigned index);
/* The RAM byte ($7E bank) that is set while a tower enemy is in play. */
unsigned MmxMetroidTowerEnemyFlag(unsigned index);
