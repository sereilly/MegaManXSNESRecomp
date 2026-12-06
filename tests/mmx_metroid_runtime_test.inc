/* ROM-backed checks for Metroidvania mode: a new game in the Central Tower,
 * every seam of the room labyrinth crossed both ways, climbing the towers,
 * the Mine's drop between two of its rooms, pits that drop into the rooms
 * beneath them and the ladders and walls that climb back, the towers'
 * enemies, the Cruiziler's shaft from the
 * Sunken Wreck down into the den under the Octopus Deep, Frost Ridge's lower
 * floor on under its door into the Penguin Glacier, sealed barriers,
 * arrivals inside a zone line's stretch (Storm Eagle's hovering platforms),
 * the Maverick Radar and the Item Radar, the map from play and from the pause
 * menu, snapshots, saves,
 * deaths in a tower and in a room, and the boss return. */
#include "mmx_metroid.h"
static MmxMetroidState mt_state(void) { return MmxMetroidGetState(); }
static bool mt_playing(void) {
  return g_ram[0xd1] == 2 && g_ram[0xd2] == 4 && g_ram[0xd3] == 4 && g_ram[0xba9] == 2 &&
      mt_state().pending == MMX_METROID_IDLE;
}
static bool mt_wait(unsigned limit) {
  for (unsigned t = 0; t < limit; ++t) { frame(0); if (mt_playing()) return true; }
  return false;
}
static void mt_idle(int n) { for (int t = 0; t < n; ++t) frame(0); }
static bool mt_near(unsigned a, unsigned want, unsigned slack) { return abs((int)mv_word(a) - (int)want) <= (int)slack; }
/* Stand X on a floor and let the camera catch up. */
static void mt_place(unsigned x, unsigned floor) {
  put16(0xbad, x); put16(0xbb0, floor - 17);
  unsigned still = 0, last = 0;
  for (int t = 0; t < 600 && still < 6; ++t) {
    frame(0);
    unsigned cam = mv_word(0x1e4d) << 16 | mv_word(0x1e50);
    still = cam == last ? still + 1 : 0; last = cam;
  }
}
static bool mt_save_file(char *path, size_t n) {
  const char *dir = getenv("MMX_METROIDVANIA_SAVE_DIR");
  snprintf(path, n, "%s/mmx-metroidvania.sav", dir ? dir : ".");
  FILE *f = fopen(path, "rb"); if (!f) return false; fclose(f); return true;
}
/* Walk toward a seam until it is crossed, then wait for the next region.
 * The arrival is a step inside the other side, facing the way X walked. */
/* X stands at a door's floor line, or a little below it where the floor
 * slopes away from the door. */
static bool mt_floor_near(unsigned y) {
  unsigned py = mv_word(0xbb0);
  return py + 2 >= y && py <= y + 20;
}
static bool mt_cross(int dir, unsigned stage, unsigned x, unsigned y, const char *bmp) {
  uint16_t pad = dir > 0 ? SNES_PAD_RIGHT : SNES_PAD_LEFT;
  for (int t = 0; t < 600 && mt_state().pending == MMX_METROID_IDLE; ++t) frame(pad);
  if (mt_state().pending == MMX_METROID_IDLE) { mv_status("  no crossing"); return false; }
  unsigned frames = 0;
  for (; frames < 1500 && !mt_playing(); ++frames) {
    frame(0);
    if (bmp && frames == 3) { char p[96]; snprintf(p, sizeof p, "%s-mid.bmp", bmp); mv_bmp(p); }
  }
  bool facing = dir > 0 ? (g_ram[0xbb9] & 0x40) != 0 : (g_ram[0xbb9] & 0x40) == 0;
  printf("  crossing took %u frames\n", frames);
  mt_idle(12);
  mv_status("  crossed");
  if (bmp) { char p[96]; snprintf(p, sizeof p, "%s.bmp", bmp); mv_bmp(p); }
  return mt_playing() && g_ram[0x1f7a] == stage && mt_near(0xbad, x, 2) && mt_floor_near(y) && facing;
}
static void mt_walk_to(int x) {
  for (int t = 0; t < 600; ++t) {
    int px = (int)mv_word(0xbad);
    if (abs(px - x) <= 2) break;
    frame(px < x ? SNES_PAD_RIGHT : SNES_PAD_LEFT);
  }
  mt_idle(4);
}
/* The loaded stage's metatile at a level position. */
static unsigned mt_tile(unsigned x, unsigned y) {
  unsigned screen = g_ram[0xe800 + (y >> 8) * 32 + (x >> 8)];
  unsigned a = 0x2000 + screen * 512 + (((y >> 4) & 15) * 16 + ((x >> 4) & 15)) * 2;
  return g_ram[a] | g_ram[a + 1] << 8;
}
/* Whether the loaded stage's metatile at a level position is solid:
 * collision class $30 and up, from $86:8EE0 + stage*3 (water and ladders are
 * lower). -1 without a ROM. */
static int mt_class(unsigned stage, unsigned x, unsigned y) {
  size_t n = 0;
  const uint8_t *rom = MmxMetroidRom(&n);
  size_t dir = 0x30ee0 + stage * 3u;
  if (!rom || dir + 3 > n) return -1;
  uint32_t table = rom[dir] | rom[dir + 1] << 8 | (uint32_t)rom[dir + 2] << 16;
  size_t at = ((table >> 16) & 0x7f) * 0x8000u + (table & 0x7fff) + mt_tile(x, y);
  return at < n ? rom[at] & 63 : -1;
}
static int mt_solid(unsigned stage, unsigned x, unsigned y) {
  int k = mt_class(stage, x, y);
  return k < 0 ? -1 : k >= 0x30;
}
/* A door's opening in the loaded stage: the space above its floor, over the
 * two metatile columns inside the seam line, up to the first solid metatile,
 * at most 128. -1 without a ROM. */
static int mt_opening(const MmxMetroidSide *d) {
  int h = 128;
  for (int k = 0; k < 2; ++k) {
    unsigned x = d->dir > 0 ? d->x - 8u - 16u * k : d->x + 8u + 16u * k;
    for (int up = 16; up <= h; up += 16) {
      int solid = mt_solid(d->stage, x, (unsigned)((int)d->floor - up + 8));
      if (solid < 0) return -1;
      if (solid) { h = up - 16; break; }
    }
  }
  return h;
}
/* A frame of play with X invulnerable, as during a charged Storm Tornado
 * ($0BD8 bit 7): enemies can't knock him off a route. */
static void mt_frame_safe(uint16_t pad) { g_ram[0xbd8] |= 0x80; frame(pad); }
/* Through the Sunken Wreck's west end: jump in short bursts, which climbs a
 * wall by kicks. West, until X is over the pit's west wall (x 3904..3935),
 * then walk; east, all the way (the pit's east side is a 32 px step). */
static uint16_t mt_west_kick(int t) {
  return (uint16_t)(SNES_PAD_LEFT | (mv_word(0xbad) > 3890 && t % 16 < 6 ? SNES_PAD_B : 0));
}
static uint16_t mt_east_kick(int t) { return (uint16_t)(SNES_PAD_RIGHT | (t % 16 < 6 ? SNES_PAD_B : 0)); }
/* mt_frame_safe, noting whether X died (a pit, or out of the view's bottom):
 * the level leaves play ($D3 4) or his HP is gone. */
static void mt_frame_watch(uint16_t pad, bool *died) {
  mt_frame_safe(pad);
  if (g_ram[0xd3] != 4 || !(g_ram[0xbcf] & 0x7f)) *died = true;
}
/* Remove every enemy, as an arrival removes those on its spot ($0E68 slots,
 * +0 active); the spawner brings each back when the camera next passes its
 * place. For walks an enemy would hold up: the Sunken Wreck's puffer fish
 * inhales X, pulling him toward it. */
static void mt_clear_enemies(void) { for (unsigned e = 0xe68; e < 0xe68 + 15 * 0x40; e += 0x40) g_ram[e] = 0; }
/* Climb a tower by its ladders, as a player would: from the girder X stands
 * on, walk to a ladder that comes down onto it and climb, until X stands on
 * the floor at `floor` or higher. X is kept invulnerable on the way: a Ladder
 * Yadder riding a ladder would knock him off it again and again. */
static bool mt_climb_ladders(unsigned floor);
static bool mt_climb(unsigned floor) {
  bool ok = mt_climb_ladders(floor);
  g_ram[0xbd8] &= (uint8_t)~0x80;
  return ok;
}
static bool mt_climb_ladders(unsigned floor) {
  unsigned column = mv_word(0xbad) & ~255u;
  for (int step = 0; step < 80; ++step) {
    unsigned feet = mv_word(0xbb0) + 17;
    if (feet <= floor) return feet == floor;
    int best = -1, px = (int)mv_word(0xbad);
    for (int col = 1; col < 15; ++col) {
      int x = (int)column + col * 16 + 8;
      if (mt_tile((unsigned)x, feet - 16) == 0x0a4 && (best < 0 || abs(x - px) < abs(best - px))) best = x;
    }
    if (best < 0) { mv_status("  no ladder"); return false; }
    for (int t = 0; t < 600 && abs((int)mv_word(0xbad) - best) > 2; ++t)
      mt_frame_safe((int)mv_word(0xbad) < best ? SNES_PAD_RIGHT : SNES_PAD_LEFT);
    for (int t = 0; t < 4; ++t) mt_frame_safe(0);
    unsigned still = 0, last = feet;
    for (int t = 0; t < 600 && still < 10; ++t) {
      mt_frame_safe(SNES_PAD_UP);
      unsigned now = mv_word(0xbb0) + 17;
      still = now == last && now < feet && !g_ram[0xbaa] ? still + 1 : 0;
      last = now;
    }
    if (mv_word(0xbb0) + 17 >= feet) { mv_status("  climb stalled"); return false; }
    printf("  climbed at x=%d from %u to %u%c", best, feet, mv_word(0xbb0) + 17, 10);
  }
  return false;
}
static const MmxMetroidSide *mt_side(unsigned seam, unsigned side) { return &MmxMetroidSeamAt(seam)->side[side]; }
static unsigned mt_arrive_x(const MmxMetroidSide *d) { return (unsigned)((int)d->x - d->dir * 24); }
/* The seam joining two rooms, by name: side 0 in room `a`. */
static unsigned mt_find_seam(const char *a, const char *b) {
  for (unsigned k = 0; k < MmxMetroidSeamCount(); ++k)
    if (!strcmp(MmxMetroidRoomAt(mt_side(k, 0)->room)->name, a) && !strcmp(MmxMetroidRoomAt(mt_side(k, 1)->room)->name, b))
      return k;
  fprintf(stderr, "no seam %s / %s%c", a, b, 10);
  exit(1);
}
/* The first pit in room `a` that drops into room `b`, and the first way up
 * from room `a` to room `b`, by name. */
static unsigned mt_find_drop(const char *a, const char *b) {
  for (unsigned k = 0; k < MmxMetroidDropCount(); ++k)
    if (!strcmp(MmxMetroidRoomAt(MmxMetroidDropAt(k)->room)->name, a) && !strcmp(MmxMetroidRoomAt(MmxMetroidDropAt(k)->to)->name, b))
      return k;
  fprintf(stderr, "no drop %s / %s%c", a, b, 10);
  exit(1);
}
static unsigned mt_find_climb(const char *a, const char *b) {
  for (unsigned k = 0; k < MmxMetroidClimbCount(); ++k)
    if (!strcmp(MmxMetroidRoomAt(MmxMetroidClimbAt(k)->room)->name, a) && !strcmp(MmxMetroidRoomAt(MmxMetroidClimbAt(k)->to)->name, b))
      return k;
  fprintf(stderr, "no climb %s / %s%c", a, b, 10);
  exit(1);
}
/* Wait out a drop or climb's load; X then stands at its arrival. */
static bool mt_await_load(void) {
  for (int t = 0; t < 60 && mt_state().pending == MMX_METROID_IDLE; ++t) frame(0);
  if (mt_state().pending == MMX_METROID_IDLE) return false;
  bool ok = mt_wait(1500);
  mt_idle(30);
  return ok;
}
static bool mt_on_screen(void) {
  int dx = (int)mv_word(0xbad) - (int)mv_word(0x1e4d), dy = (int)mv_word(0xbb0) - (int)mv_word(0x1e50);
  return dx > 8 && dx < 248 && dy > 16 && dy < 224;
}
/* The fortress seam, sealed until all eight Mavericks are down. */
static unsigned mt_sigma_seam(void) {
  for (unsigned k = 0; k < MmxMetroidSeamCount(); ++k)
    if (MmxMetroidSeamAt(k)->lock == MMX_METROID_LOCK_ALL) return k;
  fprintf(stderr, "no fortress seam%c", 10);
  exit(1);
}
#define MT_HOME_SEAM mt_find_seam("CENTRAL TOWER", "SNOWFIELD GATE")
#define MT_FAR_WEST_HIGH_SEAM mt_find_seam("HIGHWAY RAMP", "FAR WEST TOWER")
#define MT_FAR_WEST_LOW_SEAM mt_find_seam("SCRAP YARD", "FAR WEST TOWER")
#define MT_PLANT_SEAM mt_find_seam("CENTRAL TOWER", "GENERATOR HALL")
#define MT_BOULDER_SEAM mt_find_seam("CENTRAL TOWER", "SMELTER BRIDGE")
#define MT_PENGUIN_SEAM mt_find_seam("FROST RIDGE", "PENGUIN GLACIER")
#define MT_EAST_LOW_SEAM mt_find_seam("EAST TOWER", "MINECART RUN")
#define MT_EAST_HIGH_SEAM mt_find_seam("EAST TOWER", "THORN CANOPY")
/* Cross seam `seam` from `side` and check the arrival on the other side. */
static bool mt_seam(unsigned seam, unsigned side, const char *bmp) {
  const MmxMetroidSide *from = mt_side(seam, side), *to = mt_side(seam, side ^ 1);
  return mt_cross(from->dir, to->stage, mt_arrive_x(to), to->floor - 17u, bmp);
}
/* Arrive through side `index` (seam*2+side) as if from its partner. */
static bool mt_teleport(unsigned index) {
  MmxMetroidState a = mt_state();
  a.pending = MMX_METROID_REQUESTED; a.cross_side = (uint8_t)index; MmxMetroidSetState(&a);
  for (int t = 0; t < 120 && mt_state().pending == MMX_METROID_REQUESTED; ++t) frame(0);
  bool ok = mt_wait(1500);
  mt_idle(12);
  return ok;
}
/* After an arrival at a side: X stands at the door inside its room, the
 * camera shows him and, in a native room, stays inside the room. */
static bool mt_door_ok(unsigned index, char *why, size_t n) {
  const MmxMetroidSide *d = mt_side(index / 2, index & 1);
  const MmxMetroidRoom *m = MmxMetroidRoomAt(d->room);
  unsigned px = mv_word(0xbad), py = mv_word(0xbb0), cx = mv_word(0x1e4d), cy = mv_word(0x1e50);
  if (!mt_playing() || g_ram[0x1f7a] != d->stage) { snprintf(why, n, "not playing in stage %u", d->stage); return false; }
  if (!mt_near(0xbad, mt_arrive_x(d), 2) || !mt_floor_near(d->floor - 17u)) {
    snprintf(why, n, "X at (%u,%u), not (%u,%u)", px, py, mt_arrive_x(d), d->floor - 17u); return false;
  }
  if (mt_state().room != d->room) { snprintf(why, n, "room %u, not %u", mt_state().room, d->room); return false; }
  if (px < cx + 8 || px > cx + 248 || py < cy + 16 || py > cy + 216) {
    snprintf(why, n, "X (%u,%u) off the camera (%u,%u)", px, py, cx, cy); return false;
  }
  if (m->kind == MMX_METROID_ROOM_NATIVE && (cx < m->x0 || cx + 256 > m->x1 || cy < m->y0 || cy + 224 > m->y1)) {
    snprintf(why, n, "camera (%u,%u) outside the room", cx, cy); return false;
  }
  return true;
}
/* Enemy slots ($0E68, 15 of 0x40 bytes: +0 active, +1 state, +2 substate,
 * +5 x, +8 y, +0A event ID, +27 HP). The slot of the first live event with
 * this ID, or 0. */
static unsigned mt_event_slot(unsigned id) {
  for (unsigned e = 0xe68; e < 0xe68 + 15 * 0x40; e += 0x40)
    if (g_ram[e] && g_ram[e + 10] == id) return e;
  return 0;
}
/* Fight the Thunder Slimer (event 03) from its arena, shooting every eighth
 * frame: it came, leapt to the ceiling (action $0A) at least once, stayed in
 * the arena's view (x 3072..3328, y 768..960, give or take 16) and went down. */
static bool mt_fight_slimer(void) {
  for (int t = 0; t < 120 && !mt_event_slot(0x03); ++t) mt_frame_safe(0);
  bool met = mt_event_slot(0x03) != 0, leapt = false, strayed = false;
  for (int t = 0; t < 4000 && mt_event_slot(0x03); ++t) {
    unsigned e = mt_event_slot(0x03), x = mv_word(e + 5), y = mv_word(e + 8);
    leapt |= g_ram[e + 2] == 0x0a;
    if (x < 3072 - 16 || x > 3328 + 16 || y < 768 - 16 || y > 960 + 16) {
      if (!strayed) printf("  the Thunder Slimer strays to (%u,%u)%c", x, y, 10);
      strayed = true;
    }
    mt_frame_safe(t % 8 ? 0 : SNES_PAD_Y);
  }
  return met && leapt && !strayed && !mt_event_slot(0x03);
}
/* Shoot an event down at once: its HP to 0 and its state to the one its own
 * hit check enters on the fatal hit (state 4, substates 0, as $82:D5E9 does
 * for the Cruiziler and $82:BE84 for Utuboros's head). */
static bool mt_kill_event(unsigned id) {
  unsigned e = mt_event_slot(id);
  if (!e) return false;
  g_ram[e + 1] = 4; g_ram[e + 2] = 0; g_ram[e + 3] = 0; g_ram[e + 0x27] = 0;
  return true;
}
/* Probe: kill every event whose ID is in MT_KILL, a comma-separated hex list. */
static void mt_kill_listed(void) {
  for (const char *p = getenv("MT_KILL"); p && *p;) {
    char *end = NULL;
    unsigned id = (unsigned)strtoul(p, &end, 16);
    if (end == p) break;
    mt_kill_event(id);
    p = *end == ',' ? end + 1 : end;
  }
}
/* Probe: run the spawner's record producer ($80:DCDB) over every column in
 * view, as a scroll across them would (the arrival removes enemies on the
 * pad, and walls can keep the camera from scrolling them back in). */
static void mt_spawn_view(void) {
  uint8_t scratch[32]; memcpy(scratch, g_ram, sizeof scratch);
  CpuState base = g_cpu; base.D = 0; base.PB = 0; base.DB = 0x7e; base.P = 0x20; base.emulation = 0;
  cpu_p_to_mirrors(&base);
  unsigned cx = mv_word(0x1e4d), cy = mv_word(0x1e50);
  for (unsigned column = cx - 32; column <= cx + 288; column += 32) {
    CpuState spawn = base;
    put16(0, column); put16(2, cy - 32); put16(4, 0x120);
    (void)cpu_dispatch_call_pc(&spawn, 0x00dcdbu, 0x00dc8fu);
  }
  memcpy(g_ram, scratch, sizeof scratch);
}
static void mt_run_script(const char *sp, const char *prefix, unsigned every) {
  unsigned t = 0, left = 0; uint16_t cur = 0;
  while (sp && *sp) {
    cur = 0;
    while (*sp && !(*sp >= '0' && *sp <= '9')) {
      switch (*sp) { case 'K': mt_kill_listed(); break;
        case 'Z': mt_spawn_view(); break;
        case 'F': { MmxMetroidState m = mt_state(); m.waypoints = 1; MmxMetroidSetState(&m); } break; /* forget the pads */
        case 'P': if (getenv("MT_PLACE_LATE")) {
            unsigned x = 0, f = 0; sscanf(getenv("MT_PLACE_LATE"), "%u.%u", &x, &f); mt_place(x, f);
          } break;
        case 'R': cur |= SNES_PAD_RIGHT; break; case 'L': cur |= SNES_PAD_LEFT; break;
        case 'U': cur |= SNES_PAD_UP; break; case 'D': cur |= SNES_PAD_DOWN; break; case 'J': cur |= SNES_PAD_B; break;
        case 'S': cur |= SNES_PAD_Y; break; case 'A': cur |= SNES_PAD_A; break; case 'T': cur |= SNES_PAD_START; break;
        case 'E': cur |= SNES_PAD_SELECT; break; case 'Q': cur |= SNES_PAD_L; break; case 'W': cur |= SNES_PAD_R; break;
        default: break; }
      ++sp;
    }
    left = (unsigned)strtoul(sp, (char **)&sp, 10);
    if (*sp == ',') ++sp;
    for (; left; --left, ++t) {
      if (getenv("MT_GOD")) g_ram[0xbd8] |= 0x80; /* invulnerable, as during a charged Storm Tornado */
      frame(cur);
      if (t % every == 0) {
        char p[96]; snprintf(p, sizeof p, "%s-%05u.bmp", prefix, t); mv_bmp(p);
        printf("  t=%u in=%04x stage=%u d3=%02x p=(%u,%u) cam=(%u,%u) act=%02x/%02x pend=%u near=%u\n", t, cur, g_ram[0x1f7a],
            g_ram[0xd3], mv_word(0xbad), mv_word(0xbb0), mv_word(0x1e4d), mv_word(0x1e50), g_ram[0xbaa], g_ram[0xbab],
            mt_state().pending, mt_state().near_seam);
        if (getenv("MT_KILL")) {
          printf("    borders L=%u R=%u T=%u B=%u targets %u %u %u %u sets %02x %02x %02x\n", mv_word(0x1e56), mv_word(0x1e58),
                 mv_word(0x1e5a), mv_word(0x1e5c), mv_word(0x1e5e), mv_word(0x1e60), mv_word(0x1e68), mv_word(0x1e6e),
                 g_ram[0x1f08], g_ram[0x1f09], g_ram[0x1f0a]);
          unsigned e = mt_event_slot((unsigned)strtoul(getenv("MT_KILL"), NULL, 16));
          if (e) printf("    event at (%u,%u) state %02x/%02x hp %02x room %u\n", mv_word(e + 5), mv_word(e + 8), g_ram[e + 1],
                        g_ram[e + 2], g_ram[e + 0x27], mt_state().room);
        }
        if (getenv("MT_WATCH")) { /* hex RAM addresses, comma separated */
          printf("    watch");
          for (const char *p = getenv("MT_WATCH"); p && *p;) {
            char *end = NULL; unsigned a = (unsigned)strtoul(p, &end, 16);
            if (end == p) break;
            if (a < 0x20000) printf(" %x=%02x", a, g_ram[a]);
            p = *end == ',' ? end + 1 : end;
          }
          printf("%c", 10);
        }
        if (getenv("MT_RIDE"))
          printf("    ride armor %02x state %02x/%02x at (%u,%u) flags %02x waypoints %04x%c", g_ram[0xe18], g_ram[0xe19],
                 g_ram[0xe1a], mv_word(0xe1d), mv_word(0xe20), g_ram[0xe22], mt_state().waypoints, 10);
        if (getenv("MT_ENEMIES")) {
          /* The object pools by type ($82:82B1): base, stride, slots. */
          static const unsigned pool[4][3] = {{0x1628, 0x30, 16}, {0x1928, 0x20, 31}, {0x1d08, 0x10, 16}, {0xe68, 0x40, 15}};
          for (unsigned k = 0; k < 4; ++k)
            for (unsigned i = 0; i < pool[k][2]; ++i) {
              unsigned e = pool[k][0] + i * pool[k][1];
              if (g_ram[e]) printf("    type %u slot %02u: id %02x sub %02x at (%u,%u) state %02x/%02x%c", k, i, g_ram[e + 10],
                                   g_ram[e + 11], mv_word(e + 5), mv_word(e + 8), g_ram[e + 1], g_ram[e + 2], 10);
            }
        }
      }
    }
  }
}
static bool mt_start(void) {
  for (unsigned i = 0; i < 40 && !mt_playing(); ++i) {
    frame(SNES_PAD_START); for (int k = 0; k < 89 && !mt_playing(); ++k) frame(0);
  }
  return mt_playing();
}
static void mt_kill(void) {
  /* The native fatal hit ($84:9F69): HP 0, X's death state $0C. */
  g_ram[0xbcf] = 0x80; g_ram[0xbaa] = 0x0c; g_ram[0xc12] = 0x0c; g_ram[0xbab] = 0;
}
/* Arrive anywhere in a stage, as a seam would, from a nearby checkpoint
 * (whose camera zone the load starts from). Facing 1 is right, 2 left. */
static bool mt_arrive_at(unsigned stage, unsigned cp, unsigned x, unsigned floor, unsigned facing) {
  MmxMetroidState a = mt_state(); a.pending = MMX_METROID_REQUESTED; a.cross_side = 1; MmxMetroidSetState(&a);
  for (int t = 0; t < 60 && mt_state().pending != MMX_METROID_LOADING; ++t) frame(0);
  a = mt_state(); a.target_stage = (uint8_t)stage; a.target_cp = (uint8_t)cp; a.arrive_x = (uint16_t)x;
  a.arrive_y = (uint16_t)(floor - 17); a.arrive_facing = (uint8_t)facing; MmxMetroidSetState(&a);
  g_ram[0x1f7a] = (uint8_t)stage; g_ram[0x1f81] = (uint8_t)cp;
  return mt_wait(1500);
}

/* Second boot with the first run's save beside it: the continue prompt. */
static void metroid_continue_checks(void) {
  char path[512];
  check(mt_save_file(path, sizeof(path)), "a save from the previous run exists");
  /* MT_SAVE_V3=1 or MT_SAVE_V4=1: first rewrite the save as version 3, the
   * layout before waypoints (no waypoint word; its checksum where the word
   * begins), or as version 4, the layout before the drops and climbs used
   * (its checksum where they begin). */
  bool v3 = getenv("MT_SAVE_V3") != NULL, v4 = !v3 && getenv("MT_SAVE_V4") != NULL;
  if (v3 || v4) {
    uint8_t image[1736] = {0};
    FILE *f = fopen(path, "rb"); size_t got = f ? fread(image, 1, sizeof(image), f) : 0; if (f) fclose(f);
    check(got == sizeof(image) && image[8] == 5, "the previous run wrote a version 5 save");
    unsigned body = v3 ? 1720 : 1724;
    image[8] = v3 ? 3 : 4;
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < body; ++i) h = (h ^ image[i]) * 16777619u;
    memcpy(image + body, &h, 4);
    f = fopen(path, "wb"); if (f) { fwrite(image, 1, body + 4, f); fclose(f); }
  }
  MmxMetroidSetEnabled(true); MmxMetroidConfigure(MMX_METROID_MAP_SELECT, false);
  bool prompt = false;
  for (unsigned i = 0; i < 40 && !prompt; ++i) {
    frame(SNES_PAD_START);
    for (int k = 0; k < 89 && !prompt; ++k) { frame(0); prompt = mt_state().phase == MMX_METROID_CHOOSING; }
  }
  check(prompt, "GAME START with a save offers to continue");
  mt_idle(10);
  check(mt_state().phase == MMX_METROID_CHOOSING && g_ram[0xd2] == 0, "the guest waits on the prompt");
  mv_bmp("mt-prompt.bmp");
  frame(SNES_PAD_START); frame(0);
  check(mt_wait(1500), "CONTINUE resumes play");
  mt_idle(20);
  mv_status("continued");
  if (getenv("MT_CONT_MAP")) {
    /* Probe: the continued save's map, zoomed in and out. */
    frame(SNES_PAD_SELECT); mt_idle(4);
    mv_bmp("mt-cont-local.bmp");
    frame(SNES_PAD_L); mt_idle(4);
    mv_bmp("mt-cont-world.bmp");
    return;
  }
  if (getenv("MT_CONT_SCRIPT")) {
    /* Probe: drive the continued save, optionally from MT_PLACE. */
    if (getenv("MT_PLACE")) { unsigned x = 0, f = 0; sscanf(getenv("MT_PLACE"), "%u.%u", &x, &f); mt_place(x, f); }
    mt_run_script(getenv("MT_CONT_SCRIPT"), "mt-cont", getenv("MT_EVERY") ? (unsigned)atoi(getenv("MT_EVERY")) : 20);
    return;
  }
  const MmxMetroidSide *home = mt_side(MT_HOME_SEAM, 1);
  check(g_ram[0x1f7a] == home->stage && mt_near(0xbad, mt_arrive_x(home), 2) && mt_floor_near(home->floor - 17u),
      "CONTINUE returns to the saved station");
  check((g_ram[0x1f96] & 0x40) && (g_ram[0x1f8c] & 0x40) && (mt_state().unlocked >> MT_BOULDER_SEAM & 1),
      "CONTINUE restores weapons and broken barriers");
  check((g_ram[0x1f7c] & 0x40) != 0, "CONTINUE with all eight Mavericks keeps the fortress revealed");
  MmxMetroidState st = mt_state();
  check(MmxMetroidStageVisited(&st, 0) && MmxMetroidStageVisited(&st, 4) && MmxMetroidStageVisited(&st, 8) &&
      MmxMetroidVisited(&st, 7, 6, 20), "CONTINUE restores the explored map");
  if (v3) check(st.waypoints == 1 && MmxMetroidWaypointFound(&st, 0) && !st.upgrades,
                "a version 3 save continues, with the Central Tower's waypoint and no radar");
  else {
    check((st.waypoints & 3) == 3, "CONTINUE restores the waypoints found");
    check(MmxMetroidUpgradeOwned(&st, MMX_METROID_UPGRADE_RADAR) && MmxMetroidUpgradeOwned(&st, MMX_METROID_UPGRADE_ITEM_RADAR),
          "CONTINUE restores the Maverick Radar and the Item Radar");
  }
  {
    /* The first run fell through the Highway Ramp's crack and climbed the
     * Scrap Yard's ladder. */
    unsigned drop = mt_find_drop("HIGHWAY RAMP", "SCRAP YARD"), climb = mt_find_climb("SCRAP YARD", "HIGHWAY RAMP");
    if (v3 || v4) check(!st.drops_used && !st.climbs_used, "an older save continues with no drop or climb used");
    else check((st.drops_used >> drop & 1) && (st.climbs_used >> climb & 1) && MmxMetroidMapShowsDrop(&st, drop) &&
                   MmxMetroidMapShowsClimb(&st, climb), "CONTINUE restores the drops and climbs used, and the map draws them");
  }
  /* With all eight Mavericks down, the girder on Kuwanger's face reaches the
   * fortress. X gets there as a player does: from the Sky Tower's pad east
   * through the doorway, down onto the face's top girder and up its ladder. */
  unsigned sigma = mt_sigma_seam();
  check(MmxMetroidSeamAt(sigma)->lock == MMX_METROID_LOCK_ALL && MmxMetroidSeamOpen(&st, g_ram, sigma),
      "the fortress seam is open after CONTINUE");
  {
    unsigned sky = MMX_METROID_NONE;
    for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) if (MmxMetroidWaypointAt(i)->room == 8) sky = i;
    check(sky != MMX_METROID_NONE, "the Sky Tower has a waypoint");
    MmxMetroidState m = mt_state();
    m.waypoints |= (uint16_t)(1u << sky); m.warp_menu = (uint8_t)(sky + 1); MmxMetroidSetState(&m);
    frame(SNES_PAD_A);
    check(mt_wait(1500), "a warp reaches the Sky Tower's pad");
    mt_idle(30);
    mt_walk_to(1720);
    check(mt_floor_near(1104 - 17u), "east through the doorway, X drops onto the face's top girder");
    check(mt_climb(mt_side(sigma, 0)->floor), "a ladder climbs from the face's top girder to the fortress girder");
  }
  int open_face = mt_opening(mt_side(sigma, 0));
  mv_bmp("mt-face-exit.bmp");
  check(mt_seam(sigma, 0, "mt-fortress"), "the girder on Kuwanger's face leads into Sigma's fortress");
  int open_fortress = mt_opening(mt_side(sigma, 1));
  check((open_face < open_fortress ? open_face : open_fortress) == MmxMetroidSeamAt(sigma)->height,
      "the fortress door's map marker is as tall as its doorway");
  check(mt_seam(sigma, 1, "mt-fortress-back"), "the fortress entrance leads back out onto Kuwanger's face");
}

static void metroid_runtime_checks(void) {
  char path[512];
  static uint8_t snapshot[8 << 20];
  if (!getenv("MMX_METROIDVANIA_SAVE_DIR")) { putenv("MMX_METROIDVANIA_SAVE_DIR=."); }
  mt_save_file(path, sizeof(path)); remove(path);
  MmxMetroidSetEnabled(true); MmxMetroidConfigure(MMX_METROID_MAP_SELECT, false);
  check(mt_start(), "GAME START reaches play in Metroidvania mode");
  mt_idle(30);
  mv_status("start");
  unsigned start_stage = 0, start_x = 0, start_y = 0;
  MmxMetroidStartPoint(&start_stage, &start_x, &start_y);
  check(g_ram[0x1f7a] == start_stage && mt_near(0xbad, start_x, 2) && mt_near(0xbb0, start_y, 2) &&
      !strcmp(MmxMetroidRegionName(start_stage, start_x >> 8, start_y >> 8, NULL), "CENTRAL TOWER"),
      "a new game begins in the Central Tower");
  {
    MmxMetroidState w0 = mt_state();
    bool only_home = MmxMetroidWaypointCount() >= 14 && MmxMetroidWaypointFound(&w0, 0);
    for (unsigned i = 1; i < MmxMetroidWaypointCount(); ++i) only_home = only_home && !MmxMetroidWaypointFound(&w0, i);
    check(only_home, "a new game has found only the Central Tower's waypoint");
  }
  printf("  towers take %u of 41 free screen slots\n", MmxMetroidTowerSlots());
  check(MmxMetroidTowerSlots() > 0 && MmxMetroidTowerSlots() <= 41, "the towers fit stage 7's free screen slots");
  check(g_ram[0x1f9b] == 1 && g_ram[0x1f80] >= 2, "the intro is treated as cleared and lives are kept");
  check(mv_word(0x1e5c) > 7000 && mv_word(0x1e56) == 1536 && mv_word(0x1e58) == 1536,
      "the camera follows the hub's column over its full height");
  mv_bmp("mt-start.bmp");
  if (getenv("MT_DUMP")) { FILE *f = fopen("mt-ram.bin", "wb"); if (f) { fwrite(g_ram, 1, 0x20000, f); fclose(f); } return; }
  if (getenv("MT_SCRIPT")) {
    /* Probe: drive the new game with an input script. */
    if (getenv("MT_REVEAL")) MmxMetroidConfigure(MMX_METROID_MAP_SELECT, true); /* the reveal_map option */
    if (getenv("MT_UNLOCK")) {
      MmxMetroidState u = mt_state(); u.unlocked = strtoull(getenv("MT_UNLOCK"), NULL, 0); MmxMetroidSetState(&u);
    }
    if (getenv("MT_VISIT")) { /* every screen explored: every climb open */
      MmxMetroidState u = mt_state(); memset(u.visited, 0xff, sizeof u.visited); MmxMetroidSetState(&u);
    }
    if (getenv("MT_SIDE")) {
      unsigned index = (unsigned)atoi(getenv("MT_SIDE"));
      bool ok = mt_teleport(index);
      char why[128] = "";
      bool door = ok && mt_door_ok(index, why, sizeof why);
      printf("  side %u: %s %s%c", index, door ? "ok" : "FAILED", why, 10);
      mv_bmp("mt-side.bmp");
    }
    if (getenv("MT_WARP")) {
      /* Warp to waypoint MT_WARP (an index) as the warp menu does. */
      unsigned w = (unsigned)atoi(getenv("MT_WARP"));
      MmxMetroidState m = mt_state();
      m.waypoints |= (uint16_t)(1u << w); m.warp_menu = (uint8_t)(w + 1); MmxMetroidSetState(&m);
      frame(SNES_PAD_A);
      for (unsigned t = 0; t < 1500 && !mt_playing(); ++t) {
        frame(0);
        if (getenv("MT_WARP_TRACE"))
          for (unsigned e = 0xe68; e < 0xe68 + 15 * 0x40; e += 0x40)
            if (g_ram[e]) printf("    f%u d3=%02x xs=%02x/%02x slot %u: id %02x at (%u,%u) flag@%04x%c", t, g_ram[0xd3], g_ram[0xbaa],
                                 g_ram[0xbab], (e - 0xe68) / 0x40, g_ram[e + 10], mv_word(e + 5), mv_word(e + 8), mv_word(e + 12), 10);
      }
      if (!mt_playing()) printf("  warp FAILED%c", 10);
      mv_status("  warped");
      if (getenv("MT_ADUMP")) { FILE *f = fopen(getenv("MT_ADUMP"), "wb"); if (f) { fwrite(g_ram, 1, 0x20000, f); fclose(f); } }
    }
    if (getenv("MT_ARRIVE")) {
      /* Arrive anywhere: stage.cp.x.floor.facing (1 right, 2 left). */
      unsigned st = 0, cp = 0, x = 0, f = 0, face = 1;
      sscanf(getenv("MT_ARRIVE"), "%u.%u.%u.%u.%u", &st, &cp, &x, &f, &face);
      if (!mt_arrive_at(st, cp, x, f, face)) printf("  arrival FAILED%c", 10);
      mv_status("  arrived");
      if (getenv("MT_ADUMP")) { FILE *f = fopen(getenv("MT_ADUMP"), "wb"); if (f) { fwrite(g_ram, 1, 0x20000, f); fclose(f); } }
      if (getenv("MT_TOWER_ENEMIES"))
        for (unsigned i = 0; i < MmxMetroidTowerEnemyCount(); ++i) {
          const MmxMetroidTowerEnemy *e = MmxMetroidTowerEnemyAt(i);
          printf("  tower enemy %u: tower %u id %02x at (%u,%u)%c", i, e->tower, e->id, e->x, e->y, 10);
        }
    }
    if (getenv("MT_BORDERS")) {
      /* l.r.t.b written as the stage's own camera borders, so MT_PLACE can
       * put X where the arrival checkpoint's camera zone doesn't reach. */
      static const uint16_t at[8] = {0x1e56, 0x1e58, 0x1e5a, 0x1e5c, 0x1e5e, 0x1e60, 0x1e68, 0x1e6e};
      unsigned v[4] = {0};
      sscanf(getenv("MT_BORDERS"), "%u.%u.%u.%u", v, v + 1, v + 2, v + 3);
      for (unsigned i = 0; i < 8; ++i) put16(at[i], v[i & 3]);
    }
    if (getenv("MT_POKE")) {
      /* addr=value pairs in hex, comma separated, e.g. 1f94=dc,bdb=e. */
      for (const char *p = getenv("MT_POKE"); p && *p;) {
        unsigned a = 0, v = 0; int n = 0;
        if (sscanf(p, "%x=%x%n", &a, &v, &n) != 2) break;
        if (a < 0x20000) g_ram[a] = (uint8_t)v;
        p += n; if (*p == ',') ++p;
      }
    }
    if (getenv("MT_PLACE")) { unsigned x = 0, f = 0; sscanf(getenv("MT_PLACE"), "%u.%u", &x, &f); mt_place(x, f); }
    if (getenv("MT_RAMTEST")) for (unsigned a = 0xc800; a < 0xe800; ++a) g_ram[a] = 0x5a;
    mt_run_script(getenv("MT_SCRIPT"), "mt-script", getenv("MT_EVERY") ? (unsigned)atoi(getenv("MT_EVERY")) : 20);
    if (getenv("MT_EDUMP")) { FILE *f = fopen(getenv("MT_EDUMP"), "wb"); if (f) { fwrite(g_ram, 1, 0x20000, f); fclose(f); } }
    printf("  after script: items 1f99=%02x hearts 1f9c=%02x weapon bdb=%02x tm/ts/cgwsel/cgadsub %02x %02x %02x %02x%c", g_ram[0x1f99],
           g_ram[0x1f9c], g_ram[0xbdb], g_ram[0xc0], g_ram[0xc1], g_ram[0xc9], g_ram[0xca], 10);
    if (getenv("MT_RAMTEST")) {
      unsigned changed = 0, first = 0;
      for (unsigned a = 0xc800; a < 0xe800; ++a) if (g_ram[a] != 0x5a) { if (!changed) first = a; ++changed; }
      printf("RAMTEST changed=%u first=%04x%c", changed, first, 10);
    }
    return;
  }

  /* The Snow Field: up the tower's ladders to the girder whose east end is
   * the Snow Field's door. */
  const MmxMetroidSide *tower = mt_side(MT_HOME_SEAM, 0);
  check(mt_climb(tower->floor), "the tower's ladders climb from the start to the Snow Field's girder");
  mv_bmp("mt-hub-exit.bmp");
  check(mt_seam(MT_HOME_SEAM, 0, "mt-snow"), "walking east off the tower's girder enters the Snow Field");
  check(mt_state().station_stage == 8 && mt_state().station_side == MT_HOME_SEAM * 2 + 1,
      "the arrival becomes the station");
  mt_idle(4);
  check(mt_save_file(path, sizeof(path)), "progress is written after arriving");

  unsigned x0 = mv_word(0xbad), cam0 = mv_word(0x1e4d);
  frame(SNES_PAD_SELECT); frame(0);
  check(mt_state().map_open && !mt_state().map_paused, "Select opens the map during play");
  for (int t = 0; t < 20; ++t) frame(SNES_PAD_RIGHT);
  check(mv_word(0xbad) == x0 && mv_word(0x1e4d) == cam0, "play is frozen while the map is open");
  mv_bmp("mt-map-local.bmp");
  frame(SNES_PAD_L); frame(0);
  check(mt_state().map_zoom == 0, "L switches to the whole world");
  mt_idle(4);
  mv_bmp("mt-map-world.bmp");
  frame(SNES_PAD_SELECT); frame(0); frame(0);
  check(!mt_state().map_open, "Select closes the map");
  for (int t = 0; t < 10; ++t) frame(SNES_PAD_RIGHT);
  check(mv_word(0xbad) != x0, "play resumes after the map closes");

  /* A death in a room returns to the door X came in by. */
  mt_walk_to((int)x0 + 200);
  mt_kill();
  bool died = false;
  for (unsigned t = 0; t < 900 && !(died && mt_playing()); ++t) {
    frame(0); if (g_ram[0xd3] != 4 || !mt_playing()) died = true;
  }
  mt_idle(20);
  mv_status("respawned in the room");
  {
    char why[128] = "";
    check(died && mt_door_ok(MT_HOME_SEAM * 2 + 1, why, sizeof why), "a death in a room respawns at its door");
    if (*why) printf("  %s\n", why);
  }
  check(mt_seam(MT_HOME_SEAM, 1, "mt-snow-back"), "walking back west returns to the tower's girder");
  /* On up: the tower's top ladder climbs through the floor under Kuwanger's
   * face, where the face's own camera takes over again. */
  check(mt_climb(2752) && mt_playing() && !mt_state().borders_held && mv_word(0x1e5c) == 2560,
      "the top ladder leads out onto Kuwanger's face with its native camera");
  mt_idle(30);
  mv_bmp("mt-face.bmp");

  /* A sealed seam: the Power Plant's fire barrier holds X back. */
  check(mt_teleport(MT_PLANT_SEAM * 2), "the tower loads beside the Power Plant's door");
  for (int t = 0; t < 90; ++t) frame(SNES_PAD_RIGHT);
  const MmxMetroidSide *plant = mt_side(MT_PLANT_SEAM, 0);
  check(mt_state().pending == MMX_METROID_IDLE && mt_state().deny_timer && (int)mv_word(0xbad) <= (int)plant->x - 40,
      "a sealed barrier stops X short of the seam");
  mv_bmp("mt-sealed.bmp");

  /* Rolling Shield breaks the Factory's boulder; the seam opens. */
  check(mt_teleport(MT_BOULDER_SEAM * 2), "the tower loads beside the Factory's door");
  g_ram[0x1f8c] = 0xdc; g_ram[0x1f8b] = 0;
  frame(SNES_PAD_RIGHT); frame(0);
  g_ram[0xbdb] = 6;
  mt_idle(20);
  bool broke = false;
  for (int t = 0; t < 90 && !broke; ++t) {
    frame(t < 3 ? SNES_PAD_Y : 0);
    broke = (mt_state().unlocked >> MT_BOULDER_SEAM & 1) != 0;
    if (broke) { mt_idle(3); mv_bmp("mt-break.bmp"); }
  }
  check(broke, "a Rolling Shield shot breaks the boulder");
  mt_idle(60);
  g_ram[0xbdb] = 0;
  check(mt_seam(MT_BOULDER_SEAM, 0, "mt-factory"), "the opened seam leads into the Factory");
  check(mt_seam(MT_BOULDER_SEAM, 1, NULL), "and back to the tower");

  /* Every seam, both ways, with the barriers lifted (as if broken; barriers
   * never seal again). The fortress seam is checked on CONTINUE. */
  MmxMetroidState keep = mt_state();
  {
    MmxMetroidState u = mt_state();
    u.unlocked = ((uint64_t)1 << MmxMetroidSeamCount()) - 1; MmxMetroidSetState(&u);
    unsigned failed = 0, heights = 0;
    for (unsigned k = 0; k < MmxMetroidSeamCount(); ++k) {
      if (k == mt_sigma_seam()) continue;
      char why[128] = "", bmp[64], what[160];
      const MmxMetroidSide *a = mt_side(k, 0), *b = mt_side(k, 1);
      snprintf(bmp, sizeof bmp, "mt-door-%02u-0", k);
      bool ok = mt_teleport(k * 2) && mt_door_ok(k * 2, why, sizeof why);
      int open_a = ok ? mt_opening(a) : -1, open_b = -1;
      if (ok) mv_bmp(strcat(bmp, ".bmp"));
      snprintf(bmp, sizeof bmp, "mt-door-%02u-1", k);
      bool there = ok && mt_seam(k, 0, bmp);
      if (there && !mt_door_ok(k * 2 + 1, why, sizeof why)) there = false;
      if (there) open_b = mt_opening(b);
      bool back = there && mt_seam(k, 1, NULL);
      if (back && !mt_door_ok(k * 2, why, sizeof why)) back = false;
      snprintf(what, sizeof what, "seam %u (%s / %s) crosses both ways", k, MmxMetroidRoomAt(a->room)->name,
          MmxMetroidRoomAt(b->room)->name);
      printf("%s %s: %s%c", back ? "  ok  " : "  FAIL", what, why, 10);
      failed += !back;
      /* The map draws the door as tall as the lower of its two openings. */
      int opening = open_a < open_b ? open_a : open_b;
      if (there && opening != MmxMetroidSeamAt(k)->height) {
        printf("  FAIL seam %u: map height %u, doorway %d (%d / %d)%c", k, MmxMetroidSeamAt(k)->height, opening, open_a,
            open_b, 10);
        ++heights;
      }
    }
    check(!failed, "every seam crosses both ways");
    check(!heights, "every door's map marker is as tall as its doorway");
    /* An arrival loads the sprite, tile and palette sets ($1F08..$1F0A) the
     * stage has where X arrives: those of the nearest line that changes them
     * (type 2 objects $15..$1A), not its checkpoint's. */
    static const struct { uint8_t side, sets[3]; } want[] = {
        {1, {0, 0, 0}},  /* Snowfield Gate, at the stage's start, as checkpoint 0 */
        {3, {1, 0, 0}},  /* Ice Cavern, past the sprite line at x 1503 */
        {7, {3, 0, 1}},  /* Frost Ridge, though it loads checkpoint 0 (0/0/0) */
        {10, {6, 0, 1}}, /* Kuwanger's face at the Jungle Edge's door, between lines at y 1339 and 1845 */
        {32, {5, 1, 2}}, /* Sunken Wreck at its door to the East Tower */
        {39, {1, 0, 4}}, /* Conduit Works */
        {67, {3, 0, 3}}, /* Mammoth Foundry, below its shaft's lines */
    };
    unsigned wrong = 0;
    for (unsigned i = 0; i < sizeof(want) / sizeof(*want); ++i) {
      const MmxMetroidSide *d = mt_side(want[i].side / 2u, want[i].side & 1u);
      bool ok = mt_teleport(want[i].side) && g_ram[0x1f7a] == d->stage && g_ram[0x1f08] == want[i].sets[0] &&
          g_ram[0x1f09] == want[i].sets[1] && g_ram[0x1f0a] == want[i].sets[2];
      printf("%s side %u (%s): sets %x/%x/%x, want %x/%x/%x%c", ok ? "  ok  " : "  FAIL", want[i].side,
             MmxMetroidRoomAt(d->room)->name, g_ram[0x1f08], g_ram[0x1f09], g_ram[0x1f0a], want[i].sets[0],
             want[i].sets[1], want[i].sets[2], 10);
      wrong += !ok;
    }
    check(!wrong, "an arrival loads the graphics sets of the spot X arrives at");
  }
  { MmxMetroidState u = mt_state(); u.unlocked = keep.unlocked; MmxMetroidSetState(&u); }

  /* Zone lines (type 2 objects $04) give a stretch of a stage its own objects
   * or screen effect when X crosses them; an arrival inside the stretch gets
   * them too. Storm Eagle's runway is bridged by twelve hovering platforms
   * (type 0 objects $0F, slots $1628), which the Runway's west door (inside)
   * has and its east door (past the stretch) does not; Chameleon's forest
   * blends BG3 off the main screen ($C0 TM, $CA CGADSUB). */
  {
    unsigned runway = mt_find_seam("AIRPORT TERMINAL", "RUNWAY"), east = mt_find_seam("RUNWAY", "EAST TOWER");
    unsigned forest = mt_find_seam("THORN CANOPY", "CHAMELEON GROVE");
    const struct { unsigned side, platforms; bool blend; const char *what; } want[] = {
        {runway * 2 + 1, 12, false, "the Runway's west door"}, {runway * 2, 12, false, "the Airport Terminal's east door"},
        {east * 2, 0, false, "the Runway's east door"}, {forest * 2 + 1, 0, true, "Chameleon Grove's west door"},
    };
    unsigned wrong = 0;
    for (unsigned i = 0; i < sizeof(want) / sizeof(*want); ++i) {
      unsigned side = want[i].side;
      bool ok = mt_teleport(side);
      unsigned platforms = 0;
      for (unsigned e = 0x1628; e < 0x1928; e += 0x30) platforms += g_ram[e] && g_ram[e + 10] == 0x0f;
      bool blend = g_ram[0xc0] == 0x13 && g_ram[0xca] == 0x4b;
      ok = ok && platforms == want[i].platforms && blend == want[i].blend;
      printf("%s side %u (%s): %u platforms, TM %02x CGADSUB %02x%c", ok ? "  ok  " : "  FAIL", side, want[i].what, platforms,
             g_ram[0xc0], g_ram[0xca], 10);
      wrong += !ok;
    }
    check(!wrong, "an arrival inside a zone line's stretch has its objects and screen effect");
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* Up the East Tower from its base to its top exit. */
  {
    const MmxMetroidSide *low = mt_side(MT_EAST_LOW_SEAM, 0), *high = mt_side(MT_EAST_HIGH_SEAM, 0);
    MmxMetroidState u = mt_state(); u.unlocked = ((uint64_t)1 << MmxMetroidSeamCount()) - 1; MmxMetroidSetState(&u);
    check(mt_teleport(MT_EAST_LOW_SEAM * 2) && mv_word(0xbad) >> 8 == (low->x - 1u) >> 8, "the East Tower loads at its lowest exit");
    bool up = mt_climb(high->floor);
    mt_idle(10);
    mv_status("east tower top");
    check(up, "the East Tower's ladders climb from its lowest exit to its highest");
    mv_bmp("mt-east-tower.bmp");
    u = mt_state(); u.unlocked = keep.unlocked; MmxMetroidSetState(&u);
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* The Mine's own drop: off the east end of the Minecart Run, the game moves
   * X and the camera 30 screens west into the Armadillo Depths, and the room
   * clamp has to let the camera follow him down. */
  {
    check(mt_arrive_at(3, 1, 7968, 1376, 1), "X arrives at the east end of the Minecart Run");
    for (int t = 0; t < 120; ++t) frame(SNES_PAD_RIGHT);
    bool down = false;
    for (int t = 0; t < 300 && !down; ++t) {
      frame(0);
      down = g_ram[0xbaa] == 0 && mv_word(0xbb0) > 2048;
    }
    mt_idle(10);
    mv_status("mine drop");
    unsigned room = MmxMetroidRoomIndex(3, mv_word(0xbad), mv_word(0xbb0));
    int on_screen = (int)mv_word(0xbb0) - (int)mv_word(0x1e50);
    check(down && mt_playing() && room != MMX_METROID_NONE && !strcmp(MmxMetroidRoomAt(room)->name, "ARMADILLO DEPTHS") &&
              on_screen > 0 && on_screen < 224,
          "the drop off the Minecart Run lands X in the Armadillo Depths, on screen");
    mv_bmp("mt-mine-drop.bmp");
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* Pits that lead down, and the ways back up. The ladder from the end of the
   * Scrap Yard's conveyor stands from the start and climbs to the Highway
   * Ramp, explored or not; a crack in the ramp drops X back onto the
   * conveyor. The map draws each way as a dashed line once X has been
   * through it: having seen both its ends is not enough. */
  {
    const unsigned drop = mt_find_drop("HIGHWAY RAMP", "SCRAP YARD"), climb = mt_find_climb("SCRAP YARD", "HIGHWAY RAMP");
    const MmxMetroidDrop *d = MmxMetroidDropAt(drop);
    const MmxMetroidClimb *c = MmxMetroidClimbAt(climb);
    const unsigned ladder_x = c->x0, ladder_y = c->top + 40u;
    MmxMetroidState seen = mt_state(), fresh = seen;
    fresh.drops_used = fresh.climbs_used = 0;
    memset(fresh.visited, 0xff, sizeof fresh.visited);
    check(!MmxMetroidMapShowsDrop(&fresh, drop) && !MmxMetroidMapShowsClimb(&fresh, climb),
          "with every screen explored but neither way used, the map shows neither the crack's drop nor the ladder");
    memset(fresh.visited, 0, sizeof fresh.visited); MmxMetroidSetState(&fresh);
    check(mt_arrive_at(d->stage, d->cp, (d->lx0 + d->lx1) / 2u, d->floor, 1) && mt_class(d->stage, ladder_x, ladder_y) == 0x12,
          "the Scrap Yard's ladder stands before the Highway Ramp has been seen");
    /* The conveyor carries X east, to the ladder at its end. */
    for (int t = 0; t < 600 && mt_state().pending == MMX_METROID_IDLE; ++t) {
      unsigned px = mv_word(0xbad);
      mt_frame_safe(px + 4 < ladder_x ? SNES_PAD_RIGHT : px > ladder_x + 8 ? SNES_PAD_LEFT : SNES_PAD_UP);
    }
    bool up = mt_await_load();
    mv_status("ramp");
    check(up && g_ram[0x1f7a] == c->stage && MmxMetroidRoomIndex(c->stage, mv_word(0xbad), mv_word(0xbb0)) == c->to &&
              mt_near(0xbad, c->x, 2) && mt_floor_near(c->floor - 17u),
          "the Scrap Yard's ladder climbs up to the Highway Ramp, unexplored until then");
    MmxMetroidState now = mt_state();
    check(MmxMetroidMapShowsClimb(&now, climb) && !MmxMetroidMapShowsDrop(&now, drop),
          "then the map shows the ladder, but not the crack's drop: X has not been down it");
    /* Into the crack, not over it: it is two metatiles wide. */
    for (int t = 0; t < 400 && mt_state().pending == MMX_METROID_IDLE; ++t)
      mt_frame_safe(mv_word(0xbad) < (d->x0 + d->x1) / 2u ? SNES_PAD_RIGHT : 0);
    bool down = mt_await_load();
    mv_status("scrap yard");
    unsigned room = MmxMetroidRoomIndex(g_ram[0x1f7a], mv_word(0xbad), mv_word(0xbb0));
    check(down && g_ram[0x1f7a] == d->stage && room == d->to && mt_floor_near(d->floor - 17u) && mt_on_screen(),
          "falling through the Highway Ramp's crack lands X on the Scrap Yard's conveyor, on screen");
    mv_bmp("mt-pit-drop.bmp");
    now = mt_state();
    check(MmxMetroidMapShowsDrop(&now, drop), "after the fall, the map shows the crack's drop too");
    frame(SNES_PAD_SELECT); frame(0);
    if (!mt_state().map_zoom) { frame(SNES_PAD_L); frame(0); }
    mt_idle(4);
    check(mt_state().map_open && mt_state().map_zoom, "the zoomed map opens over the Scrap Yard");
    mv_bmp("mt-map-paths.bmp");
    frame(SNES_PAD_SELECT); frame(0); frame(0);
    check(!mt_state().map_open, "and closes");
    MmxMetroidState s = mt_state();
    for (size_t k = 0; k < sizeof s.visited; ++k) ((uint8_t *)s.visited)[k] |= ((const uint8_t *)seen.visited)[k];
    MmxMetroidSetState(&s);
    g_ram[0xbd8] &= (uint8_t)~0x80;
  }

  /* The Airport Terminal's west pit drops X into the Shallows; from where he
   * lands, jumping west up the sand and kicking up the wall of the pillar
   * that hangs from the surface climbs back into the terminal. */
  {
    const MmxMetroidDrop *d = MmxMetroidDropAt(mt_find_drop("AIRPORT TERMINAL", "SHALLOWS"));
    const MmxMetroidClimb *c = MmxMetroidClimbAt(mt_find_climb("SHALLOWS", "AIRPORT TERMINAL"));
    check(mt_arrive_at(c->stage, c->cp, c->x, c->floor, c->facing), "X arrives in the Airport Terminal beside its west pit");
    for (int t = 0; t < 400 && mt_state().pending == MMX_METROID_IDLE; ++t)
      mt_frame_safe(mv_word(0xbad) < (d->x0 + d->x1) / 2u ? SNES_PAD_RIGHT : 0);
    bool down = mt_await_load();
    for (int t = 0; t < 300 && g_ram[0xbaa]; ++t) frame(0); /* sinking through the water */
    mv_status("shallows");
    check(down && g_ram[0x1f7a] == d->stage && MmxMetroidRoomIndex(d->stage, mv_word(0xbad), mv_word(0xbb0)) == d->to &&
              !g_ram[0xbaa] && mt_on_screen(),
          "falling into the Airport Terminal's west pit lands X in the Shallows, on screen");
    mv_bmp("mt-pit-shallows.bmp");
    for (int t = 0; t < 1500 && mt_state().pending == MMX_METROID_IDLE; ++t)
      mt_frame_safe((uint16_t)(SNES_PAD_LEFT | (t % 17 < 14 ? SNES_PAD_B : 0)));
    bool up = mt_await_load();
    mv_status("terminal");
    check(up && g_ram[0x1f7a] == c->stage && MmxMetroidRoomIndex(c->stage, mv_word(0xbad), mv_word(0xbb0)) == c->to &&
              mt_near(0xbad, c->x, 2),
          "kicking up the Shallows' hanging pillar climbs back into the Airport Terminal");
    g_ram[0xbd8] &= (uint8_t)~0x80;
  }

  /* The Ice Cavern's first pit drops X into Conduit Works' upper hall. From
   * there the Thunder Slimer's arena is down the ladder onto the platform,
   * off its west end and east under it. The Slimer shuts a gate under the
   * platform as it appears, so it must not appear before X is past the gate:
   * a camera free to run east from the landing spawned it while X was still
   * above, which shut him out. The flamingle turret by the ladder is shot
   * down first, as it stands in X's way. */
  {
    const MmxMetroidDrop *d = MmxMetroidDropAt(mt_find_drop("ICE CAVERN", "CONDUIT WORKS"));
    const MmxMetroidClimb *c = MmxMetroidClimbAt(mt_find_climb("CONDUIT WORKS", "ICE CAVERN"));
    static const uint16_t borders[8] = {0x1e56, 0x1e58, 0x1e5a, 0x1e5c, 0x1e5e, 0x1e60, 0x1e68, 0x1e6e};
    const unsigned gate_x = 2904, gate_y = 936, ladder_x = 3016, platform = 880, hall = 960, arena_x = 3104;
    bool in = mt_arrive_at(c->stage, c->cp, c->x, c->floor, c->facing);
    for (unsigned i = 0; i < 8; ++i) put16(borders[i], c->cam[i & 3]); /* as the ladder up arrives */
    check(in, "X arrives in the Ice Cavern beside its first pit");
    for (int t = 0; t < 400 && mt_state().pending == MMX_METROID_IDLE; ++t)
      mt_frame_safe(mv_word(0xbad) < (d->x0 + d->x1) / 2u ? SNES_PAD_RIGHT : 0);
    bool down = mt_await_load();
    mv_status("conduit works");
    check(down && g_ram[0x1f7a] == d->stage && MmxMetroidRoomIndex(d->stage, mv_word(0xbad), mv_word(0xbb0)) == d->to &&
              mt_floor_near(d->floor - 17u) && mt_on_screen(),
          "falling into the Ice Cavern's first pit lands X in Conduit Works' upper hall");
    for (int t = 0; t < 120 && !mt_event_slot(0x04); ++t) mt_frame_safe(0);
    mt_kill_event(0x04);
    for (int t = 0; t < 120 && mt_event_slot(0x04); ++t) mt_frame_safe(0);
    for (int t = 0; t < 600 && abs((int)mv_word(0xbad) - (int)ladder_x) > 2; ++t)
      mt_frame_safe(mv_word(0xbad) < ladder_x ? SNES_PAD_RIGHT : SNES_PAD_LEFT);
    for (int t = 0; t < 300 && (mv_word(0xbb0) + 17u != platform || g_ram[0xbaa]); ++t) mt_frame_safe(SNES_PAD_DOWN);
    bool on_platform = mv_word(0xbb0) + 17u == platform;
    for (int t = 0; t < 300 && mv_word(0xbb0) + 17u < hall - 16u; ++t)
      mt_frame_safe(mv_word(0xbb0) + 17u == platform ? SNES_PAD_LEFT : 0);
    for (int t = 0; t < 120 && !(mv_word(0xbb0) + 17u == hall && !g_ram[0xbaa]); ++t) mt_frame_safe(0);
    mv_status("under the platform");
    check(on_platform && mv_word(0xbb0) + 17u == hall && mv_word(0xbad) < gate_x && mt_solid(d->stage, gate_x, gate_y) == 0 &&
              !mt_event_slot(0x03) && g_ram[0x1e89] == 0x0c,
          "down the ladder and off the platform, X reaches the hall under it with the gate still open");
    for (int t = 0; t < 600 && mv_word(0xbad) < arena_x; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    mt_idle(20);
    mv_status("arena");
    check(mv_word(0xbad) >= arena_x && mt_event_slot(0x03) && mt_solid(d->stage, gate_x, gate_y) == 1,
          "X walks into the Thunder Slimer's arena, and the gate shuts behind him");
    mv_bmp("mt-slimer-arena.bmp");
    g_ram[0xbd8] &= (uint8_t)~0x80;
  }

  /* The Ice Cavern's second pit lands X beside that ladder. The hall below
   * shows BG2 ($1E89 0x0C), which the Thunder Slimer is drawn on and places
   * itself by when it leaps to the ceiling, only once the stage's switch by
   * the ladder (type 2 object $0D) has set it up as X goes down. The load
   * had X at checkpoint 1's spawn, east of the arena, until the beam was in,
   * and the switch deletes itself when it first runs with X there: the
   * Slimer then leapt far off screen mid-fight, out of reach. */
  {
    unsigned first = mt_find_drop("ICE CAVERN", "CONDUIT WORKS");
    const MmxMetroidDrop *d0 = MmxMetroidDropAt(first), *d = MmxMetroidDropAt(first + 1);
    const MmxMetroidClimb *c = MmxMetroidClimbAt(mt_find_climb("CONDUIT WORKS", "ICE CAVERN"));
    static const uint16_t borders[8] = {0x1e56, 0x1e58, 0x1e5a, 0x1e5c, 0x1e5e, 0x1e60, 0x1e68, 0x1e6e};
    const unsigned ledge_x = 3170, ledge = 688, ladder_x = 3016, platform = 880, hall = 960, arena_x = 3104;
    check(first + 1 < MmxMetroidDropCount() && d->room == d0->room && d->to == d0->to,
          "the Ice Cavern has a second pit into Conduit Works");
    bool in = mt_arrive_at(c->stage, c->cp, c->x, c->floor, c->facing);
    for (unsigned i = 0; i < 8; ++i) put16(borders[i], c->cam[i & 3]);
    mt_place(ledge_x, ledge);
    check(in && mv_word(0xbad) >= d->x0 && mv_word(0xbad) <= d->x1, "X stands on the ice beside the second pit");
    for (int t = 0; t < 400 && mt_state().pending == MMX_METROID_IDLE; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    bool down = mt_await_load();
    bool bg2_switch = false;
    for (unsigned e = 0x1d08; e < 0x1d08 + 16 * 0x10; e += 0x10) bg2_switch |= g_ram[e] && g_ram[e + 10] == 0x0d;
    mv_status("beside the ladder");
    check(down && g_ram[0x1f7a] == d->stage && MmxMetroidRoomIndex(d->stage, mv_word(0xbad), mv_word(0xbb0)) == d->to &&
              mt_floor_near(d->floor - 17u) && mv_word(0xbad) >= d->lx0 && mv_word(0xbad) <= d->lx1 && mt_on_screen(),
          "falling into the Ice Cavern's second pit lands X beside Conduit Works' ladder down");
    check(bg2_switch && g_ram[0x1e89] == 2, "the stage's BG2 switch by the ladder is in play as X lands");
    for (int t = 0; t < 600 && abs((int)mv_word(0xbad) - (int)ladder_x) > 2; ++t)
      mt_frame_safe(mv_word(0xbad) < ladder_x ? SNES_PAD_RIGHT : SNES_PAD_LEFT);
    for (int t = 0; t < 300 && (mv_word(0xbb0) + 17u != platform || g_ram[0xbaa]); ++t) mt_frame_safe(SNES_PAD_DOWN);
    for (int t = 0; t < 300 && mv_word(0xbb0) + 17u < hall - 16u; ++t)
      mt_frame_safe(mv_word(0xbb0) + 17u == platform ? SNES_PAD_LEFT : 0);
    for (int t = 0; t < 120 && !(mv_word(0xbb0) + 17u == hall && !g_ram[0xbaa]); ++t) mt_frame_safe(0);
    check(mv_word(0xbb0) + 17u == hall && g_ram[0x1e89] == 0x0c, "down the ladder, the hall under the platform shows the Slimer's BG2");
    for (int t = 0; t < 600 && mv_word(0xbad) < arena_x; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    mv_status("slimer arena");
    check(mt_fight_slimer(), "the Thunder Slimer stays in its arena through its leap to the ceiling, and goes down to X's buster");
    g_ram[0xbd8] &= (uint8_t)~0x80;
  }

  /* The second pit used to land X in the hall under the platform, so saves
   * hold stations there: CONTINUE, or a death, returns X there with the
   * camera down in the hall, where the BG2 switch is never spawned. The
   * arrival sets the Slimer's BG2 up itself. */
  {
    const unsigned hall_x = 3021, hall = 960, arena_x = 3104;
    bool in = mt_arrive_at(6, 1, hall_x, hall, 1);
    mv_status("hall station");
    /* The BG2 loader draws a screen in about 16 frames; X stands by then. */
    for (int t = 0; t < 60 && g_ram[0x1e89] != 0x0c; ++t) mt_frame_safe(0);
    check(in && mt_floor_near(hall - 17u) && g_ram[0x1e89] == 0x0c && (g_ram[0xc0] & 2),
          "arriving in the hall under Conduit Works' platform sets up the Slimer's BG2");
    for (int t = 0; t < 600 && mv_word(0xbad) < arena_x; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    check(mt_fight_slimer(), "from there, the Thunder Slimer stays in its arena through its leap and goes down");
    g_ram[0xbd8] &= (uint8_t)~0x80;
  }

  /* The towers' enemies: Ladder Yadders on ladders and Jammingers, each in a
   * tower, none on a waypoint's screen. Arriving beside a Jamminger spawns it,
   * flagged so it doesn't spawn twice. */
  {
    unsigned n = MmxMetroidTowerEnemyCount(), yadders = 0, jammers = 0, misplaced = 0, jammer = MMX_METROID_NONE;
    for (unsigned i = 0; i < n; ++i) {
      const MmxMetroidTowerEnemy *e = MmxMetroidTowerEnemyAt(i);
      unsigned room = MmxMetroidRoomIndex(7, e->x, e->y);
      bool tower = room != MMX_METROID_NONE && MmxMetroidRoomAt(room)->kind == MMX_METROID_ROOM_SHAFT;
      for (unsigned w = 0; w < MmxMetroidWaypointCount(); ++w) {
        const MmxMetroidWaypoint *p = MmxMetroidWaypointAt(w);
        if (p->stage == 7 && p->x >> 8 == e->x >> 8 && p->floor >> 8 == e->y >> 8) tower = false;
      }
      misplaced += !tower;
      yadders += e->id == 0x3b; jammers += e->id == 0x36;
      if (e->id == 0x36 && e->x >> 8 == 4528 >> 8 && e->y >> 8 == 5448 >> 8) jammer = i;
    }
    printf("  the towers hold %u Ladder Yadders and %u Jammingers%c", yadders, jammers, 10);
    check(yadders >= 20 && jammers >= 10 && yadders + jammers == n && !misplaced,
          "every tower has enemies, each inside a tower and off the waypoints' screens");
    check(jammer != MMX_METROID_NONE && mt_arrive_at(7, 1, 4408, 5488, 1), "X arrives on the West Spire's lowest girder");
    unsigned flag = jammer != MMX_METROID_NONE ? MmxMetroidTowerEnemyFlag(jammer) : 0, found = 0, most = 0;
    bool flagged = flag && g_ram[flag] == 1;
    for (int t = 0; t < 60; ++t) {
      unsigned k = 0;
      for (unsigned e = 0xe68; e < 0xe68 + 15 * 0x40; e += 0x40)
        if ((g_ram[e] || g_ram[e + 1]) && g_ram[e + 10] == 0x36 && mv_word(e + 12) == flag) ++k;
      if (!t) found = k;
      if (k > most) most = k;
      mt_frame_safe(0);
    }
    check(found == 1 && most == 1 && flagged, "the girder's Jamminger spawns once, flagged");
    g_ram[0xbd8] &= (uint8_t)~0x80;
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* The Cruiziler's shaft: shot down, the Cruiziler sinks through the seabed
   * at the Sunken Wreck's east end into the Utuboros den, which lies under
   * the Octopus Deep and holds its heart tank. X walks east from the foot of
   * the shaft into the den, the camera following him past the Sunken Wreck's
   * edge, takes the heart and climbs the shaft's east wall back out, breaking
   * the still-sealed east door's barrier on the ledge at its top. The
   * Cruiziler and Utuboros are shot down by setting their fatal-hit state,
   * and X is kept invulnerable on the way. */
  {
    const unsigned seabed_x = 5488, seabed_y = 752; /* the seabed over the shaft */
    check(mt_arrive_at(1, 1, 4700, 352, 1) && mt_solid(1, seabed_x, seabed_y) == 1,
          "X arrives on the Sunken Wreck's pier, the seabed whole");
    unsigned cruiziler = 0;
    for (int t = 0; t < 240 && !cruiziler; ++t) { mt_frame_safe(SNES_PAD_RIGHT); cruiziler = mt_event_slot(0x28); }
    check(cruiziler && mt_kill_event(0x28), "walking east along the pier brings the Cruiziler");
    bool sunk = false;
    for (int t = 0; t < 900 && !sunk; ++t) { mt_frame_safe(0); sunk = g_ram[cruiziler + 1] == 6; }
    printf("  the Cruiziler came to rest at (%u,%u)%c", mv_word(cruiziler + 5), mv_word(cruiziler + 8), 10);
    check(sunk && mv_word(cruiziler + 8) > 1100 && mt_solid(1, seabed_x, seabed_y) == 0,
          "shot down, the Cruiziler sinks through the seabed into the shaft below");
    /* West of the line at x 5176 where the background set changes, so X
     * crosses it on foot; then over the seabed and down the hole. */
    mt_place(5110, 688);
    for (int k = 0; k < 3; ++k) {
      for (int t = 0; t < 40; ++t) mt_frame_safe(SNES_PAD_RIGHT | SNES_PAD_B);
      for (int t = 0; t < 6; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    }
    for (int t = 0; t < 400 && mv_word(0xbb0) < 1180; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    mt_idle(10);
    mv_status("shaft");
    check(mv_word(0xbb0) >= 1180 && mv_word(0xbad) < 5600 && mt_state().room == 31,
          "X drops down the hole to the foot of the shaft, still in the Sunken Wreck");
    unsigned room_edge = MmxMetroidRoomAt(31)->x1;
    for (int t = 0; t < 120 && mv_word(0xbad) < room_edge + 8; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    mt_idle(20);
    mv_status("den");
    unsigned px = mv_word(0xbad), cx = mv_word(0x1e4d);
    check(px >= room_edge + 8 && mt_state().room == 32 && cx + 256 > room_edge && px > cx + 8 && px < cx + 248,
          "X walks east from the shaft into the den under the Octopus Deep, the camera following");
    mv_bmp("mt-octopus-den.bmp");
    const MmxMetroidItem *heart = MmxMetroidItemAt(0);
    check(heart->stage == 1 && !MmxMetroidItemOwned(g_ram, heart), "the Octopus Deep's heart tank is not yet taken");
    g_ram[0xbd8] |= 0x80;
    mt_place(heart->x - 40u, heart->y + 12u);
    for (int t = 0; t < 120 && !MmxMetroidItemOwned(g_ram, heart); ++t) mt_frame_safe(SNES_PAD_RIGHT);
    check(MmxMetroidItemOwned(g_ram, heart), "the den's far end holds the heart tank, and X takes it");
    for (int t = 0; t < 120; ++t) mt_frame_safe(0);
    /* Utuboros holds the camera to the den until it falls. */
    mt_kill_event(0x23);
    for (int t = 0; t < 600 && mt_event_slot(0x23); ++t) mt_frame_safe(0);
    g_ram[0xbd8] |= 0x80;
    mt_place(room_edge + 24u, 1216);
    for (int t = 0; t < 120 && mv_word(0xbad) > 5592; ++t) mt_frame_safe(SNES_PAD_LEFT);
    mt_idle(30);
    check(mt_state().room == 31 && mv_word(0x1e4d) <= MmxMetroidRoomAt(31)->x1 - 256u,
          "back at the foot of the shaft, the Sunken Wreck's camera holds again");
    /* Up the east wall: jump onto it, then kick off it and back, holding
     * toward it, until X is over the seabed east of the hole; let go there,
     * short of the door. The Sunken Wreck's east door is still sealed, and
     * its barrier stands on the ledge at the wall's top, holding X off it.
     * Storm Tornado, which every way into the Ocean has needed, breaks it:
     * fired east over the ledge from a kick off the wall's top. */
    const unsigned east_door = mt_find_seam("SUNKEN WRECK", "EAST TOWER");
    MmxMetroidState sealed = mt_state();
    check(!MmxMetroidSeamOpen(&sealed, g_ram, east_door), "the Sunken Wreck's east door is still sealed");
    uint8_t tornado = g_ram[0x1f90], weapon = g_ram[0xbdb];
    g_ram[0x1f90] = 0xdc; g_ram[0xbdb] = 10;
    for (int t = 0; t < 20; ++t) mt_frame_safe(SNES_PAD_B);
    bool broke = false;
    for (int t = 0; t < 1200 && !(mv_word(0xbad) >= 5600 && mv_word(0xbb0) + 17 <= 704); ++t) {
      uint16_t pad = (uint16_t)(SNES_PAD_RIGHT | (t % 16 < 6 ? SNES_PAD_B : 0));
      if (!broke && g_ram[0xbaa] == 0x08 && mv_word(0xbb0) + 17 < 720 && t % 4 == 0) pad |= SNES_PAD_Y;
      mt_frame_safe(pad);
      broke = broke || ((mt_state().unlocked >> east_door) & 1);
    }
    mt_idle(30);
    g_ram[0x1f90] = tornado; g_ram[0xbdb] = weapon;
    mv_status("seabed");
    check(broke && mt_playing() && g_ram[0x1f7a] == 1 && mt_floor_near(704 - 17) && mt_state().room == 31 &&
              mv_word(0x1e4d) <= MmxMetroidRoomAt(31)->x1 - 256u,
          "a Storm Tornado from the shaft breaks the door's barrier, and X climbs the east wall back to the seabed");
    g_ram[0xbd8] &= (uint8_t)~0x80;
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* Frost Ridge's lower floor runs on east under the door to the Penguin
   * Glacier, which stands on the floor above it. From the pad X walks to the
   * lower floor's east end, jumps the pit, and kicks up the post and the
   * dip's east wall onto the glacier's upper floor, the camera following him
   * past Frost Ridge's edge, where it used to stop him. Back west from the
   * glacier, Frost Ridge's camera reaches west again: it is not left at the
   * passage's edge. X is kept invulnerable. */
  {
    unsigned frost = MMX_METROID_NONE;
    for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) if (MmxMetroidWaypointAt(i)->room == 11) frost = i;
    MmxMetroidState saved = mt_state();
    bool there = frost < MmxMetroidWaypointCount();
    if (there) {
      MmxMetroidState m = saved; m.waypoints |= (uint16_t)(1u << frost); m.warp_menu = (uint8_t)(frost + 1);
      MmxMetroidSetState(&m);
      frame(SNES_PAD_A);
      there = mt_wait(1500) && g_ram[0x1f7a] == 8 && mt_state().room == 11;
    }
    const unsigned edge = MmxMetroidRoomAt(11)->x1;
    check(there && mv_word(0x1e60) == edge - 256u, "warped to Frost Ridge's pad, its camera stops at the room's edge");
    g_ram[0xbd8] |= 0x80;
    mt_place(5540, 928);
    /* The Armor Soldier there, its Ride Armor (which X would board, and could
     * not kick up walls in) and the Tombots. */
    mt_clear_enemies(); g_ram[0xe18] = 0;
    for (int t = 0; t < 200 && mv_word(0xbad) < 5672; ++t) mt_frame_safe(SNES_PAD_RIGHT);
    for (int t = 0; t < 30; ++t) mt_frame_safe(SNES_PAD_RIGHT | SNES_PAD_B);
    for (int t = 0; t < 900 && !(mv_word(0xbad) >= 6000 && mv_word(0xbb0) + 17 <= 680); ++t) mt_frame_safe(mt_east_kick(t));
    mt_idle(20);
    mv_status("glacier");
    mv_bmp("mt-frost-passage.bmp");
    unsigned px = mv_word(0xbad), cx = mv_word(0x1e4d);
    check(mt_playing() && px >= 6000 && mv_word(0xbb0) + 17 <= 680 && mt_state().room == 12 && px > cx + 8 && px < cx + 248,
          "from Frost Ridge's lower floor X goes on under its door onto the Penguin Glacier, the camera following");
    /* Back west the way X came: off the upper floor's west edge into the dip
     * (the stage's camera zone there lowers the view again), kicking up the
     * post (x 5792..5823) and walking off it, then over the pit and two more
     * into Frost Ridge's last screens, jumping from the ground. */
    bool died = false;
    for (int t = 0; t < 900 && !died && mv_word(0xbad) > 5823; ++t)
      mt_frame_watch((uint16_t)(SNES_PAD_LEFT | (t % 16 < 6 ? SNES_PAD_B : 0)), &died);
    const unsigned jumps[3] = {5738, 5512, 5380};
    for (unsigned j = 0; j < 3 && !died; ++j) {
      for (int t = 0; t < 200 && !died && (mv_word(0xbad) > jumps[j] || g_ram[0xbaa] != 0x04); ++t)
        mt_frame_watch(SNES_PAD_LEFT, &died);
      for (int t = 0; t < 30; ++t) mt_frame_watch(SNES_PAD_LEFT | SNES_PAD_B, &died);
    }
    for (int t = 0; t < 40; ++t) mt_frame_watch(SNES_PAD_LEFT, &died);
    mt_idle(20);
    mv_status("ridge");
    px = mv_word(0xbad); cx = mv_word(0x1e4d);
    check(!died && mt_playing() && px < 5300 && px > 5216 && mt_state().room == 11 && mv_word(0x1e5e) == MmxMetroidRoomAt(11)->x0 &&
              mv_word(0x1e60) == edge - 256u && px > cx + 8,
          "walking back west, X is in Frost Ridge again, with its own camera");
    g_ram[0xbd8] &= (uint8_t)~0x80;
    MmxMetroidState back = mt_state(); back.waypoints = saved.waypoints; MmxMetroidSetState(&back);
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* The Far West Tower: the Maverick Radar on its base, taken by walking onto
   * it, marks the Mavericks left on the map; the tower's ladders climb from
   * the base, past the Scrap Yard's sealed door, to the Highway Ramp's. */
  {
    const MmxMetroidUpgrade *radar = MmxMetroidUpgradeAt(MMX_METROID_UPGRADE_RADAR);
    const MmxMetroidSide *high = mt_side(MT_FAR_WEST_HIGH_SEAM, 1);
    MmxMetroidState none = mt_state();
    check(radar && !MmxMetroidUpgradeOwned(&none, MMX_METROID_UPGRADE_RADAR), "a new game starts without the radar");
    check(mt_teleport(MT_FAR_WEST_HIGH_SEAM * 2 + 1) && g_ram[0x1f7a] == 7 && mt_state().room == high->room,
          "the Far West Tower loads at the Highway Ramp's door");
    mt_place(radar->x + 24u, radar->floor);
    mv_bmp("mt-radar.bmp");
    MmxMetroidState beside = mt_state();
    check(!MmxMetroidUpgradeOwned(&beside, MMX_METROID_UPGRADE_RADAR) && mt_floor_near(radar->floor - 17u),
          "X stands on the tower's base beside the radar");
    mt_walk_to((int)radar->x);
    MmxMetroidState got = mt_state();
    check(MmxMetroidUpgradeOwned(&got, MMX_METROID_UPGRADE_RADAR) && got.upgrade_flash,
          "walking onto the Maverick Radar takes it");
    mt_idle(30);
    mv_bmp("mt-radar-notice.bmp");
    unsigned lost = 0, marked = 0;
    for (unsigned i = 0; i < MmxMetroidBossCount(); ++i) {
      const MmxMetroidBoss *b = MmxMetroidBossAt(i);
      unsigned room = MmxMetroidRoomIndex(b->stage, b->x, b->y);
      if (room == MMX_METROID_NONE || !MmxMetroidRoomScreen(room, b->x >> 8, b->y >> 8)) {
        printf("  FAIL boss %s at (%u,%u) lies in no room%c", b->name, b->x, b->y, 10); ++lost;
      }
      marked += MmxMetroidBossMarked(g_ram, b);
    }
    check(!lost && MmxMetroidBossCount() == 9, "every boss the radar marks lies on a screen of a room on the map");
    check(marked == 8 - MmxMetroidBossesDefeated(g_ram), "the radar marks the Mavericks left, and not yet Sigma");
    frame(SNES_PAD_SELECT); frame(0); mt_idle(4);
    check(mt_state().map_open, "the map opens with the radar");
    mv_bmp("mt-radar-map-local.bmp");
    frame(SNES_PAD_L); mt_idle(4);
    mv_bmp("mt-radar-map-world.bmp");
    frame(SNES_PAD_SELECT); frame(0); frame(0);
    check(!mt_state().map_open, "and closes");
    bool up = mt_climb(high->floor);
    mt_idle(10);
    mv_status("far west tower top");
    check(up, "the Far West Tower's ladders climb from its base to the Highway Ramp's door");
    mv_bmp("mt-far-west.bmp");
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* The Sunken Wreck: the Item Radar on the sandy rise in its westmost
   * screen, taken by walking west from the room's pad, shows every item left
   * on the map, on screens X has never seen as well. Every way into the room
   * reaches it: the camera's left border reaches the room's west edge after a
   * warp to the pad, an arrival at the east door and a restart at the stage's
   * mid checkpoint, whose own border (x 4032) keeps X from going back in the
   * original game. */
  {
    const unsigned which = MMX_METROID_UPGRADE_ITEM_RADAR, wreck = mt_find_seam("SHALLOWS", "SUNKEN WRECK"),
                   east = mt_find_seam("SUNKEN WRECK", "EAST TOWER");
    const MmxMetroidUpgrade *radar = MmxMetroidUpgradeAt(which);
    const MmxMetroidSide *door = mt_side(wreck, 1);
    const MmxMetroidRoom *room = MmxMetroidRoomAt(door->room);
    unsigned pad = MMX_METROID_NONE;
    for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) if (MmxMetroidWaypointAt(i)->room == door->room) pad = i;
    MmxMetroidState none = mt_state();
    check(radar && radar->stage == door->stage && radar->room == door->room && radar->x >= room->x0 &&
              radar->x < room->x0 + 256u && pad != MMX_METROID_NONE && !MmxMetroidUpgradeOwned(&none, which),
          "the Item Radar stands in the Sunken Wreck's westmost screen, and a new game starts without it");
    /* An item left on a screen X has not seen yet. */
    const MmxMetroidItem *unseen = NULL;
    for (unsigned i = 0; i < MmxMetroidItemCount() && !unseen; ++i) {
      const MmxMetroidItem *t = MmxMetroidItemAt(i);
      if (!MmxMetroidItemOwned(g_ram, t) && !MmxMetroidVisited(&none, t->stage, t->x >> 8, t->y >> 8)) unseen = t;
    }
    check(unseen && (MmxMetroidRevealMap() || !MmxMetroidMapShowsPickup(&none, unseen->stage, unseen->x, unseen->y)),
          "without the Item Radar, the map leaves out an item on a screen X has not seen");
    check(mt_teleport(east * 2) && g_ram[0x1f7a] == door->stage && mt_state().room == door->room &&
              mv_word(0x1e56) <= room->x0,
          "arriving at the Sunken Wreck's east door, the camera reaches the room's west end");
    MmxMetroidState m = mt_state();
    m.waypoints |= (uint16_t)(1u << pad); m.warp_menu = (uint8_t)(pad + 1); MmxMetroidSetState(&m);
    frame(SNES_PAD_A);
    check(mt_wait(1500) && g_ram[0x1f7a] == door->stage && MmxMetroidWaypointUnder(g_ram) == pad &&
              mv_word(0x1e56) <= room->x0,
          "after a warp to the Sunken Wreck's pad, the camera reaches the room's west end");
    mt_idle(12);
    /* West along the seabed, out of the pit west of the pad by wall kicks up
     * its west wall (112 px, x 3935), and up the rise; invulnerable so that
     * the wreck's fish can't knock X back. */
    for (int t = 0; t < 900 && !(mt_state().upgrades >> which & 1) && (int)mv_word(0xbad) > (int)radar->x - 8; ++t) {
      mt_clear_enemies(); mt_frame_safe(mt_west_kick(t));
    }
    for (int t = 0; t < 60 && g_ram[0xbaa]; ++t) mt_frame_safe(0);
    for (int t = 0; t < 4; ++t) mt_frame_safe(0);
    g_ram[0xbd8] &= (uint8_t)~0x80;
    MmxMetroidState got = mt_state();
    mv_status("item radar");
    check(MmxMetroidUpgradeOwned(&got, which) && got.upgrade_flash && mt_floor_near(radar->floor - 17u),
          "walking west from the pad and up the rise onto the Item Radar takes it");
    mt_idle(30);
    mv_bmp("mt-item-radar-notice.bmp");
    check(MmxMetroidMapShowsPickup(&got, unseen->stage, unseen->x, unseen->y),
          "with the Item Radar, the map shows the item X has not seen");
    unsigned lost = 0;
    for (unsigned i = 0; i < MmxMetroidItemCount(); ++i) {
      const MmxMetroidItem *t = MmxMetroidItemAt(i);
      unsigned r = MmxMetroidRoomIndex(t->stage, t->x, t->y);
      if (r == MMX_METROID_NONE || !MmxMetroidRoomScreen(r, t->x >> 8, t->y >> 8)) {
        printf("  FAIL item at stage %u (%u,%u) lies in no room%c", t->stage, t->x, t->y, 10); ++lost;
      }
    }
    check(!lost, "every item the Item Radar shows lies on a screen of a room on the map");
    frame(SNES_PAD_SELECT); frame(0); mt_idle(4);
    check(mt_state().map_open, "the map opens with the Item Radar");
    mv_bmp("mt-item-radar-map-local.bmp");
    frame(SNES_PAD_L); mt_idle(4);
    mv_bmp("mt-item-radar-map-world.bmp");
    frame(SNES_PAD_SELECT); frame(0); frame(0);
    check(!mt_state().map_open, "and closes");
    for (int t = 0; t < 600 && mt_state().pending == MMX_METROID_IDLE; ++t) { mt_clear_enemies(); mt_frame_safe(SNES_PAD_LEFT); }
    g_ram[0xbd8] &= (uint8_t)~0x80;
    bool crossed = mt_wait(1500);
    mt_idle(12);
    {
      char why[128] = "";
      check(crossed && mt_door_ok(wreck * 2, why, sizeof why), "on west, the Sunken Wreck's west door leads into the Shallows");
      if (*why) printf("  %s%c", why, 10);
    }
    /* Back in from the Shallows and east past the mid checkpoint, then a
     * death: X restarts at that checkpoint, and can still go back west. */
    check(mt_seam(wreck, 0, NULL), "and back east into the Sunken Wreck");
    for (int t = 0; t < 900 && mv_word(0xbad) < 4240; ++t) { mt_clear_enemies(); mt_frame_safe(mt_east_kick(t)); }
    for (int t = 0; t < 60 && g_ram[0xbaa]; ++t) mt_frame_safe(0);
    mt_idle(4);
    g_ram[0xbd8] &= (uint8_t)~0x80;
    check(g_ram[0x1f81] == 1 && mt_state().room == door->room, "X passes the stage's mid checkpoint in the Sunken Wreck");
    mt_kill();
    bool died = false;
    for (unsigned t = 0; t < 900 && !(died && mt_playing()); ++t) {
      frame(0); if (g_ram[0xd3] != 4 || !mt_playing()) died = true;
    }
    mt_idle(20);
    mv_status("restart at the wreck's checkpoint");
    unsigned restart_x = mv_word(0xbad);
    for (int t = 0; t < 900 && mv_word(0xbad) > 3900; ++t) { mt_clear_enemies(); mt_frame_safe(mt_west_kick(t)); }
    g_ram[0xbd8] &= (uint8_t)~0x80;
    check(died && g_ram[0x1f7a] == door->stage && restart_x > 4032 && mv_word(0x1e56) <= room->x0 && mv_word(0xbad) <= 3900,
          "after a death past it, X restarts at the mid checkpoint and can walk back west of its old camera border");
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* Waypoints: standing on the Middle Spire's pad finds it, Up opens the warp
   * menu with play frozen, and the Central Tower's pad, found from the start,
   * is a warp away. Then a warp to every waypoint in turn. */
  {
    /* The East Tower climb and the Mine drop have walked over two pads. */
    MmxMetroidState w0 = mt_state(); w0.waypoints = 1; MmxMetroidSetState(&w0);
    const MmxMetroidWaypoint *home = MmxMetroidWaypointAt(0), *spire = MmxMetroidWaypointAt(1);
    check(mt_arrive_at(spire->stage, spire->cp, spire->x, spire->floor, 1), "X arrives on the Middle Spire's pad");
    mt_idle(2);
    MmxMetroidState w1 = mt_state();
    check(MmxMetroidWaypointFound(&w1, 1) && w1.warp_flash, "standing on a pad finds its waypoint");
    /* Past the fade-in, on a frame where the blinking notice shows. */
    for (int t = 0; t < 60 && (mt_state().warp_flash > 90 || (mt_state().warp_flash & 8)); ++t) frame(0);
    mv_bmp("mt-waypoint-found.bmp");
    frame(SNES_PAD_UP); frame(0);
    unsigned x0 = mv_word(0xbad);
    for (int t = 0; t < 10; ++t) frame(SNES_PAD_RIGHT);
    check(mt_state().warp_menu == 2 && mv_word(0xbad) == x0, "Up on a found pad opens the warp menu, and play is frozen");
    mt_idle(4);
    mv_bmp("mt-warp-menu.bmp");
    frame(SNES_PAD_DOWN); frame(0);
    check(mt_state().warp_menu == 1, "Down moves to the next waypoint found, past those not found");
    frame(SNES_PAD_RIGHT); frame(0);
    check(mt_state().warp_menu == 2, "Right moves across to the list's second column");
    frame(SNES_PAD_LEFT); frame(0);
    check(mt_state().warp_menu == 1, "and Left back to the first");
    frame(SNES_PAD_A);
    bool warped = mt_wait(1500);
    mt_idle(30);
    mv_status("warped home");
    check(warped && g_ram[0x1f7a] == home->stage && mt_near(0xbad, home->x, 2) && mt_floor_near(home->floor - 17u) &&
              mt_state().room == home->room,
          "choosing a waypoint warps X onto its pad");
    {
      MmxMetroidState all = mt_state();
      all.waypoints = (uint16_t)((1u << MmxMetroidWaypointCount()) - 1); MmxMetroidSetState(&all);
      unsigned failed = 0;
      for (unsigned k = 1; k <= MmxMetroidWaypointCount(); ++k) {
        unsigned i = k % MmxMetroidWaypointCount();
        const MmxMetroidWaypoint *w = MmxMetroidWaypointAt(i);
        MmxMetroidState m = mt_state(); m.warp_menu = (uint8_t)(i + 1); MmxMetroidSetState(&m);
        frame(SNES_PAD_A);
        bool ok = mt_wait(1500);
        mt_idle(30);
        int on_screen = (int)mv_word(0xbb0) - (int)mv_word(0x1e50), on_x = (int)mv_word(0xbad) - (int)mv_word(0x1e4d);
        ok = ok && g_ram[0x1f7a] == w->stage && mt_near(0xbad, w->x, 3) && mt_floor_near(w->floor - 17u) &&
            mt_state().room == w->room && MmxMetroidWaypointUnder(g_ram) == i && on_screen > 16 && on_screen < 224 &&
            on_x > 16 && on_x < 240;
        char bmp[48];
        snprintf(bmp, sizeof bmp, "mt-warp-%02u.bmp", i);
        mv_bmp(bmp);
        printf("%s warp to waypoint %u (%s): p=(%u,%u) cam=(%u,%u)%c", ok ? "  ok  " : "  FAIL", i,
               MmxMetroidRoomAt(w->room)->name, mv_word(0xbad), mv_word(0xbb0), mv_word(0x1e4d), mv_word(0x1e50), 10);
        failed += !ok;
      }
      check(!failed, "a warp reaches every waypoint, X standing on its pad");
      /* The pad warped to is where a death restarts X (the Broken Overpass's
       * pad, on a floor flat well beyond the 20 px X is moved). */
      const MmxMetroidWaypoint *w = MmxMetroidWaypointAt(6);
      MmxMetroidState m = mt_state(); m.warp_menu = 7; MmxMetroidSetState(&m);
      frame(SNES_PAD_A);
      bool there = mt_wait(1500);
      mt_idle(30);
      mt_place(w->x + 20u, w->floor);
      mt_kill();
      bool died = false;
      for (unsigned t = 0; t < 900 && !(died && mt_playing()); ++t) {
        frame(0); if (g_ram[0xd3] != 4 || !mt_playing()) died = true;
      }
      mt_idle(30);
      mv_status("respawned after a warp");
      check(there && died && g_ram[0x1f7a] == w->stage && mt_near(0xbad, w->x, 3) && mt_floor_near(w->floor - 17u),
            "a death after a warp restarts X on the pad he warped to");
      /* The Sky Tower's pad, west of the face's top, brings its own camera
       * borders, which a death there brings back: the face's checkpoint
       * would hold the camera to the face floor. */
      unsigned sky = MMX_METROID_NONE;
      for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) if (MmxMetroidWaypointAt(i)->room == 8) sky = i;
      const MmxMetroidWaypoint *sw = MmxMetroidWaypointAt(sky);
      bool sky_ok = sw != NULL, platform = false;
      if (sky_ok) {
        m = mt_state(); m.warp_menu = (uint8_t)(sky + 1); MmxMetroidSetState(&m);
        frame(SNES_PAD_A);
        sky_ok = mt_wait(1500);
        mt_idle(30);
        /* The hovering platform west of the pad (event $16, with its turret)
         * glides over the pad during the beam-in; the arrival leaves it. */
        platform = mt_event_slot(0x16) != 0 && mt_event_slot(0x17) != 0;
        mt_kill();
        died = false;
        for (unsigned t = 0; t < 900 && !(died && mt_playing()); ++t) {
          frame(0); if (g_ram[0xd3] != 4 || !mt_playing()) died = true;
        }
        mt_idle(30);
        mv_status("respawned on the Sky Tower's pad");
        mv_bmp("mt-sky-pad.bmp");
        int on_x = (int)mv_word(0xbad) - (int)mv_word(0x1e4d);
        sky_ok = sky_ok && died && g_ram[0x1f7a] == 7 && mt_near(0xbad, sw->x, 3) && mt_floor_near(sw->floor - 17u) &&
            mv_word(0x1e56) == sw->cam[0] && on_x > 16 && on_x < 240;
      }
      check(sky_ok, "the Sky Tower has a waypoint, and a death on its pad restarts X there in view");
      check(platform, "a warp to the Sky Tower's pad keeps the hovering platform beside it");
      /* Arriving at the face's Jungle door, above the face's camera
       * triggers, X can still walk through the doorway west of the face
       * into the pad's screen. */
      unsigned jungle = MMX_METROID_NONE;
      for (unsigned k = 0; k < MmxMetroidSeamCount(); ++k)
        if (mt_side(k, 0)->room == 8 && MmxMetroidSeamAt(k)->lock != MMX_METROID_LOCK_ALL) jungle = k;
      bool walk_in = jungle != MMX_METROID_NONE && mt_teleport(jungle * 2);
      if (walk_in) {
        mt_place(1556, 944); /* the doorway's floor, on the face's west wall */
        for (int t = 0; t < 120; ++t) frame(SNES_PAD_LEFT);
        mt_idle(20);
        mv_status("walked in from the face");
        mv_bmp("mt-sky-door.bmp");
        int on_x = (int)mv_word(0xbad) - (int)mv_word(0x1e4d);
        walk_in = mv_word(0xbad) < sw->x + 32 && mt_floor_near(sw->floor - 17u) && on_x > 16 && on_x < 240;
      }
      check(walk_in, "after the face's Jungle door, X walks through the doorway to the Sky Tower's pad");
      MmxMetroidState back = mt_state(); back.waypoints = 3; MmxMetroidSetState(&back);
    }
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* A Ride Armor finds a pad. Frost Ridge's pad lies under the empty armor
   * Chill Penguin's stage leaves there (event $2F, subID 1, which the
   * arrival removes from the pad: the camera brings it back). Piloting it,
   * X stands at the armor's position, 34 px above the floor. Up there does
   * not open the warp menu, since Up and Jump step out of the armor. */
  {
    unsigned frost = MMX_METROID_NONE;
    for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) if (MmxMetroidWaypointAt(i)->room == 11) frost = i;
    const MmxMetroidWaypoint *fw = MmxMetroidWaypointAt(frost);
    MmxMetroidState saved = mt_state();
    bool there = fw != NULL, armor = false, boarded = false, found = false, no_menu = false, stepped_out = false;
    if (there) {
      MmxMetroidState m = saved; m.waypoints |= (uint16_t)(1u << frost); m.warp_menu = (uint8_t)(frost + 1);
      MmxMetroidSetState(&m);
      frame(SNES_PAD_A);
      there = mt_wait(1500) && g_ram[0x1f7a] == fw->stage;
      mt_idle(30);
    }
    if (there) {
      for (int t = 0; t < 60; ++t) mt_frame_safe(SNES_PAD_LEFT); /* to the step west of the pad */
      mt_idle(10);
      mt_spawn_view(); /* as the camera would, coming back from the west */
      mt_idle(20);
      armor = g_ram[0xe18] && !(g_ram[0xe22] & 0x40) && abs((int)mv_word(0xe1d) - (int)fw->x) <= 14;
      for (int t = 0; t < 240 && !boarded; ++t) { mt_frame_safe(SNES_PAD_RIGHT); boarded = MmxMetroidInRideArmor(g_ram); }
      for (int t = 0; t < 60; ++t) mt_frame_safe(0); /* the boarding animation */
      for (int t = 0; t < 40; ++t) mt_frame_safe(SNES_PAD_RIGHT); /* off the pad */
      for (int t = 0; t < 10; ++t) mt_frame_safe(0);
      MmxMetroidState m = mt_state(); m.waypoints &= (uint16_t)~(1u << frost); MmxMetroidSetState(&m);
      bool off = MmxMetroidWaypointUnder(g_ram) == MMX_METROID_NONE;
      for (int t = 0; t < 90 && !found; ++t) {
        mt_frame_safe(SNES_PAD_LEFT);
        MmxMetroidState s = mt_state();
        found = MmxMetroidWaypointFound(&s, frost) && MmxMetroidInRideArmor(g_ram);
      }
      for (int t = 0; t < 20; ++t) mt_frame_safe(0);
      mv_status("drove a Ride Armor onto Frost Ridge's pad");
      mv_bmp("mt-ride-armor-pad.bmp");
      found = found && off && MmxMetroidWaypointUnder(g_ram) == frost;
      mt_frame_safe(SNES_PAD_UP); mt_frame_safe(SNES_PAD_UP);
      no_menu = !mt_state().warp_menu;
      mt_frame_safe(SNES_PAD_UP | SNES_PAD_B); mt_frame_safe(SNES_PAD_UP | SNES_PAD_B);
      for (int t = 0; t < 12; ++t) mt_frame_safe(0);
      stepped_out = !MmxMetroidInRideArmor(g_ram) && !mt_state().warp_menu;
      g_ram[0xbd8] &= (uint8_t)~0x80;
    }
    check(there && armor && boarded, "X boards the Ride Armor on Frost Ridge's pad");
    check(found, "driving a Ride Armor onto a pad finds its waypoint");
    check(no_menu && stepped_out, "Up in a Ride Armor leaves the warp menu shut, and Up and Jump still step out");
    MmxMetroidState back = mt_state(); back.waypoints = saved.waypoints; MmxMetroidSetState(&back);
    mt_teleport(MT_HOME_SEAM * 2);
  }

  /* Start, then Select: the map over the pause menu. */
  frame(SNES_PAD_START); mt_idle(40);
  check(g_ram[0x1f24] != 0, "Start opens the pause menu");
  mv_bmp("mt-pause.bmp");
  frame(SNES_PAD_SELECT); frame(0);
  check(mt_state().map_open && mt_state().map_paused, "Select on the pause menu opens the map");
  mt_idle(4);
  mv_bmp("mt-pause-map.bmp");
  frame(SNES_PAD_SELECT); mt_idle(4);
  check(!mt_state().map_open && g_ram[0x1f24] != 0, "closing the map returns to the pause menu");
  frame(SNES_PAD_START); mt_idle(60);
  check(g_ram[0x1f24] == 0 && mt_playing(), "Start leaves the pause menu");

  size_t n = RtlSaveSnapshotToMemory(snapshot, sizeof(snapshot));
  check(n != 0, "Metroidvania snapshot saves");
  MmxMetroidState saved = mt_state(), changed = saved;
  changed.unlocked = 0; changed.station_x = 99; changed.visited[7][0] ^= 1; changed.waypoints = 1; changed.upgrades = 0;
  changed.drops_used = changed.climbs_used = 0;
  MmxMetroidSetState(&changed);
  check(RtlLoadSnapshotFromMemory(snapshot, n), "Metroidvania snapshot restores");
  check(mt_state().unlocked == saved.unlocked && mt_state().station_x == saved.station_x &&
      !memcmp(mt_state().visited, saved.visited, sizeof(saved.visited)) && mt_state().waypoints == saved.waypoints &&
      mt_state().upgrades == saved.upgrades && saved.upgrades == 3 && mt_state().drops_used == saved.drops_used &&
      mt_state().climbs_used == saved.climbs_used && saved.drops_used && saved.climbs_used,
      "snapshots carry broken barriers, the station, the explored map, the waypoints found, both radars and the drops and climbs used");
  {
    /* A snapshot from before the drops and climbs used: game chunk version
     * 28, ending in a version 3 state that lacks them. */
    static uint8_t legacy[sizeof(snapshot)];
    size_t chunk = 0, length = n - (sizeof(MmxMetroidState) - offsetof(MmxMetroidState, drops_used));
    for (size_t i = n - 8; i > 8 && !chunk; --i) { uint32_t magic; memcpy(&magic, snapshot + i, 4); if (magic == 0x4d4d5854u) chunk = i; }
    memcpy(legacy, snapshot, length);
    uint32_t version = 28; memcpy(legacy + chunk + 4, &version, 4);
    legacy[n - sizeof(MmxMetroidState)] = 3; /* the state's version byte */
    MmxMetroidSetState(&changed);
    check(chunk && RtlLoadSnapshotFromMemory(legacy, length) && mt_state().unlocked == saved.unlocked &&
              mt_state().station_x == saved.station_x && mt_state().upgrades == 3 && !mt_state().drops_used && !mt_state().climbs_used,
          "an older snapshot, from before the drops and climbs used, restores with none used");
    check(RtlLoadSnapshotFromMemory(snapshot, n) && mt_state().drops_used == saved.drops_used, "and the current snapshot restores again");
  }
  mt_idle(4);
  {
    FILE *f = fopen(path, "rb"); uint8_t image[4096] = {0};
    size_t got = f ? fread(image, 1, sizeof(image), f) : 0; if (f) fclose(f);
    uint64_t unlocked = 0;
    memcpy(&unlocked, image + 16, 8);
    /* Version 5: the waypoints follow the explored map (56 + 13 * 128), then
     * the upgrades, the drops used and the climbs used. */
    unsigned found = image[1720] | image[1721] << 8, owned = image[1722] | image[1723] << 8;
    uint32_t drops_used, climbs_used;
    memcpy(&drops_used, image + 1724, 4); memcpy(&climbs_used, image + 1728, 4);
    check(got == 1736 && !memcmp(image, "MMXMVSAV", 8) && image[8] == 5 && (unlocked >> MT_BOULDER_SEAM & 1) &&
        image[28] == 7 && image[30] == MT_HOME_SEAM * 2 && found == 3 && owned == 3 &&
        drops_used == mt_state().drops_used && climbs_used == mt_state().climbs_used && drops_used && climbs_used,
        "the save file records broken barriers, the station, the waypoints found, both radars and the drops and climbs used");
  }

  /* A death in a tower respawns at the tower station. */
  unsigned hx = mt_state().station_x, hy = mt_state().station_y;
  mt_walk_to(hx < 1664 ? (int)hx + 60 : (int)hx - 60);
  check(mt_state().borders_held && mt_playing(), "X stands in the tower before the fatal hit");
  mt_kill();
  died = false;
  for (unsigned t = 0; t < 900 && !(died && mt_playing()); ++t) {
    frame(0); if (g_ram[0xd3] != 4 || !mt_playing()) died = true;
  }
  mt_idle(20);
  mv_status("respawned");
  check(died && mt_playing() && g_ram[0x1f7a] == 7 && mt_near(0xbad, hx, 2) && mt_near(0xbb0, hy, 2),
      "a death in a tower respawns at the tower station");
  mv_bmp("mt-respawn.bmp");

  /* Into the Snow Field and on to its last checkpoint, then beat Penguin as
   * the eighth Maverick: the native fortress reveal plays, then X is back
   * outside the boss room, at the door of the room before it. */
  MmxMetroidState s = mt_state(); s.pending = MMX_METROID_REQUESTED; s.cross_side = MT_HOME_SEAM * 2 + 1; MmxMetroidSetState(&s);
  for (int t = 0; t < 60 && mt_state().pending != MMX_METROID_LOADING; ++t) frame(0);
  s = mt_state(); s.target_cp = 2; s.arrive_x = s.arrive_y = 0; s.arrive_side = MMX_METROID_NONE; MmxMetroidSetState(&s);
  check(mt_wait(1500) && g_ram[0x1f7a] == 8 && g_ram[0x1f81] == 2, "the Snow Field's last checkpoint loads");
  for (unsigned w = 1; w <= 7; ++w) g_ram[0x1f86 + w * 2] = 0xdc;
  interp_bridge_add_pre_opcode_hook(0x84aadd, mv_boss_hook);
  mv_boss_obj = 0;
  mv_boss_run(6000, true);
  mv_status("boss run end");
  mv_bmp("mt-boss-end.bmp");
  check((g_ram[0x1f96] & 0x40) != 0, "defeating Chill Penguin awards Shotgun Ice");
  /* Only the reveal ($80:9C13) sets this flag; a new game clears it. */
  check((g_ram[0x1f7c] & 0x40) != 0, "the eighth Maverick shows the fortress reveal");
  check(mt_wait(3000), "play resumes after the boss without waiting on the password screen");
  mt_idle(20);
  mv_status("after boss");
  {
    const MmxMetroidSide *before = mt_side(MT_PENGUIN_SEAM, 0);
    check(g_ram[0x1f7a] == 8 && mt_near(0xbad, mt_arrive_x(before), 2) && mt_floor_near(before->floor - 17u) &&
        (g_ram[0xbb9] & 0x40) == 0, "a defeated boss returns X outside its room, facing away");
  }
  check(g_ram[0x1f80] >= 2, "lives stay topped up");
  {
    MmxMetroidState st = mt_state();
    check(MmxMetroidSeamOpen(&st, g_ram, mt_sigma_seam()), "all eight Mavericks open the fortress seam");
  }
  mv_bmp("mt-after-boss.bmp");
  /* Home for the continue run: the Snow Field's door from the tower. */
  check(mt_teleport(MT_HOME_SEAM * 2 + 1), "the Snow Field loads at its door");

  /* Every screen X has stood on in this run, through every seam, tower,
   * warp and the Mine's drop, is one the map shows. The Sky Tower shows the
   * face and the way to Kuwanger's door, not his stage's first half. */
  {
    MmxMetroidState st = mt_state();
    unsigned bad = 0;
    for (unsigned stage = 0; stage < MMX_METROID_STAGES; ++stage)
      for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 32; ++x)
          if (MmxMetroidVisited(&st, stage, x, y) && (MmxMetroidHiddenScreens(stage, y) >> x & 1)) {
            printf("  FAIL X stood on stage %u screen (%u,%u), which the map leaves out%c", stage, x, y, 10);
            ++bad;
          }
    check(!bad, "X never stands on a screen the map leaves out");
    check(MmxMetroidRoomScreen(8, 6, 5) && MmxMetroidRoomScreen(8, 5, 2) && MmxMetroidRoomScreen(8, 7, 0) &&
        !MmxMetroidRoomScreen(8, 5, 12) && !MmxMetroidRoomScreen(8, 0, 23),
        "the Sky Tower's map shows its face and Kuwanger's door, not the first half of his stage");
  }

  /* Seams stay inert while a scripted sequence ($1F7F, the ending's ride)
   * runs. */
  g_ram[0x1f7f] = 1;
  for (int t = 0; t < 60; ++t) frame(SNES_PAD_LEFT);
  check(mt_state().pending == MMX_METROID_IDLE && mt_state().near_seam == MMX_METROID_NONE,
      "seams stay inert while a scripted sequence runs");
  g_ram[0x1f7f] = 0; mt_idle(2);
  if (getenv("MT_MAP_DEMO")) {
    /* Presentation fixture: most rooms explored, a few barriers broken. */
    MmxMetroidState d = mt_state();
    for (unsigned i = 0; i < MmxMetroidRoomCount(); ++i) {
      const MmxMetroidRoom *m = MmxMetroidRoomAt(i);
      if (m->stage >= 9 || m->stage == 5 || i == 18 || i == 36) continue;
      for (unsigned y = m->y0 / 256; y < m->y1 / 256; ++y)
        for (unsigned x = m->x0 / 256; x < m->x1 / 256; ++x)
          if (MmxMetroidRoomScreen(i, x, y)) d.visited[m->stage][y * 4 + x / 8] |= (uint8_t)(1u << (x & 7));
    }
    d.unlocked |= (uint64_t)1 << MT_BOULDER_SEAM | (uint64_t)1 << MT_PLANT_SEAM;
    for (unsigned i = 0; i < MmxMetroidWaypointCount(); ++i) {
      const MmxMetroidWaypoint *w = MmxMetroidWaypointAt(i);
      if (w->stage != 5 && w->room != 18) d.waypoints |= (uint16_t)(1u << i); /* those of explored rooms */
    }
    MmxMetroidSetState(&d);
    frame(SNES_PAD_SELECT); mt_idle(4);
    mv_bmp("mt-demo-local.bmp");
    frame(SNES_PAD_L); mt_idle(4);
    mv_bmp("mt-demo-world.bmp");
    frame(SNES_PAD_L); frame(0); for (int t = 0; t < 30; ++t) frame(SNES_PAD_RIGHT);
    mv_bmp("mt-demo-pan.bmp");
    frame(SNES_PAD_SELECT); frame(0);
    /* The warp menu with those waypoints found, the Frost Ridge's chosen. */
    MmxMetroidState w = mt_state(); w.warp_menu = 8; MmxMetroidSetState(&w);
    mt_idle(4);
    mv_bmp("mt-demo-warp.bmp");
    frame(SNES_PAD_B); frame(0);
  }
}
