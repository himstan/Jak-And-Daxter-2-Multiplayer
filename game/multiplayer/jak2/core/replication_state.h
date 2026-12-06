#pragma once

#include <array>
#include <deque>
#include <span>
#include <unordered_map>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/platform/session/game_adapter.h"

namespace multiplayer::jak2::core {

using ApplyContext = platform::PacketContext;

class PlayerReplicationState {
 public:
  void reset();
  void expire(uint64_t now_ms);
  bool apply(const PlayerState& state, const ApplyContext& context);
  bool apply(const PlayerVehicleState& state, const ApplyContext& context);
  bool apply(const TurretState& state, const ApplyContext& context);
  bool update_identity(const PlayerIdentity& identity);
  void depart(PlayerSlot player_slot);
  bool owns_vehicle(PlayerSlot player_slot, EntityId net_id, uint64_t now_ms) const;

  const auto& identities() const { return identities_; }
  const auto& players() const { return player_states_; }
  const auto& player_vehicles() const { return player_vehicles_; }
  const auto& turrets() const { return turrets_; }
  const auto& turret_sequences() const { return turret_sequences_; }

 private:
  std::array<PlayerIdentity, kMaxPlayers> identities_ = {};
  std::array<PlayerState, kMaxPlayers> player_states_ = {};
  std::array<PlayerVehicleState, kMaxPlayers> player_vehicles_ = {};
  std::array<Sequence, kMaxPlayers> player_vehicle_sequences_ = {};
  std::array<uint64_t, kMaxPlayers> vehicle_release_deadlines_ = {};
  std::array<TurretState, kMaxPlayers> turrets_ = {};
  std::array<Sequence, kMaxPlayers> turret_sequences_ = {};
};

class TrafficReplicationState {
 public:
  void reset();
  void expire(uint64_t now_ms, std::span<const PlayerVehicleState> player_vehicles);
  bool apply(const TrafficAuthority& authority, const ApplyContext& context);
  bool apply(const TrafficSnapshot& snapshot, const ApplyContext& context);
  bool apply(const TrafficSpawnBatch& batch, const ApplyContext& context);
  void update_local(PlayerSlot selected_authority,
                    const TrafficSnapshot& pedestrians,
                    const TrafficSnapshot& vehicles);
  void clear_source(PlayerSlot source_player_slot);

  const TrafficAuthority& authority() const { return authority_; }
  PlayerSlot selected_authority() const { return selected_authority_; }
  const TrafficSnapshot& view() const { return view_; }
  uint32_t view_generation() const { return view_generation_; }
  uint8_t offer_mask(PlayerSlot source_player_slot) const;

 private:
  void prepare_level(PlayerSlot source_player_slot, uint32_t level_id);
  void rebuild_view();

  TrafficAuthority authority_ = {};
  PlayerSlot selected_authority_ = kInvalidPlayerSlot;
  std::vector<EntityId> local_offers_;
  TrafficSnapshot view_ = {};
  uint32_t view_generation_ = 0;
  std::array<Sequence, kMaxPlayers> pedestrian_sequences_ = {};
  std::array<Sequence, kMaxPlayers> vehicle_sequences_ = {};
  std::array<TrafficSnapshot, kMaxPlayers> pedestrian_snapshots_ = {};
  std::array<TrafficSnapshot, kMaxPlayers> vehicle_snapshots_ = {};
  std::array<Sequence, kMaxPlayers> spawn_sequences_ = {};
  std::unordered_map<EntityId, PedestrianSpawn> pedestrian_spawns_;
  std::unordered_map<EntityId, VehicleSpawn> vehicle_spawns_;
};

class TrafficMotionSender {
 public:
  void mark_predicted(TrafficSnapshot& snapshot,
                      std::span<const std::array<float, 3>> viewers,
                      std::span<const PlayerSlot> targets);

 private:
  std::unordered_map<EntityId, PedestrianState> pedestrians_;
  std::unordered_map<EntityId, VehicleState> vehicles_;
  std::vector<PlayerSlot> targets_;
};

uint8_t traffic_offer_mask(const TrafficSnapshot& snapshot);
TrafficSpawnBatch traffic_spawns(const TrafficSnapshot& pedestrians,
                                 const TrafficSnapshot& vehicles);

class WorldReplicationState {
 public:
  void reset();
  bool apply(const WorldState& state, const ApplyContext& context);
  bool apply(const GungameState& state, const ApplyContext& context);
  bool apply(const PlayerRulesState& state, const ApplyContext& context);
  bool apply_bootstrap(const BootstrapState& state, Sequence sequence);

  const WorldState& world() const { return world_; }
  const GungameState& gungame() const { return gungame_; }
  const BootstrapState& bootstrap() const { return bootstrap_; }
  bool player_rules_received() const { return player_rules_sequence_ != 0; }

 private:
  WorldState world_ = {};
  GungameState gungame_ = {};
  BootstrapState bootstrap_ = {};
  Sequence player_rules_sequence_ = 0;
};

class EntityReplicationState {
 public:
  void reset();
  void expire(uint64_t now_ms);
  bool apply(const EnemySnapshot& snapshot, const ApplyContext& context);
  bool apply(const BossState& state, const ApplyContext& context);
  bool apply(const AirlockSnapshot& snapshot, const ApplyContext& context);
  void depart(PlayerSlot player_slot);
  void clear_enemy_source(PlayerSlot player_slot);

  const EnemySnapshot& enemies() const { return enemies_; }
  const EnemySnapshot& enemy_snapshot(PlayerSlot source_player_slot) const {
    return enemy_snapshots_[source_player_slot];
  }
  const BossState& boss() const { return boss_; }
  const std::array<AirlockSnapshot, kMaxPlayers>& airlocks() const { return airlock_snapshots_; }

 private:
  void rebuild_enemies();

  EnemySnapshot enemies_ = {};
  std::array<EnemySnapshot, kMaxPlayers> enemy_snapshots_ = {};
  BossState boss_ = {};
  std::array<AirlockSnapshot, kMaxPlayers> airlock_snapshots_ = {};
  std::array<Sequence, kMaxPlayers> airlock_sequences_ = {};
};

class EventReplicationState {
 public:
  static constexpr size_t kMaximumQueuedEvents = 1024;

  void reset();
  platform::PacketApplyResult apply(const GameEventBatch& batch, const ApplyContext& context);
  void depart(PlayerSlot player_slot);
  std::vector<GameEvent> take(size_t maximum);
  const std::deque<GameEvent>& events() const { return events_; }

 private:
  std::array<Sequence, kMaxPlayers> sequences_ = {};
  std::deque<GameEvent> events_;
};

class ReplicationState {
 public:
  void reset();
  void expire(uint64_t now_ms);
  bool apply_bootstrap(const BootstrapState& state, Sequence sequence);
  bool update_player_identity(const PlayerIdentity& identity);
  bool depart_player(PlayerSlot player_slot);

  PlayerReplicationState& players() { return players_; }
  const PlayerReplicationState& players() const { return players_; }
  TrafficReplicationState& traffic() { return traffic_; }
  const TrafficReplicationState& traffic() const { return traffic_; }
  WorldReplicationState& world() { return world_; }
  const WorldReplicationState& world() const { return world_; }
  EntityReplicationState& entities() { return entities_; }
  const EntityReplicationState& entities() const { return entities_; }
  EventReplicationState& events() { return events_; }
  const EventReplicationState& events() const { return events_; }

 private:
  PlayerReplicationState players_;
  TrafficReplicationState traffic_;
  WorldReplicationState world_;
  EntityReplicationState entities_;
  EventReplicationState events_;
};

}  // namespace multiplayer::jak2::core
