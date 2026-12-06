#include "mmx_metroid.h"
#include "mod_runtime.h"
#include <stdio.h>
#include <string.h>

static const char kPackage[] = "megaman-x.mode.metroidvania";

static bool option_on(const char *option) {
  char value[16] = {0};
  snes_mod_runtime_feature_option_value_c(kPackage, "metroidvania", option, value, sizeof(value));
  return !strcmp(value, "true") || !strcmp(value, "1") || !strcmp(value, "on");
}
static void reset(void) { MmxMetroidReset(); }
static void activate(void) {
  MmxMetroidSetEnabled(true);
  MmxMetroidConfigure(MMX_METROID_MAP_SELECT, option_on("reveal_map"));
  fprintf(stderr, "[mmx-metroid] Metroidvania mode: GAME START enters the connected world\n");
}

SNES_MOD_CONSTRUCTOR(mmx_register_metroid_plugin) {
  (void)snes_mod_register_reset_callback(reset);
  (void)snes_mod_register_activation_plugin("megaman-x.metroidvania", activate);
}
