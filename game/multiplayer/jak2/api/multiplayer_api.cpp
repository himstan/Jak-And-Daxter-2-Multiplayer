#include "game/multiplayer/jak2/api/multiplayer_api.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "common/log/log.h"
#include "common/util/fnv.h"
#include "common/versions/versions.h"

#include "game/external/steam/steam_client.h"
#include "game/kernel/common/kmachine.h"
#include "game/kernel/jak2/kscheme.h"
#include "game/multiplayer/jak2/api/preferences.h"
#include "game/multiplayer/jak2/application/jak2_adapter.h"
#include "game/multiplayer/jak2/bridge/goal_bridge.h"
#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"
#include "game/multiplayer/platform/core/compatibility_identity.h"
#include "game/multiplayer/platform/core/sequence.h"
#include "game/multiplayer/platform/discovery/invite.h"
#include "game/multiplayer/platform/runtime/multiplayer_runtime.h"
#include "game/multiplayer/platform/session/connection_draft.h"
#include "game/runtime.h"

#include "third-party/SDL/include/SDL3/SDL.h"

namespace {

enum class ConnectionType { NONE, FRIEND, STEAM, LAN, INTERNET };

auto& runtime() {
  return multiplayer::platform::multiplayer_runtime();
}

auto& connection_draft() {
  static multiplayer::platform::ConnectionDraft draft;
  return draft;
}

multiplayer::platform::PlayerProfile local_profile() {
  const auto& preferences = multiplayer_preferences();
  multiplayer::platform::StoredPlayerProfile identity = {.display_name = preferences.player_name};
  runtime().load_profile(identity);
  multiplayer::platform::PlayerProfile profile;
  profile.player_id = identity.player_id;
  profile.display_name = std::move(identity.display_name);
  profile.character = identity.preferred_character;
  const auto* begin = reinterpret_cast<const uint8_t*>(&preferences.player_skin);
  profile.game_extension.assign(begin, begin + sizeof(preferences.player_skin));
  for (const auto session = runtime().snapshot().session; const auto& player : session.players) {
    if (player.player_slot == session.state.local_player_slot) {
      profile.player_slot = player.player_slot;
      profile.character = player.character;
      profile.ready = player.ready;
      break;
    }
  }
  return profile;
}

multiplayer::platform::ControllerHostConfig host_config(const uint32_t player_limit) {
  multiplayer::platform::ControllerHostConfig config;
  config.port = get_resolved_host_port();
  config.player_limit = static_cast<uint8_t>(player_limit);
  config.room_code = get_resolved_host_room_code();
  config.local_profile = local_profile();
  return config;
}

uint64_t steady_time_ms() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

bool enqueue_invite(const std::string& invite, multiplayer::platform::PlayerProfile profile) {
  multiplayer::platform::ControllerClientConfig request;
  if (!multiplayer::platform::build_connection_request(invite, std::move(profile), request))
    return false;
  return runtime().enqueue<multiplayer::platform::ConnectSessionCommand>(std::move(request));
}

void enqueue_host(const uint32_t player_limit, const bool internet) {
  runtime().enqueue<multiplayer::platform::HostSessionCommand>(
      multiplayer::platform::HostSessionRequest{
          .config = host_config(player_limit),
          .discovery_port = multiplayer::platform::kMultiplayerDiscoveryPort,
          .internet = internet,
          .automatic_port_mapping = internet && multiplayer_preferences().automatic_port_mapping,
          .privacy = lobby_privacy(multiplayer_preferences().host_visibility)});
}

int command_line_index(const std::string_view name) {
  for (int i = 1; i < g_argc; i++) {
    if (g_argv[i] && name == g_argv[i])
      return i;
  }
  return -1;
}

bool mock_lobbies_enabled() {
  static const bool enabled = command_line_index("-mp-mock-lobbies") >= 0;
  return enabled;
}

std::vector<multiplayer::platform::GameListing> mock_games() {
  struct MockGame {
    const char* host;
    uint8_t players;
    uint8_t limit;
    const char* details;
    bool friend_host;
    bool lan;
    bool compatible;
  };
  const MockGame mocks[] = {{"Torn", 4, 4, "88% - Palace", true, false, true},
                            {"Ashelin", 1, 4, "", false, true, true},
                            {"Keira", 2, 2, "63% - Mountain Temple", false, false, true},
                            {"Sig", 5, 8, "71% - Weapons Factory", false, false, false},
                            {"Krimzon Guard 1", 1, 3, "35% - Strip Mine", false, false, true},
                            {"Samos", 6, 8, "52% - Haven Forest", false, false, true},
                            {"Onin", 2, 4, "58% - Dig Site", false, false, true},
                            {"WWWWWWWWWWWWWWW", 1, 2, "79% - Drill Platform", false, false, true},
                            {"Krew", 3, 8, "6% - Fortress", false, false, false}};
  std::vector<multiplayer::platform::DiscoveryResult> lan;
  std::vector<multiplayer::platform::SteamLobbyListing> steam;
  uint64_t lobby_id = 1;
  for (const auto& mock : mocks) {
    const std::string identity = mock.compatible ? "mock" : "mock-old";
    if (mock.lan) {
      lan.push_back({.invite = "jadmp://127.0.0.1:26210/ABC123",
                     .advertisement = {.current_players = mock.players,
                                       .player_limit = mock.limit,
                                       .compatibility_identity = identity,
                                       .room_code = mock.host,
                                       .host_name = mock.host,
                                       .details = mock.details}});
    } else {
      steam.push_back({.lobby_id = lobby_id++,
                       .metadata = {.compatibility_identity = identity,
                                    .room_code = mock.host,
                                    .host_name = mock.host,
                                    .details = mock.details,
                                    .players = mock.players,
                                    .player_limit = mock.limit},
                       .friend_host = mock.friend_host});
    }
  }
  return multiplayer::platform::merge_game_listings(lan, steam, "mock");
}

std::vector<multiplayer::platform::GameListing> browser_games() {
  if (mock_lobbies_enabled()) {
    static const auto mock = mock_games();
    return mock;
  }
  return runtime().snapshot().browser.games;
}

std::string game_field(const multiplayer::platform::GameListing& game, const uint32_t column) {
  switch (column) {
    case 0:
      return game.host_name;
    case 1:
      return std::to_string(game.players) + "/" + std::to_string(game.player_limit);
    default:
      return game.details.empty() ? "In Lobby" : game.details;
  }
}

bool enqueue_lobby_join(const uint64_t lobby_id) {
  return lobby_id != 0 && runtime().enqueue<multiplayer::platform::JoinLobbyCommand>(
                              multiplayer::platform::JoinLobbyRequest{.lobby_id = lobby_id,
                                                                      .profile = local_profile()});
}

const multiplayer::platform::CommandResult& command_result(
    const multiplayer::platform::RuntimeSnapshot& snapshot,
    const int domain) {
  if (domain == 0)
    return snapshot.connection_result;
  if (domain == 1)
    return snapshot.session_result;
  return snapshot.control_result;
}

}  // namespace

static int pc_multi_send_chat(const u32 text_address) {
  std::string text;
  return multiplayer::jak2::bridge::read_string(text_address, text) &&
         multiplayer::platform::valid_chat_text(text) &&
         runtime().enqueue<multiplayer::platform::SendChatCommand>(std::move(text));
}

static u64 pc_multi_copy_chat(const u32 after_serial,
                              const u32 name_address,
                              const u32 text_address) {
  const auto snapshot = runtime().snapshot();
  for (const auto& message : snapshot.session.chat) {
    if (!multiplayer::platform::sequence_is_newer(message.serial, after_serial))
      continue;
    if (!multiplayer::jak2::bridge::write_string(name_address, message.display_name) ||
        !multiplayer::jak2::bridge::write_string(text_address, message.text))
      return 0;
    return (static_cast<u64>(message.serial) << 8) | message.player_slot;
  }
  return 0;
}

static int pc_multi_get_local_player_slot() {
  return runtime().snapshot().session.state.local_player_slot;
}

static int pc_multi_get_host_player_slot() {
  return runtime().snapshot().session.state.host_player_slot;
}

static int64_t pc_multi_get_player_ping(const u32 player_slot) {
  if (player_slot >= kMPMaxPlayers)
    return -1;
  const auto snapshot = runtime().snapshot();
  return snapshot.session
      .player_ping_ms(static_cast<multiplayer::platform::PlayerSlot>(player_slot))
      .value_or(-1);
}

static int pc_multi_get_player_connection_type(const u32 player_slot) {
  const auto snapshot = runtime().snapshot();
  const auto& players = snapshot.session.players;
  const auto profile =
      std::ranges::find(players, player_slot, &multiplayer::platform::PlayerProfile::player_slot);
  if (profile == players.end())
    return static_cast<int>(ConnectionType::NONE);
  if (profile->steam_id != 0)
    return static_cast<int>(steam::is_friend(profile->steam_id) ? ConnectionType::FRIEND
                                                                : ConnectionType::STEAM);
  if (profile->player_slot == snapshot.session.state.host_player_slot)
    return static_cast<int>(ConnectionType::NONE);
  return static_cast<int>(profile->lan ? ConnectionType::LAN : ConnectionType::INTERNET);
}

static int pc_multi_open_player_steam_profile(const u32 player_slot) {
  const auto snapshot = runtime().snapshot();
  const auto& players = snapshot.session.players;
  const auto profile =
      std::ranges::find(players, player_slot, &multiplayer::platform::PlayerProfile::player_slot);
  return profile != players.end() && steam::show_profile(profile->steam_id) ? 1 : 0;
}

static u32 pc_multi_get_local_player_character() {
  for (const auto snapshot = runtime().snapshot(); const auto& profile : snapshot.session.players) {
    if (profile.player_slot == snapshot.session.state.local_player_slot)
      return static_cast<u32>(profile.character);
  }
  return static_cast<u32>(PlayerCharacter::UNKNOWN);
}

static int pc_multi_set_local_version(const u32 version_ptr) {
  std::string configured_version;
  if (!multiplayer::jak2::bridge::read_string(version_ptr, configured_version)) {
    return 0;
  }
  size_t length = 0;
  while (length <= multiplayer::platform::kCompatibilityIdentityMaxLength &&
         length < configured_version.size()) {
    ++length;
  }
  std::string resolved_version;
  if (length > multiplayer::platform::kCompatibilityIdentityMaxLength ||
      !multiplayer::platform::resolve_compatibility_identity(
          std::string_view(configured_version.data(), length), build_commit(), resolved_version)) {
    return 0;
  }
  return runtime().enqueue<multiplayer::platform::SetCompatibilityIdentityCommand>(
             std::move(resolved_version))
             ? 1
             : 0;
}

static u64 pc_multi_get_local_version() {
  const auto identity = runtime().snapshot().compatibility_identity;
  return jak2::make_string_from_c(identity.c_str());
}

static u64 pc_multi_get_required_version() {
  const auto view = runtime().snapshot();
  if (view.session.rejection != multiplayer::platform::RejectionReason::VERSION_MISMATCH) {
    return jak2::make_string_from_c("");
  }
  return jak2::make_string_from_c(view.session.required_identity.c_str());
}

static int pc_multi_exchange_state(const u32 state_ptr) {
  try {
    auto& service = multiplayer::jak2::application::jak2_adapter();
    return multiplayer::jak2::bridge::exchange_state(state_ptr, service.mailbox()) ? 1 : 0;
  } catch (...) {
    lg::error("[Multiplayer] Exception in pc_multi_exchange_state");
    return 0;
  }
}

void pc_multi_disconnect() {
  runtime().enqueue<multiplayer::platform::DisconnectSessionCommand>();
}

std::string discord_party_id() {
  const auto snapshot = runtime().snapshot();
  const auto& players = snapshot.session.players;
  const auto host = std::ranges::find(players, snapshot.session.state.host_player_slot,
                                      &multiplayer::platform::PlayerProfile::player_slot);
  if (host == players.end())
    return {};
  const auto& id = host->player_id.bytes;
  return fmt::format("{:016x}", fnv64(id.data(), id.size()));
}

static void pc_multi_setup_host(const u32 player_limit) {
  enqueue_host(player_limit, false);
}

static void pc_multi_setup_internet_host(const u32 player_limit) {
  enqueue_host(player_limit, true);
}

static void pc_multi_setup_client(const u32 ip_ptr, const u32 port) {
  std::string invite;
  if (!multiplayer::jak2::bridge::read_string(ip_ptr, invite) || invite.empty()) {
    lg::warn("[Multiplayer] Ignoring setup-client with empty invite string.");
    return;
  }
  if (port != 0 && port <= (std::numeric_limits<uint16_t>::max)()) {
    runtime().enqueue<multiplayer::platform::StartDiscoveryCommand>(
        multiplayer::platform::DiscoveryRequest{
            .discovery_port = multiplayer::platform::kMultiplayerDiscoveryPort,
            .expected_game_port = static_cast<uint16_t>(port),
            .directed_address = std::move(invite),
            .profile = local_profile()});
  } else {
    enqueue_invite(std::move(invite), local_profile());
  }
}

static int pc_multi_get_session_status() {
  return static_cast<int>(runtime().snapshot().session.state.status);
}

static int pc_multi_get_session_rejection() {
  return static_cast<int>(runtime().snapshot().session.rejection);
}

static int pc_multi_get_discovery_kind() {
  return static_cast<int>(runtime().snapshot().discovery.kind);
}

static int pc_multi_get_discovery_status() {
  return static_cast<int>(runtime().snapshot().discovery.status);
}

static int pc_multi_discovery_result_available() {
  return runtime().snapshot().discovery.result_available ? 1 : 0;
}

static int pc_multi_get_command_outcome(const int domain) {
  const auto view = runtime().snapshot();
  return static_cast<int>(command_result(view, domain).outcome);
}

static int pc_multi_get_command_error(const int domain) {
  const auto view = runtime().snapshot();
  return static_cast<int>(command_result(view, domain).error);
}

static void pc_multi_session_enter_game() {
  runtime().enqueue<multiplayer::platform::EnterGameCommand>();
}

static void pc_multi_session_start_game() {
  runtime().enqueue<multiplayer::platform::StartGameCommand>();
}

static void pc_multi_session_enter_lobby() {
  runtime().enqueue<multiplayer::platform::EnterLobbyCommand>();
}

static int pc_multi_game_data_save(u32 action, u32 save_slot, u32 modifiers) {
  using namespace multiplayer::jak2;
  if (runtime().snapshot().session.state.role == multiplayer::platform::SessionRole::CLIENT)
    return 1;
  if (action > static_cast<u32>(GameDataSaveAction::LOAD) ||
      (save_slot >= 4 &&
       !(action == static_cast<u32>(GameDataSaveAction::LOAD) && save_slot == 0xff)))
    return 0;
  if (action == static_cast<u32>(GameDataSaveAction::CAPTURE))
    application::jak2_adapter().store_local_player_data(local_profile().player_id);
  return application::jak2_adapter().game_data_save(static_cast<GameDataSaveAction>(action),
                                                    static_cast<uint8_t>(save_slot), modifiers);
}

static u64 pc_multi_saved_modifiers(u32 save_slot) {
  const auto modifiers =
      save_slot < 4 ? multiplayer::jak2::application::jak2_adapter().saved_modifiers(
                          static_cast<uint8_t>(save_slot))
                    : std::nullopt;
  return modifiers.value_or(0);
}

static u64 pc_multi_saved_local_dead() {
  return multiplayer::jak2::application::jak2_adapter().saved_player_dead(local_profile().player_id) ? 1 : 0;
}

static void pc_multi_add_player_stat(const u32 player_slot, const u32 stat, const u32 amount) {
  const auto session = runtime().snapshot().session;
  if (session.state.role != multiplayer::platform::SessionRole::HOST)
    return;
  for (const auto& player : session.players) {
    if (player.player_slot != player_slot)
      continue;
    MPPlayerSkin skin = {};
    if (player.game_extension.size() == sizeof(skin))
      std::memcpy(&skin, player.game_extension.data(), sizeof(skin));
    multiplayer::jak2::application::jak2_adapter().add_player_stat(
        player.player_id, player.display_name, skin.colors[0], stat, amount);
    return;
  }
}

static int pc_multi_saved_player(const u32 index, const u32 destination) {
  const auto players = multiplayer::jak2::application::jak2_adapter().saved_players();
  return index < players.size() &&
                 multiplayer::jak2::bridge::write_saved_player(destination, players[index])
             ? 1
             : 0;
}

static void pc_multi_request_bootstrap() {
  runtime().enqueue<multiplayer::platform::RequestBootstrapCommand>();
}

static void pc_multi_stop_search() {
  runtime().enqueue<multiplayer::platform::StopDiscoveryCommand>();
}

static u64 pc_multi_get_command_line_arg(const u32 str_ptr) {
  std::string arg_name;
  if (!multiplayer::jak2::bridge::read_string(str_ptr, arg_name)) {
    return s7.offset;
  }
  const int index = command_line_index(arg_name);
  if (index < 0)
    return s7.offset;
  return jak2::make_string_from_c(index + 1 < g_argc ? g_argv[index + 1] : "");
}

static int pc_multi_reconnect() {
  return runtime().enqueue<multiplayer::platform::ReconnectCommand>() ? 1 : 0;
}

static void pc_multi_clear_direct_connect() {
  connection_draft().clear();
}

static void pc_multi_reset_direct_connect() {
  connection_draft().reset(multiplayer_preferences().network_port);
}

static u64 pc_multi_get_direct_field(const int field) {
  const std::string display = connection_draft().field(field);
  return jak2::make_string_from_c(display.c_str());
}

static int pc_multi_set_direct_field(const int field, const u32 value_ptr) {
  std::string value;
  return multiplayer::jak2::bridge::read_string(value_ptr, value) &&
                 connection_draft().set_field(field, value)
             ? 1
             : 0;
}

static int pc_multi_direct_connect_ready() {
  return connection_draft().ready() ? 1 : 0;
}

static int pc_multi_connect_direct() {
  multiplayer::platform::DraftConnectionRequest request;
  if (!connection_draft().build_direct(local_profile(),
                                       multiplayer::platform::kMultiplayerDiscoveryPort, request))
    return 0;
  const bool accepted = request.connection
                            ? runtime().enqueue<multiplayer::platform::ConnectSessionCommand>(
                                  std::move(*request.connection))
                            : runtime().enqueue<multiplayer::platform::StartDiscoveryCommand>(
                                  std::move(*request.discovery));
  if (accepted && request.connection)
    connection_draft().clear();
  return accepted ? 1 : 0;
}

static int pc_multi_steam_available() {
  return runtime().snapshot().steam.available ? 1 : 0;
}

static void pc_multi_search_lobbies() {
  runtime().enqueue<multiplayer::platform::SearchLobbiesCommand>();
}

static int pc_multi_get_lobby_search_status() {
  return static_cast<int>(mock_lobbies_enabled() ? multiplayer::platform::DiscoveryStatus::FOUND
                                                 : runtime().snapshot().browser.status);
}

static int pc_multi_get_lobby_count() {
  return static_cast<int>(browser_games().size());
}

static int pc_multi_get_lobby_field(const u32 index, const u32 column, const u32 destination) {
  const auto games = browser_games();
  return index < games.size() && multiplayer::jak2::bridge::write_string(
                                     destination, game_field(games[index], column))
             ? 1
             : 0;
}

static int pc_multi_get_lobby_summary(const u32 index, const u32 destination) {
  const auto games = browser_games();
  if (index >= games.size())
    return 0;
  const auto summary = multiplayer::jak2::wire::decode_lobby_summary(games[index].summary);
  return summary && multiplayer::jak2::bridge::write_lobby_summary(destination, *summary) ? 1 : 0;
}

static int pc_multi_get_lobby_connection_type(const u32 index) {
  const auto games = browser_games();
  if (index >= games.size())
    return static_cast<int>(ConnectionType::NONE);
  if (games[index].friend_host)
    return static_cast<int>(ConnectionType::FRIEND);
  return static_cast<int>(games[index].invite.empty() ? ConnectionType::INTERNET
                                                      : ConnectionType::LAN);
}

static int pc_multi_lobby_compatible(const u32 index) {
  const auto games = browser_games();
  return index < games.size() && games[index].compatible ? 1 : 0;
}

static int pc_multi_join_lobby(const u32 index) {
  const auto games = browser_games();
  if (index >= games.size())
    return 0;
  const auto& game = games[index];
  const bool joined = game.invite.empty() ? enqueue_lobby_join(game.lobby_id)
                                          : enqueue_invite(game.invite, local_profile());
  return joined ? 1 : 0;
}

static int pc_multi_steam_invite_pending() {
  return runtime().snapshot().steam.invite_lobby != 0 ? 1 : 0;
}

static int pc_multi_join_steam_invite() {
  return enqueue_lobby_join(runtime().snapshot().steam.invite_lobby) ? 1 : 0;
}

static void pc_multi_set_lobby_details(const u32 summary_ptr) {
  const auto summary = multiplayer::jak2::bridge::read_lobby_summary(summary_ptr);
  if (!summary)
    return;
  runtime().enqueue<multiplayer::platform::SetLobbyDetailsCommand>(multiplayer::platform::LobbyDetails{
      summary->summary, multiplayer::jak2::wire::encode_lobby_summary(*summary)});
}

static int pc_multi_invite_friends() {
  return runtime().enqueue<multiplayer::platform::InviteFriendsCommand>() ? 1 : 0;
}

static int pc_multi_get_preferences(const u32 preferences_ptr) {
  return multiplayer::jak2::bridge::write_preferences(preferences_ptr,
                                                      get_multiplayer_preferences())
             ? 1
             : 0;
}

static u32 pc_multi_get_tutorials_seen() {
  return multiplayer_preferences().tutorials_seen;
}

static int pc_multi_mark_tutorial_seen(const u32 tutorial) {
  return mark_multiplayer_tutorial_seen(tutorial) ? 1 : 0;
}

static int pc_multi_set_preferences(const u32 preferences_ptr) {
  MultiplayerPreferences preferences;
  const auto previous = get_multiplayer_preferences();
  const auto session = runtime().snapshot().session;
  if (!multiplayer::jak2::bridge::read_preferences(preferences_ptr, preferences) ||
      !can_edit_multiplayer_preferences(previous, preferences, session.state))
    return 0;
  auto profile = local_profile();
  const bool character_changed = preferences.preferred_character != previous.preferred_character;
  if (character_changed && preferences.preferred_character != profile.character &&
      session.state.role != multiplayer::platform::SessionRole::NONE &&
      session.state.status != multiplayer::platform::SessionStatus::IN_GAME &&
      (session.state.status != multiplayer::platform::SessionStatus::LOBBY || profile.ready ||
       session.countdown_active))
    return 0;
  const bool profile_changed = character_changed ||
                               preferences.player_name != previous.player_name ||
                               preferences.player_skin.colors != previous.player_skin.colors ||
                               preferences.player_skin.strengths != previous.player_skin.strengths;
  const bool privacy_changed = preferences.host_visibility != previous.host_visibility;
  if (!set_multiplayer_preferences(std::move(preferences)))
    return 0;
  if (privacy_changed && session.state.role == multiplayer::platform::SessionRole::HOST)
    runtime().enqueue<multiplayer::platform::SetLobbyPrivacyCommand>(
        lobby_privacy(multiplayer_preferences().host_visibility));
  if (profile_changed && session.state.role != multiplayer::platform::SessionRole::NONE) {
    auto updated = local_profile();
    if (character_changed)
      updated.character = multiplayer_preferences().preferred_character;
    if (!runtime().enqueue<multiplayer::platform::SetProfileCommand>(std::move(updated))) {
      set_multiplayer_preferences(previous);
      return 0;
    }
  }
  return multiplayer::jak2::bridge::write_preferences(preferences_ptr,
                                                      get_multiplayer_preferences())
             ? 1
             : 0;
}

static int pc_multi_is_lobby_host() {
  return runtime().snapshot().session.state.role == multiplayer::platform::SessionRole::HOST ? 1
                                                                                             : 0;
}

static u32 pc_multi_get_session_player_limit() {
  return runtime().snapshot().session.state.player_limit;
}

static int pc_multi_lobby_start_game() {
  return runtime().enqueue<multiplayer::platform::StartGameCommand>() ? 1 : 0;
}

static int pc_multi_lobby_set_character(u32 character) {
  if (const auto char_enum = static_cast<PlayerCharacter>(character);
      !is_player_character_valid(char_enum)) {
    return 0;
  }
  return runtime().enqueue<multiplayer::platform::SetCharacterCommand>(
             static_cast<PlayerCharacter>(character))
             ? 1
             : 0;
}

static int pc_multi_lobby_set_ready(const u32 ready) {
  return runtime().enqueue<multiplayer::platform::SetReadyCommand>(ready != 0) ? 1 : 0;
}

static int pc_multi_lobby_kick(const u32 player_slot) {
  return player_slot <= (std::numeric_limits<multiplayer::platform::PlayerSlot>::max)() &&
                 runtime().enqueue<multiplayer::platform::KickPlayerCommand>(
                     static_cast<multiplayer::platform::PlayerSlot>(player_slot))
             ? 1
             : 0;
}

static int pc_multi_lobby_start_countdown(const u32 seconds) {
  return runtime().enqueue<multiplayer::platform::StartCountdownCommand>(seconds == 0 ? 3 : seconds)
             ? 1
             : 0;
}

static int pc_multi_lobby_cancel_countdown() {
  return runtime().enqueue<multiplayer::platform::CancelCountdownCommand>() ? 1 : 0;
}

static int64_t pc_multi_lobby_get_countdown_remaining_ms() {
  const auto view = runtime().snapshot().session;
  if (!view.countdown_active) {
    return -1;
  }
  const uint64_t now = steady_time_ms();
  if (now >= view.countdown_target_ms) {
    return 0;
  }
  return static_cast<int64_t>(view.countdown_target_ms - now);
}

static int pc_multi_lobby_is_countdown() {
  return runtime().snapshot().session.countdown_active ? 1 : 0;
}

static int pc_multi_lobby_set_skin(const u32 skin_ptr) {
  MPPlayerSkin skin = {};
  if (!multiplayer::jak2::bridge::read_skin(skin_ptr, skin)) {
    return 0;
  }
  if (!set_player_skin(skin)) {
    return 0;
  }
  auto profile = local_profile();
  return runtime().enqueue<multiplayer::platform::SetProfileCommand>(std::move(profile)) ? 1 : 0;
}

static int pc_multi_get_skin_preset(const u32 index, const u32 skin_ptr) {
  if (index >= kSkinPresetCount)
    return 0;
  const auto& preset = multiplayer_preferences().skin_presets[index];
  return preset && multiplayer::jak2::bridge::write_skin(skin_ptr, *preset) ? 1 : 0;
}

static int pc_multi_set_skin_preset(const u32 index, const u32 skin_ptr) {
  MPPlayerSkin skin = {};
  return multiplayer::jak2::bridge::read_skin(skin_ptr, skin) && set_skin_preset(index, skin) ? 1
                                                                                             : 0;
}

static int pc_multi_get_host_lifecycle() {
  return static_cast<int>(runtime().snapshot().host.lifecycle);
}

static int pc_multi_get_host_mapping_state() {
  return static_cast<int>(runtime().snapshot().host.mapping);
}

static int pc_multi_get_host_port() {
  const auto port = runtime().snapshot().host.port;
  return port != 0 ? port : get_resolved_host_port();
}

static void pc_multi_connect_found_host() {
  runtime().enqueue<multiplayer::platform::ConnectDiscoveredCommand>();
}

static int pc_multi_get_host_access_kind() {
  return static_cast<int>(runtime().snapshot().host.access);
}

static int pc_multi_copy_host_access() {
  const std::string payload = runtime().snapshot().host.access_text;
  if (payload.empty()) {
    return 0;
  }
  struct ClipboardCopy {
    const char* text;
    bool copied = false;
  } copy{payload.c_str()};
  const bool dispatched = SDL_RunOnMainThread(
      [](void* userdata) {
        auto& copy = *static_cast<ClipboardCopy*>(userdata);
        copy.copied = SDL_SetClipboardText(copy.text);
      },
      &copy, true);
  return dispatched && copy.copied ? 1 : 0;
}

static void pc_multi_clear_staged_invite() {
  connection_draft().clear_staged();
}

static int pc_multi_stage_clipboard_invite() {
  char* clipboard_text = nullptr;
  const bool dispatched = SDL_RunOnMainThread(
      [](void* userdata) { *static_cast<char**>(userdata) = SDL_GetClipboardText(); },
      &clipboard_text, true);
  if (!dispatched || !clipboard_text) {
    return 0;
  }

  size_t length = 0;
  while (length <= multiplayer::platform::kMaximumInviteLength && clipboard_text[length] != '\0') {
    ++length;
  }
  const bool valid = length <= multiplayer::platform::kMaximumInviteLength;
  std::string candidate = valid ? std::string(clipboard_text, length) : std::string();
  SDL_free(clipboard_text);

  return connection_draft().stage(std::move(candidate)) ? 1 : 0;
}

static int pc_multi_get_staged_invite_status() {
  return connection_draft().staged() ? 1 : 0;
}

static void pc_multi_connect_staged_invite() {
  multiplayer::platform::ControllerClientConfig request;
  if (connection_draft().build_staged(local_profile(), request))
    runtime().enqueue<multiplayer::platform::ConnectSessionCommand>(std::move(request));
}

void init_jak2_multiplayer(const bool disable_steam) {
  if (runtime().active()) {
    if (!runtime().adapter("jak2"))
      throw std::runtime_error("another game adapter is already installed");
    return;
  }
  auto profile = multiplayer::platform::ProfileLease::acquire(
      {.game_id = "jak2",
       .root_directory = file_util::get_user_settings_dir(g_game_version) / "multiplayer-profiles",
       .maximum_instances = kMPMaxPlayers});
  if (!profile)
    throw std::runtime_error("failed to acquire Jak 2 multiplayer profile");
  if (!disable_steam) {
    try {
      const auto path = profile->game_preferences_path();
      if (file_util::file_exists(path.string()) &&
          parse_multiplayer_preferences(file_util::read_text_file(path)).steam_integration)
        steam::initialize(steam::kSpacewarAppId);
    } catch (const std::exception& error) {
      lg::warn("[Multiplayer] Could not read Steam integration preference: {}", error.what());
    }
  }
  auto adapter = std::make_unique<multiplayer::jak2::application::Jak2Adapter>(profile->directory());
  if (!runtime().install(std::move(adapter), std::move(*profile)))
    throw std::runtime_error("failed to install Jak 2 adapter");
}

void init_jak2_bridge() {
  load_multiplayer_preferences();
  const auto register_symbol = [](const char* name, auto function) {
    jak2::make_function_symbol_from_c(name, reinterpret_cast<void*>(function));
  };
  register_symbol("pc-multi-set-local-version", &pc_multi_set_local_version);
  register_symbol("pc-multi-get-local-version", &pc_multi_get_local_version);
  register_symbol("pc-multi-get-required-version", &pc_multi_get_required_version);
  register_symbol("pc-multi-setup-host", &pc_multi_setup_host);
  register_symbol("pc-multi-setup-internet-host", &pc_multi_setup_internet_host);
  register_symbol("pc-multi-setup-client", &pc_multi_setup_client);
  register_symbol("pc-multi-get-session-status", &pc_multi_get_session_status);
  register_symbol("pc-multi-get-session-rejection", &pc_multi_get_session_rejection);
  register_symbol("pc-multi-get-discovery-kind", &pc_multi_get_discovery_kind);
  register_symbol("pc-multi-get-discovery-status", &pc_multi_get_discovery_status);
  register_symbol("pc-multi-discovery-result-available", &pc_multi_discovery_result_available);
  register_symbol("pc-multi-get-command-outcome", &pc_multi_get_command_outcome);
  register_symbol("pc-multi-get-command-error", &pc_multi_get_command_error);
  register_symbol("pc-multi-session-enter-game", &pc_multi_session_enter_game);
  register_symbol("pc-multi-session-start-game", &pc_multi_session_start_game);
  register_symbol("pc-multi-session-enter-lobby", &pc_multi_session_enter_lobby);
  register_symbol("pc-multi-request-bootstrap", &pc_multi_request_bootstrap);
  register_symbol("pc-multi-game-data-save", &pc_multi_game_data_save);
  register_symbol("pc-multi-saved-modifiers", &pc_multi_saved_modifiers);
  register_symbol("pc-multi-saved-local-dead", &pc_multi_saved_local_dead);
  register_symbol("pc-multi-add-player-stat", &pc_multi_add_player_stat);
  register_symbol("pc-multi-saved-player", &pc_multi_saved_player);
  register_symbol("pc-multi-stop-search", &pc_multi_stop_search);
  register_symbol("pc-multi-connect-found-host", &pc_multi_connect_found_host);
  register_symbol("pc-multi-get-host-access-kind", &pc_multi_get_host_access_kind);
  register_symbol("pc-multi-copy-host-access", &pc_multi_copy_host_access);
  register_symbol("pc-multi-stage-clipboard-invite", &pc_multi_stage_clipboard_invite);
  register_symbol("pc-multi-get-staged-invite-status", &pc_multi_get_staged_invite_status);
  register_symbol("pc-multi-connect-staged-invite", &pc_multi_connect_staged_invite);
  register_symbol("pc-multi-clear-staged-invite", &pc_multi_clear_staged_invite);
  register_symbol("pc-multi-clear-direct-connect", &pc_multi_clear_direct_connect);
  register_symbol("pc-multi-reset-direct-connect", &pc_multi_reset_direct_connect);
  register_symbol("pc-multi-get-direct-field", &pc_multi_get_direct_field);
  register_symbol("pc-multi-set-direct-field", &pc_multi_set_direct_field);
  register_symbol("pc-multi-direct-connect-ready", &pc_multi_direct_connect_ready);
  register_symbol("pc-multi-connect-direct", &pc_multi_connect_direct);
  register_symbol("pc-multi-steam-available", &pc_multi_steam_available);
  register_symbol("pc-multi-search-lobbies", &pc_multi_search_lobbies);
  register_symbol("pc-multi-get-lobby-search-status", &pc_multi_get_lobby_search_status);
  register_symbol("pc-multi-get-lobby-count", &pc_multi_get_lobby_count);
  register_symbol("pc-multi-get-lobby-field", &pc_multi_get_lobby_field);
  register_symbol("pc-multi-get-lobby-summary", &pc_multi_get_lobby_summary);
  register_symbol("pc-multi-join-lobby", &pc_multi_join_lobby);
  register_symbol("pc-multi-get-lobby-connection-type", &pc_multi_get_lobby_connection_type);
  register_symbol("pc-multi-lobby-compatible?", &pc_multi_lobby_compatible);
  register_symbol("pc-multi-steam-invite-pending", &pc_multi_steam_invite_pending);
  register_symbol("pc-multi-join-steam-invite", &pc_multi_join_steam_invite);
  register_symbol("pc-multi-invite-friends", &pc_multi_invite_friends);
  register_symbol("pc-multi-set-lobby-details", &pc_multi_set_lobby_details);
  register_symbol("pc-multi-get-preferences", &pc_multi_get_preferences);
  register_symbol("pc-multi-get-tutorials-seen", &pc_multi_get_tutorials_seen);
  register_symbol("pc-multi-mark-tutorial-seen", &pc_multi_mark_tutorial_seen);
  register_symbol("pc-multi-set-preferences", &pc_multi_set_preferences);
  register_symbol("pc-multi-is-lobby-host", &pc_multi_is_lobby_host);
  register_symbol("pc-multi-get-session-player-limit", &pc_multi_get_session_player_limit);
  register_symbol("pc-multi-lobby-start-game", &pc_multi_lobby_start_game);
  register_symbol("pc-multi-lobby-set-character", &pc_multi_lobby_set_character);
  register_symbol("pc-multi-lobby-set-ready", &pc_multi_lobby_set_ready);
  register_symbol("pc-multi-lobby-kick", &pc_multi_lobby_kick);
  register_symbol("pc-multi-lobby-start-countdown", &pc_multi_lobby_start_countdown);
  register_symbol("pc-multi-lobby-cancel-countdown", &pc_multi_lobby_cancel_countdown);
  register_symbol("pc-multi-lobby-get-countdown-remaining-ms",
                  &pc_multi_lobby_get_countdown_remaining_ms);
  register_symbol("pc-multi-lobby-is-countdown", &pc_multi_lobby_is_countdown);
  register_symbol("pc-multi-lobby-set-skin", &pc_multi_lobby_set_skin);
  register_symbol("pc-multi-get-skin-preset", &pc_multi_get_skin_preset);
  register_symbol("pc-multi-set-skin-preset", &pc_multi_set_skin_preset);
  register_symbol("pc-multi-get-host-lifecycle", &pc_multi_get_host_lifecycle);
  register_symbol("pc-multi-get-host-mapping-state", &pc_multi_get_host_mapping_state);
  register_symbol("pc-multi-get-host-port", &pc_multi_get_host_port);
  register_symbol("pc-multi-exchange-state", &pc_multi_exchange_state);
  register_symbol("pc-multi-get-local-player-slot", &pc_multi_get_local_player_slot);
  register_symbol("pc-multi-get-host-player-slot", &pc_multi_get_host_player_slot);
  register_symbol("pc-multi-send-chat", &pc_multi_send_chat);
  register_symbol("pc-multi-copy-chat", &pc_multi_copy_chat);
  register_symbol("pc-multi-get-player-ping", &pc_multi_get_player_ping);
  register_symbol("pc-multi-get-player-connection-type", &pc_multi_get_player_connection_type);
  register_symbol("pc-multi-open-player-steam-profile", &pc_multi_open_player_steam_profile);
  register_symbol("pc-multi-get-local-player-character", &pc_multi_get_local_player_character);
  register_symbol("pc-multi-disconnect", &pc_multi_disconnect);
  register_symbol("pc-multi-reconnect", &pc_multi_reconnect);
  register_symbol("pc-multi-get-command-line-arg", &pc_multi_get_command_line_arg);
}
