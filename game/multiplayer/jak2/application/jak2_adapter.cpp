#include "game/multiplayer/jak2/application/jak2_adapter.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "common/global_profiler/GlobalProfiler.h"
#include "common/log/log.h"

#include "game/multiplayer/jak2/core/validation.h"
#include "game/multiplayer/jak2/player_skin.h"
#include "game/multiplayer/jak2/wire/packets/bootstrap_state_packet.h"
#include "game/multiplayer/platform/core/compatibility_identity.h"
#include "game/multiplayer/platform/runtime/multiplayer_runtime.h"

namespace multiplayer::jak2::application {
namespace {
constexpr uint32_t kRemoteFrameIntervalMs = 8;
}  // namespace

Jak2Adapter::Jak2Adapter(fs::path profile_directory)
    : game_data_store_(std::move(profile_directory)),
      descriptor_{.game_id = "jak2",
                  .maximum_payload_bytes = 32768,
                  .maximum_players = core::kMaxPlayers,
                  .maximum_profile_extension_bytes = sizeof(core::PlayerSkin),
                  .supported_characters = {PlayerCharacter::JAK, PlayerCharacter::DAXTER},
                  .allow_in_game_character_changes = true},
      packets_(make_packet_handlers(), descriptor_.maximum_payload_bytes) {}

bool Jak2Adapter::configure_compatibility_identity(const std::string identity) {
  if (!platform::valid_compatibility_identity(identity))
    return false;
  descriptor_.compatibility_identity = identity;
  return true;
}

void Jak2Adapter::installed(platform::GameSessionEndpoint& endpoint) {
  endpoint_ = &endpoint;
}

void Jak2Adapter::session_started(const platform::SessionState&) {
  {
    std::lock_guard lock(player_data_mutex_);
    restore_player_data_.fill(true);
    player_data_generations_ = {};
  }
  last_player_data_.reset();
  state_.reset();
  local_frame_.reset();
  last_traffic_authority_.reset();
  traffic_spawn_sender_ = {};
  traffic_motion_senders_ = {};
  last_player_rules_.reset();
  local_rules_.reset();
  player_rules_pending_ = false;
  last_remote_publish_ms_.reset();
  remote_generation_ = 0;
  presentation_.reset();
}

void Jak2Adapter::session_reset() {
  last_player_data_.reset();
  state_.reset();
  mailbox_.reset();
  local_frame_.reset();
  last_traffic_authority_.reset();
  traffic_spawn_sender_ = {};
  traffic_motion_senders_ = {};
  last_player_rules_.reset();
  local_rules_.reset();
  player_rules_pending_ = false;
  last_remote_publish_ms_.reset();
  remote_generation_ = 0;
  presentation_.reset();
}

bool Jak2Adapter::validate_profile_extension(const std::span<const uint8_t> extension,
                                             std::vector<uint8_t>& canonical) {
  if (extension.size() != sizeof(core::PlayerSkin))
    return false;
  core::PlayerSkin skin;
  std::memcpy(&skin, extension.data(), sizeof(skin));
  if (!is_player_skin_valid(skin))
    return false;
  canonical.assign(extension.begin(), extension.end());
  return true;
}

std::vector<uint8_t> Jak2Adapter::create_bootstrap(platform::PlayerSlot player_slot,
                                                   uint32_t generation) {
  std::lock_guard lock(player_data_mutex_);
  if (player_data_load_pending_ || generation == 0 || player_slot >= core::kMaxPlayers ||
      !local_frame_ || local_frame_->bootstrap.host_continue[0] == 0)
    return {};
  auto bootstrap = local_frame_->bootstrap;
  bootstrap.world = local_frame_->world;
  bootstrap.player_data = {};
  player_data_generations_[player_slot] = generation;
  if (restore_player_data_[player_slot])
    bootstrap.player_data =
        game_data_store_.get(state_.players().identities()[player_slot].player_id);
  return platform::wire::encode_packet(wire::to_packet(bootstrap)).value_or(std::vector<uint8_t>{});
}

bool Jak2Adapter::apply_bootstrap(const uint32_t generation,
                                  const std::span<const uint8_t> payload) {
  const auto packet = platform::wire::decode_packet<wire::BootstrapStatePacket>(payload);
  if (!packet)
    return false;
  core::BootstrapState bootstrap;
  wire::from_packet(*packet, bootstrap);
  return state_.apply_bootstrap(bootstrap, generation);
}

void Jak2Adapter::player_profile_changed(const platform::PlayerProfile& profile) {
  if (profile.player_slot < core::kMaxPlayers &&
      state_.players().identities()[profile.player_slot].player_id != profile.player_id) {
    std::lock_guard lock(player_data_mutex_);
    restore_player_data_[profile.player_slot] = true;
    player_data_generations_[profile.player_slot] = 0;
    if (endpoint_) {
      const auto& session = endpoint_->snapshot().state;
      player_rules_pending_ |= session.role == platform::SessionRole::HOST &&
                               profile.player_slot != session.local_player_slot;
    }
  }
  core::PlayerIdentity identity = {};
  identity.player_slot = profile.player_slot;
  identity.player_id = profile.player_id;
  identity.character = profile.character;
  identity.lobby_ready = profile.ready;
  const auto name_size = std::min(profile.display_name.size(), identity.name.size() - 1);
  std::memcpy(identity.name.data(), profile.display_name.data(), name_size);
  if (profile.game_extension.size() == sizeof(identity.skin))
    std::memcpy(&identity.skin, profile.game_extension.data(), sizeof(identity.skin));
  if (!state_.update_player_identity(identity)) {
    lg::error("[MP-Jak2] Rejected canonical platform profile for player {}.", profile.player_slot);
  }
}

void Jak2Adapter::player_departed(const platform::PlayerSlot player_slot,
                                  const platform::PlayerDepartureReason reason) {
  if (player_slot < core::kMaxPlayers) {
    {
      std::lock_guard lock(player_data_mutex_);
      restore_player_data_[player_slot] = true;
      player_data_generations_[player_slot] = 0;
    }
    ++player_lifecycles_[player_slot];
    player_departures_[player_slot] = reason;
    presentation_.reset_player(player_slot);
    mailbox_.discard_player_events(player_slot);
  }
  state_.depart_player(player_slot);
}

void Jak2Adapter::tick(const uint64_t now_ms) {
  if (!endpoint_)
    return;
  const auto session = endpoint_->snapshot().state;
  bool loaded = false;
  {
    std::lock_guard lock(player_data_mutex_);
    if (player_data_load_pending_)
      local_frame_.reset();
    if (auto frame = mailbox_.take_local_frame()) {
      const bool session_frame = frame->local_player_slot == session.local_player_slot &&
                                 frame->host_player_slot == session.host_player_slot;
      if (session_frame)
        local_rules_ = core::player_rules(frame->world);
      if (session_frame &&
          (!player_data_load_pending_ || frame->bootstrap.host_continue[0] != 0)) {
        local_frame_ = std::move(frame);
        loaded = std::exchange(player_data_load_pending_, false);
      } else {
        local_frame_.reset();
      }
    }
  }
  state_.expire(now_ms);
  packets_.publish(*endpoint_, now_ms);
  if (loaded && session.role == platform::SessionRole::HOST)
    endpoint_->request_bootstrap();

  if (local_frame_ && session.role != platform::SessionRole::NONE)
    state_.traffic().update_local(local_frame_->selected_traffic_authority,
                                  local_frame_->pedestrians, local_frame_->vehicles);
  if (const auto available = mailbox_.inbound_event_capacity(); available != 0)
    mailbox_.push_inbound_events(state_.events().take(available));
  if (!last_remote_publish_ms_ || now_ms - *last_remote_publish_ms_ >= kRemoteFrameIntervalMs) {
    publish_remote_frame(session, now_ms);
    last_remote_publish_ms_ = now_ms;
  }
}

void Jak2Adapter::stop() {
  session_reset();
  endpoint_ = nullptr;
}

bool Jak2Adapter::game_data_save(GameDataSaveAction action,
                                   uint8_t save_slot,
                                   uint32_t modifiers) {
  std::lock_guard lock(player_data_mutex_);
  switch (action) {
    case GameDataSaveAction::CAPTURE:
      return game_data_store_.stage_save(save_slot, modifiers);
    case GameDataSaveAction::COMMIT:
      return game_data_store_.commit_save(save_slot);
    case GameDataSaveAction::LOAD:
      game_data_store_.load(save_slot);
      mailbox_.take_local_frame();
      restore_player_data_.fill(true);
      player_data_generations_ = {};
      player_data_load_pending_ = true;
      return true;
  }
  return false;
}

std::optional<uint32_t> Jak2Adapter::saved_modifiers(uint8_t save_slot) {
  std::lock_guard lock(player_data_mutex_);
  return game_data_store_.saved_modifiers(save_slot);
}

void Jak2Adapter::store_local_player_data(const platform::PlayerId& player_id) {
  std::lock_guard lock(player_data_mutex_);
  if (local_frame_ && local_frame_->player_data)
    game_data_store_.update(player_id, *local_frame_->player_data);
}

bool Jak2Adapter::saved_player_dead(const platform::PlayerId& player_id) {
  std::lock_guard lock(player_data_mutex_);
  const auto data = game_data_store_.get(player_id);
  return data && data->health <= 0.0f;
}

void Jak2Adapter::add_player_stat(const platform::PlayerId& player_id,
                                  const std::string_view name,
                                  const uint32_t color,
                                  const size_t stat,
                                  const uint32_t amount) {
  std::lock_guard lock(player_data_mutex_);
  game_data_store_.add_stat(player_id, name, color, stat, amount);
}

std::vector<SavedPlayer> Jak2Adapter::saved_players() {
  std::lock_guard lock(player_data_mutex_);
  return game_data_store_.saved_players();
}

void Jak2Adapter::publish_remote_frame(const platform::SessionState& session,
                                       const uint64_t now_ms) {
  auto profile = scoped_prof("multiplayer::jak2::publish_remote_frame");
  auto frame = std::make_unique<RemoteReplicationFrame>();
  frame->player_lifecycles = player_lifecycles_;
  frame->player_departures = player_departures_;
  frame->identities = state_.players().identities();
  frame->players = state_.players().players();
  frame->player_vehicles = state_.players().player_vehicles();
  frame->turrets = state_.players().turrets();
  frame->world = state_.world().world();
  frame->player_rules_valid = state_.world().player_rules_received();
  frame->gungame = state_.world().gungame();
  frame->bootstrap = state_.world().bootstrap();
  const auto& enemy_snapshot = state_.entities().enemies();
  frame->enemies.source_player_slot = enemy_snapshot.source_player_slot;
  frame->enemies.sample_time_ms = enemy_snapshot.sample_time_ms;
  frame->enemies.sequence = enemy_snapshot.sequence;
  for (const auto& enemy : enemy_snapshot.enemies) {
    if (enemy.owner_player_slot != session.local_player_slot)
      frame->enemies.enemies.push_back(enemy);
  }
  frame->traffic = state_.traffic().view();
  frame->boss = state_.entities().boss();
  frame->airlocks = state_.entities().airlocks();
  frame->traffic_authority = state_.traffic().authority();
  frame->selected_traffic_authority = state_.traffic().selected_authority();
  presentation_.prepare(*frame, state_, now_ms);
  frame->generation = ++remote_generation_;
  mailbox_.publish_remote_frame(std::move(frame));
}

Jak2Adapter& jak2_adapter() {
  auto* adapter = dynamic_cast<Jak2Adapter*>(platform::multiplayer_runtime().adapter("jak2"));
  if (!adapter)
    throw std::logic_error("Jak 2 multiplayer adapter is not installed");
  return *adapter;
}

}  // namespace multiplayer::jak2::application
