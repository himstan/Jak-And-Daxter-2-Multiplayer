#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

#include "game/multiplayer/jak2/core/replication_state.h"
#include "game/multiplayer/jak2/core/validation.h"
#include "game/multiplayer/platform/core/sequence.h"

namespace multiplayer::jak2::core {
namespace {

constexpr uint64_t kEntityExpiryMs = 2000;
constexpr uint64_t kOfferExpiryMs = 500;
constexpr uint64_t kSpawnExpiryMs = 10000;
constexpr uint32_t kMotionHeartbeatMs = 1000;
constexpr float kMotionPositionTolerance = 0.05f * kGoalUnitsPerMeter;
constexpr float kMotionRotationTolerance = 0.0174533f;
constexpr float kMotionNearViewerDistance = 50.0f * kGoalUnitsPerMeter;
constexpr float kMotionMaximumToleranceScale = 8.0f;

template <typename State>
bool offered(const State& entity) {
  return valid_index(entity.handover_target, kMaxPlayers);
}

template <typename State>
bool expired(const State& entity, const uint64_t now_ms, const bool root) {
  return now_ms - entity.received_time_ms >
         (offered(entity) || !root ? kOfferExpiryMs : kEntityExpiryMs);
}

template <typename State>
State predict(State entity, const uint32_t sample_time_ms) {
  if constexpr (requires { entity.linear_velocity; }) {
    const float seconds = static_cast<float>(sample_time_ms - entity.sample_time_ms) / 1000.0f;
    for (size_t axis = 0; axis < entity.position.size(); ++axis)
      entity.position[axis] += entity.linear_velocity[axis] * seconds;
  }
  entity.sample_time_ms = sample_time_ms;
  entity.predicted = false;
  return entity;
}

template <typename State>
void resolve_predicted(std::vector<State>& entities,
                       const std::vector<State>& previous,
                       const uint32_t sample_time_ms) {
  for (auto& entity : entities) {
    if (!entity.predicted)
      continue;
    if (const auto base = std::ranges::find(previous, entity.net_id, &State::net_id);
        base != previous.end())
      entity = predict(*base, sample_time_ms);
  }
  std::erase_if(entities, [](const State& entity) { return entity.predicted; });
}

bool same_discrete_state(const PedestrianState& left, const PedestrianState& right) {
  return std::tie(left.state_id, left.state_flags, left.target_player_slot, left.handover_target) ==
         std::tie(right.state_id, right.state_flags, right.target_player_slot,
                  right.handover_target);
}

bool same_discrete_state(const VehicleState& left, const VehicleState& right) {
  return std::tie(left.state_id, left.state_flags, left.rider_player_slots, left.handover_target) ==
         std::tie(right.state_id, right.state_flags, right.rider_player_slots,
                  right.handover_target);
}

float distance_squared(const std::array<float, 3>& left, const std::array<float, 3>& right) {
  float squared = 0.0f;
  for (size_t axis = 0; axis < left.size(); ++axis)
    squared += (left[axis] - right[axis]) * (left[axis] - right[axis]);
  return squared;
}

float tolerance_scale(const std::array<float, 3>& position,
                      const std::span<const std::array<float, 3>> viewers) {
  float nearest = std::numeric_limits<float>::max();
  for (const auto& viewer : viewers)
    nearest = std::min(nearest, distance_squared(position, viewer));
  return viewers.empty() ? 1.0f
                         : std::clamp(std::sqrt(nearest) / kMotionNearViewerDistance, 1.0f,
                                      kMotionMaximumToleranceScale);
}

template <typename State>
bool predictable(const State& sent, const State& entity, const float scale) {
  if (entity.sample_time_ms - sent.sample_time_ms >= kMotionHeartbeatMs ||
      !same_discrete_state(sent, entity))
    return false;
  const auto predicted = predict(sent, entity.sample_time_ms);
  float dot = 0.0f;
  for (size_t component = 0; component < entity.quaternion.size(); ++component)
    dot += predicted.quaternion[component] * entity.quaternion[component];
  const float position_tolerance = kMotionPositionTolerance * scale;
  return distance_squared(predicted.position, entity.position) <=
             position_tolerance * position_tolerance &&
         std::fabs(dot) >= std::cos(kMotionRotationTolerance * scale / 2.0f);
}

template <typename State>
void mark_predictable(std::vector<State>& entities,
                      std::unordered_map<EntityId, State>& sent,
                      const uint32_t sample_time_ms,
                      const std::span<const std::array<float, 3>> viewers,
                      const bool resend) {
  std::unordered_map<EntityId, State> next;
  for (auto& entity : entities) {
    auto sample = entity;
    sample.sample_time_ms = sample_time_ms;
    const auto previous = sent.find(entity.net_id);
    entity.predicted =
        !resend && previous != sent.end() &&
        predictable(previous->second, sample, tolerance_scale(entity.position, viewers));
    next.emplace(entity.net_id, entity.predicted ? previous->second : sample);
  }
  sent = std::move(next);
}

template <typename State>
bool valid_handover(const State& entity, const PlayerSlot source_player_slot, const bool root) {
  return offered(entity) ? entity.handover_target != source_player_slot : root;
}

PlayerSlot accepted_source(const PlayerSlot snapshot_source_id, const ApplyContext& context) {
  const auto source_player_slot = snapshot_source(snapshot_source_id, context.source);
  if (!valid_index(source_player_slot, kMaxPlayers) ||
      source_player_slot == context.local_player_slot ||
      (!context.source.from_host &&
       context.source.authenticated_player_slot != kInvalidPlayerSlot &&
       source_player_slot != context.source.authenticated_player_slot)) {
    return kInvalidPlayerSlot;
  }
  return source_player_slot;
}

void fill_spawn(PedestrianState& pedestrian, const PedestrianSpawn& spawn) {
  pedestrian.object_type = spawn.object_type;
  pedestrian.appearance_mask = spawn.appearance_mask;
  pedestrian.hit_points = spawn.hit_points;
  pedestrian.vehicle_net_id = spawn.vehicle_net_id;
  pedestrian.transport_id = spawn.transport_id;
  pedestrian.transport_side = spawn.transport_side;
  pedestrian.level_id = spawn.level_id;
}

void fill_spawn(VehicleState& vehicle, const VehicleSpawn& spawn) {
  vehicle.vehicle_type = spawn.vehicle_type;
  vehicle.color_index = spawn.color_index;
  vehicle.hit_points = spawn.hit_points;
  vehicle.level_id = spawn.level_id;
}

template <typename Spawn>
bool store_spawn(std::unordered_map<EntityId, Spawn>& spawns, Spawn spawn, const uint64_t now_ms) {
  auto& stored = spawns[spawn.net_id];
  spawn.received_time_ms = stored.received_time_ms;
  const bool changed = stored != spawn;
  spawn.received_time_ms = now_ms;
  stored = spawn;
  return changed;
}

template <typename State, typename Spawn>
void merge_into_view(std::vector<State>& view,
                     const std::unordered_map<EntityId, Spawn>& spawns,
                     State entity,
                     const PlayerSlot source_player_slot,
                     const PlayerSlot selected_authority) {
  const auto spawn = spawns.find(entity.net_id);
  if (spawn == spawns.end())
    return;
  fill_spawn(entity, spawn->second);
  entity.owner_player_slot = source_player_slot;
  const auto existing = std::ranges::find(view, entity.net_id, &State::net_id);
  if (existing == view.end()) {
    view.push_back(entity);
  } else if ((offered(*existing) && !offered(entity)) ||
             (offered(*existing) == offered(entity) &&
              source_player_slot == selected_authority)) {
    *existing = entity;
  }
}

template <typename State>
void stamp(std::vector<State>& entities,
           const TrafficSnapshot& incoming,
           const ApplyContext& context) {
  for (auto& entity : entities) {
    entity.sample_time_ms = incoming.sample_time_ms;
    entity.last_sequence = context.sequence;
    entity.received_time_ms = context.received_at_ms;
  }
}

template <typename State>
void add_offers(uint8_t& mask, const std::vector<State>& entities) {
  for (const auto& entity : entities) {
    if (offered(entity))
      mask |= static_cast<uint8_t>(1u << entity.handover_target);
  }
}

}  // namespace

uint8_t traffic_offer_mask(const TrafficSnapshot& snapshot) {
  uint8_t mask = 0;
  add_offers(mask, snapshot.pedestrians);
  add_offers(mask, snapshot.vehicles);
  return mask;
}

TrafficSpawnBatch traffic_spawns(const TrafficSnapshot& pedestrians,
                                 const TrafficSnapshot& vehicles) {
  TrafficSpawnBatch batch;
  for (const auto& pedestrian : pedestrians.pedestrians) {
    batch.pedestrians.push_back({.net_id = pedestrian.net_id,
                                 .object_type = pedestrian.object_type,
                                 .appearance_mask = pedestrian.appearance_mask,
                                 .hit_points = pedestrian.hit_points,
                                 .vehicle_net_id = pedestrian.vehicle_net_id,
                                 .transport_id = pedestrian.transport_id,
                                 .transport_side = pedestrian.transport_side,
                                 .level_id = pedestrian.level_id});
  }
  for (const auto& vehicle : vehicles.vehicles) {
    batch.vehicles.push_back({.net_id = vehicle.net_id,
                              .vehicle_type = vehicle.vehicle_type,
                              .color_index = vehicle.color_index,
                              .hit_points = vehicle.hit_points,
                              .level_id = vehicle.level_id});
  }
  return batch;
}

void TrafficMotionSender::mark_predicted(TrafficSnapshot& snapshot,
                                         const std::span<const std::array<float, 3>> viewers,
                                         const std::span<const PlayerSlot> targets) {
  const bool resend = std::ranges::any_of(targets, [&](const PlayerSlot target) {
    return std::ranges::find(targets_, target) == targets_.end();
  });
  targets_.assign(targets.begin(), targets.end());
  mark_predictable(snapshot.pedestrians, pedestrians_, snapshot.sample_time_ms, viewers, resend);
  mark_predictable(snapshot.vehicles, vehicles_, snapshot.sample_time_ms, viewers, resend);
}

void TrafficReplicationState::reset() {
  const auto generation = view_generation_;
  *this = {};
  authority_.assignments.fill(kInvalidPlayerSlot);
  view_generation_ = generation + 1;
}

void TrafficReplicationState::expire(const uint64_t now_ms,
                                     const std::span<const PlayerVehicleState> player_vehicles) {
  bool changed = false;
  for (PlayerSlot source = 0; source < kMaxPlayers; ++source) {
    const bool root = authority_.assignments[source] == source;
    changed |= std::erase_if(pedestrian_snapshots_[source].pedestrians, [&](const auto& pedestrian) {
                 return expired(pedestrian, now_ms, root);
               }) != 0;
    changed |= std::erase_if(vehicle_snapshots_[source].vehicles, [&](const auto& vehicle) {
                 return expired(vehicle, now_ms, root) ||
                        std::ranges::any_of(player_vehicles, [&](const auto& player_vehicle) {
                          return player_vehicle.seat_index == 0 &&
                                 player_vehicle.vehicle.net_id == vehicle.net_id;
                        });
               }) != 0;
  }
  const auto stale = [&](const auto& entry) {
    return now_ms - entry.second.received_time_ms > kSpawnExpiryMs;
  };
  changed |= std::erase_if(pedestrian_spawns_, stale) != 0;
  changed |= std::erase_if(vehicle_spawns_, stale) != 0;
  if (changed)
    rebuild_view();
}

bool TrafficReplicationState::apply(const TrafficAuthority& authority,
                                    const ApplyContext& context) {
  if (!context.source.from_host || !valid_traffic_authority(authority))
    return false;
  if (authority.revision == authority_.revision)
    return authority.assignments == authority_.assignments;
  if (!platform::sequence_is_newer(authority.revision, authority_.revision))
    return false;
  authority_ = authority;
  rebuild_view();
  return true;
}

bool TrafficReplicationState::apply(const TrafficSnapshot& incoming, const ApplyContext& context) {
  if (incoming.kind != TrafficSnapshot::Kind::PEDESTRIANS &&
      incoming.kind != TrafficSnapshot::Kind::VEHICLES) {
    return false;
  }
  const auto source_player_slot = accepted_source(incoming.source_player_slot, context);
  if (source_player_slot == kInvalidPlayerSlot)
    return false;
  const bool pedestrians = incoming.kind == TrafficSnapshot::Kind::PEDESTRIANS;
  auto& snapshot = pedestrians ? pedestrian_snapshots_[source_player_slot]
                               : vehicle_snapshots_[source_player_slot];
  auto resolved = incoming;
  resolve_predicted(resolved.pedestrians, snapshot.pedestrians, incoming.sample_time_ms);
  resolve_predicted(resolved.vehicles, snapshot.vehicles, incoming.sample_time_ms);
  const auto valid_entities = [](const auto& entities, const size_t maximum,
                                 const auto& valid_state) {
    return entities.size() <= maximum && std::ranges::all_of(entities, valid_state);
  };
  if (pedestrians) {
    if (!incoming.vehicles.empty() ||
        !valid_entities(resolved.pedestrians, kMaxPedestrians,
                        [](const auto& pedestrian) {
                          return valid_pedestrian_state(pedestrian) &&
                                 valid_traffic_pedestrian_net_id(pedestrian.net_id);
                        }) ||
        !platform::sequence_is_newer(context.sequence, pedestrian_sequences_[source_player_slot])) {
      return false;
    }
  } else if (!incoming.pedestrians.empty() ||
             !valid_entities(resolved.vehicles, kMaxVehicles,
                             [](const auto& vehicle) { return valid_vehicle_state(vehicle); }) ||
             !platform::sequence_is_newer(context.sequence,
                                          vehicle_sequences_[source_player_slot])) {
    return false;
  }
  prepare_level(source_player_slot, incoming.level_id);
  snapshot = std::move(resolved);
  const bool root = authority_.assignments[source_player_slot] == source_player_slot;
  const auto unclaimed = [&](const auto& entity) {
    return !valid_handover(entity, source_player_slot, root);
  };
  std::erase_if(snapshot.pedestrians, unclaimed);
  std::erase_if(snapshot.vehicles, unclaimed);
  stamp(snapshot.pedestrians, incoming, context);
  stamp(snapshot.vehicles, incoming, context);
  snapshot.source_player_slot = source_player_slot;
  snapshot.sequence = context.sequence;
  (pedestrians ? pedestrian_sequences_ : vehicle_sequences_)[source_player_slot] = context.sequence;
  rebuild_view();
  return true;
}

bool TrafficReplicationState::apply(const TrafficSpawnBatch& batch, const ApplyContext& context) {
  const auto source_player_slot = accepted_source(batch.source_player_slot, context);
  if (source_player_slot == kInvalidPlayerSlot ||
      !platform::sequence_is_newer(context.sequence, spawn_sequences_[source_player_slot])) {
    return false;
  }
  spawn_sequences_[source_player_slot] = context.sequence;
  bool changed = false;
  for (const auto& pedestrian : batch.pedestrians)
    changed |= store_spawn(pedestrian_spawns_, pedestrian, context.received_at_ms);
  for (const auto& vehicle : batch.vehicles)
    changed |= store_spawn(vehicle_spawns_, vehicle, context.received_at_ms);
  if (changed)
    rebuild_view();
  return true;
}

void TrafficReplicationState::update_local(const PlayerSlot selected_authority,
                                           const TrafficSnapshot& pedestrians,
                                           const TrafficSnapshot& vehicles) {
  std::vector<EntityId> offers;
  for (const auto& pedestrian : pedestrians.pedestrians) {
    if (offered(pedestrian))
      offers.push_back(pedestrian.net_id);
  }
  for (const auto& vehicle : vehicles.vehicles) {
    if (offered(vehicle))
      offers.push_back(vehicle.net_id);
  }
  const PlayerSlot selected =
      valid_index(selected_authority, kMaxPlayers) ? selected_authority : kInvalidPlayerSlot;
  if (selected == selected_authority_ && offers == local_offers_)
    return;
  selected_authority_ = selected;
  local_offers_ = std::move(offers);
  rebuild_view();
}

void TrafficReplicationState::clear_source(const PlayerSlot source_player_slot) {
  if (!valid_index(source_player_slot, kMaxPlayers))
    return;
  pedestrian_sequences_[source_player_slot] = 0;
  vehicle_sequences_[source_player_slot] = 0;
  spawn_sequences_[source_player_slot] = 0;
  pedestrian_snapshots_[source_player_slot] = {};
  vehicle_snapshots_[source_player_slot] = {};
  rebuild_view();
}

uint8_t TrafficReplicationState::offer_mask(const PlayerSlot source_player_slot) const {
  if (!valid_index(source_player_slot, kMaxPlayers))
    return 0;
  return traffic_offer_mask(pedestrian_snapshots_[source_player_slot]) |
         traffic_offer_mask(vehicle_snapshots_[source_player_slot]);
}

void TrafficReplicationState::prepare_level(const PlayerSlot source_player_slot,
                                            const uint32_t level_id) {
  auto& pedestrians = pedestrian_snapshots_[source_player_slot];
  auto& vehicles = vehicle_snapshots_[source_player_slot];
  if (level_id == 0)
    return;
  if ((pedestrians.level_id != 0 && pedestrians.level_id != level_id) ||
      (vehicles.level_id != 0 && vehicles.level_id != level_id)) {
    pedestrians.pedestrians.clear();
    vehicles.vehicles.clear();
  }
  pedestrians.level_id = vehicles.level_id = level_id;
}

void TrafficReplicationState::rebuild_view() {
  view_ = {.kind = TrafficSnapshot::Kind::VEHICLES, .source_player_slot = selected_authority_};
  const auto merge_sources = [&](const auto& include) {
    for (PlayerSlot source = 0; source < kMaxPlayers; ++source) {
      for (const auto& pedestrian : pedestrian_snapshots_[source].pedestrians) {
        if (include(source, pedestrian))
          merge_into_view(view_.pedestrians, pedestrian_spawns_, pedestrian, source,
                          selected_authority_);
      }
      for (const auto& vehicle : vehicle_snapshots_[source].vehicles) {
        if (include(source, vehicle))
          merge_into_view(view_.vehicles, vehicle_spawns_, vehicle, source, selected_authority_);
      }
      view_.sequence = std::max({view_.sequence, pedestrian_snapshots_[source].sequence,
                                 vehicle_snapshots_[source].sequence});
    }
  };
  merge_sources([&](const PlayerSlot source, const auto& entity) {
    return source == selected_authority_ ||
           (offered(entity) && entity.handover_target == selected_authority_) ||
           std::ranges::find(local_offers_, entity.net_id) != local_offers_.end();
  });
  merge_sources([&](const PlayerSlot source, const auto& entity) {
    return authority_.assignments[source] == source || !offered(entity);
  });
  ++view_generation_;
}

}  // namespace multiplayer::jak2::core
