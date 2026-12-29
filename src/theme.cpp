// The title reads its menus out of its own MEDIA resource through XexGetModuleSection. With a theme set, that call is
// answered with a recoloured copy built once in guest memory; the game file and the loaded image stay untouched.

#include "theme.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include <windows.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "theme_art.h"

REXCVAR_DEFINE_STRING(theme, "original", "AE",
                      "Menu colours: original, ocean, teal, violet, pink, crimson, ember, gold, graphite, or your own "
                      "as #RRGGBB. Takes effect at the next launch.");
REXCVAR_DEFINE_STRING(theme_background, "", "AE",
                      "Picture behind the avatar (PNG, JPG, BMP or TGA), cropped to fill 1280x720. Relative paths "
                      "resolve against the exe folder. Empty uses the theme's own.");

namespace ae::theme {
namespace {

std::mutex g_picked_mutex;
std::string g_picked;  // the theme F8 stopped at, empty until it is pressed

PPCFunc* OriginalExport(const char* name) {
  HMODULE runtime = GetModuleHandleW(L"rexruntimerd.dll");
  if (!runtime) runtime = GetModuleHandleW(L"rexruntime.dll");
  if (!runtime) return nullptr;
  return reinterpret_cast<PPCFunc*>(GetProcAddress(runtime, name));
}

Colour ConfiguredColour() {
  const std::string name = REXCVAR_GET(theme);
  for (const Preset& preset : Presets()) {
    if (name == preset.name) return preset.rgb ? FromAccent(preset.rgb) : Colour{};
  }
  uint32_t rgb = 0;
  if (ParseHex(name, rgb)) return FromAccent(rgb);
  if (!name.empty()) REXLOG_WARN("[theme] '{}' is neither a theme nor #RRGGBB; keeping the original look", name);
  return Colour{};
}

std::vector<uint8_t> ConfiguredBackground() {
  const std::string text = REXCVAR_GET(theme_background);
  if (text.empty()) return {};
  std::filesystem::path path(std::u8string(text.begin(), text.end()));
  if (path.is_relative()) path = rex::filesystem::GetExecutableFolder() / path;
  std::ifstream file(path, std::ios::binary);
  std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  if (bytes.empty()) REXLOG_WARN("[theme] cannot read the background picture {}", text);
  return bytes;
}

struct Section {
  uint32_t address = 0, size = 0;
};

// The themed copy of the package at address, or nothing to keep the title's own.
Section BuildSection(uint32_t address, uint32_t size) {
  const Colour colour = ConfiguredColour();
  const std::vector<uint8_t> background = ConfiguredBackground();
  if (colour.identity() && background.empty()) return {};
  auto* memory = rex::system::kernel_memory();
  const auto* package = memory->TranslateVirtual<const uint8_t*>(address);
  const std::vector<uint8_t> themed = BuildPackage(package, size, colour, background);
  if (themed.empty()) {
    REXLOG_WARN("[theme] the menu package is not one this build knows; keeping the original look");
    return {};
  }
  const uint32_t copy = memory->SystemHeapAlloc(uint32_t(themed.size()));
  if (!copy) {
    REXLOG_WARN("[theme] no guest memory for the themed menus ({} bytes)", themed.size());
    return {};
  }
  std::memcpy(memory->TranslateVirtual<uint8_t*>(copy), themed.data(), themed.size());
  REXLOG_INFO("[theme] menus in '{}' ({} bytes at {:08X})", REXCVAR_GET(theme), themed.size(), copy);
  return {copy, uint32_t(themed.size())};
}

// Replaces the theme line in the config, or adds one ahead of the first table; comments and the rest stay as written.
void SaveTheme(const std::string& name) {
  const auto path = rex::filesystem::GetExecutableFolder() / "avatareditor.toml";
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
  }
  const std::string entry = "theme = \"" + name + "\"";
  size_t at = 0;
  bool found = false;
  for (; at < lines.size() && !found; ++at) {
    const size_t start = lines[at].find_first_not_of(" \t");
    if (start == std::string::npos) continue;
    if (lines[at][start] == '[') break;
    if (lines[at].compare(start, 5, "theme") != 0) continue;
    const size_t next = lines[at].find_first_not_of(" \t", start + 5);
    if (next == std::string::npos || lines[at][next] != '=') continue;
    const size_t comment = lines[at].find(" #", next);
    lines[at] = entry + (comment == std::string::npos ? "" : lines[at].substr(comment));
    found = true;
  }
  if (!found) lines.insert(lines.begin() + ptrdiff_t(at), entry);
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& line : lines) out << line << '\n';
  if (!out) REXLOG_WARN("[theme] could not save the theme to {}", path.string());
}

}  // namespace

void Next() {
  const auto& presets = Presets();
  const std::string current = REXCVAR_GET(theme);
  size_t next = 0;
  for (size_t i = 0; i < presets.size(); ++i) {
    if (current == presets[i].name) next = (i + 1) % presets.size();
  }
  const std::string name = presets[next].name;
  rex::cvar::SetFlagByName("theme", name);
  SaveTheme(name);
  std::lock_guard lock(g_picked_mutex);
  g_picked = name;
}

std::string WindowTitle() {
  std::lock_guard lock(g_picked_mutex);
  return g_picked.empty() ? "Avatar Editor" : "Avatar Editor - theme: " + g_picked + " (restart to apply)";
}

}  // namespace ae::theme

// XexGetModuleSection(hmodule, name, data_ptr, size_ptr)
REX_HOOK_RAW(__imp__XexGetModuleSection) {
  const uint32_t name_ptr = ctx.r4.u32, data_ptr = ctx.r5.u32, size_ptr = ctx.r6.u32;
  static PPCFunc* original = ae::theme::OriginalExport("__imp__XexGetModuleSection");
  if (!original) {
    ctx.r3.u64 = 0xC0000225u;  // X_STATUS_NOT_FOUND
    return;
  }
  original(ctx, base);
  if (ctx.r3.s32 < 0 || !name_ptr || !data_ptr || !size_ptr) return;
  auto* memory = rex::system::kernel_memory();
  if (std::strcmp(memory->TranslateVirtual<const char*>(name_ptr), "MEDIA") != 0) return;
  auto* data = memory->TranslateVirtual<rex::be<uint32_t>*>(data_ptr);
  auto* size = memory->TranslateVirtual<rex::be<uint32_t>*>(size_ptr);
  static std::once_flag once;
  static ae::theme::Section themed;
  std::call_once(once, [&] { themed = ae::theme::BuildSection(data->get(), size->get()); });
  if (themed.address) {
    *data = themed.address;
    *size = themed.size;
  }
}
