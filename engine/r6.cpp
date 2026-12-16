#include "r6.hpp"
#include <png.h>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>

namespace viclite::r6 {
namespace {
TexPtr loadPng(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return nullptr;
  unsigned char head[8];
  if (std::fread(head, 1, 8, f) != 8 || png_sig_cmp(head, 0, 8)) { std::fclose(f); return nullptr; }
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (!png) { std::fclose(f); return nullptr; }
  png_infop info = png_create_info_struct(png);
  if (!info) { png_destroy_read_struct(&png, nullptr, nullptr); std::fclose(f); return nullptr; }
  if (setjmp(png_jmpbuf(png))) { png_destroy_read_struct(&png, &info, nullptr); std::fclose(f); return nullptr; }
  png_init_io(png, f);
  png_set_sig_bytes(png, 8);
  png_read_info(png, info);
  auto tex = std::make_shared<Texture>();
  tex->w = (int)png_get_image_width(png, info);
  tex->h = (int)png_get_image_height(png, info);
  if (tex->w < 1 || tex->h < 1 || tex->w > 8192 || tex->h > 8192) {
    png_destroy_read_struct(&png, &info, nullptr); std::fclose(f); return nullptr;
  }
  png_byte color = png_get_color_type(png, info), depth = png_get_bit_depth(png, info);
  if (depth == 16) png_set_strip_16(png);
  if (color == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
  if (color == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
  if (color == PNG_COLOR_TYPE_GRAY || color == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
  if (!(color & PNG_COLOR_MASK_ALPHA)) png_set_add_alpha(png, 0xff, PNG_FILLER_AFTER);
  png_read_update_info(png, info);
  tex->rgba.resize((size_t)tex->w * tex->h * 4);
  std::vector<png_bytep> rows(tex->h);
  for (int y = 0; y < tex->h; y++) rows[y] = &tex->rgba[(size_t)y * tex->w * 4];
  png_read_image(png, rows.data());
  png_destroy_read_struct(&png, &info, nullptr);
  std::fclose(f);
  return tex;
}
std::map<std::string, TexPtr>& cache() { static std::map<std::string, TexPtr> c; return c; }
std::mutex& cacheMu() { static std::mutex m; return m; }
}  // namespace

TexPtr clothingTexture(const std::string& charName, const std::string& kind) {
  std::string key = charName + "_" + kind;
  std::lock_guard<std::mutex> lk(cacheMu());
  auto it = cache().find(key);
  if (it != cache().end()) return it->second;
  TexPtr t = loadPng((rootDir() / "library/textures" / (key + ".png")).string());
  cache()[key] = t;
  return t;
}

TexPtr bodyTexture(const std::string& charName) {
  std::string key = charName + "_bodyatlas";
  std::lock_guard<std::mutex> lk(cacheMu());
  auto it = cache().find(key);
  if (it != cache().end()) return it->second;
  TexPtr t = loadPng((rootDir() / "library/body" / (charName + "_body.png")).string());
  cache()[key] = t;
  return t;
}
TexPtr faceTexture(const std::string& charName) {
  std::string key = charName + "_faceatlas";
  std::lock_guard<std::mutex> lk(cacheMu());
  auto it = cache().find(key);
  if (it != cache().end()) return it->second;
  TexPtr t = loadPng((rootDir() / "library/body" / (charName + "_face.png")).string());
  cache()[key] = t;
  return t;
}

TexPtr libraryTexture(const std::string& relPath) {
  std::lock_guard<std::mutex> lk(cacheMu());
  auto it = cache().find(relPath);
  if (it != cache().end()) return it->second;
  TexPtr t = loadPng((rootDir() / "library" / relPath).string());
  cache()[relPath] = t;
  return t;
}

// Classic Roblox smile face: two vertical oval eyes + smile arc, black on
// transparent (decal over skin). Speaking = open oval mouth.
TexPtr classicFaceTexture(bool speaking) {
  std::lock_guard<std::mutex> lk(cacheMu());  // render threads may race here
  static TexPtr smile, talk;
  TexPtr& slot = speaking ? talk : smile;
  if (slot) return slot;
  auto t = std::make_shared<Texture>();
  t->w = t->h = 256;
  t->rgba.assign((size_t)256 * 256 * 4, 0);
  auto ink = [&](int x, int y) {
    if (x < 0 || y < 0 || x >= 256 || y >= 256) return;
    uint8_t* p = &t->rgba[((size_t)y * 256 + x) * 4];
    p[0] = p[1] = p[2] = 18; p[3] = 255;
  };
  for (int eye = 0; eye < 2; eye++) {  // oval eyes
    int cx = eye ? 172 : 84, cy = 92;
    for (int y = -42; y <= 42; y++)
      for (int x = -21; x <= 21; x++)
        if ((x * x) / 441.0 + (y * y) / 1764.0 <= 1.0) ink(cx + x, cy + y);
  }
  if (speaking) {
    for (int y = -26; y <= 26; y++)
      for (int x = -30; x <= 30; x++)
        if ((x * x) / 900.0 + (y * y) / 676.0 <= 1.0) ink(128 + x, 176 + y);
  } else {  // smile arc, thick stroke
    for (double a = 0.25; a <= 3.14159 - 0.25; a += 0.004) {
      int cx = 128 + (int)(74 * std::cos(a)), cy = 140 + (int)(62 * std::sin(a));
      for (int dy = -7; dy <= 7; dy++)
        for (int dx = -7; dx <= 7; dx++)
          if (dx * dx + dy * dy <= 49) ink(cx + dx, cy + dy);
    }
  }
  slot = t;
  return slot;
}
}  // namespace viclite::r6
