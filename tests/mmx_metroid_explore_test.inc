/* Exploratory ROM-backed probes for the metroidvania world mod. */
#include "mmx_weapon_combat.h"
static unsigned mv_word(unsigned a) { return g_ram[a] | g_ram[a + 1] << 8; }
static void mv_bmp(const char *path) {
  static uint32_t pixels[256 * 224];
  if (!MmxRendererDraw(pixels, (MmxRenderView){256, 0, 4.0 / 3.0}, true)) {
    printf("  (no frame for %s)\n", path); return;
  }
  FILE *f = fopen(path, "wb"); if (!f) return;
  uint32_t bytes = 256 * 224 * 4;
  uint32_t header[] = {54 + bytes, 0, 54, 40, 256, (uint32_t)-224, 0x200001, 0, bytes, 0, 0, 0, 0};
  fwrite("BM", 1, 2, f); fwrite(header, sizeof(header), 1, f); fwrite(pixels, bytes, 1, f); fclose(f);
}
static void mv_status(const char *tag) {
  printf("%s: d=%02x%02x%02x%02x stage=%u cp=%u cpf=%u p=(%u,%u) cam=(%u,%u) L=%u R=%u T=%u B=%u hp=%02x act=%02x exist=%02x 1f9b=%02x 1f0b=%02x\n",
      tag, g_ram[0xd1], g_ram[0xd2], g_ram[0xd3], g_ram[0xd4], g_ram[0x1f7a], g_ram[0x1f81], g_ram[0x1f82],
      mv_word(0xbad), mv_word(0xbb0), mv_word(0x1e4d), mv_word(0x1e50), mv_word(0x1e56), mv_word(0x1e58),
      mv_word(0x1e5a), mv_word(0x1e5c), g_ram[0xbcf], g_ram[0xbaa], g_ram[0xba9], g_ram[0x1f9b], g_ram[0x1f0b]);
}
static int mv_req_stage = -1, mv_req_cp = 0;
static int mv_pending_cp = -1;
static void mv_transition_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu;
  if (mv_req_stage < 0) return;
  g_ram[0x1f7a] = (uint8_t)mv_req_stage; g_ram[0x1f81] = (uint8_t)mv_req_cp; g_ram[0x1f82] = 0;
  mv_pending_cp = mv_req_cp; mv_req_stage = -1;
  if (getenv("MMX_METROID_EXPLORE_RESTART")) {
    interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9b46); return;
  }
  g_ram[0xd2] = 2; g_ram[0xd3] = 0x16; g_ram[0xd4] = 0;
  interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x9b4e);
}
static void mv_checkpoint_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  if (mv_pending_cp >= 0) g_ram[0x1f81] = (uint8_t)mv_pending_cp;
}
static bool mv_wait_gameplay(unsigned limit, const char *prefix) {
  for (unsigned t = 0; t < limit; ++t) {
    frame(0);
    if (prefix && t % 40 == 0) { char p[128]; snprintf(p, sizeof p, "%s-%04u.bmp", prefix, t); mv_bmp(p); }
    if (g_ram[0xd1] == 2 && g_ram[0xd2] == 4 && g_ram[0xd3] == 4 && g_ram[0xba9] == 2 && !g_ram[0xbaa]) {
      printf("  gameplay after %u frames\n", t); mv_pending_cp = -1; return true;
    }
  }
  return false;
}
static void mv_go(unsigned stage, unsigned cp, const char *prefix) {
  mv_req_stage = (int)stage; mv_req_cp = (int)cp;
  frame(0);
  bool ok = mv_wait_gameplay(1500, prefix);
  char tag[64]; snprintf(tag, sizeof tag, "arrive stage %u cp %u (%s)", stage, cp, ok ? "ok" : "TIMEOUT");
  mv_status(tag);
  for (int i = 0; i < 30; ++i) frame(0);
  char p[128]; snprintf(p, sizeof p, "%s-arrived.bmp", prefix); mv_bmp(p);
  mv_status("  +30");
}
static bool mvf_on; static unsigned mvf_ax, mvf_ay; static int mvf_mode;
static void put16(unsigned a, unsigned v) { g_ram[a] = (uint8_t)v; g_ram[a + 1] = (uint8_t)(v >> 8); }
static void mvf_fade_hook(CpuState *cpu, uint32_t pc) {
  (void)pc; if (!mvf_on) return;
  cpu->X = 1; cpu->Y = 4;
}
static void mvf_ready_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc; if (mvf_on) g_ram[0x1ce8] = 0;
}
static void mvf_scroll_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; if (mvf_on) interp_bridge_pre_opcode_redirect((pc & 0xff0000) | 0x99d4);
}
static bool mvh_on;
static void mvh_inject(void) {
  static const uint8_t pat[6] = {0x0a, 0x0c, 0x0e, 0x0f, 0x10, 0x12};
  for (unsigned r = 11; r < 32; ++r) {
    g_ram[0xe800 + r * 32 + 6] = pat[(r - 11) % 6];
    g_ram[0xec00 + r * 32 + 6] = (r & 1) ? 0x0a : 0x09;
  }
}
static void mvh_borders(void) {
  if (!mvh_on) return;
  unsigned y = mv_word(0xbb0);
  if (y < 2700) return;
  unsigned top = 2560, bot = 31 * 256;
  put16(0x1e56, 1536); put16(0x1e58, 1536); put16(0x1e5a, top); put16(0x1e5c, bot);
  put16(0x1e5e, 1536); put16(0x1e60, 1536); put16(0x1e68, top); put16(0x1e6e, bot);
}
static void mvf_camera_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu; (void)pc;
  printf("  hook9DF8 frame=%d stage=%u cp=%u d=%02x%02x%c", snes_frame_counter, g_ram[0x1f7a], g_ram[0x1f81], g_ram[0xd2], g_ram[0xd3], 10);
  if (!mvf_on) return;
  if (mvh_on) { mvh_inject(); mvh_borders(); }
  int cx = (int)mvf_ax - 128, cy = (int)mvf_ay - 112;
  int l = (int)mv_word(0x1e56), r = (int)mv_word(0x1e58), t = (int)mv_word(0x1e5a), b = (int)mv_word(0x1e5c);
  if (cx < l) cx = l; if (cx > r) cx = r; if (cy < t) cy = t; if (cy > b) cy = b;
  printf("  camera override (%d,%d) borders L=%d R=%d T=%d B=%d was (%u,%u)\n", cx, cy, l, r, t, b, mv_word(0x1e4d), mv_word(0x1e50));
  put16(0x1e4d, cx); put16(0x1e6a, cx); put16(0xb4, cx);
  put16(0x1e50, cy); put16(0x1e6c, cy); put16(0xb6, cy);
}
static unsigned long mv_spin_count;
static void mv_spin_hook(CpuState *cpu, uint32_t pc) {
  if ((++mv_spin_count % 200000) != 1) return;
  Apu *apu = g_snes->apu;
  printf("spin@%06x n=%lu want=%02x out=%02x %02x %02x %02x in=%02x %02x %02x %02x spcpc=%04x frame=%d\n", pc, mv_spin_count,
      g_ram[0xfffe], apu->outPorts[0], apu->outPorts[1], apu->outPorts[2], apu->outPorts[3],
      apu->inPorts[0], apu->inPorts[1], apu->inPorts[2], apu->inPorts[3], apu->spc->pc, snes_frame_counter);
  (void)cpu;
}
static unsigned mv_boss_obj;
static void mv_boss_hook(CpuState *cpu, uint32_t pc) {
  (void)pc; if (!mv_boss_obj) printf("  boss guard: object %04x kind %02x frame %d\n", cpu->D, g_ram[cpu->D + 10], snes_frame_counter);
  mv_boss_obj = cpu->D;
}
static void mv_flow_hook(CpuState *cpu, uint32_t pc) {
  (void)cpu;
  printf("  flow %06x d=%02x%02x%02x%02x stage=%u 1f9b=%02x frame=%d\n", pc, g_ram[0xd1], g_ram[0xd2], g_ram[0xd3], g_ram[0xd4],
      g_ram[0x1f7a], g_ram[0x1f9b], snes_frame_counter);
}
static void mv_boss_run(unsigned limit, bool kill) {
  unsigned last = 0xffffffff, shots = 0;
  for (unsigned t = 0; t < limit; ++t) {
    uint16_t in = 0;
    if (!mv_boss_obj) in = SNES_PAD_RIGHT | ((t / 20) % 4 == 0 ? SNES_PAD_B : 0);
    else { in = (t & 4) ? SNES_PAD_Y : 0; if ((t / 60) % 2) in |= SNES_PAD_RIGHT; else in |= SNES_PAD_LEFT; }
    if (g_ram[0xd2] == 4 && g_ram[0xd3] == 4) g_ram[0xbcf] = (g_ram[0xbcf] & 0x80) | 16;
    if (kill && mv_boss_obj && g_ram[mv_boss_obj] && g_ram[mv_boss_obj + 1] >= 4 && (g_ram[mv_boss_obj + 0x27] & 127) > 1) {
      g_ram[mv_boss_obj + 0x27] = (g_ram[mv_boss_obj + 0x27] & 0x80) | 1; ++shots;
    }
    frame(in);
    unsigned cur = g_ram[0xd1] << 24 | g_ram[0xd2] << 16 | g_ram[0xd3] << 8 | g_ram[0xd4];
    if ((cur & 0xffffff00) != (last & 0xffffff00)) {
      char tag[64]; snprintf(tag, sizeof tag, "  t=%u", t); mv_status(tag);
      char p[64]; snprintf(p, sizeof p, "mv-boss-%04u.bmp", t); mv_bmp(p);
      last = cur;
    }
    if (g_ram[0xd1] == 2 && g_ram[0xd2] == 2 && g_ram[0xd3] == 0x16) { printf("  stage load begins t=%u\n", t); break; }
  }
  (void)shots;
}
static void metroid_explore_checks(void) {
  if (getenv("MMX_METROID_SPIN")) {
    interp_bridge_add_pre_opcode_hook(0x008701, mv_spin_hook);
    interp_bridge_add_pre_opcode_hook(0x008706, mv_spin_hook);
    interp_bridge_add_pre_opcode_hook(0x008736, mv_spin_hook);
    interp_bridge_add_pre_opcode_hook(0x008746, mv_spin_hook);
  }
  for (unsigned i = 0; i < 30; ++i) {
    frame(SNES_PAD_START); for (int k = 0; k < 119; ++k) frame(0);
    if (g_ram[0xd1] == 2 && g_ram[0xd2] == 4) break;
  }
  check(mv_wait_gameplay(3000, NULL), "boot reaches Highway gameplay");
  mv_status("highway");
  mv_bmp("mv-highway.bmp");
  interp_bridge_add_pre_opcode_hook(0x009a6a, mv_transition_hook);
  interp_bridge_add_pre_opcode_hook(0x00e68e, mv_checkpoint_hook);
  g_ram[0x1f9b] = 1;
  if (getenv("MMX_METROID_PAUSE")) {
    static const uint16_t probe[] = {0x1f24, 0x1f10, 0xc3, 0x1f0c, 0xbaa, 0x1f12, 0x1ed2, 0xd3, 0xd4, 0x1f0e, 0xb9d, 0x1f9e};
    static uint8_t before[0x2000];
    for (unsigned i = 1; i <= 8; ++i) { g_ram[0x1f86 + i * 2] = 0xdc; g_ram[0x1f85 + i * 2] = 0; }
    for (int k = 0; k < 10; ++k) frame(0);
    memcpy(before, g_ram, sizeof before);
    frame(SNES_PAD_START); for (int k = 0; k < 40; ++k) frame(0);
    printf("PAUSE probe:"); for (unsigned i = 0; i < sizeof probe / 2; ++i) printf(" %04x=%02x->%02x", probe[i], before[probe[i]], g_ram[probe[i]]);
    printf("\nPAUSE diffs:");
    for (unsigned a = 0; a < 0x2000; ++a) if (before[a] != g_ram[a] && (a < 0xe00 || a >= 0x1e00)) printf(" %04x:%02x>%02x", a, before[a], g_ram[a]);
    printf("\n"); mv_bmp("mv-pause.bmp");
    frame(SNES_PAD_START); for (int k = 0; k < 60; ++k) frame(0);
    mv_status("unpaused");
    printf("PAUSE after close:"); for (unsigned i = 0; i < sizeof probe / 2; ++i) printf(" %04x=%02x", probe[i], g_ram[probe[i]]);
    printf("\n");
    for (unsigned w = 0; w <= 8; ++w) {
      /* Select through the native menu: Start, move the cursor, Start. */
      g_ram[0xbdb] = (uint8_t)(w * 2);
      for (int k = 0; k < 30; ++k) frame(0);
      frame(SNES_PAD_Y);
      unsigned seen = 0;
      for (int k = 0; k < 16; ++k) {
        frame(k < 2 ? SNES_PAD_Y : 0);
        for (unsigned d = 0x1228; d < 0x1428; d += 64) if (g_ram[d] && !(seen & (1u << ((d - 0x1228) / 64)))) {
          seen |= 1u << ((d - 0x1228) / 64);
          printf("  weapon %u frame %d slot %04x kind=%02x id1=%02x x=%u y=%u p=(%u,%u) e=%02x\n", w, k, d, g_ram[d + 10], g_ram[d + 1],
              mv_word(d + 5), mv_word(d + 8), mv_word(0xbad), mv_word(0xbb0), g_ram[0x1f86 + w * 2]);
        }
      }
      for (int k = 0; k < 60; ++k) frame(0);
    }
    return;
  }
  if (getenv("MMX_METROID_FAST")) {
    unsigned st = 8, cp = 0, ax = 200, ay = 1100;
    sscanf(getenv("MMX_METROID_FAST"), "%u.%u.%u.%u", &st, &cp, &ax, &ay);
    mvf_ax = ax; mvf_ay = ay; mvf_on = true; mvf_mode = getenv("MMX_METROID_FAST_MODE") ? atoi(getenv("MMX_METROID_FAST_MODE")) : 0;
    interp_bridge_add_pre_opcode_hook(0x00899b, mvf_fade_hook);
    interp_bridge_add_pre_opcode_hook(0x008979, mvf_fade_hook);
    interp_bridge_add_pre_opcode_hook(0x009a4e, mvf_ready_hook);
    interp_bridge_add_pre_opcode_hook(0x0099c6, mvf_scroll_hook);
    interp_bridge_add_pre_opcode_hook(0x009df8, mvf_camera_hook);
    mv_req_stage = (int)st; mv_req_cp = (int)cp;
    mvh_on = getenv("MMX_METROID_HUB") != NULL;
    const char *script = getenv("MMX_METROID_INPUT");
    const char *sp = script; unsigned sleft = 0; uint16_t scur = 0;
    unsigned total = getenv("MMX_METROID_FRAMES") ? (unsigned)atoi(getenv("MMX_METROID_FRAMES")) : 400;
    unsigned ctl = 0;
    for (unsigned t = 0; t < total; ++t) {
      uint16_t in = (!script && t > 150 && t < 260) ? SNES_PAD_RIGHT : 0;
      if (script && ctl) {
        while (!sleft && sp && *sp) {
          scur = 0;
          while (*sp && !(*sp >= '0' && *sp <= '9')) {
            switch (*sp) { case 'R': scur |= SNES_PAD_RIGHT; break; case 'L': scur |= SNES_PAD_LEFT; break;
              case 'U': scur |= SNES_PAD_UP; break; case 'D': scur |= SNES_PAD_DOWN; break; case 'J': scur |= SNES_PAD_B; break;
              case 'S': scur |= SNES_PAD_Y; break; case 'A': scur |= SNES_PAD_A; break; case 'T': scur |= SNES_PAD_START; break;
              case 'E': scur |= SNES_PAD_SELECT; break; default: break; }
            ++sp;
          }
          sleft = (unsigned)strtoul(sp, (char **)&sp, 10);
          if (*sp == ',') ++sp;
        }
        if (sleft) { in = scur; --sleft; }
      }
      mvh_borders();
      frame(in);
      if (g_ram[0xd2] == 4 && g_ram[0xd3] == 4 && mvf_on && g_ram[0xba9] == 2 && (mvf_mode == 2 || (mvf_mode == 3 ? g_ram[0xbab] >= 4 : g_ram[0xbab] >= 2))) {
        printf("  arrive frame t=%u baa=%02x bab=%02x p=(%u,%u)\n", t, g_ram[0xbaa], g_ram[0xbab], mv_word(0xbad), mv_word(0xbb0));
        if (mvf_mode == 0) { put16(0xbad, ax); put16(0xbb0, ay); g_ram[0xbaa] = 0; g_ram[0xbab] = 0; g_ram[0xbfd] = 0; g_ram[0xbd7] = 0; }
        else if (mvf_mode == 1) { put16(0xbad, ax); put16(0xbb0, ay); g_ram[0xbaa] = 8; g_ram[0xbab] = 0; }
        else if (mvf_mode == 2) { put16(0xbad, ax); }
        else if (mvf_mode == 3) { put16(0xbad, ax); put16(0xbb0, ay); g_ram[0xbaa] = 0; g_ram[0xbab] = 0; g_ram[0xbfd] = 0; g_ram[0xbd7] = 0; }
        mvf_on = false; ctl = t;
      }
      if (t < 140 || (t % 4) == 0)
        printf("FAST t=%3u L=%u R=%u T=%u B=%u  d=%02x%02x%02x%02x b3=%02x ba9=%02x baa=%02x bab=%02x p=(%u,%u) cam=(%u,%u) bg2=(%u,%u)\n", t,
          mv_word(0x1e56), mv_word(0x1e58), mv_word(0x1e5a), mv_word(0x1e5c), g_ram[0xd1], g_ram[0xd2], g_ram[0xd3], g_ram[0xd4], g_ram[0xb3], g_ram[0xba9], g_ram[0xbaa], g_ram[0xbab],
          mv_word(0xbad), mv_word(0xbb0), mv_word(0x1e4d), mv_word(0x1e50), mv_word(0x1e8d), mv_word(0x1e90));
      if (getenv("MMX_METROID_XDUMP") && ctl && (t - ctl) % 20 == 0) {
        printf("XDUMP t=%u in=%04x:", t, in);
        for (unsigned a = 0xba8; a < 0xbf8; ++a) printf(" %02x", g_ram[a]);
        putchar('\n');
      }
      unsigned every = getenv("MMX_METROID_SHOT_EVERY") ? (unsigned)atoi(getenv("MMX_METROID_SHOT_EVERY")) : 10;
      if (t % every == 0 || (ctl && t - ctl < 12 && !script)) { char p[64]; snprintf(p, sizeof p, "mv-fast-%04u.bmp", t); mv_bmp(p); }
    }
    return;
  }
  if (getenv("MMX_METROID_BOSSWALK")) {
    unsigned st = (unsigned)atoi(getenv("MMX_METROID_BOSSWALK"));
    if (!getenv("MMX_METROID_BOSSWALK_FRESH")) g_ram[0x1f86 + st * 2] = 0xdc;
    mv_go(st, 2, "mv-bw");
    unsigned last = 0;
    for (unsigned t = 0; t < 900; ++t) {
      uint16_t in = t < 700 ? SNES_PAD_RIGHT : SNES_PAD_LEFT;
      if (t % 50 < 3) in |= SNES_PAD_B;
      frame(in);
      unsigned cur = g_ram[0xd2] << 16 | g_ram[0xd3] << 8 | g_ram[0xd4];
      if (cur != last || t % 30 == 0) {
        printf("BW t=%u d=%02x%02x%02x%02x p=(%u,%u) cam=(%u,%u) L=%u R=%u baa=%02x 1f23=%02x 1f7f=%02x\n", t, g_ram[0xd1], g_ram[0xd2], g_ram[0xd3], g_ram[0xd4],
            mv_word(0xbad), mv_word(0xbb0), mv_word(0x1e4d), mv_word(0x1e50), mv_word(0x1e56), mv_word(0x1e58), g_ram[0xbaa], g_ram[0x1f23], g_ram[0x1f7f]);
        last = cur;
      }
      if (t % 60 == 0) { char p[64]; snprintf(p, sizeof p, "mv-bw-%03u.bmp", t); mv_bmp(p); }
    }
    return;
  }
  if (getenv("MMX_METROID_SEAM")) {
    unsigned st = 8, cp = 0;
    sscanf(getenv("MMX_METROID_SEAM"), "%u.%u", &st, &cp);
    mv_req_stage = (int)st; mv_req_cp = (int)cp;
    for (unsigned t = 0; t < 360; ++t) {
      frame(0);
      printf("SEAM t=%3u d=%02x%02x%02x%02x b3=%02x ba9=%02x baa=%02x bab=%02x bb4=%02x p=(%u,%u) cam=(%u,%u) 1f12=%02x 1f0b=%02x\n", t,
          g_ram[0xd1], g_ram[0xd2], g_ram[0xd3], g_ram[0xd4], g_ram[0xb3], g_ram[0xba9], g_ram[0xbaa], g_ram[0xbab], g_ram[0xbb4],
          mv_word(0xbad), mv_word(0xbb0), mv_word(0x1e4d), mv_word(0x1e50), g_ram[0x1f12], g_ram[0x1f0b]);
      if (t % 30 == 0) { char p[64]; snprintf(p, sizeof p, "mv-seam-%03u.bmp", t); mv_bmp(p); }
    }
    return;
  }
  if (getenv("MMX_METROID_FLOORS")) {
    static const uint8_t st[][2] = {{0,0},{0,1},{0,2},{1,0},{1,1},{1,2},{2,0},{2,1},{2,2},{3,0},{3,1},{3,2},
      {4,0},{4,1},{4,2},{5,0},{5,1},{5,2},{6,0},{6,1},{6,2},{7,0},{7,1},{7,2},{8,0},{8,1},{8,2},{9,0}};
    for (unsigned i = 0; i < sizeof(st) / sizeof(*st); ++i) {
      mv_req_stage = st[i][0]; mv_req_cp = st[i][1]; frame(0);
      bool ok = mv_wait_gameplay(1500, NULL);
      for (int k = 0; k < 50; ++k) frame(0);
      int px = (int)mv_word(0xbad), py = (int)mv_word(0xbb0), feet = py + 16;
      printf("FLOOR s%u c%u ok=%d p=(%d,%d) feet=%d cam=(%u,%u) :", st[i][0], st[i][1], ok, px, py, feet, mv_word(0x1e4d), mv_word(0x1e50));
      for (int dx = -96; dx <= 96; dx += 8) {
        int found = 999, ceil = 99;
        for (int y = py - 4; y < feet + 160; ++y) {
          int surface;
          if (MmxWeaponsTerrainSolid(g_ram, px + dx, y, true, &surface)) { found = surface - feet; break; }
        }
        for (int y = py - 4; y > py - 100; --y)
          if (MmxWeaponsTerrainSolid(g_ram, px + dx, y, false, NULL)) { ceil = (feet - y) ; break; }
        printf(" %d/%d", found, ceil);
      }
      printf("\n");
      char p[64]; snprintf(p, sizeof p, "mv-floor-s%u-c%u.bmp", st[i][0], st[i][1]); mv_bmp(p);
    }
    return;
  }
  if (getenv("MMX_METROID_BOSS")) {
    unsigned st = (unsigned)atoi(getenv("MMX_METROID_BOSS"));
    interp_bridge_add_pre_opcode_hook(0x84aadd, mv_boss_hook);
    interp_bridge_add_pre_opcode_hook(0x009562, mv_flow_hook);
    interp_bridge_add_pre_opcode_hook(0x009576, mv_flow_hook);
    mv_go(st, 2, "mv-bossgo");
    mv_boss_run(6000, true);
    mv_status("after first boss");
    /* Re-enter the defeated boss's stage at its last checkpoint. */
    mv_boss_obj = 0;
    for (int i = 0; i < 200 && !(g_ram[0xd2] == 4 && g_ram[0xd3] == 4); ++i) frame(0);
    mv_status("settled");
    return;
  }
  if (getenv("MMX_METROID_DUMP")) {
    unsigned st = 7, cp = 1;
    sscanf(getenv("MMX_METROID_DUMP"), "%u.%u", &st, &cp);
    mv_go(st, cp, "mv-dump");
    FILE *f = fopen("mv-ram.bin", "wb");
    if (f) { fwrite(g_ram, 1, 0x20000, f); fclose(f); }
    return;
  }
  const char *seq = getenv("MMX_METROID_EXPLORE_SEQ");
  if (!seq) seq = "8.0,8.1,0.1,7.2,4.2";
  while (*seq) {
    unsigned st, cp; int n = 0;
    if (sscanf(seq, "%u.%u%n", &st, &cp, &n) != 2) break;
    seq += n; if (*seq == ',') ++seq;
    char prefix[64]; snprintf(prefix, sizeof prefix, "mv-s%u-c%u", st, cp);
    mv_go(st, cp, prefix);
  }
}
