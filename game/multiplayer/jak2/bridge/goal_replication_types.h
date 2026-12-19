#pragma once

#include <cstddef>
#include <cstdint>

#include "game/multiplayer/jak2/bridge/goal_airlock_types.h"
#include "game/multiplayer/jak2/bridge/goal_boss_types.h"
#include "game/multiplayer/jak2/bridge/goal_enemy_types.h"
#include "game/multiplayer/jak2/bridge/goal_event_types.h"
#include "game/multiplayer/jak2/bridge/goal_player_types.h"
#include "game/multiplayer/jak2/bridge/goal_traffic_types.h"
#include "game/multiplayer/jak2/bridge/goal_world_types.h"
#include "game/multiplayer/jak2/core/multiplayer_types.h"

inline constexpr size_t kMPReplicationEnemyCapacity =
    multiplayer::jak2::core::kMaxEnemies * (multiplayer::jak2::core::kMaxPlayers - 1);
inline constexpr size_t kMPReplicationPedestrianCapacity = 128;
inline constexpr size_t kMPReplicationVehicleCapacity = 64;
inline constexpr size_t kMPReplicationAirlockCapacity =
    multiplayer::jak2::core::kMaxPlayers * multiplayer::jak2::core::kMaxAirlockStatesPerSnapshot;
inline constexpr size_t kMPReplicationEventCapacity = 64;
inline constexpr uint32_t kMPReplicationStateSize = 196352;

#pragma pack(push, 1)
struct MPReplicationPlayerVehicleGOAL {
  MPReplicationVehicleStateGOAL state;
  uint32_t vehicle_id;
  float turret_roty;
  float turret_rotx;
  uint8_t seat_index;
  uint8_t turret_active;
  uint16_t turret_progress;
};
#pragma pack(pop)
static_assert(sizeof(MPReplicationPlayerVehicleGOAL) == 96);

struct alignas(16) MPReplicationPlayerGOAL {
  alignas(16) float presentation_position[4];
  alignas(16) float presentation_quaternion[4];
  alignas(16) float presentation_velocity[4];
  alignas(16) MPReplicationPlayerIdentityGOAL identity;
  alignas(16) MPReplicationPlayerVehicleGOAL vehicle;
  alignas(16) MPReplicationPlayerTransformGOAL transform;
  alignas(16) MPReplicationPlayerActionGOAL action;
  alignas(16) MPReplicationPlayerInputGOAL input;
  uint32_t generation;
  uint32_t lifecycle_generation;
  uint8_t activity;
  uint8_t valid;
  uint8_t mission_flags;
  uint8_t departure_reason;
  uint8_t primary_level_slot;
  uint32_t anchor_id;
  alignas(16) float anchor_offset[4];
};
static_assert(sizeof(MPReplicationPlayerGOAL) == 576);
static_assert(offsetof(MPReplicationPlayerGOAL, identity) == 48);
static_assert(offsetof(MPReplicationPlayerGOAL, vehicle) == 352);
static_assert(offsetof(MPReplicationPlayerGOAL, transform) == 448);
static_assert(offsetof(MPReplicationPlayerGOAL, action) == 496);
static_assert(offsetof(MPReplicationPlayerGOAL, input) == 528);
static_assert(offsetof(MPReplicationPlayerGOAL, generation) == 540);
static_assert(offsetof(MPReplicationPlayerGOAL, lifecycle_generation) == 544);
static_assert(offsetof(MPReplicationPlayerGOAL, primary_level_slot) == 552);
static_assert(offsetof(MPReplicationPlayerGOAL, anchor_id) == 556);
static_assert(offsetof(MPReplicationPlayerGOAL, anchor_offset) == 560);

struct alignas(16) MPReplicationPedestrianSlotGOAL {
  MPReplicationPedestrianStateGOAL value;
};
struct alignas(16) MPReplicationAirlockSlotGOAL {
  MPReplicationAirlockStateGOAL value;
};
static_assert(sizeof(MPReplicationPedestrianSlotGOAL) == 64);
static_assert(sizeof(MPReplicationAirlockSlotGOAL) == 16);

struct alignas(16) MPReplicationEnemySetGOAL {
  uint32_t generation;
  uint8_t valid;
  uint16_t count;
  alignas(16) MPReplicationEnemyStateGOAL enemies[kMPReplicationEnemyCapacity];
};
static_assert(sizeof(MPReplicationEnemySetGOAL) == 57360);
static_assert(offsetof(MPReplicationEnemySetGOAL, enemies) == 16);

struct alignas(16) MPReplicationTrafficSetGOAL {
  uint32_t generation;
  uint8_t valid;
  uint8_t pedestrian_count;
  uint8_t vehicle_count;
  alignas(16) MPReplicationPedestrianSlotGOAL pedestrians[kMPReplicationPedestrianCapacity];
  alignas(16) MPReplicationVehicleStateGOAL vehicles[kMPReplicationVehicleCapacity];
  uint8_t pedestrian_handovers[kMPReplicationPedestrianCapacity];
  uint8_t vehicle_handovers[kMPReplicationVehicleCapacity];
};
static_assert(sizeof(MPReplicationTrafficSetGOAL) == 13520);
static_assert(offsetof(MPReplicationTrafficSetGOAL, pedestrians) == 16);
static_assert(offsetof(MPReplicationTrafficSetGOAL, vehicles) == 8208);
static_assert(offsetof(MPReplicationTrafficSetGOAL, pedestrian_handovers) == 13328);

struct alignas(16) MPReplicationAirlockSetGOAL {
  uint32_t generation;
  uint32_t sequence;
  uint8_t valid;
  uint8_t count;
  alignas(16) MPReplicationAirlockSlotGOAL states[kMPReplicationAirlockCapacity];
};
static_assert(sizeof(MPReplicationAirlockSetGOAL) == 528);
static_assert(offsetof(MPReplicationAirlockSetGOAL, states) == 16);

#pragma pack(push, 1)
struct MPReplicationAuthorityGOAL {
  uint32_t generation;
  uint32_t revision;
  uint8_t valid;
  uint8_t selected;
  uint8_t assignments[kMPMaxPlayers];
};
#pragma pack(pop)
static_assert(sizeof(MPReplicationAuthorityGOAL) == 18);

struct GungameTargetRecordGOAL {
  int32_t spawn_time;
  uint8_t state;
};
static_assert(sizeof(GungameTargetRecordGOAL) == 8);

#pragma pack(push, 1)
struct GungameStateGOAL {
  uint32_t sequence;
  uint32_t run_id;
  int32_t score;
  int32_t elapsed_time;
  uint32_t targets;
  uint16_t count;
  uint16_t capacity;
  uint8_t course_id;
  uint8_t phase;
  uint8_t red_intro_step;
  uint8_t yellow_intro_step;
  uint8_t end_door;
  uint8_t open_end;
};
#pragma pack(pop)
static_assert(sizeof(GungameStateGOAL) == 30);

struct alignas(16) MPReplicationFrameGOAL {
  uint32_t generation;
  alignas(16) MPReplicationPlayerGOAL players[kMPMaxPlayers];
  alignas(16) MPWorldSyncStateGOAL world;
  alignas(16) MPReplicationBootstrapStateGOAL bootstrap;
  alignas(16) MPReplicationEnemySetGOAL enemies;
  alignas(16) MPReplicationTrafficSetGOAL traffic;
  alignas(16) MPReplicationBossStateGOAL boss;
  alignas(16) MPReplicationAirlockSetGOAL airlocks;
  alignas(16) GungameStateGOAL gungame;
  alignas(16) MPReplicationAuthorityGOAL authority;
  uint32_t world_generation;
  uint32_t bootstrap_generation;
  uint8_t world_valid;
  uint8_t bootstrap_valid;
  uint8_t player_rules_valid;
  uint32_t identity_generation;
};
static_assert(sizeof(MPReplicationFrameGOAL) == 93024);
static_assert(offsetof(MPReplicationFrameGOAL, players) == 16);
static_assert(offsetof(MPReplicationFrameGOAL, world) == 4624);
static_assert(offsetof(MPReplicationFrameGOAL, bootstrap) == 4928);
static_assert(offsetof(MPReplicationFrameGOAL, enemies) == 21424);
static_assert(offsetof(MPReplicationFrameGOAL, traffic) == 78784);
static_assert(offsetof(MPReplicationFrameGOAL, boss) == 92304);
static_assert(offsetof(MPReplicationFrameGOAL, airlocks) == 92416);
static_assert(offsetof(MPReplicationFrameGOAL, authority) == 92976);

struct alignas(16) MPReplicationStateGOAL {
  uint32_t abi_size;
  uint8_t local_player_slot;
  uint8_t host_player_slot;
  uint8_t outbound_event_count;
  uint8_t inbound_event_count;
  alignas(16) PlayerDataGOAL player_data;
  uint8_t player_data_valid;
  alignas(16) MPReplicationFrameGOAL local;
  alignas(16) MPReplicationFrameGOAL remote;
  alignas(16) MPEventGOAL outbound_events[kMPReplicationEventCapacity];
  alignas(16) MPEventGOAL inbound_events[kMPReplicationEventCapacity];
};

static_assert(sizeof(MPReplicationStateGOAL) == kMPReplicationStateSize);
static_assert(offsetof(MPReplicationStateGOAL, local) == 64);
static_assert(offsetof(MPReplicationStateGOAL, remote) == 93088);
static_assert(offsetof(MPReplicationStateGOAL, outbound_events) == 186112);
static_assert(offsetof(MPReplicationStateGOAL, inbound_events) == 191232);
