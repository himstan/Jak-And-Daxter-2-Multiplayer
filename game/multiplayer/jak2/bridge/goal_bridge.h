#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "game/multiplayer/jak2/bridge/goal_player_types.h"
#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/wire/lobby_summary.h"

struct MultiplayerPreferences;

namespace multiplayer::jak2 {
struct SavedPlayer;
}

namespace multiplayer::jak2::application {
class ReplicationMailbox;
}

namespace multiplayer::jak2::bridge {

bool exchange_state(uint32_t state_address, application::ReplicationMailbox& mailbox);
bool read_string(uint32_t address, std::string& value);
bool write_string(uint32_t address, std::string_view value);
bool read_preferences(uint32_t address, MultiplayerPreferences& preferences);
bool write_preferences(uint32_t address, const MultiplayerPreferences& preferences);
bool read_skin(uint32_t address, MPPlayerSkin& skin);
bool write_skin(uint32_t address, const MPPlayerSkin& skin);
std::optional<wire::LobbySummary> read_lobby_summary(uint32_t address);
bool write_lobby_summary(uint32_t address, const wire::LobbySummary& summary);
bool write_saved_player(uint32_t address, const SavedPlayer& player);

}  // namespace multiplayer::jak2::bridge
