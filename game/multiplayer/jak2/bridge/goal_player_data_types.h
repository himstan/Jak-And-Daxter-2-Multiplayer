#pragma once

#include <cstdint>

struct PlayerDataGOAL {
  float health;
  float dark_eco;
  float ammo[4];
  uint32_t cosmetic_secrets;
  uint32_t unlocked_cosmetic_secrets;
};
static_assert(sizeof(PlayerDataGOAL) == 32);

struct SavedPlayerGOAL {
  uint32_t stats[7];
  uint32_t color;
  char name[16];
};
static_assert(sizeof(SavedPlayerGOAL) == 48);
