#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/core/validation.h"

namespace multiplayer::jak2::wire {

struct LobbyPlayer {
  std::array<uint8_t, core::kPlayerNameSize> name = {};
  uint8_t character = 0;
  bool operator==(const LobbyPlayer&) const = default;
};

struct LobbySummary {
  uint8_t game_mode = 0;
  std::string summary;
  uint32_t modifiers = 0;
  std::vector<uint16_t> rule_values;
  std::vector<LobbyPlayer> players;
  bool operator==(const LobbySummary&) const = default;
};

inline std::vector<uint8_t> encode_lobby_summary(const LobbySummary& summary) {
  if (!core::valid_game_summary(summary.summary) || summary.rule_values.size() > core::kGameRuleCapacity ||
      summary.players.size() > core::kMaxPlayers)
    return {};
  std::vector<uint8_t> bytes = {summary.game_mode, static_cast<uint8_t>(summary.summary.size())};
  bytes.insert(bytes.end(), summary.summary.begin(), summary.summary.end());
  for (int shift = 0; shift < 32; shift += 8)
    bytes.push_back(static_cast<uint8_t>(summary.modifiers >> shift));
  bytes.push_back(static_cast<uint8_t>(summary.rule_values.size()));
  for (const auto value : summary.rule_values) {
    bytes.push_back(static_cast<uint8_t>(value));
    bytes.push_back(static_cast<uint8_t>(value >> 8));
  }
  bytes.push_back(static_cast<uint8_t>(summary.players.size()));
  for (const auto& player : summary.players) {
    bytes.insert(bytes.end(), player.name.begin(), player.name.end());
    bytes.push_back(player.character);
  }
  return bytes;
}

inline std::optional<LobbySummary> decode_lobby_summary(const std::span<const uint8_t> bytes) {
  LobbySummary summary;
  size_t cursor = 0;
  const auto take = [&](const size_t count) {
    const auto start = cursor;
    cursor += count;
    return cursor <= bytes.size() ? bytes.subspan(start, count) : std::span<const uint8_t>{};
  };
  const auto header = take(2);
  if (header.size() != 2)
    return std::nullopt;
  summary.game_mode = header[0];
  const auto text = take(header[1]);
  const auto modifiers = take(4);
  const auto rule_count = take(1);
  if (text.size() != header[1] || modifiers.size() != 4 || rule_count.size() != 1 ||
      rule_count[0] > core::kGameRuleCapacity)
    return std::nullopt;
  summary.summary.assign(text.begin(), text.end());
  for (int index = 3; index >= 0; --index)
    summary.modifiers = summary.modifiers << 8 | modifiers[index];
  const auto rules = take(rule_count[0] * 2);
  const auto player_count = take(1);
  if (rules.size() != rule_count[0] * 2u || player_count.size() != 1 || player_count[0] > core::kMaxPlayers)
    return std::nullopt;
  for (size_t index = 0; index < rules.size(); index += 2)
    summary.rule_values.push_back(static_cast<uint16_t>(rules[index] | rules[index + 1] << 8));
  for (uint8_t index = 0; index < player_count[0]; ++index) {
    const auto player = take(core::kPlayerNameSize + 1);
    if (player.size() != core::kPlayerNameSize + 1)
      return std::nullopt;
    LobbyPlayer& entry = summary.players.emplace_back();
    std::ranges::copy(player.first(core::kPlayerNameSize), entry.name.begin());
    entry.character = player.back();
  }
  if (cursor != bytes.size() || !core::valid_game_summary(summary.summary))
    return std::nullopt;
  return summary;
}

}  // namespace multiplayer::jak2::wire
