#include <algorithm>
#include <limits>
#include <optional>
#include <type_traits>

#include "common/log/log.h"

#include "game/multiplayer/jak2/application/jak2_adapter.h"
#include "game/multiplayer/jak2/core/validation.h"
#include "game/multiplayer/jak2/wire/packet_source.h"
#include "game/multiplayer/jak2/wire/packets/airlock_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/boss_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/enemy_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/game_event_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/gungame_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/pedestrian_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/player_data_packet.h"
#include "game/multiplayer/jak2/wire/packets/player_rules_packet.h"
#include "game/multiplayer/jak2/wire/packets/player_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/player_vehicle_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/traffic_authority_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/traffic_spawn_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/turret_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/vehicle_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/world_state_packet.h"
#include "game/multiplayer/platform/session/typed_packet_handler.h"

namespace multiplayer::jak2::application {
namespace {

using Handlers = std::vector<std::unique_ptr<platform::PacketHandler>>;
constexpr uint8_t kCityWideLevelId = 4;
constexpr float kTrafficInterestRadius = 500.0f * kGoalUnitsPerMeter;
constexpr uint64_t kTrafficSpawnRefreshMs = 3000;
using Ready = std::function<std::optional<bool>()>;
using Relay =
    std::function<std::optional<std::vector<platform::PlayerSlot>>(const platform::GameplayMessage&,
                                                                   const platform::SessionState&)>;

template <typename Packet, typename Model, typename Domain, typename Produce>
void add_packet_handler(
    Handlers& handlers,
    Packet (*convert)(const Model&),
    Domain& domain,
    void (*canonicalize)(Model&, const platform::MessageOrigin&),
    Produce produce,
    Ready ready,
    Relay relay = [](const auto&, const auto&) { return std::nullopt; }) {
  using Handler = platform::TypedPacketHandler<Model, Packet>;
  handlers.push_back(std::make_unique<Handler>(
      Packet::kPolicy,
      typename Handler::Hooks{
          .to_wire = convert,
          .canonicalize = canonicalize,
          .apply =
              [&domain](const Model& model, const auto& context) {
                if constexpr (const auto result = domain.apply(model, context);
                              std::is_same_v<std::remove_cv_t<decltype(result)>, bool>)
                  return result ? platform::PacketApplyResult::ACCEPT
                                : platform::PacketApplyResult::REJECT;
                else
                  return result;
              },
          .produce = std::move(produce),
          .ready = std::move(ready),
          .relay = std::move(relay)}));
}

Ready frame_ready(const std::unique_ptr<LocalReplicationFrame>& frame) {
  return [&frame]() -> std::optional<bool> {
    return frame && frame->local_player_slot < core::kMaxPlayers ? std::optional{true}
                                                                 : std::nullopt;
  };
}

bool bootstrap_equal(const core::BootstrapState& left, const core::BootstrapState& right) {
  const auto& a = left.world;
  const auto& b = right.world;
  return a.money == b.money && a.gems == b.gems && a.skill == b.skill &&
         core::player_rules(a) == core::player_rules(b) &&
         a.task_mask == b.task_mask && a.active_task_mask == b.active_task_mask &&
         a.completed_task_mask == b.completed_task_mask && left.host_task == right.host_task &&
         left.host_continue == right.host_continue &&
         left.host_spawn_position == right.host_spawn_position &&
         left.host_spawn_angle == right.host_spawn_angle &&
         left.host_camera_angle_y == right.host_camera_angle_y &&
         left.synchronized_aid_count == right.synchronized_aid_count &&
         left.synchronized_aids == right.synchronized_aids;
}

float distance_squared(const std::array<float, 3>& position,
                       const std::array<core::PlayerState, core::kMaxPlayers>& players) {
  float nearest = std::numeric_limits<float>::max();
  for (const auto& player : players) {
    if (!player.state_ready || player.spectator_only)
      continue;
    float squared = 0.0f;
    for (size_t axis = 0; axis < position.size(); ++axis) {
      const float delta = position[axis] - player.position[axis];
      squared += delta * delta;
    }
    nearest = std::min(nearest, squared);
  }
  return nearest;
}

template <typename Entity, typename Important, typename Id>
void prioritize_and_limit(std::vector<Entity>& entities,
                          const LocalReplicationFrame& frame,
                          size_t limit,
                          Important important,
                          Id id) {
  if (entities.size() <= limit)
    return;
  std::stable_sort(entities.begin(), entities.end(), [&](const auto& left, const auto& right) {
    if (important(left) != important(right))
      return important(left);
    const float left_distance = distance_squared(left.position, frame.players);
    const float right_distance = distance_squared(right.position, frame.players);
    return left_distance != right_distance ? left_distance < right_distance : id(left) < id(right);
  });
  entities.resize(limit);
}

}  // namespace

std::vector<std::unique_ptr<platform::PacketHandler>> Jak2Adapter::make_packet_handlers() {
  Handlers handlers;
  add_event_handler(handlers);
  add_player_handlers(handlers);
  add_world_handlers(handlers);
  add_entity_handlers(handlers);
  add_traffic_handlers(handlers);
  add_packet_handler<wire::BossStatePacket>(
      handlers, wire::to_boss_state_packet, state_.entities(), wire::canonicalize_host_state,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        if (local_frame_->boss.kind == core::BossState::Kind::NONE)
          return;
        auto boss = local_frame_->boss;
        boss.sample_time_ms = local_frame_->sample_time_ms;
        handler.send(boss, endpoint, now_ms);
      },
      frame_ready(local_frame_));
  add_packet_handler<wire::AirlockStateBatchPacket>(
      handlers, wire::to_packet, state_.entities(), wire::canonicalize_snapshot,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        auto snapshot = local_frame_->airlocks;
        snapshot.source_player_slot = endpoint.snapshot().state.local_player_slot;
        handler.send(snapshot, endpoint, now_ms, false);
      },
      frame_ready(local_frame_));
  return handlers;
}

void Jak2Adapter::add_player_handlers(Handlers& handlers) {
  const auto ready = frame_ready(local_frame_);
  using DataHandler = platform::TypedPacketHandler<wire::PlayerDataPacket, wire::PlayerDataPacket>;
  handlers.push_back(std::make_unique<DataHandler>(
      wire::PlayerDataPacket::kPolicy,
      DataHandler::Hooks{
          .to_wire = +[](const wire::PlayerDataPacket& data) { return data; },
          .canonicalize = +[](wire::PlayerDataPacket&, const platform::MessageOrigin&) {},
          .apply =
              [this](const wire::PlayerDataPacket& data, const auto& context) {
                const auto slot = context.source.authenticated_player_slot;
                if (slot >= core::kMaxPlayers || context.source.from_host)
                  return platform::PacketApplyResult::REJECT;
                std::lock_guard lock(player_data_mutex_);
                if (data.bootstrap_generation == player_data_generations_[slot]) {
                  game_data_store_.update(state_.players().identities()[slot].player_id,
                                            data.data);
                  restore_player_data_[slot] = false;
                }
                return platform::PacketApplyResult::ACCEPT;
              },
          .produce =
              [this](auto& handler, auto& endpoint, uint64_t now_ms) {
                wire::PlayerDataPacket data;
                data.bootstrap_generation = local_frame_->player_data_generation;
                data.data = *local_frame_->player_data;
                if (handler.send(data, endpoint, now_ms, false))
                  last_player_data_ = {data.bootstrap_generation, data.data};
              },
          .ready = [this]() -> std::optional<bool> {
            if (!local_frame_ || local_frame_->local_player_slot >= core::kMaxPlayers ||
                !local_frame_->player_data ||
                local_frame_->players[local_frame_->local_player_slot].spectator_only ||
                local_frame_->player_data_generation == 0)
              return std::nullopt;
            return !last_player_data_ ||
                   last_player_data_->first != local_frame_->player_data_generation ||
                   last_player_data_->second != *local_frame_->player_data;
          },
          .relay = [](const auto&,
                      const auto&) -> std::optional<std::vector<platform::PlayerSlot>> {
            return std::vector<platform::PlayerSlot>{};
          }}));
  add_packet_handler<wire::PlayerStatePacket>(
      handlers, wire::to_packet, state_.players(), wire::canonicalize_player,
      [this, failed_at = std::optional<uint64_t>{}](auto& handler, auto& endpoint,
                                                    uint64_t now_ms) mutable {
        const auto& session = endpoint.snapshot().state;
        auto player = local_frame_->players[session.local_player_slot];
        player.player_slot = session.local_player_slot;
        player.sample_time_ms = local_frame_->sample_time_ms;
        player.selected_traffic_authority = local_frame_->selected_traffic_authority;
        player.activity = core::PlayerActivity::LOBBY;
        if (session.status == platform::SessionStatus::IN_GAME)
          player.activity = core::PlayerActivity::IN_GAME;
        else if (session.status == platform::SessionStatus::GAME_STARTING)
          player.activity = core::PlayerActivity::GAME_STARTING;
        const auto sequence = handler.send(player, endpoint, now_ms);
        if (!sequence) {
          if (!failed_at) {
            const auto packet = wire::to_packet(player);
            lg::debug(
                "[MP-PlayerState] Player {} snapshot send failed: packet-valid={} "
                "position-valid={} velocity-valid={} velocity=({},{},{}) limits=[{},{}] "
                "position=({},{},{}) sample-time={} activity={} vehicle={}.",
                player.player_slot, wire::validate_packet(packet),
                platform::wire::valid_position_array(packet.position),
                platform::wire::valid_linear_velocity_array(packet.velocity), player.velocity[0],
                player.velocity[1], player.velocity[2], platform::wire::kLinearVelocityMin,
                platform::wire::kLinearVelocityMax, player.position[0], player.position[1],
                player.position[2], player.sample_time_ms, static_cast<uint8_t>(player.activity),
                player.vehicle_id);
            failed_at = now_ms;
          }
        } else if (failed_at) {
          lg::debug(
              "[MP-PlayerState] Player {} snapshot send resumed after {}ms: sequence={} "
              "velocity=({},{},{}) sample-time={} vehicle={}.",
              player.player_slot, now_ms - *failed_at, *sequence, player.velocity[0],
              player.velocity[1], player.velocity[2], player.sample_time_ms, player.vehicle_id);
          failed_at.reset();
        }
      },
      ready);
  add_packet_handler<wire::PlayerVehicleStatePacket>(
      handlers, wire::to_packet, state_.players(), wire::canonicalize_player,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        const auto local_id = endpoint.snapshot().state.local_player_slot;
        const auto& player = local_frame_->players[local_id];
        if (!local_frame_->player_vehicle || player.spectator_only || player.vehicle_seat != 0 ||
            !state_.players().owns_vehicle(local_id, local_frame_->player_vehicle->vehicle.net_id,
                                           now_ms))
          return;
        auto vehicle = *local_frame_->player_vehicle;
        vehicle.player_slot = local_id;
        vehicle.vehicle.sample_time_ms = local_frame_->sample_time_ms;
        handler.send(vehicle, endpoint, now_ms);
      },
      ready);
  add_packet_handler<wire::TurretStatePacket>(
      handlers, wire::to_packet, state_.players(), wire::canonicalize_player,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        const auto local_id = endpoint.snapshot().state.local_player_slot;
        if (!local_frame_->turret || local_frame_->players[local_id].spectator_only)
          return;
        auto turret = *local_frame_->turret;
        turret.player_slot = local_id;
        handler.send(turret, endpoint, now_ms);
      },
      ready);
}

void Jak2Adapter::add_world_handlers(Handlers& handlers) {
  add_packet_handler<wire::PlayerRulesPacket>(
      handlers, wire::to_packet, state_.world(), wire::canonicalize_player_rules,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        if (handler.send(*local_rules_, endpoint, now_ms)) {
          last_player_rules_ = local_rules_;
          player_rules_pending_ = false;
        }
      },
      [this]() -> std::optional<bool> {
        if (!local_rules_)
          return std::nullopt;
        if (!last_player_rules_)
          last_player_rules_ = local_rules_;
        return player_rules_pending_ || *last_player_rules_ != *local_rules_;
      });
  add_packet_handler<wire::GungameStatePacket>(
      handlers, wire::to_packet, state_.world(), wire::canonicalize_host_state,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        if (local_frame_->gungame)
          handler.send(*local_frame_->gungame, endpoint, now_ms);
      },
      frame_ready(local_frame_));
  add_packet_handler<wire::WorldStatePacket>(
      handlers, wire::to_packet, state_.world(), wire::canonicalize_host_state,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        handler.send(local_frame_->world, endpoint, now_ms);
        auto bootstrap = local_frame_->bootstrap;
        bootstrap.world = local_frame_->world;
        if (!bootstrap_equal(state_.world().bootstrap(), bootstrap))
          state_.apply_bootstrap(bootstrap, 0);
      },
      frame_ready(local_frame_));
}

void Jak2Adapter::add_entity_handlers(Handlers& handlers) {
  add_packet_handler<wire::EnemyStateBatchPacket>(
      handlers, wire::to_packet, state_.entities(), wire::canonicalize_snapshot,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        auto snapshot = local_frame_->enemies;
        if (endpoint.severe_pressure_sustained(now_ms))
          prioritize_and_limit(
              snapshot.enemies, *local_frame_, core::kMaxEnemies / 2,
              [](const auto& enemy) { return enemy.attack_active || enemy.aggro; },
              [](const auto& enemy) { return enemy.actor_id; });
        snapshot.source_player_slot = endpoint.snapshot().state.local_player_slot;
        snapshot.sample_time_ms = local_frame_->sample_time_ms;
        handler.send(snapshot, endpoint, now_ms);
      },
      frame_ready(local_frame_));
}

uint8_t Jak2Adapter::traffic_offers(const core::PlayerSlot source,
                                    const platform::SessionSnapshot& session) const {
  if (source == session.state.local_player_slot)
    return local_frame_ ? core::traffic_offer_mask(local_frame_->pedestrians) |
                              core::traffic_offer_mask(local_frame_->vehicles)
                        : 0;
  return state_.traffic().offer_mask(source);
}

const core::PlayerState* Jak2Adapter::known_player(const core::PlayerSlot player_slot,
                                                   const platform::SessionSnapshot& session) const {
  if (player_slot == session.state.local_player_slot)
    return local_frame_ ? &local_frame_->players[player_slot] : nullptr;
  const auto& player = state_.players().players()[player_slot];
  return player.state_ready ? &player : nullptr;
}

std::vector<core::PlayerSlot> Jak2Adapter::traffic_subscribers(
    const core::PlayerSlot source,
    const platform::SessionSnapshot& session) const {
  std::vector<core::PlayerSlot> targets;
  const auto& authority = state_.traffic().authority();
  const auto& assignments = authority.assignments;
  if (source >= core::kMaxPlayers || authority.revision == 0)
    return targets;
  const auto bit = [](const core::PlayerSlot player_slot) -> uint8_t {
    return player_slot < core::kMaxPlayers ? static_cast<uint8_t>(1u << player_slot) : 0;
  };
  const bool root = assignments[source] == source;
  const uint8_t offers = traffic_offers(source, session);
  const auto nearby = [](const core::PlayerState& left, const core::PlayerState& right) {
    float distance_squared = 0.0f;
    for (size_t axis = 0; axis < 3; ++axis) {
      const float delta = left.position[axis] - right.position[axis];
      distance_squared += delta * delta;
    }
    return distance_squared < kTrafficInterestRadius * kTrafficInterestRadius ||
           std::ranges::any_of(left.levels, [&](const auto& level) {
             return level.level_id != 0 && level.level_id != kCityWideLevelId &&
                    std::ranges::find(right.levels, level.level_id,
                                      &core::PlayerLevelSlot::level_id) != right.levels.end();
           });
  };
  const auto in_group = [&](const core::PlayerSlot member, const core::PlayerSlot group_root) {
    return member == group_root || assignments[member] == group_root;
  };
  const auto near_source_group = [&](const core::PlayerSlot player_slot) {
    const auto player_root =
        assignments[player_slot] < core::kMaxPlayers ? assignments[player_slot] : player_slot;
    for (core::PlayerSlot member = 0; member < core::kMaxPlayers; ++member) {
      if (!in_group(member, player_root))
        continue;
      const auto* player = known_player(member, session);
      for (core::PlayerSlot other = 0; other < core::kMaxPlayers; ++other) {
        if (!in_group(other, source))
          continue;
        const auto* source_player = known_player(other, session);
        if (!player || !source_player || nearby(*player, *source_player))
          return true;
      }
    }
    return false;
  };
  for (const auto& profile : session.players) {
    const auto player_slot = profile.player_slot;
    if (player_slot == source || player_slot >= session.state.player_limit ||
        player_slot >= core::kMaxPlayers)
      continue;
    const auto& player = state_.players().players()[player_slot];
    auto selected =
        player.state_ready ? player.selected_traffic_authority : core::kInvalidPlayerSlot;
    if (player_slot == session.state.local_player_slot && local_frame_)
      selected = local_frame_->selected_traffic_authority;
    if ((root && (assignments[player_slot] == source || near_source_group(player_slot))) ||
        (offers & (bit(assignments[player_slot]) | bit(selected))) != 0 ||
        (traffic_offers(player_slot, session) & bit(source)) != 0)
      targets.push_back(player_slot);
  }
  return targets;
}

void Jak2Adapter::add_traffic_handlers(Handlers& handlers) {
  add_packet_handler<wire::TrafficAuthorityStatePacket>(
      handlers, wire::to_packet, state_.traffic(), wire::canonicalize_host_state,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        if (handler.send(local_frame_->traffic_authority, endpoint, now_ms))
          last_traffic_authority_ = local_frame_->traffic_authority;
      },
      [this]() -> std::optional<bool> {
        if (!local_frame_ || local_frame_->traffic_authority.revision == 0)
          return std::nullopt;
        return !last_traffic_authority_ ||
               last_traffic_authority_->revision != local_frame_->traffic_authority.revision ||
               last_traffic_authority_->assignments != local_frame_->traffic_authority.assignments;
      });
  const auto relay = [this](const auto& message,
                            const auto&) -> std::optional<std::vector<platform::PlayerSlot>> {
    auto targets =
        traffic_subscribers(message.origin.authenticated_player_slot, endpoint_->snapshot());
    std::erase(targets, endpoint_->snapshot().state.local_player_slot);
    return targets;
  };
  const auto send = [](auto& handler, auto& endpoint, uint64_t now_ms, const auto& model,
                       const std::vector<core::PlayerSlot>& targets) {
    if (endpoint.snapshot().state.role == platform::SessionRole::CLIENT)
      return handler.send(model, endpoint, now_ms).has_value();
    bool applied = false;
    for (const auto& connection : endpoint.snapshot().connections) {
      if (std::ranges::find(targets, connection.player_slot) != targets.end())
        applied |= handler
                       .send(model, endpoint, now_ms, !applied,
                             platform::Audience::one(connection.network.connection_id))
                       .has_value();
    }
    return applied;
  };
  const auto produce = [this, send](auto& handler, auto& endpoint, uint64_t now_ms) {
    const auto& session = endpoint.snapshot().state;
    const auto targets = traffic_subscribers(session.local_player_slot, endpoint.snapshot());
    if (targets.empty())
      return;
    const bool pedestrians =
        handler.policy().id == static_cast<uint8_t>(PacketType::PEDESTRIAN_STATE_BATCH);
    auto snapshot = pedestrians ? local_frame_->pedestrians : local_frame_->vehicles;
    if (endpoint.severe_pressure_sustained(now_ms)) {
      prioritize_and_limit(
          snapshot.pedestrians, *local_frame_, core::kMaxPedestrians / 2,
          [](const auto&) { return false; },
          [](const auto& pedestrian) { return pedestrian.net_id; });
      prioritize_and_limit(
          snapshot.vehicles, *local_frame_, core::kMaxVehicles / 2,
          [](const auto& vehicle) {
            return std::ranges::any_of(vehicle.rider_player_slots,
                                       [](auto rider) { return rider < core::kMaxPlayers; });
          },
          [](const auto& vehicle) { return vehicle.net_id; });
    }
    snapshot.source_player_slot = session.local_player_slot;
    snapshot.level_id = core::primary_level_id(local_frame_->players[session.local_player_slot]);
    snapshot.sample_time_ms = local_frame_->sample_time_ms;
    std::vector<std::array<float, 3>> viewers;
    for (const auto target : targets) {
      if (const auto* player = known_player(target, endpoint.snapshot()))
        viewers.push_back(player->position);
    }
    traffic_motion_senders_[pedestrians ? 0 : 1].mark_predicted(snapshot, viewers, targets);
    send(handler, endpoint, now_ms, snapshot, targets);
  };
  const auto ready = [this]() -> std::optional<bool> {
    if (!local_frame_ || !endpoint_ ||
        traffic_subscribers(local_frame_->local_player_slot, endpoint_->snapshot()).empty())
      return std::nullopt;
    return true;
  };
  add_packet_handler<wire::PedestrianStateBatchPacket>(
      handlers, wire::to_pedestrian_state_batch_packet, state_.traffic(),
      wire::canonicalize_snapshot, produce, ready, relay);
  add_packet_handler<wire::VehicleStateBatchPacket>(handlers, wire::to_vehicle_state_batch_packet,
                                                    state_.traffic(), wire::canonicalize_snapshot,
                                                    produce, ready, relay);
  add_packet_handler<wire::TrafficSpawnBatchPacket>(
      handlers, wire::to_packet, state_.traffic(), wire::canonicalize_snapshot,
      [this, send](auto& handler, auto& endpoint, uint64_t now_ms) {
        const auto& session = endpoint.snapshot().state;
        const auto targets = traffic_subscribers(session.local_player_slot, endpoint.snapshot());
        auto& sender = traffic_spawn_sender_;
        auto spawns = core::traffic_spawns(local_frame_->pedestrians, local_frame_->vehicles);
        spawns.source_player_slot = session.local_player_slot;
        const bool periodic = now_ms - sender.refreshed_ms >= kTrafficSpawnRefreshMs;
        std::vector<core::PlayerSlot> full_targets;
        std::vector<core::PlayerSlot> change_targets;
        for (const auto target : targets) {
          const bool joined = std::ranges::find(sender.targets, target) == sender.targets.end();
          (periodic || joined ? full_targets : change_targets).push_back(target);
        }
        if (session.role == platform::SessionRole::CLIENT && !full_targets.empty())
          change_targets.clear();
        auto changes = spawns;
        const auto unchanged = [](const auto& sent) {
          return
              [&sent](const auto& spawn) { return std::ranges::find(sent, spawn) != sent.end(); };
        };
        std::erase_if(changes.pedestrians, unchanged(sender.sent.pedestrians));
        std::erase_if(changes.vehicles, unchanged(sender.sent.vehicles));
        if (changes.pedestrians.empty() && changes.vehicles.empty())
          change_targets.clear();
        if ((!full_targets.empty() && !send(handler, endpoint, now_ms, spawns, full_targets)) ||
            (!change_targets.empty() && !send(handler, endpoint, now_ms, changes, change_targets)))
          return;
        sender.sent = std::move(spawns);
        sender.targets = targets;
        if (periodic)
          sender.refreshed_ms = now_ms;
      },
      ready, relay);
}

void Jak2Adapter::add_event_handler(Handlers& handlers) {
  add_packet_handler<wire::GameEventBatchPacket>(
      handlers, wire::to_packet, state_.events(), wire::canonicalize_events,
      [this](auto& handler, auto& endpoint, uint64_t now_ms) {
        auto events = mailbox_.take_outbound_events(kReplicationEventCapacity);
        size_t begin = 0;
        while (begin < events.size()) {
          size_t end = begin;
          size_t wire_size = wire::kGameEventBatchPacketPrefixWireSize;
          while (end < events.size() && end - begin < UINT8_MAX) {
            const size_t entry_size =
                wire::kGameEventRecordPrefixWireSize + events[end].payload_size;
            if (wire_size + entry_size > handler.policy().maximum_payload_bytes)
              break;
            wire_size += entry_size;
            ++end;
          }
          core::GameEventBatch batch = {
              .events = std::vector<core::GameEvent>(events.begin() + begin, events.begin() + end)};
          wire::canonicalize_events(
              batch, {.authenticated_player_slot = endpoint.snapshot().state.local_player_slot});
          if (end == begin || !handler.send(batch, endpoint, now_ms, false)) {
            mailbox_.restore_outbound_events(
                std::vector<core::GameEvent>(events.begin() + begin, events.end()));
            return;
          }
          begin = end;
        }
      },
      [this]() -> std::optional<bool> {
        return mailbox_.outbound_event_count() != 0 ? std::optional{true} : std::nullopt;
      });
}

}  // namespace multiplayer::jak2::application
