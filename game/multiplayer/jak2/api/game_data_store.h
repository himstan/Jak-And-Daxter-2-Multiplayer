#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/util/FileUtil.h"
#include "common/util/json_util.h"

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/core/player_data.h"
#include "game/multiplayer/platform/core/player_id.h"

namespace multiplayer::jak2 {

enum class GameDataSaveAction : uint8_t { CAPTURE, COMMIT, LOAD };

inline constexpr std::array<std::string_view, 7> kPlayStatNames = {
    "deaths", "kills", "orbs", "gems", "shots", "citizens_killed", "powerup_seconds"};

struct SavedPlayer {
  std::string name;
  uint32_t color = 0;
  std::array<uint32_t, kPlayStatNames.size()> stats = {};
  bool operator==(const SavedPlayer&) const = default;
};

class GameDataStore {
 public:
  explicit GameDataStore(fs::path directory = {});
  bool stage_save(uint8_t save_slot, uint32_t modifiers);
  bool commit_save(uint8_t save_slot);
  void load(uint8_t save_slot);
  std::optional<uint32_t> saved_modifiers(uint8_t save_slot) const;
  std::optional<core::PlayerData> get(const platform::PlayerId& player_id) const;
  void update(const platform::PlayerId& player_id, const core::PlayerData& player_data);
  void add_stat(const platform::PlayerId& player_id,
                std::string_view name,
                uint32_t color,
                size_t stat,
                uint32_t amount);
  std::vector<SavedPlayer> saved_players() const;

 private:
  using Players = std::map<std::string, json>;
  using Slots = std::map<uint8_t, Players>;
  struct PendingSave {
    Players players;
    uint32_t modifiers;
    uint8_t save_slot;
  };
  fs::path path_;
  Players players_;
  Slots saved_slots_;
  std::map<uint8_t, uint32_t> saved_modifiers_;
  std::optional<PendingSave> pending_save_;
};

}  // namespace multiplayer::jak2
