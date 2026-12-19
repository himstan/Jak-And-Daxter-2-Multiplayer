#pragma once

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"
#include "game/multiplayer/jak2/wire/packets/summary_codec.h"
#include "game/multiplayer/platform/wire/packet_codec.h"
#include "game/multiplayer/platform/wire/quantization.h"

namespace multiplayer::jak2::wire {

struct PlayerRulesPacket : platform::wire::Packet<PlayerRulesPacket, PacketType::PLAYER_RULES> {
  static constexpr platform::GameMessagePolicy kPolicy = {
      .id = static_cast<uint8_t>(kPacketType),
      .name = "PLAYER_RULES",
      .direction = platform::MessageDirection::HOST_TO_CLIENT,
      .delivery = platform::Delivery::RELIABLE_ORDERED,
      .cadence = platform::CadenceMode::DIRTY,
      .maximum_payload_bytes = 40 + 2 * core::kGameSummaryBytes};

  uint16_t respawn_delay_seconds = core::kDefaultRespawnDelaySeconds;
  uint8_t player_collision = 0;
  uint8_t friendly_fire = 0;
  uint8_t hoverless = 0;
  uint8_t debug_permissions = 0;
  uint32_t modifiers = 0;
  uint8_t game_mode = 0;
  uint8_t speedrun = 0;
  core::SpeedrunRules speedrun_rules;
  std::string summary;
};

template <typename Stream, typename PacketT>
  requires(std::is_same_v<std::remove_cvref_t<PacketT>, PlayerRulesPacket>)
bool serialize_fields(Stream& stream, PacketT&& packet) {
  return platform::wire::serialize_u16(stream, packet.respawn_delay_seconds) &&
         platform::wire::serialize_u8(stream, packet.player_collision) &&
         platform::wire::serialize_u8(stream, packet.friendly_fire) &&
         platform::wire::serialize_u8(stream, packet.hoverless) &&
         platform::wire::serialize_u8(stream, packet.debug_permissions) &&
         platform::wire::serialize_u32(stream, packet.modifiers) &&
         platform::wire::serialize_u8(stream, packet.game_mode) &&
         platform::wire::serialize_u8(stream, packet.speedrun) &&
         serialize_speedrun_rules(stream, packet.speedrun_rules) &&
         serialize_game_summary(stream, packet.summary);
}

inline bool validate_packet(const PlayerRulesPacket& packet) {
  return packet.player_collision <= 1 && packet.friendly_fire <= 1 && packet.hoverless <= 1 &&
         (packet.debug_permissions & ~core::kDebugPermissionMask) == 0 &&
         core::valid_game_summary(packet.speedrun_rules.name) &&
         core::valid_game_summary(packet.summary);
}

inline PlayerRulesPacket to_packet(const core::PlayerRulesState& state) {
  PlayerRulesPacket packet;
  packet.respawn_delay_seconds = state.respawn_delay_seconds;
  packet.player_collision = state.player_collision;
  packet.friendly_fire = state.friendly_fire;
  packet.hoverless = state.hoverless;
  packet.debug_permissions = state.debug_permissions;
  packet.modifiers = state.modifiers;
  packet.game_mode = state.game_mode;
  packet.speedrun = state.speedrun;
  packet.speedrun_rules = state.speedrun_rules;
  packet.summary = state.summary;
  return packet;
}

inline void from_packet(const PlayerRulesPacket& packet, core::PlayerRulesState& state) {
  state = {.respawn_delay_seconds = packet.respawn_delay_seconds,
           .player_collision = packet.player_collision != 0,
           .friendly_fire = packet.friendly_fire != 0,
           .hoverless = packet.hoverless != 0,
           .debug_permissions = packet.debug_permissions,
           .modifiers = packet.modifiers,
           .game_mode = packet.game_mode,
           .speedrun = packet.speedrun,
           .speedrun_rules = packet.speedrun_rules,
           .summary = packet.summary};
}

inline void canonicalize_player_rules(core::PlayerRulesState&, const platform::MessageOrigin&) {}

}  // namespace multiplayer::jak2::wire
