#include "game/multiplayer/jak2/api/preferences.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>
#include <thread>

#include "common/log/log.h"
#include "common/util/FileUtil.h"
#include "common/util/json_util.h"

#include "game/external/steam/steam_client.h"
#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"
#include "game/multiplayer/platform/profile/profile_store.h"
#include "game/multiplayer/platform/runtime/multiplayer_runtime.h"
#include "game/runtime.h"

namespace {
constexpr std::string_view kSettingsFileName = "multiplayer-profile.json";
constexpr uint8_t kAllTutorials = static_cast<uint8_t>(MultiplayerTutorial::RIDE_ALONG) |
                                  static_cast<uint8_t>(MultiplayerTutorial::PLAYER_LIST);

MultiplayerPreferences g_preferences;
std::optional<multiplayer::platform::ProfileLease> g_profile_lease;
std::optional<fs::path> g_profile_root;

fs::path settings_path() {
  if (g_profile_lease)
    return g_profile_lease->game_preferences_path();
  const auto path = multiplayer::platform::multiplayer_runtime().game_preferences_path();
  if (path.empty())
    throw std::runtime_error("multiplayer profile has not been acquired");
  return path;
}

void acquire_profile() {
  if (g_profile_lease)
    return;
  if (!g_profile_root)
    return;
  g_profile_lease = multiplayer::platform::ProfileLease::acquire(
      {.game_id = "jak2", .root_directory = *g_profile_root, .maximum_instances = kMPMaxPlayers});
  if (!g_profile_lease) {
    throw std::runtime_error("could not acquire a multiplayer profile slot");
  }
}

bool load_common_profile(multiplayer::platform::StoredPlayerProfile& profile) {
  return g_profile_lease ? multiplayer::platform::load_player_profile(*g_profile_lease, profile)
                         : multiplayer::platform::multiplayer_runtime().load_profile(profile);
}

bool save_common_profile(const multiplayer::platform::StoredPlayerProfile& profile) {
  return g_profile_lease ? multiplayer::platform::save_player_profile(*g_profile_lease, profile)
                         : multiplayer::platform::multiplayer_runtime().save_profile(profile);
}

bool command_line_port(uint16_t& output) {
  for (int index = 1; index + 1 < g_argc; ++index) {
    if (g_argv[index] && g_argv[index + 1] && std::string_view(g_argv[index]) == "-mp-port") {
      return multiplayer::platform::parse_network_port(g_argv[index + 1], output);
    }
  }
  return false;
}

bool command_line_room_code(std::string& output) {
  for (int index = 1; index + 1 < g_argc; ++index) {
    if (g_argv[index] && g_argv[index + 1] && std::string_view(g_argv[index]) == "-mp-room-code") {
      return multiplayer::platform::normalize_room_code(g_argv[index + 1], output, false);
    }
  }
  return false;
}

void save_after_edit() {
  std::thread([] {
    try {
      save_multiplayer_preferences();
    } catch (const std::exception& error) {
      lg::error("[Multiplayer] Could not save multiplayer settings: {}", error.what());
    }
  }).join();
}

int hex_digit(const char value) {
  if (value >= '0' && value <= '9') {
    return value - '0';
  }
  if (value >= 'a' && value <= 'f') {
    return value - 'a' + 10;
  }
  if (value >= 'A' && value <= 'F') {
    return value - 'A' + 10;
  }
  return -1;
}

bool valid_player_name_character(const char character) {
  return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') ||
         (character >= '0' && character <= '9');
}

uint8_t color_channel(const float value) {
  return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}
}  // namespace
bool normalize_player_name(const std::string_view input,
                           std::string& output,
                           const bool allow_empty) {
  output.clear();
  if (input.empty()) {
    return allow_empty;
  }
  if (input.size() >= kMultiplayerPlayerNameSize) {
    return false;
  }
  if (!std::ranges::all_of(input, valid_player_name_character))
    return false;
  output.assign(input);
  return true;
}

std::string player_name_from_steam(const std::string_view persona_name) {
  std::string name;
  for (const char character : persona_name) {
    if (name.size() + 1 >= kMultiplayerPlayerNameSize)
      break;
    if (valid_player_name_character(character))
      name.push_back(character);
  }
  return name;
}

bool parse_player_color(const std::string_view input, uint32_t& output) {
  if (input.size() != 7 || input.front() != '#') {
    return false;
  }
  uint32_t parsed = 0;
  for (size_t index = 1; index < input.size(); ++index) {
    const int digit = hex_digit(input[index]);
    if (digit < 0) {
      return false;
    }
    parsed = (parsed << 4) | static_cast<uint32_t>(digit);
  }
  output = parsed;
  return true;
}

std::string format_player_color(uint32_t color_rgb) {
  std::string result(7, '0');
  result[0] = '#';
  for (int index = 6; index >= 1; --index) {
    constexpr char kHexDigits[] = "0123456789ABCDEF";
    result[index] = kHexDigits[color_rgb & 0xf];
    color_rgb >>= 4;
  }
  return result;
}

uint32_t generate_player_color() {
  static std::mt19937 generator(std::random_device{}());
  std::uniform_real_distribution<float> hue_distribution(0.0f, 360.0f);
  const float hue = hue_distribution(generator);
  constexpr float saturation = 0.85f;
  constexpr float value = 1.0f;
  constexpr float chroma = value * saturation;
  const float hue_sector = hue / 60.0f;
  const float second = chroma * (1.0f - std::fabs(std::fmod(hue_sector, 2.0f) - 1.0f));
  constexpr float match = value - chroma;
  float red = 0.0f;
  float green = 0.0f;
  float blue = 0.0f;
  if (hue_sector < 1.0f) {
    red = chroma;
    green = second;
  } else if (hue_sector < 2.0f) {
    red = second;
    green = chroma;
  } else if (hue_sector < 3.0f) {
    green = chroma;
    blue = second;
  } else if (hue_sector < 4.0f) {
    green = second;
    blue = chroma;
  } else if (hue_sector < 5.0f) {
    red = second;
    blue = chroma;
  } else {
    red = chroma;
    blue = second;
  }
  return (static_cast<uint32_t>(color_channel(red + match)) << 16) |
         (static_cast<uint32_t>(color_channel(green + match)) << 8) |
         static_cast<uint32_t>(color_channel(blue + match));
}

namespace {

bool parse_texture_group(const json& group, uint32_t& color, float& strength) {
  if (!group.is_object() || !group.contains("color") || !group.at("color").is_string() ||
      !group.contains("tint_strength") || !group.at("tint_strength").is_number() ||
      !parse_player_color(group.at("color").get<std::string>(), color))
    return false;
  strength = group.at("tint_strength").get<float>();
  return std::isfinite(strength) && strength >= 0.0f && strength <= 1.0f;
}

bool parse_skin(const json& object, MPPlayerSkin& skin) {
  uint32_t primary_color = kInvalidMultiplayerPlayerColor;
  if (object.contains("player_color") && object.at("player_color").is_string()) {
    parse_player_color(object.at("player_color").get<std::string>(), primary_color);
  }
  skin = get_default_player_skin(primary_color);
  if (!object.contains("player_texture_groups") || !object.at("player_texture_groups").is_object()) {
    return false;
  }
  bool complete = true;
  const auto& texture_groups = object.at("player_texture_groups");
  for (const auto& definition : kMPPlayerTextureGroups) {
    const std::string key(definition.preference_key);
    const size_t slot = player_skin_group_index(definition.group);
    uint32_t group_color = 0;
    float group_strength = 0.0f;
    if (!texture_groups.contains(key) ||
        !parse_texture_group(texture_groups.at(key), group_color, group_strength)) {
      complete = false;
      if (definition.group == MPPlayerSkinGroup::DAXTER_MARKINGS) {
        constexpr size_t fur_slot = player_skin_group_index(MPPlayerSkinGroup::DAXTER_FUR);
        skin.colors[slot] = skin.colors[fur_slot];
        skin.strengths[slot] = skin.strengths[fur_slot];
      }
      continue;
    }
    skin.colors[slot] = group_color;
    skin.strengths[slot] = group_strength;
  }
  return complete;
}

void write_skin(json& object, const MPPlayerSkin& skin) {
  const auto& [colors, strengths] = skin;
  object["player_color"] =
      format_player_color(colors[player_skin_group_index(MPPlayerSkinGroup::PRIMARY)]);
  json texture_groups = json::object();
  for (const auto& definition : kMPPlayerTextureGroups) {
    const size_t slot = player_skin_group_index(definition.group);
    texture_groups[std::string(definition.preference_key)] = {
        {"color", format_player_color(colors[slot])},
        {"tint_strength", strengths[slot]},
    };
  }
  object["player_texture_groups"] = std::move(texture_groups);
}

bool repair_skin(MPPlayerSkin& skin) {
  auto& [colors, strengths] = skin;
  constexpr size_t primary_slot = player_skin_group_index(MPPlayerSkinGroup::PRIMARY);
  bool repaired = false;
  for (const auto& definition : kMPPlayerTextureGroups) {
    if (const size_t slot = player_skin_group_index(definition.group);
        (colors[slot] & 0xff000000u) != 0 || !std::isfinite(strengths[slot]) ||
        strengths[slot] < 0.0f || strengths[slot] > 1.0f) {
      colors[slot] = colors[primary_slot];
      strengths[slot] = definition.group == MPPlayerSkinGroup::JAK_JACKET ||
                                definition.group == MPPlayerSkinGroup::DAXTER_HAT
                            ? 1.0f
                            : 0.0f;
      repaired = true;
    }
  }
  for (size_t slot = 0; slot < kMPPlayerSkinSlotCount; ++slot) {
    if (!is_player_skin_slot_registered(slot) &&
        (colors[slot] != colors[primary_slot] || strengths[slot] != 0.0f)) {
      colors[slot] = colors[primary_slot];
      strengths[slot] = 0.0f;
      repaired = true;
    }
  }
  strengths[primary_slot] = 0.0f;
  return repaired;
}

void parse_skin_presets(const json& root, MultiplayerPreferences& parsed) {
  if (!root.contains("skin_presets") || !root.at("skin_presets").is_array()) {
    return;
  }
  const auto& presets = root.at("skin_presets");
  for (size_t index = 0; index < (std::min)(presets.size(), kSkinPresetCount); ++index) {
    if (!presets[index].is_object()) {
      continue;
    }
    MPPlayerSkin skin;
    parse_skin(presets[index], skin);
    if ((skin.colors[player_skin_group_index(MPPlayerSkinGroup::PRIMARY)] & 0xff000000u) != 0) {
      continue;
    }
    repair_skin(skin);
    parsed.skin_presets[index] = skin;
  }
}

void parse_preferences_root(const json& root, MultiplayerPreferences& parsed, bool& needs_save) {
  needs_save |= root.contains("session_characters");
  try {
    if (root.contains("network_port") && root.at("network_port").is_number_unsigned()) {
      if (const uint32_t port = root.at("network_port").get<uint32_t>();
          multiplayer::platform::is_port_valid(port)) {
        parsed.network_port = static_cast<uint16_t>(port);
      }
    }
    if (root.contains("room_code") && root.at("room_code").is_string()) {
      if (std::string normalized; multiplayer::platform::normalize_room_code(
              root.at("room_code").get<std::string>(), normalized)) {
        parsed.room_code = std::move(normalized);
      }
    }
    if (root.contains("tutorials_seen") && root.at("tutorials_seen").is_number_unsigned() &&
        root.at("tutorials_seen") <= kAllTutorials) {
      parsed.tutorials_seen = root.at("tutorials_seen").get<uint8_t>();
    }
    needs_save |= !parse_skin(root, parsed.player_skin);
    parse_skin_presets(root, parsed);
    if (root.contains("automatic_port_mapping") && root.at("automatic_port_mapping").is_boolean()) {
      parsed.automatic_port_mapping = root.at("automatic_port_mapping").get<bool>();
    }
    if (root.contains("steam_integration") && root.at("steam_integration").is_boolean()) {
      parsed.steam_integration = root.at("steam_integration").get<bool>();
    }
    if (root.contains("player_collision") && root.at("player_collision").is_boolean()) {
      parsed.player_collision = root.at("player_collision").get<bool>();
    }
    if (root.contains("friendly_fire") && root.at("friendly_fire").is_boolean()) {
      parsed.friendly_fire = root.at("friendly_fire").get<bool>();
    }
    if (root.contains("hoverless") && root.at("hoverless").is_boolean()) {
      parsed.hoverless = root.at("hoverless").get<bool>();
    }
    if (root.contains("player_map_marker") && root.at("player_map_marker").is_boolean()) {
      parsed.player_map_marker = root.at("player_map_marker").get<bool>();
    }
    if (root.contains("nametag_visibility") && root.at("nametag_visibility").is_number_unsigned() &&
        root.at("nametag_visibility") <= static_cast<uint8_t>(PlayerNametagVisibility::OFF)) {
      parsed.nametag_visibility =
          static_cast<PlayerNametagVisibility>(root.at("nametag_visibility").get<uint8_t>());
    }
    if (root.contains("host_visibility") && root.at("host_visibility").is_number_unsigned() &&
        root.at("host_visibility") <= static_cast<uint8_t>(HostVisibility::LAN_ONLY)) {
      parsed.host_visibility =
          static_cast<HostVisibility>(root.at("host_visibility").get<uint8_t>());
    }
    if (root.contains("respawn_delay_seconds") &&
        root.at("respawn_delay_seconds").is_number_unsigned() &&
        root.at("respawn_delay_seconds") <= std::numeric_limits<uint16_t>::max()) {
      parsed.respawn_delay_seconds = root.at("respawn_delay_seconds").get<uint16_t>();
    }
    if (root.contains("session_player_limit") &&
        root.at("session_player_limit").is_number_unsigned()) {
      if (const uint32_t limit = root.at("session_player_limit").get<uint32_t>();
          limit >= 2 && limit <= kMPMaxPlayers) {
        parsed.session_player_limit = static_cast<uint8_t>(limit);
      }
    }
    if (root.contains("debug_permissions") && root.at("debug_permissions").is_number_unsigned() &&
        root.at("debug_permissions") <= multiplayer::jak2::core::kDebugPermissionMask) {
      parsed.debug_permissions = root.at("debug_permissions").get<uint8_t>();
    }
  } catch (const std::exception& error) {
    lg::warn("[Multiplayer] Ignoring invalid multiplayer settings: {}", error.what());
  }
}

}  // namespace

MultiplayerPreferences parse_multiplayer_preferences(const std::string_view contents) {
  MultiplayerPreferences parsed;
  try {
    bool needs_save = false;
    const json root = parse_commented_json(std::string(contents), std::string(kSettingsFileName));
    parse_preferences_root(root, parsed, needs_save);
  } catch (const std::exception& error) {
    lg::warn("[Multiplayer] Ignoring invalid multiplayer settings: {}", error.what());
  }
  return parsed;
}

void load_multiplayer_preferences() {
  g_preferences = {};
  bool needs_save = false;
  try {
    acquire_profile();
    multiplayer::platform::StoredPlayerProfile identity;
    if (!load_common_profile(identity)) {
      throw std::runtime_error("invalid multiplayer identity profile");
    }
    if (identity.display_name.empty()) {
      identity.display_name = player_name_from_steam(steam::persona_name());
      if (!identity.display_name.empty())
        save_common_profile(identity);
    }
    g_preferences.player_name = identity.display_name;
    const auto path = settings_path();
    if (!file_util::file_exists(path.string())) {
      g_preferences.player_skin = get_default_player_skin(generate_player_color());
      save_after_edit();
      return;
    }
    lg::info("Loading multiplayer settings at {}", path.string());
    const std::string contents = file_util::read_text_file(path);
    const json root = parse_commented_json(contents, std::string(kSettingsFileName));
    g_preferences = {};
    parse_preferences_root(root, g_preferences, needs_save);
    g_preferences.player_name = identity.display_name;
  } catch (const std::exception& error) {
    g_preferences = {};
    lg::error("[Multiplayer] Could not load multiplayer settings: {}", error.what());
  }
  auto& primary_color =
      g_preferences.player_skin.colors[player_skin_group_index(MPPlayerSkinGroup::PRIMARY)];
  if ((primary_color & 0xff000000u) != 0) {
    primary_color = generate_player_color();
    needs_save = true;
  }
  needs_save |= repair_skin(g_preferences.player_skin);
  if (needs_save) {
    save_after_edit();
  }
}

void save_multiplayer_preferences() {
  acquire_profile();
  json root;
  root["network_port"] = g_preferences.network_port;
  root["room_code"] = g_preferences.room_code;
  write_skin(root, g_preferences.player_skin);
  json presets = json::array();
  for (const auto& preset : g_preferences.skin_presets) {
    json entry;
    if (preset) {
      write_skin(entry, *preset);
    }
    presets.push_back(std::move(entry));
  }
  root["skin_presets"] = std::move(presets);
  root["player_collision"] = g_preferences.player_collision;
  root["friendly_fire"] = g_preferences.friendly_fire;
  root["hoverless"] = g_preferences.hoverless;
  root["player_map_marker"] = g_preferences.player_map_marker;
  root["nametag_visibility"] = static_cast<uint8_t>(g_preferences.nametag_visibility);
  root["respawn_delay_seconds"] = g_preferences.respawn_delay_seconds;
  root["automatic_port_mapping"] = g_preferences.automatic_port_mapping;
  root["steam_integration"] = g_preferences.steam_integration;
  root["session_player_limit"] = g_preferences.session_player_limit;
  root["host_visibility"] = static_cast<uint8_t>(g_preferences.host_visibility);
  root["tutorials_seen"] = g_preferences.tutorials_seen;
  root["debug_permissions"] = g_preferences.debug_permissions;
  const auto path = settings_path();
  file_util::create_dir_if_needed_for_file(path);
  file_util::write_text_file(path, root.dump(2));
  multiplayer::platform::StoredPlayerProfile identity;
  if (!load_common_profile(identity)) {
    throw std::runtime_error("could not load multiplayer identity profile");
  }
  identity.display_name = g_preferences.player_name;
  if (!save_common_profile(identity)) {
    throw std::runtime_error("could not save multiplayer identity profile");
  }
}

void set_multiplayer_preferences_root(fs::path root) {
  g_profile_lease.reset();
  g_profile_root = std::move(root);
}

void reset_multiplayer_preferences() {
  const std::string player_name = g_preferences.player_name;
  const MPPlayerSkin player_skin = g_preferences.player_skin;
  const auto skin_presets = g_preferences.skin_presets;
  const uint8_t tutorials_seen = g_preferences.tutorials_seen;
  g_preferences = {};
  g_preferences.player_name = player_name;
  g_preferences.player_skin = player_skin;
  g_preferences.skin_presets = skin_presets;
  g_preferences.tutorials_seen = tutorials_seen;
  save_after_edit();
}

const MultiplayerPreferences& multiplayer_preferences() {
  return g_preferences;
}

bool mark_multiplayer_tutorial_seen(const uint32_t tutorial) {
  if (tutorial != static_cast<uint8_t>(MultiplayerTutorial::RIDE_ALONG) &&
      tutorial != static_cast<uint8_t>(MultiplayerTutorial::PLAYER_LIST)) {
    return false;
  }
  if ((g_preferences.tutorials_seen & tutorial) != 0) {
    return true;
  }
  const uint8_t previous = g_preferences.tutorials_seen;
  g_preferences.tutorials_seen |= static_cast<uint8_t>(tutorial);
  try {
    save_multiplayer_preferences();
    return true;
  } catch (const std::exception& error) {
    g_preferences.tutorials_seen = previous;
    lg::error("[Multiplayer] Could not save tutorial progress: {}", error.what());
    return false;
  }
}

uint16_t get_resolved_host_port() {
  if (uint16_t override_port = 0; command_line_port(override_port)) {
    return override_port;
  }
  return g_preferences.network_port;
}

std::string get_resolved_host_room_code() {
  if (std::string cli_code; command_line_room_code(cli_code)) {
    return cli_code;
  }
  if (std::string normalized;
      multiplayer::platform::normalize_room_code(g_preferences.room_code, normalized, false)) {
    return normalized;
  }
  return multiplayer::platform::generate_room_code();
}

MultiplayerPreferences get_multiplayer_preferences() {
  auto preferences = g_preferences;
  multiplayer::platform::StoredPlayerProfile identity;
  load_common_profile(identity);
  preferences.preferred_character = identity.preferred_character;
  return preferences;
}

multiplayer::platform::LobbyPrivacy lobby_privacy(const HostVisibility visibility) {
  return visibility == HostVisibility::LAN_ONLY
             ? multiplayer::platform::LobbyPrivacy::PUBLIC
             : static_cast<multiplayer::platform::LobbyPrivacy>(visibility);
}

bool can_edit_multiplayer_preferences(const MultiplayerPreferences& previous,
                                      const MultiplayerPreferences& next,
                                      const multiplayer::platform::SessionState& session) {
  using multiplayer::platform::SessionRole;
  if (session.role == SessionRole::NONE)
    return true;
  if (previous.network_port != next.network_port || previous.room_code != next.room_code ||
      previous.session_player_limit != next.session_player_limit ||
      previous.automatic_port_mapping != next.automatic_port_mapping ||
      (previous.host_visibility == HostVisibility::LAN_ONLY) !=
          (next.host_visibility == HostVisibility::LAN_ONLY))
    return false;
  return session.role == SessionRole::HOST ||
         (previous.friendly_fire == next.friendly_fire && previous.hoverless == next.hoverless &&
          previous.player_collision == next.player_collision &&
          previous.respawn_delay_seconds == next.respawn_delay_seconds &&
          previous.host_visibility == next.host_visibility);
}

bool set_multiplayer_preferences(MultiplayerPreferences preferences) {
  std::string name;
  std::string room_code;
  if (!multiplayer::platform::is_port_valid(preferences.network_port) ||
      !normalize_player_name(preferences.player_name, name) ||
      !multiplayer::platform::normalize_room_code(preferences.room_code, room_code) ||
      !is_player_skin_valid(preferences.player_skin) ||
      preferences.nametag_visibility > PlayerNametagVisibility::OFF ||
      preferences.host_visibility > HostVisibility::LAN_ONLY ||
      preferences.session_player_limit < 2 || preferences.session_player_limit > kMPMaxPlayers ||
      (preferences.debug_permissions & ~multiplayer::jak2::core::kDebugPermissionMask) != 0 ||
      (preferences.preferred_character != PlayerCharacter::JAK &&
       preferences.preferred_character != PlayerCharacter::DAXTER)) {
    return false;
  }
  multiplayer::platform::StoredPlayerProfile identity;
  if (!load_common_profile(identity)) {
    return false;
  }
  if (identity.preferred_character != preferences.preferred_character) {
    identity.preferred_character = preferences.preferred_character;
    if (!save_common_profile(identity)) {
      return false;
    }
  }
  preferences.player_name = std::move(name);
  preferences.room_code = std::move(room_code);
  preferences.tutorials_seen = g_preferences.tutorials_seen;
  preferences.skin_presets = g_preferences.skin_presets;
  g_preferences = std::move(preferences);
  save_after_edit();
  return true;
}

bool set_player_skin(const MPPlayerSkin& skin) {
  if (!is_player_skin_valid(skin)) {
    return false;
  }
  if (g_preferences.player_skin.colors == skin.colors &&
      g_preferences.player_skin.strengths == skin.strengths) {
    return true;
  }
  g_preferences.player_skin = skin;
  save_after_edit();
  return true;
}

bool set_skin_preset(const size_t index, const MPPlayerSkin& skin) {
  if (index >= kSkinPresetCount || !is_player_skin_valid(skin)) {
    return false;
  }
  g_preferences.skin_presets[index] = skin;
  save_after_edit();
  return true;
}
