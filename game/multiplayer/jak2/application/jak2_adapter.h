#pragma once

#include <cstdint>
#include <mutex>
#include <optional>

#include "game/multiplayer/jak2/api/game_data_store.h"
#include "game/multiplayer/jak2/application/presentation_runtime.h"
#include "game/multiplayer/jak2/application/replication_mailbox.h"
#include "game/multiplayer/jak2/core/replication_state.h"
#include "game/multiplayer/platform/session/packet_registry.h"

namespace multiplayer::jak2::application {

class Jak2Adapter final : public platform::GameAdapter {
 public:
  explicit Jak2Adapter(fs::path profile_directory = {});
  ~Jak2Adapter() noexcept override = default;

  Jak2Adapter(const Jak2Adapter&) = delete;
  Jak2Adapter& operator=(const Jak2Adapter&) = delete;

  ReplicationMailbox& mailbox() { return mailbox_; }
  const platform::GameDescriptor& descriptor() const override { return descriptor_; }
  bool configure_compatibility_identity(std::string identity) override;
  void installed(platform::GameSessionEndpoint& endpoint) override;
  void session_started(const platform::SessionState& session) override;
  void session_reset() override;
  platform::PacketRegistry& packets() override { return packets_; }
  bool validate_profile_extension(std::span<const uint8_t> extension,
                                  std::vector<uint8_t>& canonical) override;
  std::vector<uint8_t> create_bootstrap(platform::PlayerSlot player_slot,
                                        uint32_t generation) override;
  bool game_data_save(GameDataSaveAction action, uint8_t save_slot, uint32_t modifiers);
  std::optional<uint32_t> saved_modifiers(uint8_t save_slot);
  void store_local_player_data(const platform::PlayerId& player_id);
  bool saved_player_dead(const platform::PlayerId& player_id);
  void add_player_stat(const platform::PlayerId& player_id,
                       std::string_view name,
                       uint32_t color,
                       size_t stat,
                       uint32_t amount);
  std::vector<SavedPlayer> saved_players();
  bool apply_bootstrap(uint32_t generation, std::span<const uint8_t> payload) override;
  void player_profile_changed(const platform::PlayerProfile& profile) override;
  void player_departed(
      platform::PlayerSlot player_slot,
      platform::PlayerDepartureReason reason = platform::PlayerDepartureReason::LEFT) override;
  void tick(uint64_t now_ms) override;
  void stop() override;

 private:
  std::vector<std::unique_ptr<platform::PacketHandler>> make_packet_handlers();
  void add_player_handlers(std::vector<std::unique_ptr<platform::PacketHandler>>&);
  void add_world_handlers(std::vector<std::unique_ptr<platform::PacketHandler>>&);
  void add_entity_handlers(std::vector<std::unique_ptr<platform::PacketHandler>>&);
  void add_traffic_handlers(std::vector<std::unique_ptr<platform::PacketHandler>>&);
  uint8_t traffic_offers(core::PlayerSlot source, const platform::SessionSnapshot& session) const;
  std::vector<core::PlayerSlot> traffic_subscribers(core::PlayerSlot source,
                                                    const platform::SessionSnapshot& session) const;
  const core::PlayerState* known_player(core::PlayerSlot player_slot,
                                        const platform::SessionSnapshot& session) const;
  void add_event_handler(std::vector<std::unique_ptr<platform::PacketHandler>>&);
  void publish_remote_frame(const platform::SessionState& session, uint64_t now_ms);

  platform::GameSessionEndpoint* endpoint_ = nullptr;
  GameDataStore game_data_store_;
  std::mutex player_data_mutex_;
  bool player_data_load_pending_ = false;
  std::array<bool, core::kMaxPlayers> restore_player_data_ = {};
  std::array<uint32_t, core::kMaxPlayers> player_data_generations_ = {};
  std::optional<std::pair<uint32_t, core::PlayerData>> last_player_data_;
  ReplicationMailbox mailbox_;
  core::ReplicationState state_;
  std::unique_ptr<LocalReplicationFrame> local_frame_;
  std::optional<core::TrafficAuthority> last_traffic_authority_;
  struct TrafficSpawnSender {
    core::TrafficSpawnBatch sent;
    std::vector<core::PlayerSlot> targets;
    uint64_t refreshed_ms = 0;
  } traffic_spawn_sender_;
  std::array<core::TrafficMotionSender, 2> traffic_motion_senders_;
  std::optional<core::PlayerRulesState> last_player_rules_;
  std::optional<core::PlayerRulesState> local_rules_;
  bool player_rules_pending_ = false;
  std::optional<uint64_t> last_remote_publish_ms_;
  uint32_t remote_generation_ = 0;
  std::array<uint32_t, core::kMaxPlayers> player_lifecycles_ = {};
  std::array<platform::PlayerDepartureReason, core::kMaxPlayers> player_departures_ = {};
  PresentationRuntime presentation_;
  platform::GameDescriptor descriptor_;
  platform::PacketRegistry packets_;
};

Jak2Adapter& jak2_adapter();

}  // namespace multiplayer::jak2::application
