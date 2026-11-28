#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "game/multiplayer/platform/core/limits.h"
#include "game/multiplayer/platform/core/player_id.h"
#include "game/multiplayer/platform/core/types.h"

namespace multiplayer::platform {

constexpr uint8_t kMaximumChatBytes = 192;
constexpr uint8_t kChatHistoryCapacity = 32;
bool valid_chat_text(std::string_view text);

constexpr uint16_t kUnknownPlayerPing = UINT16_MAX;

enum class RejectionReason : uint8_t {
  NONE,
  HOST_FULL,
  WRONG_ROOM_CODE,
  WRONG_GAME,
  VERSION_MISMATCH,
  MALFORMED_GATE,
  GATE_TIMEOUT,
  THROTTLED,
  KICKED,
};

enum class PlayerDepartureReason : uint8_t { LEFT, TIMED_OUT, KICKED };

inline constexpr uint8_t kSessionCloseKicked = 1;

struct ClientGate {
  std::string game_id;
  std::string compatibility_identity;
  std::string room_code;
};

struct ServerGate {
  bool accepted = false;
  RejectionReason rejection = RejectionReason::NONE;
  PlayerSlot player_slot = kInvalidPlayerSlot;
  PlayerSlot host_player_slot = 0;
  uint8_t player_capacity = 0;
  std::string required_identity;
};

struct PlayerProfile {
  PlayerSlot player_slot = kInvalidPlayerSlot;
  PlayerId player_id;
  std::string display_name;
  PlayerCharacter character = PlayerCharacter::UNKNOWN;
  bool ready = false;
  std::vector<uint8_t> game_extension;
  uint64_t steam_id = 0;
  bool lan = false;

  bool operator==(const PlayerProfile&) const = default;
};

enum class ControlKind : uint8_t {
  PROFILE = 1,
  ROSTER = 2,
  DEPARTURE = 3,
  SET_CHARACTER = 4,
  SET_READY = 5,
  START_COUNTDOWN = 6,
  CANCEL_COUNTDOWN = 7,
  START_GAME = 8,
  BOOTSTRAP_ACK = 9,
  SESSION_CLOSE = 10,
  PLAYER_PINGS = 11,
  CHAT = 12,
  RETURN_TO_LOBBY = 13,
};

bool control_allowed_from(ControlKind kind, SessionRole sender);

struct ControlMessage {
  ControlKind kind = ControlKind::PROFILE;
  PlayerProfile profile;
  std::vector<PlayerProfile> roster;
  std::vector<uint16_t> player_pings;
  PlayerSlot player_slot = kInvalidPlayerSlot;
  PlayerCharacter character = PlayerCharacter::UNKNOWN;
  bool ready = false;
  uint32_t value = 0;
  uint8_t reason = 0;
  std::string chat_text;
};

struct GameplayEnvelope {
  uint8_t message_id = 0;
  uint32_t sequence = 0;
  std::span<const uint8_t> payload;
};

struct BootstrapEnvelope {
  uint32_t generation = 0;
  std::span<const uint8_t> payload;
};

std::vector<uint8_t> encode_control_message(const ControlMessage& message,
                                            uint16_t maximum_extension_bytes);
bool decode_control_message(std::span<const uint8_t> bytes,
                            uint16_t maximum_extension_bytes,
                            uint8_t maximum_players,
                            ControlMessage& message);
std::vector<uint8_t> encode_gameplay_envelope(uint8_t message_id,
                                              uint32_t sequence,
                                              std::span<const uint8_t> payload);
bool decode_gameplay_envelope(std::span<const uint8_t> bytes, GameplayEnvelope& envelope);
std::vector<uint8_t> encode_bootstrap_envelope(uint32_t generation,
                                               std::span<const uint8_t> payload);
bool decode_bootstrap_envelope(std::span<const uint8_t> bytes, BootstrapEnvelope& envelope);
std::vector<uint8_t> encode_client_gate(const ClientGate& gate);
bool decode_client_gate(std::span<const uint8_t> bytes, ClientGate& gate);
std::vector<uint8_t> encode_server_gate(const ServerGate& gate);
bool decode_server_gate(std::span<const uint8_t> bytes, ServerGate& gate);

}  // namespace multiplayer::platform
