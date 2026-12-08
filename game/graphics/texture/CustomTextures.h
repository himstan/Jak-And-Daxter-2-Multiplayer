#pragma once

#include <string>

#include "common/common_types.h"
#include "common/versions/versions.h"

class TexturePool;

namespace custom_textures {
bool load(GameVersion version, const std::string& name, u8* goal_texture);
void upload_pending(TexturePool& pool, GameVersion version);
void clear();
}  // namespace custom_textures
