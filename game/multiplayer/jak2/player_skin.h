#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>

#include "game/multiplayer/platform/core/types.h"

using multiplayer::platform::PlayerCharacter;

enum class MPPlayerSkinGroup : uint32_t {
  PRIMARY = 0,
  JAK_JACKET = 1,
  JAK_ARMOR = 2,
  JAK_LEGGINGS = 3,
  JAK_PANTS = 4,
  JAK_BOOTS = 5,
  JAK_SCARF = 6,
  JAK_POUCH = 7,
  JAK_STRAPS = 8,
  JAK_GLOVES = 9,
  BOARD_FRAME = 10,
  BOARD_EDGE = 11,
  BOARD_FINS = 12,
  BOARD_IRIS = 13,
  BOARD_GLOW = 14,
  SPEC_OPS_GUN_GLOW = 15,
  DAXTER_HAT = 16,
  DAXTER_FUR = 17,
  DAXTER_MARKINGS = 18,
  GUN_FRAME = 19,
  GUN_GRIP = 20,
  GUN_COLLAR = 21,
  GUN_PUMP = 22,
  GUN_COVER = 23,
  GUN_AMMO = 24,
  GUN_CENTER_BARREL = 25,
  GUN_LOWER_BARREL = 26,
  GUN_UPPER_BARREL = 27,
  GUN_LASER = 28,
  INVALID = 0xffffffffu,
};

enum class MPPlayerTintPolicy : uint8_t {
  PRESERVE_DETAIL = 0,
  KEEP_BRIGHTNESS = 1,
  UNSHADED_DETAIL = 2,
};

inline constexpr size_t kMPPlayerSkinSlotCount = 32;
inline constexpr size_t kMPJakSkinSlotBegin = 1;
inline constexpr size_t kMPJakSkinSlotEnd = 16;
inline constexpr size_t kMPDaxterSkinSlotBegin = 16;
inline constexpr size_t kMPDaxterSkinSlotEnd = kMPPlayerSkinSlotCount;
inline constexpr uint8_t kMPInvalidPlayerSkinSlot = 0xff;

static_assert(kMPJakSkinSlotBegin < kMPJakSkinSlotEnd);
static_assert(kMPJakSkinSlotEnd == kMPDaxterSkinSlotBegin);
static_assert(kMPDaxterSkinSlotEnd <= kMPInvalidPlayerSkinSlot);
static_assert(static_cast<size_t>(MPPlayerSkinGroup::JAK_GLOVES) < kMPJakSkinSlotEnd);
static_assert(static_cast<size_t>(MPPlayerSkinGroup::DAXTER_HAT) >= kMPDaxterSkinSlotBegin);
static_assert(static_cast<size_t>(MPPlayerSkinGroup::DAXTER_FUR) < kMPDaxterSkinSlotEnd);

struct MPPlayerSkin {
  std::array<uint32_t, kMPPlayerSkinSlotCount> colors = {};
  std::array<float, kMPPlayerSkinSlotCount> strengths = {};
};
static_assert(sizeof(MPPlayerSkin) == 256);

struct MPPlayerTextureGroupDefinition {
  MPPlayerSkinGroup group;
  std::string_view name;
  std::string_view preference_key;
  PlayerCharacter character;
  MPPlayerTintPolicy tint_policy;
  std::span<const std::string_view> textures;
};

inline constexpr std::array<std::string_view, 4> kMPJakJacketTextures = {
    "jakbsmall-jacketbody",
    "jakbsmall-jacketsleeve",
    "jakb-jacketbody",
    "jakb-jacketsleeve",
};
inline constexpr std::array<std::string_view, 2> kMPJakArmorTextures = {
    "jakbsmall-armor",
    "jakb-armor",
};
inline constexpr std::array<std::string_view, 1> kMPJakLeggingsTextures = {
    "jakbsmall-leggging",
};
inline constexpr std::array<std::string_view, 2> kMPJakPantsTextures = {
    "jakbsmall-pants",
    "jakb-pants",
};
inline constexpr std::array<std::string_view, 6> kMPJakBootsTextures = {
    "jakbsmall-shoetop", "jakbsmall-shoebottom", "jakb-shoeteop",
    "jakb-shoebottom",   "jakb-shoemetal",       "jakb-lightbrownspat",
};
inline constexpr std::array<std::string_view, 2> kMPJakScarfTextures = {
    "jakbsmall-scarf",
    "jakb-scarf",
};
inline constexpr std::array<std::string_view, 2> kMPJakPouchTextures = {
    "jakbsmall-leatherpouch",
    "jakb-leatherpouch",
};
inline constexpr std::array<std::string_view, 8> kMPJakStrapsTextures = {
    "jak-belt",        "jakbsmall-blackstrap", "jakbsmall-brownleather", "jakbsmall-leatherstrap",
    "jakb-blackstrap", "jakb-brownleather",    "jakb-leatherstrap",      "jakb-lightbrownstrap",
};
inline constexpr std::array<std::string_view, 2> kMPJakGlovesTextures = {
    "jakbsmall-glovetop",
    "jakb-glovetop",
};
inline constexpr std::array<std::string_view, 2> kMPDaxterHatTextures = {
    "bam-leather-belt",
    "daxterhelmetplain",
};
inline constexpr std::array<std::string_view, 20> kMPDaxterFurTextures = {
    "bam-hairhilite",  "sk-armfur",           "sk-bodyfur",          "sk-ear",
    "sk-eye-lid",      "sk-finger",           "sk-orange2yellowfur", "sk-solidorangefur",
    "sk-yellowfurnew", "daxter-eyelid",       "daxter-furhilite",    "daxter-orange",
    "daxterarm",       "daxterbodyshort-eix", "daxterear",           "daxterfinger",
    "daxterfoot",      "daxterfoot-bottom",   "daxterheadwidenew",   "daxtertuft",
};
inline constexpr std::array<std::string_view, 2> kMPGunFrameTextures = {"gun-main", "gun-backslit"};
inline constexpr std::array<std::string_view, 1> kMPGunGripTextures = {"gun-leather"};
inline constexpr std::array<std::string_view, 1> kMPGunLowerBarrelTextures = {"gun-laser"};
inline constexpr std::array<std::string_view, 1> kMPGunCoverTextures = {"gun-cover"};
inline constexpr std::array<std::string_view, 5> kMPGunAmmoTextures = {
    "gun-red-mag", "gun-yellow-mag", "gun-blue-mag", "gun-dark-mag", "gun-yellow-mag-end",
};
inline constexpr std::array<std::string_view, 1> kMPGunCenterBarrelTextures = {"gun-barrel-alt"};
inline constexpr std::array<std::string_view, 1> kMPGunCollarTextures = {"gun-magport"};
inline constexpr std::array<std::string_view, 1> kMPGunPumpTextures = {"gun-pump"};
inline constexpr std::array<std::string_view, 2> kMPGunUpperBarrelTextures = {"gun-tip", "jakbsmall-armor"};
inline constexpr std::array<std::string_view, 2> kMPBoardFrameTextures = {
    "board-main",
    "board-main-bottom",
};
inline constexpr std::array<std::string_view, 1> kMPBoardEdgeTextures = {
    "board-edge",
};
inline constexpr std::array<std::string_view, 2> kMPBoardFinsTextures = {
    "board-fins",
    "board-fins-bottom",
};
inline constexpr std::array<std::string_view, 2> kMPBoardIrisTextures = {
    "board-iris",
    "board-iris-bottom",
};
inline constexpr std::array<std::string_view, 1> kMPBoardGlowTextures = {
    "board-blueglow",
};

inline constexpr auto kMPPlayerTextureGroups = std::to_array<MPPlayerTextureGroupDefinition>({
    {.group = MPPlayerSkinGroup::JAK_JACKET,
     .name = "Jacket",
     .preference_key = "jak_jacket",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakJacketTextures},
    {.group = MPPlayerSkinGroup::JAK_ARMOR,
     .name = "Armor",
     .preference_key = "jak_armor",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakArmorTextures},
    {.group = MPPlayerSkinGroup::JAK_LEGGINGS,
     .name = "Leggings",
     .preference_key = "jak_leggings",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakLeggingsTextures},
    {.group = MPPlayerSkinGroup::JAK_PANTS,
     .name = "Pants",
     .preference_key = "jak_pants",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakPantsTextures},
    {.group = MPPlayerSkinGroup::JAK_BOOTS,
     .name = "Boots",
     .preference_key = "jak_boots",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakBootsTextures},
    {.group = MPPlayerSkinGroup::JAK_SCARF,
     .name = "Scarf",
     .preference_key = "jak_scarf",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakScarfTextures},
    {.group = MPPlayerSkinGroup::JAK_POUCH,
     .name = "Pouch",
     .preference_key = "jak_pouch",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakPouchTextures},
    {.group = MPPlayerSkinGroup::JAK_STRAPS,
     .name = "Straps",
     .preference_key = "jak_straps",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakStrapsTextures},
    {.group = MPPlayerSkinGroup::JAK_GLOVES,
     .name = "Gloves",
     .preference_key = "jak_gloves",
     .character = PlayerCharacter::JAK,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPJakGlovesTextures},
    {.group = MPPlayerSkinGroup::DAXTER_HAT,
     .name = "Hat",
     .preference_key = "daxter_hat",
     .character = PlayerCharacter::DAXTER,
     .tint_policy = MPPlayerTintPolicy::UNSHADED_DETAIL,
     .textures = kMPDaxterHatTextures},
    {.group = MPPlayerSkinGroup::DAXTER_FUR,
     .name = "Fur",
     .preference_key = "daxter_fur",
     .character = PlayerCharacter::DAXTER,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPDaxterFurTextures},
    {.group = MPPlayerSkinGroup::DAXTER_MARKINGS,
     .name = "Markings",
     .preference_key = "daxter_markings",
     .character = PlayerCharacter::DAXTER,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = {}},
    {.group = MPPlayerSkinGroup::GUN_FRAME,
     .name = "Frame",
     .preference_key = "gun_frame",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunFrameTextures},
    {.group = MPPlayerSkinGroup::GUN_GRIP,
     .name = "Grip",
     .preference_key = "gun_grip",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunGripTextures},
    {.group = MPPlayerSkinGroup::GUN_COLLAR,
     .name = "Collar",
     .preference_key = "gun_collar",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunCollarTextures},
    {.group = MPPlayerSkinGroup::GUN_PUMP,
     .name = "Pump",
     .preference_key = "gun_pump",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunPumpTextures},
    {.group = MPPlayerSkinGroup::GUN_COVER,
     .name = "Cover",
     .preference_key = "gun_cover",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunCoverTextures},
    {.group = MPPlayerSkinGroup::GUN_AMMO,
     .name = "Ammo",
     .preference_key = "gun_ammo",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::KEEP_BRIGHTNESS,
     .textures = kMPGunAmmoTextures},
    {.group = MPPlayerSkinGroup::GUN_CENTER_BARREL,
     .name = "Center Barrel",
     .preference_key = "gun_center_barrel",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunCenterBarrelTextures},
    {.group = MPPlayerSkinGroup::GUN_LOWER_BARREL,
     .name = "Lower Barrel",
     .preference_key = "gun_lower_barrel",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunLowerBarrelTextures},
    {.group = MPPlayerSkinGroup::GUN_UPPER_BARREL,
     .name = "Upper Barrel",
     .preference_key = "gun_upper_barrel",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPGunUpperBarrelTextures},
    {.group = MPPlayerSkinGroup::GUN_LASER,
     .name = "Laser Sight",
     .preference_key = "gun_laser",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = {}},
    {.group = MPPlayerSkinGroup::BOARD_FRAME,
     .name = "Frame",
     .preference_key = "board_frame",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPBoardFrameTextures},
    {.group = MPPlayerSkinGroup::BOARD_EDGE,
     .name = "Edge",
     .preference_key = "board_edge",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPBoardEdgeTextures},
    {.group = MPPlayerSkinGroup::BOARD_FINS,
     .name = "Fins",
     .preference_key = "board_fins",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPBoardFinsTextures},
    {.group = MPPlayerSkinGroup::BOARD_IRIS,
     .name = "Iris",
     .preference_key = "board_iris",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPBoardIrisTextures},
    {.group = MPPlayerSkinGroup::BOARD_GLOW,
     .name = "Glow",
     .preference_key = "board_glow",
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPBoardGlowTextures},
});

inline constexpr std::array<std::string_view, 1> kMPSpecOpsGunGlowTextures = {
    "gun-yellow-glow",
};

inline constexpr auto kMPSpecOpsGunTextureGroups = std::to_array<MPPlayerTextureGroupDefinition>({
    {.group = MPPlayerSkinGroup::SPEC_OPS_GUN_GLOW,
     .name = "Spec-Ops Gun Glow",
     .preference_key = {},
     .character = PlayerCharacter::UNKNOWN,
     .tint_policy = MPPlayerTintPolicy::PRESERVE_DETAIL,
     .textures = kMPSpecOpsGunGlowTextures},
});

inline constexpr std::array<std::span<const MPPlayerTextureGroupDefinition>, 2> kMPTintTextureGroups = {
    kMPPlayerTextureGroups,
    kMPSpecOpsGunTextureGroups,
};

constexpr size_t player_skin_group_index(MPPlayerSkinGroup group) {
  return static_cast<size_t>(group);
}

constexpr bool is_player_character_valid(const PlayerCharacter character) {
  return character == PlayerCharacter::JAK || character == PlayerCharacter::DAXTER;
}

inline const MPPlayerTextureGroupDefinition* get_player_texture_group_definition(
    const MPPlayerSkinGroup group) {
  for (const auto groups : kMPTintTextureGroups) {
    for (const auto& definition : groups) {
      if (definition.group == group) {
        return &definition;
      }
    }
  }
  return nullptr;
}

inline bool is_player_skin_slot_registered(const size_t slot) {
  if (slot == player_skin_group_index(MPPlayerSkinGroup::PRIMARY)) {
    return true;
  }
  for (const auto& definition : kMPPlayerTextureGroups) {
    if (player_skin_group_index(definition.group) == slot) {
      return true;
    }
  }
  return false;
}

inline MPPlayerSkinGroup get_player_texture_group_for_name(const std::string_view texture_name, const bool gear) {
  for (const auto groups : kMPTintTextureGroups) {
    for (const auto& definition : groups) {
      if (is_player_character_valid(definition.character) != gear &&
          std::ranges::find(definition.textures, texture_name) != definition.textures.end()) {
        return definition.group;
      }
    }
  }
  return MPPlayerSkinGroup::INVALID;
}

inline PlayerCharacter get_player_model_character(const std::string_view model_name) {
  if (model_name == "jakb-lod0" || model_name == "jak-highres-lod0") {
    return PlayerCharacter::JAK;
  }
  if (model_name == "daxter-lod0" || model_name == "daxter-highres-lod0") {
    return PlayerCharacter::DAXTER;
  }
  return PlayerCharacter::UNKNOWN;
}

inline bool is_player_skin_valid(const MPPlayerSkin& skin) {
  constexpr size_t primary_slot = player_skin_group_index(MPPlayerSkinGroup::PRIMARY);
  for (size_t slot = 0; slot < kMPPlayerSkinSlotCount; ++slot) {
    if ((skin.colors[slot] & 0xff000000u) != 0 || !std::isfinite(skin.strengths[slot]) ||
        skin.strengths[slot] < 0.0f || skin.strengths[slot] > 1.0f) {
      return false;
    }
    if (!is_player_skin_slot_registered(slot) &&
        (skin.colors[slot] != skin.colors[primary_slot] || skin.strengths[slot] != 0.0f)) {
      return false;
    }
  }
  return skin.strengths[primary_slot] == 0.0f;
}

inline MPPlayerSkin get_default_player_skin(const uint32_t primary_color) {
  MPPlayerSkin skin = {};
  for (size_t slot = 0; slot < kMPPlayerSkinSlotCount; ++slot) {
    skin.colors[slot] = primary_color;
  }
  skin.strengths[player_skin_group_index(MPPlayerSkinGroup::JAK_JACKET)] = 1.0f;
  skin.strengths[player_skin_group_index(MPPlayerSkinGroup::DAXTER_HAT)] = 1.0f;
  return skin;
}
