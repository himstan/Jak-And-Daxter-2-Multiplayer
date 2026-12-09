#include "game/multiplayer/jak2/wire/packets/player_state_packet.h"

#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"

namespace multiplayer::jak2::wire {

bool validate_packet(const PlayerStatePacket& packet) {
  return packet.activity <= core::PlayerActivity::IN_GAME &&
         platform::wire::valid_position_array(packet.position) &&
         platform::wire::valid_angle(packet.angle) &&
         platform::wire::valid_linear_velocity_array(packet.velocity) && packet.state_id <= 0xffu &&
         core::valid_player_level_state(packet.levels, packet.primary_level_slot) && packet.vehicle_seat <= 3u &&
         packet.equipped_weapon <= 5u &&
         packet.ride_aim_pitch >= -8192 && packet.ride_aim_pitch <= 8192 &&
         platform::wire::valid_angle(packet.camera_angle_y) && packet.action_sequence <= 0xffu &&
         packet.action_state_id <= 0xffu &&
         valid_wire_player_reference(packet.riding_along_player_slot) &&
         packet.mission_flags <= 0x03u && packet.visual_secrets <= 0x07u && packet.chain_flags <= 0x0fu &&
         valid_wire_player_reference(packet.selected_traffic_authority) &&
         platform::wire::valid_position_array(packet.anchor_offset);
}

PlayerStatePacket to_packet(const core::PlayerState& state) {
  return {.sample_time_ms = state.sample_time_ms,
          .activity = state.activity,
          .position = state.position,
          .angle = platform::wire::canonical_angle(state.angle),
          .velocity = state.velocity,
          .state_id = static_cast<uint8_t>(state.state_id & 0xffu),
          .levels = state.levels,
          .primary_level_slot = state.primary_level_slot,
          .darkjak_stage = state.darkjak_stage,
          .buttons = state.buttons,
          .leftx = state.leftx,
          .lefty = state.lefty,
          .flags =
              pack_player_state_flags(state.spectator_only, state.scene_active, state.turret_active,
                                      state.respawn_flags, state.hit_invulnerable, state.typing),
          .camera_angle_y = platform::wire::canonical_angle(state.camera_angle_y),
          .ride_aim_pitch = state.ride_aim_pitch,
          .vehicle_id = state.vehicle_id,
          .vehicle_seat = state.vehicle_seat,
          .equipped_weapon = state.equipped_weapon,
          .action_sequence = static_cast<uint8_t>(state.action_sequence & 0xffu),
          .action_state_id = static_cast<uint8_t>(state.action_state_id & 0xffu),
          .riding_along_player_slot = state.riding_along_player_slot < kMPMaxPlayers
                                          ? state.riding_along_player_slot
                                          : kWireInvalidPlayerSlot,
          .mission_flags = state.mission_flags,
          .visual_secrets = state.visual_secrets,
          .selected_traffic_authority = state.selected_traffic_authority < kMPMaxPlayers
                                            ? state.selected_traffic_authority
                                            : kWireInvalidPlayerSlot,
          .chain_flags = state.chain_flags,
          .anchor_id = state.anchor_id,
          .anchor_offset = state.anchor_offset};
}

void from_packet(const PlayerStatePacket& packet, core::PlayerState& state) {
  state = {};
  state.activity = packet.activity;
  state.state_ready = packet.activity != core::PlayerActivity::UNAVAILABLE;
  state.position = packet.position;
  state.angle = packet.angle;
  state.velocity = packet.velocity;
  state.state_id = packet.state_id;
  state.levels = packet.levels;
  state.primary_level_slot = packet.primary_level_slot;
  state.darkjak_stage = packet.darkjak_stage;
  state.buttons = packet.buttons;
  state.leftx = packet.leftx;
  state.lefty = packet.lefty;
  state.spectator_only = is_player_state_flag_spectator(packet.flags);
  state.scene_active = is_player_state_flag_scene_active(packet.flags);
  state.turret_active = is_player_state_flag_turret_active(packet.flags);
  state.hit_invulnerable = is_player_state_flag_hit_invulnerable(packet.flags);
  state.typing = is_player_state_flag_typing(packet.flags);
  state.respawn_flags = has_player_state_flag_respawn_flags(packet.flags);
  state.camera_angle_y = packet.camera_angle_y;
  state.ride_aim_pitch = packet.ride_aim_pitch;
  state.vehicle_id = packet.vehicle_id;
  state.vehicle_seat = packet.vehicle_seat;
  state.anchor_id = packet.anchor_id;
  state.anchor_offset = packet.anchor_offset;
  state.equipped_weapon = packet.equipped_weapon;
  state.action_sequence = packet.action_sequence;
  state.action_state_id = packet.action_state_id;
  state.riding_along_player_slot = packet.riding_along_player_slot < kMPMaxPlayers
                                       ? packet.riding_along_player_slot
                                       : core::kInvalidPlayerSlot;
  state.mission_flags = packet.mission_flags;
  state.visual_secrets = packet.visual_secrets;
  state.chain_flags = packet.chain_flags;
  state.selected_traffic_authority = packet.selected_traffic_authority < kMPMaxPlayers
                                         ? packet.selected_traffic_authority
                                         : core::kInvalidPlayerSlot;
  state.sample_time_ms = packet.sample_time_ms;
}

}  // namespace multiplayer::jak2::wire
