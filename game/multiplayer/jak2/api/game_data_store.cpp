#include "game/multiplayer/jak2/api/game_data_store.h"

#include <algorithm>

#include "common/log/log.h"

#include "game/multiplayer/jak2/api/player_data_json.h"

namespace multiplayer::jak2 {
namespace {

constexpr const char* kModifiersKey = "modifiers";
constexpr const char* kStatsKey = "stats";

uint32_t clamped_u32(const json& value) {
  return value.is_number_unsigned()
             ? static_cast<uint32_t>(std::min<uint64_t>(value.get<uint64_t>(), UINT32_MAX))
             : 0;
}

}  // namespace

GameDataStore::GameDataStore(fs::path directory) {
  if (directory.empty())
    return;
  path_ = directory / "game-data.json";
  const auto source = fs::exists(path_) ? path_ : directory / "player-data.json";
  try {
    if (!fs::exists(source))
      return;
    const auto root = parse_commented_json(file_util::read_text_file(source), source.string());
    for (uint8_t slot = 0; slot < 4; ++slot) {
      const auto key = std::to_string(slot);
      if (!root.contains(key) || !root.at(key).is_object())
        continue;
      for (const auto& [id, entry] : root.at(key).items()) {
        const auto player_id = platform::PlayerId::parse(id);
        if (player_id && entry.is_object())
          saved_slots_[slot][player_id->to_string()] = entry;
      }
    }
    if (root.contains(kModifiersKey) && root.at(kModifiersKey).is_object()) {
      for (uint8_t slot = 0; slot < 4; ++slot) {
        const auto key = std::to_string(slot);
        const auto& entry = root.at(kModifiersKey).value(key, json());
        if (entry.is_number_unsigned() && entry.get<uint64_t>() <= UINT32_MAX)
          saved_modifiers_[slot] = entry.get<uint32_t>();
      }
    }
  } catch (const std::exception& error) {
    lg::warn("[MP-Jak2] Could not load game data: {}", error.what());
  }
}

std::optional<core::PlayerData> GameDataStore::get(const platform::PlayerId& player_id) const {
  const auto player = players_.find(player_id.to_string());
  return player == players_.end() ? std::nullopt : read_player_data(player->second);
}

bool GameDataStore::stage_save(uint8_t save_slot, uint32_t modifiers) {
  pending_save_.reset();
  if (save_slot >= 4)
    return false;
  pending_save_ = {players_, modifiers, save_slot};
  return true;
}

bool GameDataStore::commit_save(uint8_t save_slot) {
  if (!pending_save_ || pending_save_->save_slot != save_slot)
    return false;
  auto saved = saved_slots_;
  auto modifiers = saved_modifiers_;
  saved[save_slot] = pending_save_->players;
  modifiers[save_slot] = pending_save_->modifiers;
  try {
    if (!path_.empty()) {
      json root = json::object();
      for (const auto& [slot, players] : saved)
        root[std::to_string(slot)] = players;
      for (const auto& [slot, values] : modifiers)
        root[kModifiersKey][std::to_string(slot)] = values;
      file_util::write_text_file_atomic(path_, root.dump(2) + "\n");
    }
  } catch (const std::exception& error) {
    lg::warn("[MP-Jak2] Could not save game data: {}", error.what());
    return false;
  }
  saved_slots_ = std::move(saved);
  saved_modifiers_ = std::move(modifiers);
  pending_save_.reset();
  return true;
}

void GameDataStore::load(uint8_t save_slot) {
  const auto slot = saved_slots_.find(save_slot);
  players_ = slot == saved_slots_.end() ? Players{} : slot->second;
  pending_save_.reset();
}

std::optional<uint32_t> GameDataStore::saved_modifiers(uint8_t save_slot) const {
  const auto modifiers = saved_modifiers_.find(save_slot);
  return modifiers == saved_modifiers_.end() ? std::nullopt : std::optional(modifiers->second);
}

void GameDataStore::update(const platform::PlayerId& player_id,
                             const core::PlayerData& player_data) {
  if (player_id.valid() && core::valid_player_data(player_data))
    merge_player_data(players_[player_id.to_string()], player_data);
}

void GameDataStore::add_stat(const platform::PlayerId& player_id,
                             const std::string_view name,
                             const uint32_t color,
                             const size_t stat,
                             const uint32_t amount) {
  if (!player_id.valid() || stat >= kPlayStatNames.size())
    return;
  auto& entry = players_[player_id.to_string()];
  entry["name"] = name;
  entry["color"] = color;
  if (!entry[kStatsKey].is_object())
    entry[kStatsKey] = json::object();
  auto& value = entry[kStatsKey][std::string(kPlayStatNames[stat])];
  value = std::min<uint64_t>(uint64_t{clamped_u32(value)} + amount, UINT32_MAX);
}

std::vector<SavedPlayer> GameDataStore::saved_players() const {
  std::vector<SavedPlayer> players;
  for (const auto& [id, entry] : players_) {
    const auto stats = entry.find(kStatsKey);
    if (stats == entry.end() || !stats->is_object())
      continue;
    SavedPlayer& player = players.emplace_back();
    if (const auto name = entry.find("name"); name != entry.end() && name->is_string())
      player.name = name->get<std::string>();
    if (const auto color = entry.find("color"); color != entry.end())
      player.color = clamped_u32(*color);
    for (size_t stat = 0; stat < kPlayStatNames.size(); ++stat) {
      if (const auto value = stats->find(std::string(kPlayStatNames[stat])); value != stats->end())
        player.stats[stat] = clamped_u32(*value);
    }
  }
  return players;
}

}  // namespace multiplayer::jak2
