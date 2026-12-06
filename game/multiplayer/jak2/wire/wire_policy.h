#pragma once

#include <cstdint>

#include "game/multiplayer/jak2/core/multiplayer_types.h"

namespace multiplayer::jak2::wire {

inline constexpr uint8_t kWireInvalidPlayerSlot = 0x0fu;
inline constexpr uint8_t kWireCivilianRiderId = 0x0eu;

inline bool valid_wire_player_reference(const uint8_t value) {
  return value <= 7u || value == kWireInvalidPlayerSlot;
}

inline uint8_t to_wire_player(const core::PlayerSlot player_slot) {
  return player_slot < core::kMaxPlayers ? player_slot : kWireInvalidPlayerSlot;
}

inline core::PlayerSlot from_wire_player(const uint8_t value) {
  return value < core::kMaxPlayers ? value : core::kInvalidPlayerSlot;
}

inline bool valid_wire_rider_reference(const uint8_t value) {
  return value <= 7u || value == kWireCivilianRiderId || value == kWireInvalidPlayerSlot;
}

}  // namespace multiplayer::jak2::wire
