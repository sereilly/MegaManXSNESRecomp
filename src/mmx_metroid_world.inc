/* The world of Metroidvania mode: rooms, the seams that join them, and the
 * towers built into stage 7. Laid out on a world grid of 256-pixel screens;
 * see docs/metroidvania.md. Rooms of a native stage are rectangles of its own
 * level, cut at screen boundaries where the floor is flat. */

static const MmxMetroidRoom rooms[] = {
  { 7, MMX_METROID_ROOM_SHAFT ,  1536,  2816,  1792,  7936,      0,      0, 0xFFE8E070u, "CENTRAL TOWER", "CENTRAL TOWER"}, /* 0 */
  { 7, MMX_METROID_ROOM_SHAFT ,  2816,  2816,  3072,  4352,   2304,      0, 0xFFE8E070u, "MIDDLE SPIRE", "CENTRAL TOWER"}, /* 1 */
  { 7, MMX_METROID_ROOM_SHAFT ,  3328,  1280,  3584,  2048,   2816,   -256, 0xFFE8E070u, "NORTH SPIRE", "CENTRAL TOWER"}, /* 2 */
  { 7, MMX_METROID_ROOM_SHAFT ,  3840,  5376,  4096,  7168,   3072,      0, 0xFFE8E070u, "SOUTH SPIRE", "CENTRAL TOWER"}, /* 3 */
  { 7, MMX_METROID_ROOM_SHAFT ,  4352,  5376,  4608,  7680,  -5632,    768, 0xFFE8E070u, "WEST SPIRE", "CENTRAL TOWER"}, /* 4 */
  { 7, MMX_METROID_ROOM_SHAFT ,  2304,   256,  2560,  7936,   8960,   -256, 0xFFE8E070u, "EAST TOWER", "CENTRAL TOWER"}, /* 5 */
  { 7, MMX_METROID_ROOM_BRIDGE,  2048,   256,  2304,   512,   8960,   -256, 0xFFE8E070u, "EAST TOWER", "CENTRAL TOWER"}, /* 6 */
  { 7, MMX_METROID_ROOM_BRIDGE,  2048,  3328,  2304,  3584,   8960,   -256, 0xFFE8E070u, "EAST TOWER", "CENTRAL TOWER"}, /* 7 */
  { 7, MMX_METROID_ROOM_FREE  ,     0,     0,  2048,  6144,      0,      0, 0xFFC870E8u, "SKY TOWER", "SKY TOWER"}, /* 8 */
  { 8, MMX_METROID_ROOM_NATIVE,     0,  1024,  1536,  1280,   1792,   2240, 0xFFA8ECFFu, "SNOWFIELD GATE", "SNOW FIELD"}, /* 9 */
  { 8, MMX_METROID_ROOM_NATIVE,  1536,   512,  3328,  1536,   1792,   2240, 0xFFA8ECFFu, "ICE CAVERN", "SNOW FIELD"}, /* 10 */
  { 8, MMX_METROID_ROOM_NATIVE,  3328,     0,  5632,  1024,   2048,   3648, 0xFFA8ECFFu, "FROST RIDGE", "SNOW FIELD"}, /* 11 */
  { 8, MMX_METROID_ROOM_NATIVE,  5632,     0,  7936,  1024,   2048,   3648, 0xFFA8ECFFu, "PENGUIN GLACIER", "SNOW FIELD"}, /* 12 */
  { 6, MMX_METROID_ROOM_NATIVE,     0,     0,  2560,  1280,   1792,   4624, 0xFFF0D040u, "GENERATOR HALL", "POWER PLANT"}, /* 13 */
  { 6, MMX_METROID_ROOM_NATIVE,  2560,     0,  5120,  1280,   1792,   4624, 0xFFF0D040u, "CONDUIT WORKS", "POWER PLANT"}, /* 14 */
  { 6, MMX_METROID_ROOM_NATIVE,  5120,     0,  7936,  1280,   2048,   4864, 0xFFF0D040u, "MANDRILL CORE", "POWER PLANT"}, /* 15 */
  { 3, MMX_METROID_ROOM_NATIVE,     0,     0,  2304,  1024,   7168,   6720, 0xFFD89858u, "QUARRY RIM", "MINE"}, /* 16 */
  { 3, MMX_METROID_ROOM_NATIVE,  2304,     0,  4096,  1024,   7168,   6720, 0xFFD89858u, "ORE CHUTE", "MINE"}, /* 17 */
  { 3, MMX_METROID_ROOM_NATIVE,  4096,   512,  8192,  2048,   7424,   5648, 0xFFD89858u, "MINECART RUN", "MINE"}, /* 18 */
  { 4, MMX_METROID_ROOM_NATIVE,     0,     0,  2304,  1024,  -5632,   7952, 0xFFFF7848u, "SCRAP YARD", "FACTORY"}, /* 19 */
  { 4, MMX_METROID_ROOM_NATIVE,  2304,     0,  4352,  1024,  -5632,   7952, 0xFFFF7848u, "FURNACE LINE", "FACTORY"}, /* 20 */
  { 4, MMX_METROID_ROOM_NATIVE,  4352,     0,  5632,  1024,  -2560,   7408, 0xFFFF7848u, "SMELTER BRIDGE", "FACTORY"}, /* 21 */
  { 4, MMX_METROID_ROOM_NATIVE,  5632,     0,  8192,  1024,  -2560,   7408, 0xFFFF7848u, "MAMMOTH FOUNDRY", "FACTORY"}, /* 22 */
  { 2, MMX_METROID_ROOM_NATIVE,     0,     0,  2048,  1536,   1792,    960, 0xFF58D468u, "JUNGLE EDGE", "JUNGLE"}, /* 23 */
  { 2, MMX_METROID_ROOM_NATIVE,  2048,     0,  4352,  1536,   1792,    960, 0xFF58D468u, "WATERFALL CAVE", "JUNGLE"}, /* 24 */
  { 2, MMX_METROID_ROOM_NATIVE,  4352,     0,  6400,  1536,   7168,     80, 0xFF58D468u, "THORN CANOPY", "JUNGLE"}, /* 25 */
  { 2, MMX_METROID_ROOM_NATIVE,  6400,     0,  8192,  1536,   7168,     80, 0xFF58D468u, "CHAMELEON GROVE", "JUNGLE"}, /* 26 */
  { 5, MMX_METROID_ROOM_NATIVE,     0,     0,  1792,  1792,   6400,     48, 0xFF80C0FFu, "AIRPORT TERMINAL", "AIRPORT"}, /* 27 */
  { 5, MMX_METROID_ROOM_NATIVE,  1792,     0,  4608,  1792,   6400,     48, 0xFF80C0FFu, "RUNWAY", "AIRPORT"}, /* 28 */
  { 5, MMX_METROID_ROOM_NATIVE,  4608,     0,  7424,  1792,   6912,   1936, 0xFF80C0FFu, "EAGLE AIRSHIP", "AIRPORT"}, /* 29 */
  { 1, MMX_METROID_ROOM_NATIVE,     0,     0,  3584,  1280,   5376,   2560, 0xFF4C8CFFu, "SHALLOWS", "OCEAN"}, /* 30 */
  { 1, MMX_METROID_ROOM_NATIVE,  3584,     0,  5632,  1280,   5376,   2560, 0xFF4C8CFFu, "SUNKEN WRECK", "OCEAN"}, /* 31 */
  { 1, MMX_METROID_ROOM_NATIVE,  5632,     0,  7680,  1280,   5888,   2768, 0xFF4C8CFFu, "OCTOPUS DEEP", "OCEAN"}, /* 32 */
  { 0, MMX_METROID_ROOM_NATIVE,     0,     0,  2048,   768,  -5888,   5920, 0xFFB8C0D0u, "HIGHWAY RAMP", "CENTRAL HIGHWAY"}, /* 33 */
  { 0, MMX_METROID_ROOM_NATIVE,  2048,     0,  4608,   768,  -5888,   5920, 0xFFB8C0D0u, "BROKEN OVERPASS", "CENTRAL HIGHWAY"}, /* 34 */
  { 0, MMX_METROID_ROOM_NATIVE,  4608,     0,  7168,   768,  -5632,   6784, 0xFFB8C0D0u, "HIGHWAY END", "CENTRAL HIGHWAY"}, /* 35 */
  { 3, MMX_METROID_ROOM_NATIVE,     0,  2048,  5376,  2816,   5376,   6416, 0xFFD89858u, "ARMADILLO DEPTHS", "MINE"}, /* 36 */
  { 9, MMX_METROID_ROOM_FREE  ,     0,     0,  8192,  8192,   1792,  -1776, 0xFFA898C0u, "SIGMA FORTRESS", "SIGMA FORTRESS"}, /* 37 */
  {10, MMX_METROID_ROOM_FREE  ,     0,     0,  8192,  8192,   7680,  -3056, 0xFFA898C0u, "SIGMA FORTRESS", "SIGMA FORTRESS"}, /* 38 */
  {11, MMX_METROID_ROOM_FREE  ,     0,     0,  8192,  8192,  13056,  -3824, 0xFFA898C0u, "SIGMA FORTRESS", "SIGMA FORTRESS"}, /* 39 */
  {12, MMX_METROID_ROOM_FREE  ,     0,     0,  8192,  8192,  17664,  -4848, 0xFFA898C0u, "SIGMA FORTRESS", "SIGMA FORTRESS"}, /* 40 */
  /* Added after the layout script: the Far West Tower joins the west ends of
   * the Highway Ramp and the Scrap Yard, the starts of their stages. Its rows
   * keep the West Spire's face phases, one row lower, so most of its screens
   * share the West Spire's slots. The Scrap Yard's door is a screen east of
   * the Highway Ramp's, so a bridge reaches it on the map. */
  { 7, MMX_METROID_ROOM_SHAFT ,  4864,  5376,  5120,  8192, -11008,    784, 0xFFE8E070u, "FAR WEST TOWER", "CENTRAL TOWER"}, /* 41 */
  { 7, MMX_METROID_ROOM_BRIDGE,  5120,  7680,  5376,  7936, -11008,    784, 0xFFE8E070u, "FAR WEST TOWER", "CENTRAL TOWER"}, /* 42 */
};
enum { ROOM_COUNT = sizeof(rooms) / sizeof(*rooms) };

#define SIDE(st, cp, room, dir, x, fl, l, r, t, b) {(st), (cp), (room), (dir), (x), (fl), {(l), (r), (t), (b)}}
static const MmxMetroidSeam seams[] = {
  {{SIDE(7, 1, 0, +1, 1792, 3440, 0, 0, 0, 0), SIDE(8, 0, 9, -1, 0, 1200, 0, 2560, 1024, 1024)}, 0, 128}, /* CT-P1 */
  {{SIDE(8, 0, 9, +1, 1536, 1152, 0, 2560, 1024, 1024), SIDE(8, 0, 10, -1, 1536, 1152, 0, 2560, 1024, 1024)}, 0, 128}, /* P1-P2 */
  {{SIDE(8, 0, 10, +1, 3328, 640, 2304, 7168, 512, 512), SIDE(7, 1, 1, -1, 2816, 2992, 0, 0, 0, 0)}, 0, 48}, /* P2-S1 */
  {{SIDE(7, 1, 1, +1, 3072, 4288, 0, 0, 0, 0), SIDE(8, 0, 11, -1, 3328, 640, 2304, 7168, 512, 512)}, 0, 112}, /* S1-P3 */
  {{SIDE(8, 1, 11, +1, 5632, 576, 2304, 7168, 256, 768), SIDE(8, 1, 12, -1, 5632, 576, 2304, 7168, 256, 768)}, 0, 128}, /* P3-P4 */
  /* The face doors arrive with the borders X has on the face above its
   * camera triggers (the face floor's zone sets the top to 0; climbing past
   * y 1696 sets the left to 1280): the face's column and the one west of
   * it, so X can walk through the doorway at y 944 into the Sky Tower. */
  {{SIDE(7, 1, 8, +1, 1792, 1648, 1280, 1536, 0, 2560), SIDE(2, 0, 23, -1, 0, 688, 0, 7424, 512, 512)}, 7, 128}, /* FACE-J1 */
  {{SIDE(2, 0, 23, +1, 2048, 736, 0, 7424, 512, 528), SIDE(2, 0, 24, -1, 2048, 736, 0, 7424, 512, 528)}, 0, 128}, /* J1-J2 */
  {{SIDE(2, 0, 24, +1, 4352, 320, 0, 7424, 256, 528), SIDE(7, 1, 2, -1, 3328, 1456, 0, 0, 0, 0)}, 0, 48}, /* J2-S2 */
  {{SIDE(7, 1, 2, +1, 3584, 2000, 0, 0, 0, 0), SIDE(5, 0, 27, -1, 0, 1696, 0, 6400, 1536, 1536)}, 0, 48}, /* S2-E1 */
  {{SIDE(5, 0, 27, +1, 1792, 928, 0, 6400, 0, 799), SIDE(5, 0, 28, -1, 1792, 928, 0, 6400, 0, 799)}, 0, 128}, /* E1-E2 */
  {{SIDE(5, 1, 28, +1, 4608, 224, 0, 6400, 0, 287), SIDE(7, 1, 5, -1, 2304, 464, 0, 0, 0, 0)}, 0, 48}, /* E2-S5 */
  {{SIDE(7, 1, 5, +1, 2560, 656, 0, 0, 0, 0), SIDE(2, 0, 25, -1, 4352, 320, 0, 7424, 256, 528)}, 0, 128}, /* S5-J3 */
  {{SIDE(2, 1, 25, +1, 6400, 464, 0, 7424, 256, 272), SIDE(2, 1, 26, -1, 6400, 464, 0, 7424, 256, 272)}, 0, 128}, /* J3-J4 */
  {{SIDE(7, 1, 5, +1, 2560, 2416, 0, 0, 0, 0), SIDE(5, 1, 29, -1, 4608, 224, 0, 6400, 0, 287)}, 2, 128}, /* S5-E3 */
  {{SIDE(7, 1, 1, +1, 3072, 2992, 0, 0, 0, 0), SIDE(1, 0, 30, -1, 0, 432, 16, 6912, 287, 287)}, 5, 128}, /* S1-O1 */
  {{SIDE(1, 0, 30, +1, 3584, 592, 16, 6912, 287, 543), SIDE(1, 0, 31, -1, 3584, 592, 16, 6912, 287, 543)}, 0, 128}, /* O1-O2 */
  /* Not checkpoint 1's left border (4032), which would hold X east of it:
   * see checkpoint_cams. */
  {{SIDE(1, 1, 31, +1, 5632, 704, 16, 6912, 287, 543), SIDE(7, 1, 5, -1, 2304, 3536, 0, 0, 0, 0)}, 5, 48}, /* O2-S5 */
  {{SIDE(7, 1, 5, +1, 2560, 3728, 0, 0, 0, 0), SIDE(1, 1, 32, -1, 5632, 704, 4032, 6912, 287, 543)}, 5, 128}, /* S5-O3 */
  {{SIDE(7, 1, 0, +1, 1792, 5552, 0, 0, 0, 0), SIDE(6, 0, 13, -1, 0, 928, 0, 2816, 512, 768)}, 8, 112}, /* CT-M1 */
  {{SIDE(6, 0, 13, +1, 2560, 672, 0, 2816, 512, 512), SIDE(6, 0, 14, -1, 2560, 672, 0, 2816, 512, 512)}, 0, 128}, /* M1-M2 */
  {{SIDE(6, 1, 14, +1, 5120, 944, 2816, 5376, 768, 1024), SIDE(7, 1, 3, -1, 3840, 5568, 0, 0, 0, 0)}, 0, 48}, /* M2-S3 */
  {{SIDE(7, 1, 3, +1, 4096, 5808, 0, 0, 0, 0), SIDE(6, 1, 15, -1, 5120, 944, 2816, 5376, 768, 1024)}, 8, 112}, /* S3-M3 */
  {{SIDE(7, 1, 3, +1, 4096, 7104, 0, 0, 0, 0), SIDE(3, 0, 16, -1, 0, 384, 0, 7936, 256, 512)}, 6, 128}, /* S3-A1 */
  {{SIDE(3, 0, 16, +1, 2304, 672, 0, 7936, 512, 512), SIDE(3, 0, 17, -1, 2304, 672, 0, 7936, 512, 512)}, 0, 128}, /* A1-A2 */
  {{SIDE(3, 0, 17, +1, 4096, 896, 0, 7936, 768, 768), SIDE(7, 1, 5, -1, 2304, 7888, 0, 0, 0, 0)}, 6, 48}, /* A2-S5 */
  {{SIDE(7, 1, 5, +1, 2560, 6800, 0, 0, 0, 0), SIDE(3, 0, 18, -1, 4096, 896, 0, 7936, 768, 768)}, 6, 96}, /* S5-A3 */
  {{SIDE(0, 1, 34, +1, 4608, 336, 0, 6912, 256, 256), SIDE(7, 1, 4, -1, 4352, 5488, 0, 0, 0, 0)}, 0, 48}, /* H2-S4 */
  {{SIDE(0, 0, 33, +1, 2048, 368, 0, 6912, 256, 256), SIDE(0, 0, 34, -1, 2048, 368, 0, 6912, 256, 256)}, 0, 128}, /* H1-H2 */
  {{SIDE(7, 1, 4, +1, 4608, 6352, 0, 0, 0, 0), SIDE(0, 1, 35, -1, 4608, 336, 0, 6912, 256, 256)}, 0, 128}, /* S4-H3 */
  {{SIDE(0, 2, 35, +1, 7168, 448, 0, 6912, 256, 256), SIDE(7, 1, 0, -1, 1536, 7088, 0, 0, 0, 0)}, 0, 48}, /* H3-CT */
  {{SIDE(4, 1, 20, +1, 4352, 416, 16, 7168, 256, 287), SIDE(7, 1, 4, -1, 4352, 7600, 0, 0, 0, 0)}, 3, 48}, /* F2-S4 */
  {{SIDE(4, 0, 19, +1, 2304, 960, 16, 7168, 512, 799), SIDE(4, 0, 20, -1, 2304, 960, 16, 7168, 512, 799)}, 0, 112}, /* F1-F2 */
  {{SIDE(7, 1, 0, +1, 1792, 7824, 0, 0, 0, 0), SIDE(4, 1, 21, -1, 4352, 416, 16, 7168, 256, 287)}, 3, 128}, /* CT-F3 */
  {{SIDE(4, 1, 21, +1, 5632, 704, 16, 7168, 256, 543), SIDE(4, 1, 22, -1, 5632, 704, 16, 7168, 256, 543)}, 0, 64}, /* F3-F4 */
  {{SIDE(7, 1, 8, +1, 1792, 704, 1280, 1536, 0, 2560), SIDE(9, 0, 37, -1, 0, 2480, 0, 0, 0, 0)}, 9, 128}, /* FACE-SIGMA, as FACE-J1 */
  /* The Far West Tower's doors, after the fortress's so that saved seam and
   * side numbers keep their meaning. */
  {{SIDE(0, 0, 33, -1, 0, 384, 0, 6912, 256, 256), SIDE(7, 1, 41, +1, 5120, 5520, 0, 0, 0, 0)}, 0, 128}, /* H1-S6 */
  {{SIDE(4, 0, 19, -1, 0, 688, 16, 7168, 512, 799), SIDE(7, 1, 41, +1, 5120, 7856, 0, 0, 0, 0)}, 2, 128}, /* F1-S6 */
};
#undef SIDE
enum { SEAM_COUNT = sizeof(seams) / sizeof(*seams), SIDE_COUNT = SEAM_COUNT * 2 };

/* Towers in stage 7: room, layout column, top and bottom screen rows, the
 * face pattern's phase at the top, and whether a cap closes the top. Each
 * runs from its highest door to its lowest (the Central Tower up to the face
 * floor, the Far West Tower down to its base and the radar): a roof closes
 * the top over the door, and the lowest door's girder is the base's deck. */
static const Tower towers[] = {
  {0, 6, 11, 30, 0, 0}, /* CENTRAL TOWER */
  {1, 11, 11, 16, 4, 1}, /* MIDDLE SPIRE */
  {2, 13, 5, 7, 4, 1}, /* NORTH SPIRE */
  {3, 15, 21, 27, 3, 1}, /* SOUTH SPIRE */
  {4, 17, 21, 29, 2, 1}, /* WEST SPIRE */
  {5, 9, 1, 30, 0, 1}, /* EAST TOWER */
  {41, 19, 21, 31, 1, 1}, /* FAR WEST TOWER */
};
enum { TOWER_COUNT = sizeof(towers) / sizeof(*towers) };
/* Each tower's backgrounds, by bands down from its top, so that no two look
 * alike: the Central Tower keeps the face's sky. */
static const TowerLook tower_looks[TOWER_COUNT] = {
  {32, "S"},      /* CENTRAL TOWER */
  {32, "E"},      /* MIDDLE SPIRE */
  {32, "F"},      /* NORTH SPIRE */
  {3, "SE"},      /* SOUTH SPIRE */
  {4, "FS"},      /* WEST SPIRE */
  {4, "SESFSE"},  /* EAST TOWER */
  {5, "EF"},      /* FAR WEST TOWER */
};
/* Exits: tower, screen row, girder metatile row, west side. */
static const TowerExit tower_exits[] = {
  {0, 13, 7, 0},
  {0, 21, 11, 0},
  {0, 27, 11, 1},
  {0, 30, 9, 0},
  {1, 11, 11, 1},
  {1, 16, 12, 0},
  {1, 11, 11, 0},
  {2, 5, 11, 1},
  {2, 7, 13, 0},
  {3, 21, 12, 1},
  {3, 22, 11, 0},
  {3, 27, 12, 0},
  {4, 21, 7, 1},
  {4, 24, 13, 0},
  {4, 29, 11, 1},
  {5, 1, 13, 1},
  {5, 2, 9, 0},
  {5, 9, 7, 0},
  {5, 13, 13, 1},
  {5, 14, 9, 0},
  {5, 30, 13, 1},
  {5, 26, 9, 0},
  {6, 21, 9, 0},  /* the Highway Ramp */
  {6, 30, 11, 0}, /* the Scrap Yard */
};
enum { TOWER_EXITS = sizeof(tower_exits) / sizeof(*tower_exits) };
/* Exits on Kuwanger's outer face (column 6): screen row, girder row, and the
 * column of a ladder down to the girder below. The fortress girder's ladder
 * comes down onto the face's top girder (y 1104) at that girder's own ladder
 * top, so the face's last ladder climbs on up to the fortress door. */
static const FaceExit face_exits[] = {{6, 7, 0}, {2, 12, 11}};

/* After a Maverick: the side a boss room's entry leads out to, by stage. */
static const uint8_t boss_return[MMX_METROID_STAGES] = {255, 34, 24, 50, 66, 26, 42, 255, 8, 255, 255, 255, 255};
/* Passages: native ground below a stage's doors that runs from one room into
 * the next. There no room's camera clamp applies: the stage's own borders
 * hold, widened left and right to at least the passage's camera borders.
 * Shot down, Launch Octopus's Cruiziler sinks through the seabed of the
 * Sunken Wreck at its east end and opens a shaft into the Utuboros den under
 * the Octopus Deep. The heart tank lies at the den's far end, and nothing
 * else leads in. A room's camera would stop at the room's edge, holding X in
 * the shaft. A seam cannot join the two either: the hole closes when the
 * stage reloads.
 * Chill Penguin's stage runs on two floors where Frost Ridge meets the
 * Penguin Glacier. The door between them stands on the upper one, a pillar
 * over the rock that roofs the lower floor, and nothing climbs from the lower
 * floor to it. The lower floor, the stage's own way on, goes east under it:
 * over a pit, a post and a dip in the Penguin Glacier, then up a wall X kicks
 * up onto the glacier's upper floor. Frost Ridge's camera stopped X at its
 * edge, which was a wall he could not see.
 * Stage, the rectangle in stage pixels (X's middle), and the left and right
 * borders the passage widens the camera to (see widen_borders). */
static const Passage passages[] = {
  /* The den, from the foot of the shaft's east wall. X climbs that wall to
   * the seabed (the west wall's top is a spike pit), so the shaft itself keeps
   * the Sunken Wreck's camera, which shows all of it. The wall's top is the
   * ledge before the Sunken Wreck's east door: while that door is sealed, its
   * barrier holds X off the ledge until he shoots it from the shaft. The den
   * leads only back into the shaft, so the camera widens to the den itself. */
  {1, 5600, 768, 6400, 1280, 5600, 6144},
  /* Frost Ridge's lower floor, its last screen and the Penguin Glacier's
   * first, under the rock (X's middle is at 704 or lower there only under
   * it). Both ways out lead on, so the camera widens to checkpoint 1's
   * borders, which no camera zone between changes. */
  {8, 5376, 704, 5888, 1024, 2304, 7168},
};
enum { PASSAGE_COUNT = sizeof(passages) / sizeof(*passages) };

/* Native checkpoints whose own camera borders shut off part of the room they
 * stand in, where nothing in the stage moves those borders back, and the
 * borders every load and respawn at them takes instead (left, right, top,
 * bottom). Launch Octopus's mid-stage checkpoint (x 4160) holds the left
 * border at 4032, so a restart there could not go back; no camera zone in the
 * Sunken Wreck sets the left border, and the room reaches west to 3584, where
 * the door to the Shallows and the Item Radar are. Its waypoint uses this
 * checkpoint, as do deaths past it. The room clamp cuts these borders to the
 * room. */
static const struct { uint8_t stage, cp; uint16_t cam[4]; } checkpoint_cams[] = {
  {1, 1, {16, 6912, 287, 543}}, /* the Sunken Wreck, as the Shallows' door has it */
};
enum { CHECKPOINT_CAMS = sizeof(checkpoint_cams) / sizeof(*checkpoint_cams) };

/* The room each native checkpoint stands in, by stage. */
static const uint8_t checkpoint_room[9][4] = {{33, 34, 35, 255}, {30, 31, 32, 255}, {23, 25, 26, 255}, {16, 18, 36, 255}, {19, 20, 22, 255}, {27, 28, 29, 255}, {13, 14, 15, 255}, {8, 8, 8, 255}, {9, 11, 12, 255}};

/* Waypoints: one in each tower, one at each region's mid-stage checkpoint,
 * and the Sky Tower's on the way to Kuwanger's door. New ones go last, so
 * saved waypoint bits keep their meaning; there is room for sixteen. */
static const MmxMetroidWaypoint waypoints[] = {
  {7, 1, 0, 1624, 5552}, /* CENTRAL TOWER */
  {7, 1, 1, 2920, 2992}, /* MIDDLE SPIRE */
  {7, 1, 2, 3432, 1456}, /* NORTH SPIRE */
  {7, 1, 3, 3960, 6352}, /* SOUTH SPIRE */
  {7, 1, 4, 4472, 6608}, /* WEST SPIRE */
  {7, 1, 5, 2424, 3536}, /* EAST TOWER */
  {0, 1, 34, 3648, 400}, /* BROKEN OVERPASS */
  {8, 1, 11, 4630, 944}, /* FROST RIDGE */
  {2, 1, 25, 4544, 352}, /* THORN CANOPY */
  {5, 1, 28, 3446, 672}, /* RUNWAY */
  {1, 1, 31, 4138, 704}, /* SUNKEN WRECK */
  {6, 1, 14, 3472, 848}, /* CONDUIT WORKS */
  {3, 1, 18, 7968, 1376}, /* MINECART RUN */
  {4, 1, 20, 4272, 384}, /* FURNACE LINE */
  {7, 1, 41, 5096, 8128}, /* FAR WEST TOWER, on its base beside the radar */
  /* SKY TOWER: the floor of the screen west of the face's top, where X turns
   * up toward Kuwanger's door; flat from x 1312 to the face. The face's
   * checkpoint holds the camera to the face floor, so the pad brings the
   * borders X has there walking in from the face: the face's column and the
   * one west of it, from the stage's top down to the face floor. */
  {7, 1, 8, 1408, 944, {1280, 1536, 0, 2560}},
};
enum { WAYPOINT_COUNT = sizeof(waypoints) / sizeof(*waypoints) };

/* The mod's own pickups: the Maverick Radar, on the Far West Tower's base,
 * west of the ladders that come down to it; the Item Radar, on the sandy rise
 * in the Sunken Wreck's westmost screen, a few steps east of the door from
 * the Shallows (the rise's top is flat from x 3648 to 3711). New ones go
 * last, so saved upgrade bits keep their meaning. */
static const MmxMetroidUpgrade upgrades[] = {
  {7, 41, 4920, 8128, "MAVERICK RADAR", "MAVERICKS SHOWN ON MAP"},
  {1, 31, 3680, 576, "ITEM RADAR", "ITEMS SHOWN ON MAP"},
};
enum { UPGRADE_COUNT = sizeof(upgrades) / sizeof(*upgrades) };

/* Where the radar marks each boss: the middle of a Maverick's boss room, the
 * screen past its second shutter (object type 0, ID 7, subID bit 7); Storm
 * Eagle's, which has no shutter, is the airship's top deck. Sigma's is the
 * fortress door on Kuwanger's face. */
static const MmxMetroidBoss bosses[] = {
  {8, 8, 7808, 352, "PENGUIN"},
  {6, 6, 7552, 832, "MANDRILL"},
  {3, 3, 5248, 2624, "ARMADILLO"},
  {4, 4, 7808, 608, "MAMMOTH"},
  {7, 7, 1920, 48, "KUWANGER"},
  {2, 2, 8064, 368, "CHAMELEON"},
  {5, 5, 7040, 176, "EAGLE"},
  {1, 1, 7552, 640, "OCTOPUS"},
  {MMX_METROID_LOCK_ALL, 7, 1776, 680, "SIGMA"},
};
enum { BOSS_COUNT = sizeof(bosses) / sizeof(*bosses) };

/* Screens the map leaves out: screens of a room's rectangle in its stage's
 * layout that X can never stand on. Most are solid rock or wall; the rest are
 * pockets no opening leads to (shutters and the fortress's opening walls count
 * as openings), and in stage 7 the first half of Kuwanger's own stage: the
 * Sky Tower is entered on the face, and the face floor's opening into the
 * shaft beside it lies behind a one-way camera trigger (zone 7 sets the left
 * border to the face's column and nothing sets it back). Found by filling
 * each room's open space, two metatiles tall, from its doors, checkpoints,
 * waypoints, items and boss. Two areas are kept: the middle of Storm Eagle's
 * airship, which X reaches across empty sky on its platforms, and the
 * Cruiziler's shaft below the Sunken Wreck (see passages), whose seabed is
 * still whole when the stage loads. Stage, layout row,
 * then a bit per layout column. */
static const struct { uint8_t stage, row; uint32_t columns; } hidden_screens[] = {
  { 1,  3, 0x03100000u},
  { 1,  4, 0x00100000u},
  { 2,  1, 0x00000080u},
  { 2,  2, 0x000E0000u},
  { 2,  3, 0x00080090u},
  { 2,  4, 0x00080000u},
  { 2,  5, 0x000800FFu},
  { 3,  0, 0x00000002u},
  { 3,  2, 0x00030803u},
  { 3,  3, 0x01040200u},
  { 3,  4, 0x02010000u},
  { 3,  5, 0x00800000u},
  { 3,  8, 0x0000FFFDu},
  { 3,  9, 0x00080000u},
  { 3, 10, 0x0000C000u},
  { 4,  2, 0x00000400u},
  { 4,  3, 0x00010081u},
  { 5,  1, 0x000C0000u},
  { 5,  3, 0x00004000u},
  { 6,  3, 0x00020020u},
  { 6,  4, 0x0010C001u},
  { 7,  4, 0x00000020u},
  { 7,  5, 0x00000020u},
  { 7,  6, 0x00000020u},
  { 7,  7, 0x00000020u},
  { 7,  8, 0x00000020u},
  { 7,  9, 0x00000020u},
  { 7, 10, 0x00000020u},
  { 7, 11, 0x00000020u},
  { 7, 12, 0x00000020u},
  { 7, 13, 0x00000020u},
  { 7, 14, 0x00000020u},
  { 7, 15, 0x00000020u},
  { 7, 16, 0x00000020u},
  { 7, 17, 0x00000030u},
  { 7, 18, 0x00000010u},
  { 7, 19, 0x0000001Eu},
  { 7, 20, 0x0000001Fu},
  { 7, 21, 0x00000001u},
  { 7, 22, 0x00000001u},
  { 7, 23, 0x00000001u},
  { 8,  2, 0x10010000u},
  { 8,  3, 0x00002000u},
  { 8,  4, 0x00000100u},
  { 9,  4, 0x00004000u},
  { 9,  6, 0x00000040u},
  { 9,  8, 0x00000080u},
  {10,  5, 0x00000010u},
};
enum { HIDDEN_ROWS = sizeof(hidden_screens) / sizeof(*hidden_screens) };

/* Drops: pits that lead down into the room beneath them on the map instead of
 * killing X. Each lands on a flat strip below the pit (X's middle kept to
 * lx0..lx1), clear of spikes. No drop leads into a Maverick's room, nor past
 * a lock to one: the Eagle Airship's, Thorn Canopy's and the Snow's high pits
 * (over Storm Eagle's sea, Chameleon's grove and Mandrill's core) kill as
 * before. Every room a drop lands in can be climbed out of, back up to the
 * room the drop leaves (see climbs), so a death there never strands X.
 * The Jungle's drops land in the Snow, a walk from the towers. Both of the Ice
 * Cavern's pits land in Conduit Works' upper hall, the second beside the
 * ladder down, with the stage's own right border (2816), as its doors have.
 * The Thunder Slimer below needs X to come down that ladder: a camera further
 * east spawns it while X is still above, and the gate it shuts behind him
 * under the platform then shuts him out. And the hall below shows BG2, which
 * the Slimer is drawn on and places itself by, only once the stage's switch
 * by the ladder has set it up as X goes down (type 2 object $0D, $88:EBEE);
 * landing there directly left BG2 the upper hall's background, which flung
 * the Slimer far off screen mid-fight. (Stations there, from older saves, now
 * set BG2 up on arrival: slimer_bg2_tick in mmx_metroid.c.) */
static const MmxMetroidDrop drops[] = {
  {27, 416, 671, 1, 0, 30, 1452, 1491, 480, {16, 6912, 287, 543}},   /* AIRPORT TERMINAL's first shaft -> SHALLOWS */
  {27, 1216, 1279, 1, 0, 30, 2348, 2419, 688, {16, 6912, 287, 543}}, /* AIRPORT TERMINAL's roof gap -> SHALLOWS */
  {28, 2048, 2367, 1, 0, 30, 2908, 3219, 672, {16, 6912, 287, 543}}, /* RUNWAY, west of its tower -> SHALLOWS */
  {28, 2528, 3199, 1, 0, 31, 3788, 3891, 624, {16, 6912, 287, 543}}, /* RUNWAY, east of its tower -> SUNKEN WRECK */
  {33, 800, 831, 4, 0, 19, 444, 600, 640, {16, 7168, 512, 799}},     /* HIGHWAY RAMP -> SCRAP YARD's conveyor */
  {33, 1312, 1343, 4, 0, 19, 1068, 1139, 704, {16, 7168, 512, 799}}, /* HIGHWAY RAMP -> SCRAP YARD */
  {34, 2336, 2383, 4, 0, 19, 2092, 2291, 960, {16, 7168, 512, 799}}, /* BROKEN OVERPASS -> SCRAP YARD's foot */
  {34, 3712, 3775, 4, 1, 20, 3468, 3731, 640, {16, 7168, 512, 799}}, /* BROKEN OVERPASS -> FURNACE LINE */
  {34, 4000, 4063, 4, 1, 20, 3756, 3923, 736, {16, 7168, 512, 799}}, /* BROKEN OVERPASS -> FURNACE LINE */
  {34, 4256, 4511, 4, 1, 20, 4044, 4211, 672, {16, 7168, 512, 799}}, /* BROKEN OVERPASS -> FURNACE LINE */
  {10, 2848, 2895, 6, 1, 14, 2860, 2899, 640, {2560, 2816, 512, 512}}, /* ICE CAVERN -> CONDUIT WORKS' upper hall */
  {10, 3008, 3231, 6, 1, 14, 2980, 3000, 704, {2560, 2816, 512, 512}}, /* ICE CAVERN -> CONDUIT WORKS' ladder down */
  {15, 6384, 7023, 3, 0, 16, 1164, 1811, 672, {0, 7936, 512, 512}},   /* MANDRILL CORE -> QUARRY RIM */
  {23, 1344, 1391, 8, 0, 9, 1164, 1363, 1200, {0, 2560, 1024, 1024}}, /* JUNGLE EDGE -> SNOWFIELD GATE */
};
enum { DROP_COUNT = sizeof(drops) / sizeof(*drops) };

/* Climbs: the ways back up out of the rooms the drops land in, each to the
 * pit's own room, arriving beside the pit. A wall X kicks up (a natural one,
 * or a rock pillar hanging from above, clear of the floor so it blocks
 * nothing), or a ladder up through the ceiling. X leaves once his feet pass
 * `top`, out of the view's top, where a jump alone never reaches. The new
 * pillars and ladders are in level_edits. */
static const MmxMetroidClimb climbs[] = {
  {30, 1224, 1304, 288, 5, 0, 27, 1, 384, 1696, {0, 6400, 1536, 1536}, 0},  /* SHALLOWS' pillar -> AIRPORT TERMINAL */
  {31, 4832, 4863, 280, 5, 1, 28, 2, 3480, 672, {0, 0, 0, 0}, 0},           /* SUNKEN WRECK's mast -> RUNWAY */
  {19, 640, 656, 528, 0, 0, 33, 1, 760, 384, {0, 6912, 256, 256}, 1},       /* SCRAP YARD's ladder -> HIGHWAY RAMP */
  {20, 3592, 3608, 528, 0, 1, 34, 1, 3808, 400, {0, 6912, 256, 256}, 1},    /* FURNACE LINE's ladder -> BROKEN OVERPASS */
  {14, 2856, 2872, 528, 8, 0, 10, 2, 2816, 688, {2304, 7168, 512, 512}, 1}, /* CONDUIT WORKS' ladder -> ICE CAVERN */
  {16, 1440, 1470, 532, 6, 2, 15, 1, 6360, 976, {5120, 7680, 768, 768}, 0},           /* QUARRY RIM's shaft -> MANDRILL CORE */
};
enum { CLIMB_COUNT = sizeof(climbs) / sizeof(*climbs) };

/* The climbs' pillars, ladders and openings, written into the stages' levels
 * on every load: stage, x, y (metatile aligned), width and height in
 * metatiles, the metatile (another for odd metatile rows, 0: the same), and a
 * top row's (0: none). */
#define EDIT(st, x, y, w, h, mt, alt, top) {(st), (x), (y), (w), (h), (mt), (alt), (top)}
static const LevelEdit level_edits[] = {
  /* The Shallows' pillar: the mound's rock, hanging into the view's top over
   * its eastern shelf, 48 px over the floor. */
  EDIT(1, 1248, 256, 1, 5, 0x028, 0x02a, 0),
  EDIT(1, 1264, 256, 1, 5, 0x029, 0x02b, 0),
  /* The Factory's ladders, up through the Scrap Yard's roof from the end of
   * the conveyor its drop lands on (beside the gap down to the molten floor),
   * and into the dark over a Furnace Line platform. */
  EDIT(4, 624, 512, 1, 8, 0x1e5, 0, 0x1e1), EDIT(4, 640, 512, 1, 8, 0x1e6, 0, 0x1e2),
  EDIT(4, 656, 512, 1, 8, 0x1e7, 0, 0x1e3),
  EDIT(4, 3584, 512, 1, 8, 0x1e5, 0, 0x1e1), EDIT(4, 3600, 512, 1, 8, 0x1e6, 0, 0x1e2),
  EDIT(4, 3616, 512, 1, 8, 0x1e7, 0, 0x1e3),
  /* The Power Plant's, up through the upper hall's ceiling over the floor
   * the Ice Cavern's first pit drops onto. */
  EDIT(6, 2848, 512, 1, 8, 0x03e, 0, 0x037), EDIT(6, 2864, 512, 1, 8, 0x03f, 0, 0x038),
  EDIT(6, 2880, 512, 1, 8, 0x040, 0, 0x039),
  /* The Quarry Rim's: rock hanging from the ceiling to 48 px over the floor,
   * and a gap in the ceiling east of it. */
  EDIT(3, 1424, 544, 1, 5, 0x05e, 0, 0),
  EDIT(3, 1440, 512, 2, 2, 0x000, 0, 0),
};
#undef EDIT
enum { LEVEL_EDIT_COUNT = sizeof(level_edits) / sizeof(*level_edits) };
