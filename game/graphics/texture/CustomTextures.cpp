#include "CustomTextures.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "common/log/log.h"
#include "common/util/FileUtil.h"

#include "game/graphics/texture/TexturePool.h"

#include "third-party/stb_image/stb_image.h"

namespace custom_textures {
namespace {

constexpr u16 kFirstTbp = 0x3f00;
constexpr size_t kMaxTextures = 64;
constexpr int kMaxDimension = 1024;

struct Entry {
  std::string name;
  std::string path;
  u16 tbp = 0;
  u16 w = 0;
  u16 h = 0;
  std::vector<u8> rgba;
  std::unique_ptr<GpuTexture> gpu;
};

std::mutex g_mutex;
std::vector<Entry> g_entries;
std::optional<PcTextureId> g_pool_id;

const Entry* find_or_load(GameVersion version, const std::string& name) {
  const auto existing = std::ranges::find(g_entries, name, &Entry::name);
  if (existing != g_entries.end()) {
    return &*existing;
  }
  if (g_entries.size() >= kMaxTextures) {
    lg::error("[CustomTextures] cannot load {}: limit of {} reached", name, kMaxTextures);
    return nullptr;
  }

  const auto path = file_util::get_jak_project_dir() / "custom_assets" /
                    game_version_names[version] / "textures" / (name + ".png");
  int w = 0;
  int h = 0;
  if (!stbi_info(path.string().c_str(), &w, &h, nullptr)) {
    lg::error("[CustomTextures] failed to load {}", path.string());
    return nullptr;
  }
  if (w > kMaxDimension || h > kMaxDimension) {
    lg::error("[CustomTextures] {} is {}x{}, larger than {}", path.string(), w, h, kMaxDimension);
    return nullptr;
  }

  auto& entry = g_entries.emplace_back();
  entry.name = name;
  entry.path = path.string();
  entry.tbp = kFirstTbp + g_entries.size() - 1;
  entry.w = w;
  entry.h = h;
  return &entry;
}

void decode(Entry& entry) {
  int w = 0;
  int h = 0;
  u8* data = stbi_load(entry.path.c_str(), &w, &h, nullptr, STBI_rgb_alpha);
  if (data && w == entry.w && h == entry.h) {
    entry.rgba.assign(data, data + w * h * 4);
  } else {
    lg::error("[CustomTextures] failed to decode {}", entry.path);
    entry.rgba.assign(entry.w * entry.h * 4, 0);
  }
  stbi_image_free(data);
}

void upload(Entry& entry, TexturePool& pool, GameVersion version) {
  decode(entry);
  GLuint gl_tex;
  glActiveTexture(GL_TEXTURE0);
  glGenTextures(1, &gl_tex);
  glBindTexture(GL_TEXTURE_2D, gl_tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, entry.w, entry.h, 0, GL_RGBA,
               GL_UNSIGNED_INT_8_8_8_8_REV, entry.rgba.data());
  glGenerateMipmap(GL_TEXTURE_2D);

  if (!g_pool_id) {
    g_pool_id = pool.allocate_pc_port_texture(version);
  }
  entry.gpu = std::make_unique<GpuTexture>(*g_pool_id);
  entry.gpu->w = entry.w;
  entry.gpu->h = entry.h;
  entry.gpu->gpu_textures = {{gl_tex, entry.rgba.data()}};
}

}  // namespace

bool load(GameVersion version, const std::string& name, u8* goal_texture) {
  std::lock_guard lock(g_mutex);
  const Entry* entry = find_or_load(version, name);
  if (!entry) {
    return false;
  }
  auto* texture = reinterpret_cast<GoalTexture*>(goal_texture);
  texture->w = entry->w;
  texture->h = entry->h;
  texture->num_mips = 1;
  texture->tex1_control = 3;
  texture->psm = 0;
  texture->mip_shift = 0;
  texture->clutpsm = 0;
  texture->clut_dest = 0;
  texture->dest[0] = entry->tbp;
  texture->width[0] = std::max(1, entry->w / 64);
  return true;
}

void upload_pending(TexturePool& pool, GameVersion version) {
  std::lock_guard lock(g_mutex);
  for (auto& entry : g_entries) {
    if (!entry.gpu) {
      upload(entry, pool, version);
    }
    if (pool.lookup_gpu_texture(entry.tbp) != entry.gpu.get()) {
      std::lock_guard pool_lock(pool.mutex());
      pool.move_existing_to_vram(entry.gpu.get(), entry.tbp);
    }
  }
}

void clear() {
  std::lock_guard lock(g_mutex);
  g_entries.clear();
  g_pool_id.reset();
}

}  // namespace custom_textures
