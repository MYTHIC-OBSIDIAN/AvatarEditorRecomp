#include "theme_art.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "kernel/xam/stb_image.h"

// closet.cpp keeps its copy of the writer static too.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "kernel/xam/avatars/stb_image_write.h"

namespace ae::theme {
namespace {

// The menus' lime green, the one accent every selected tile is drawn in.
constexpr float kLimeHue = 73.0f;
constexpr float kLimeValue = 0.90f;
// The backdrops are grass green, further round the wheel, and spread wider than a theme should.
constexpr float kBackdropHue = 100.0f;
constexpr float kBackdropSpread = 0.4f;
constexpr int kBackgroundWidth = 1280, kBackgroundHeight = 720;
constexpr int kJpegQuality = 92;

uint32_t Be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
void PutBe32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}

struct Hsv {
  float h, s, v;
};

Hsv ToHsv(const uint8_t* c) {
  const float r = c[0] / 255.0f, g = c[1] / 255.0f, b = c[2] / 255.0f;
  const float hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
  Hsv out{0.0f, hi > 0.0f ? d / hi : 0.0f, hi};
  if (d > 0.0f) {
    if (hi == r) {
      out.h = 60.0f * std::fmod((g - b) / d + 6.0f, 6.0f);
    } else if (hi == g) {
      out.h = 60.0f * ((b - r) / d + 2.0f);
    } else {
      out.h = 60.0f * ((r - g) / d + 4.0f);
    }
  }
  return out;
}

void FromHsv(const Hsv& in, float* rgb) {
  const float c = in.v * in.s, h = in.h / 60.0f, x = c * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f));
  const float m = in.v - c;
  const int sector = int(h) % 6;
  const float table[6][3] = {{c, x, 0}, {x, c, 0}, {0, c, x}, {0, x, c}, {x, 0, c}, {c, 0, x}};
  for (int i = 0; i < 3; ++i) rgb[i] = table[sector][i] + m;
}

float Ramp(float x, float from, float to) { return std::clamp((x - from) / (to - from), 0.0f, 1.0f); }

// Recolours one RGB pixel. Pictures share the tiles with the lime, so only hues near it move there, fading out toward
// skin tones and leaf green; backdrops move as a whole.
void Recolour(uint8_t* rgb, const Colour& colour, bool whole) {
  Hsv hsv = ToHsv(rgb);
  float weight = 1.0f;
  if (!whole) {
    weight = Ramp(hsv.h, 50.0f, 60.0f) * (1.0f - Ramp(hsv.h, 92.0f, 112.0f)) * Ramp(hsv.s, 0.12f, 0.35f);
  }
  if (weight <= 0.0f || hsv.s <= 0.0f) return;
  if (whole) {
    const float off = std::fmod(hsv.h - kBackdropHue + 540.0f, 360.0f) - 180.0f;
    hsv.h = kLimeHue + off * kBackdropSpread;
  }
  hsv.h = std::fmod(hsv.h + colour.hue + 720.0f, 360.0f);
  hsv.s = std::min(1.0f, hsv.s * colour.saturation);
  hsv.v = std::min(1.0f, hsv.v * colour.value);
  float out[3];
  FromHsv(hsv, out);
  for (int i = 0; i < 3; ++i) {
    rgb[i] = uint8_t(std::lround(std::clamp(rgb[i] + (out[i] * 255.0f - rgb[i]) * weight, 0.0f, 255.0f)));
  }
}

std::string BaseName(std::string_view path) {
  const size_t slash = path.find_last_of("\\/");
  std::string out(slash == std::string_view::npos ? path : path.substr(slash + 1));
  for (char& c : out) c = (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
  return out;
}

bool StartsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }
bool EndsWith(const std::string& s, const char* suffix) {
  const size_t n = std::strlen(suffix);
  return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

// Pictures whose colours mean something: gamer picture backdrops the player picks, palettes, warnings and the store.
bool KeepsItsColours(const std::string& name) {
  for (const char* prefix : {"gamerpic_background", "clothing", "popup_", "outfits_tutorial", "rainbow_", "more_colours",
                             "avatar_selection_beam", "amp_", "cat.png", "newitem", "rating_"}) {
    if (StartsWith(name, prefix)) return true;
  }
  return false;
}

bool IsBackdrop(const std::string& name) {
  return name == "background.jpg" || name == "camera_back.png" || name == "approachhandleglow.png";
}

void Append(void* context, void* data, int size) {
  auto* out = static_cast<std::vector<uint8_t>*>(context);
  const auto* p = static_cast<const uint8_t*>(data);
  out->insert(out->end(), p, p + size);
}

// The re-encoded image in its original format, or empty when nothing in it changes.
std::vector<uint8_t> RecolourImage(const uint8_t* data, size_t size, const std::string& name, const Colour& colour) {
  int w = 0, h = 0, channels = 0;
  stbi_uc* pixels = stbi_load_from_memory(data, int(size), &w, &h, &channels, 4);
  if (!pixels) return {};
  const bool whole = IsBackdrop(name);
  bool changed = false;
  for (size_t i = 0, n = size_t(w) * h; i < n; ++i) {
    uint8_t* p = pixels + i * 4;
    const uint8_t before[3] = {p[0], p[1], p[2]};
    Recolour(p, colour, whole);
    changed = changed || std::memcmp(before, p, 3) != 0;
  }
  std::vector<uint8_t> out;
  if (changed) {
    if (EndsWith(name, ".jpg")) {
      stbi_write_jpg_to_func(Append, &out, w, h, 4, pixels, kJpegQuality);
    } else {
      stbi_write_png_to_func(Append, &out, w, h, 4, pixels, w * 4);
    }
  }
  stbi_image_free(pixels);
  return out;
}

// Any picture as the 1280x720 JPEG the background scene shows: scaled to cover the screen, the overhang cropped.
std::vector<uint8_t> MakeBackground(const std::vector<uint8_t>& file) {
  int w = 0, h = 0, channels = 0;
  stbi_uc* src = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &channels, 3);
  if (!src) return {};
  const float scale = std::min(float(w) / kBackgroundWidth, float(h) / kBackgroundHeight);
  const float left = (w - kBackgroundWidth * scale) / 2.0f, top = (h - kBackgroundHeight * scale) / 2.0f;
  // Enough samples per pixel that a large photograph does not shimmer.
  const int taps = std::clamp(int(std::ceil(scale)), 1, 8);
  std::vector<uint8_t> pixels(size_t(kBackgroundWidth) * kBackgroundHeight * 3);
  for (int y = 0; y < kBackgroundHeight; ++y) {
    for (int x = 0; x < kBackgroundWidth; ++x) {
      float sum[3] = {};
      for (int ty = 0; ty < taps; ++ty) {
        for (int tx = 0; tx < taps; ++tx) {
          const float sx = std::clamp(left + (x + (tx + 0.5f) / taps) * scale - 0.5f, 0.0f, float(w - 1));
          const float sy = std::clamp(top + (y + (ty + 0.5f) / taps) * scale - 0.5f, 0.0f, float(h - 1));
          const int x0 = int(sx), y0 = int(sy), x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
          const float fx = sx - x0, fy = sy - y0;
          for (int c = 0; c < 3; ++c) {
            const auto at = [&](int px, int py) { return float(src[(size_t(py) * w + px) * 3 + c]); };
            sum[c] += (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) +
                      (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
          }
        }
      }
      for (int c = 0; c < 3; ++c) {
        pixels[(size_t(y) * kBackgroundWidth + x) * 3 + c] = uint8_t(sum[c] / float(taps * taps) + 0.5f);
      }
    }
  }
  stbi_image_free(src);
  std::vector<uint8_t> out;
  stbi_write_jpg_to_func(Append, &out, kBackgroundWidth, kBackgroundHeight, 3, pixels.data(), kJpegQuality);
  return out;
}

// The ARGB table of a compiled XUI layout (XUIB); its section list follows the header.
std::vector<uint8_t> RecolourLayout(const uint8_t* data, size_t size, const Colour& colour) {
  if (size < 0x40 || std::memcmp(data, "XUIB", 4) != 0) return {};
  const size_t list_end = std::min<size_t>(size, 0x120);
  for (size_t at = 8; at + 12 <= list_end; ++at) {
    if (std::memcmp(data + at, "COLR", 4) != 0) continue;
    const uint32_t offset = Be32(data + at + 4), bytes = Be32(data + at + 8);
    if (offset > size || bytes > size - offset || bytes % 4) return {};
    std::vector<uint8_t> out(data, data + size);
    for (uint32_t i = 0; i < bytes; i += 4) Recolour(out.data() + offset + i + 1, colour, false);
    if (std::memcmp(out.data(), data, size) == 0) return {};
    return out;
  }
  return {};
}

struct Entry {
  size_t record;  // where its size and offset fields are
  uint32_t size, offset;
  std::string name;
};

}  // namespace

const std::vector<Preset>& Presets() {
  static const std::vector<Preset> presets = {
      {"original", 0},       {"ocean", 0x1E90F0},  {"teal", 0x14C8B4}, {"violet", 0x9A5CF0}, {"pink", 0xF060B4},
      {"crimson", 0xE02838}, {"ember", 0xF07818},  {"gold", 0xF0BC14}, {"graphite", 0x8C9096},
  };
  return presets;
}

Colour FromAccent(uint32_t rgb) {
  const uint8_t c[3] = {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb)};
  const Hsv hsv = ToHsv(c);
  return Colour{hsv.h - kLimeHue, hsv.s, std::min(hsv.v / kLimeValue, 1.1f)};
}

bool ParseHex(std::string_view text, uint32_t& rgb) {
  if (!text.empty() && text.front() == '#') text.remove_prefix(1);
  if (text.size() != 6) return false;
  uint32_t value = 0;
  for (char c : text) {
    const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (digit < 0) return false;
    value = value * 16 + uint32_t(digit);
  }
  rgb = value;
  return true;
}

std::vector<uint8_t> BuildPackage(const uint8_t* package, size_t size, const Colour& colour,
                                  const std::vector<uint8_t>& background) {
  // XUIZ: magic, version, total size, a zero word, the directory's length, its entry count, then per entry a size,
  // an offset from the directory's end and a length-prefixed name.
  constexpr size_t kHeader = 22;
  if (size < kHeader || std::memcmp(package, "XUIZ", 4) != 0 || Be32(package + 4) != 3) return {};
  const size_t data_start = kHeader + size_t(Be32(package + 16));
  const size_t count = (size_t(package[20]) << 8) | package[21];
  if (data_start > size) return {};
  std::vector<Entry> entries;
  for (size_t i = 0, at = kHeader; i < count; ++i) {
    if (at + 9 > data_start || at + 9 + package[at + 8] > data_start) return {};
    Entry e{at, Be32(package + at), Be32(package + at + 4), {}};
    e.name = BaseName({reinterpret_cast<const char*>(package + at + 9), package[at + 8]});
    if (e.offset > size - data_start || e.size > size - data_start - e.offset) return {};
    at += 9 + size_t(package[at + 8]);
    entries.push_back(std::move(e));
  }
  // Replaced files go after the originals, so every untouched entry keeps its place.
  std::vector<uint8_t> out(package, package + size);
  for (const Entry& e : entries) {
    const uint8_t* data = package + data_start + e.offset;
    std::vector<uint8_t> changed;
    if (e.name == "background.jpg" && !background.empty()) changed = MakeBackground(background);
    if (changed.empty() && !colour.identity()) {
      if (EndsWith(e.name, ".xur")) {
        changed = RecolourLayout(data, e.size, colour);
      } else if ((EndsWith(e.name, ".png") || EndsWith(e.name, ".jpg")) && !KeepsItsColours(e.name)) {
        changed = RecolourImage(data, e.size, e.name, colour);
      }
    }
    if (changed.empty()) continue;
    out.resize((out.size() + 15) & ~size_t(15));
    PutBe32(out.data() + e.record, uint32_t(changed.size()));
    PutBe32(out.data() + e.record + 4, uint32_t(out.size() - data_start));
    out.insert(out.end(), changed.begin(), changed.end());
  }
  PutBe32(out.data() + 8, uint32_t(out.size()));
  return out;
}

}  // namespace ae::theme
