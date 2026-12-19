#pragma once

#include <cstdint>

#include "game/multiplayer/jak2/bridge/goal_player_data_types.h"
#include "game/multiplayer/jak2/core/multiplayer_types.h"

#pragma pack(push, 1)
struct MPWorldSyncStateGOAL {
  float money;
  float gems;
  float skill;
  uint32_t sequence;
  uint64_t clock;
  uint64_t time_of_day_frame;
  uint64_t speedrun_features;
  uint64_t speedrun_forbidden;
  uint64_t speedrun_cheats;
  float time_of_day_ratio;
  float weather_cloud;
  float weather_fog;
  float weather_rain;
  uint16_t respawn_delay_seconds;
  uint8_t player_collision;
  uint8_t friendly_fire;
  uint8_t hero_mode;
  uint8_t debug_permissions;
  uint8_t task_mask[64];
  uint8_t active_task_mask[64];
  uint8_t completed_task_mask[multiplayer::jak2::core::kGameTaskCompletionBytes];
  uint32_t modifiers;
  uint32_t speedrun_secrets;
  uint8_t game_mode;
  uint8_t hoverless;
  uint8_t speedrun;
  char speedrun_name[multiplayer::jak2::core::kGameSummaryBytes];
  char summary[multiplayer::jak2::core::kGameSummaryBytes];
};
#pragma pack(pop)

#pragma pack(push, 1)
struct MPReplicationBootstrapStateGOAL {
  float host_spawn_position[4];
  uint32_t synchronized_aids[multiplayer::jak2::core::kMaxBootstrapAids];
  uint8_t host_continue[32];
  PlayerDataGOAL player_data;
  uint32_t phase;
  uint32_t sequence;
  uint32_t host_task;
  float host_spawn_angle;
  float host_camera_angle_y;
  uint16_t synchronized_aid_count;
  uint8_t player_data_valid;
};
#pragma pack(pop)

static_assert(sizeof(MPWorldSyncStateGOAL) == 295);
static_assert(sizeof(MPReplicationBootstrapStateGOAL) == 16487);
