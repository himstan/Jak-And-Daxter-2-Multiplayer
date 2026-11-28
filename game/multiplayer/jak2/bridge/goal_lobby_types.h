#pragma once

#include <cstdint>

#include "game/multiplayer/jak2/core/multiplayer_types.h"

#pragma pack(push, 1)
struct LobbySummaryGOAL {
  uint32_t modifiers;
  uint16_t rule_values[multiplayer::jak2::core::kGameRuleCapacity];
  uint8_t game_mode;
  uint8_t rule_count;
  uint8_t player_count;
  char summary[multiplayer::jak2::core::kGameSummaryBytes];
  uint8_t player_names[multiplayer::jak2::core::kMaxPlayers][multiplayer::jak2::core::kPlayerNameSize];
  uint8_t player_characters[multiplayer::jak2::core::kMaxPlayers];
};
#pragma pack(pop)

static_assert(sizeof(LobbySummaryGOAL) == 191);
