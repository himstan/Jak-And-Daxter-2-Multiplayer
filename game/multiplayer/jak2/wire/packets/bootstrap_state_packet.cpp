#include "game/multiplayer/jak2/wire/packets/bootstrap_state_packet.h"

#include <algorithm>

namespace multiplayer::jak2::wire {

bool validate_packet(const BootstrapStatePacket& packet) {
  return (!packet.player_data || core::valid_player_data(*packet.player_data)) &&
         packet.player_collision <= 1 && packet.friendly_fire <= 1 && packet.hoverless <= 1 &&
         packet.hero_mode <= 1 &&
         (packet.debug_permissions & ~core::kDebugPermissionMask) == 0 &&
         core::valid_game_summary(packet.speedrun_rules.name) &&
         core::valid_game_summary(packet.summary) &&
         std::isfinite(packet.money) &&
         std::isfinite(packet.gems) && std::isfinite(packet.skill) &&
         platform::wire::valid_position_array(packet.host_spawn_position) &&
         packet.synchronized_aid_count <= core::kMaxBootstrapAids &&
         packet.synchronized_aid_count == packet.synchronized_aids.size() &&
         platform::wire::valid_unit(packet.time_of_day_ratio) &&
         platform::wire::valid_unit(packet.weather_cloud) &&
         platform::wire::valid_unit(packet.weather_fog) &&
         platform::wire::valid_unit(packet.weather_rain) &&
         platform::wire::valid_angle(packet.host_camera_angle_y);
}

BootstrapStatePacket to_packet(const core::BootstrapState& state) {
  BootstrapStatePacket packet;
  packet.player_data = state.player_data;
  packet.money = state.world.money;
  packet.gems = state.world.gems;
  packet.skill = state.world.skill;
  packet.host_spawn_position = state.host_spawn_position;
  packet.host_task = state.host_task;
  packet.host_continue = state.host_continue;
  packet.task_mask = state.world.task_mask;
  packet.active_task_mask = state.world.active_task_mask;
  packet.completed_task_mask = state.world.completed_task_mask;
  packet.synchronized_aid_count = state.synchronized_aid_count;
  const auto copied_count =
      std::min<size_t>(state.synchronized_aid_count, state.synchronized_aids.size());
  packet.synchronized_aids.assign(state.synchronized_aids.begin(),
                                  state.synchronized_aids.begin() + copied_count);
  packet.clock = state.world.clock;
  packet.time_of_day_frame = state.world.time_of_day_frame;
  packet.time_of_day_ratio = state.world.time_of_day_ratio;
  packet.weather_cloud = state.world.weather_cloud;
  packet.weather_fog = state.world.weather_fog;
  packet.weather_rain = state.world.weather_rain;
  packet.respawn_delay_seconds = state.world.respawn_delay_seconds;
  packet.player_collision = state.world.player_collision;
  packet.friendly_fire = state.world.friendly_fire;
  packet.hoverless = state.world.hoverless;
  packet.hero_mode = state.world.hero_mode;
  packet.debug_permissions = state.world.debug_permissions;
  packet.modifiers = state.world.modifiers;
  packet.game_mode = state.world.game_mode;
  packet.speedrun = state.world.speedrun;
  packet.speedrun_rules = state.world.speedrun_rules;
  packet.summary = state.world.summary;
  packet.host_camera_angle_y = platform::wire::canonical_angle(state.host_camera_angle_y);
  return packet;
}

void from_packet(const BootstrapStatePacket& packet, core::BootstrapState& state) {
  state = {};
  state.player_data = packet.player_data;
  state.world.money = packet.money;
  state.world.gems = packet.gems;
  state.world.skill = packet.skill;
  state.host_spawn_position = packet.host_spawn_position;
  state.host_task = packet.host_task;
  state.host_continue = packet.host_continue;
  state.world.task_mask = packet.task_mask;
  state.world.active_task_mask = packet.active_task_mask;
  state.world.completed_task_mask = packet.completed_task_mask;
  state.synchronized_aid_count = static_cast<uint32_t>(packet.synchronized_aids.size());
  std::ranges::copy(packet.synchronized_aids, state.synchronized_aids.begin());
  state.world.clock = packet.clock;
  state.world.time_of_day_frame = packet.time_of_day_frame;
  state.world.time_of_day_ratio = packet.time_of_day_ratio;
  state.world.weather_cloud = packet.weather_cloud;
  state.world.weather_fog = packet.weather_fog;
  state.world.weather_rain = packet.weather_rain;
  state.world.respawn_delay_seconds = packet.respawn_delay_seconds;
  state.world.player_collision = packet.player_collision != 0;
  state.world.friendly_fire = packet.friendly_fire != 0;
  state.world.hoverless = packet.hoverless != 0;
  state.world.hero_mode = packet.hero_mode != 0;
  state.world.debug_permissions = packet.debug_permissions;
  state.world.modifiers = packet.modifiers;
  state.world.game_mode = packet.game_mode;
  state.world.speedrun = packet.speedrun;
  state.world.speedrun_rules = packet.speedrun_rules;
  state.world.summary = packet.summary;
  state.host_camera_angle_y = packet.host_camera_angle_y;
}

}  // namespace multiplayer::jak2::wire
