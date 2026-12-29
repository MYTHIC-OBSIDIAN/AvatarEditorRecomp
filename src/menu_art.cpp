// The title reads its menus out of its own resources (MEDIA, controlp, common) through XexGetModuleSection. Those calls
// are answered with a copy built once in guest memory, with the pictures of menuart.pack in place of the originals; the
// game file and the loaded image's packages stay untouched. Without the pack the menus keep their original look.
//
// menuart.pack (tools/menuart/make_art.py): "AEART1\n\0", a big-endian u32 entry count, then per entry a u32 name
// length, the name ("MEDIA/background.jpg"), a u32 size and the file. "colours.txt" lists layout colours to swap, one
// "AARRGGBB AARRGGBB" pair a line; "layout.txt" lists numbers to swap in a layout's
// tables, "file.xur FLOT old new" or "file.xur VECT x y z x y z" a line; "strings.txt" swaps
// wording, old line then new; "ui.ttf" is the face of the panels drawn over the menus; "music.wav" (16-bit PCM) plays in place of the menu music.

#include "menu_art.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include <windows.h>

#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/ui/window.h>

namespace ae::menu_art {
namespace {

using Bytes = std::vector<uint8_t>;

constexpr char kPackMagic[8] = {'A', 'E', 'A', 'R', 'T', '1', '\n', '\0'};

uint32_t Be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
void PutBe32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}

std::string Lower(std::string s) {
  for (char& c : s) c = (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
  return s;
}

struct Pack {
  std::map<std::string, Bytes> files;      // by lower-case name
  std::map<uint32_t, uint32_t> colours;    // ARGB to ARGB
  struct Number {
    std::string file, table;
    std::vector<float> from, to;
  };
  std::vector<Number> layout;
  std::vector<std::pair<std::string, std::string>> strings;
};

const Pack& LoadedPack() {
  static const Pack pack = [] {
    Pack out;
    std::ifstream file(rex::filesystem::GetExecutableFolder() / "menuart.pack", std::ios::binary);
    const Bytes data{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (data.size() < 12 || std::memcmp(data.data(), kPackMagic, sizeof kPackMagic) != 0) {
      REXLOG_WARN("[menuart] menuart.pack is missing or damaged; the menus keep their original look");
      return out;
    }
    size_t at = 12;
    const auto field = [&](Bytes& to) {
      if (data.size() - at < 4) return false;
      const uint32_t n = Be32(data.data() + at);
      at += 4;
      if (n > data.size() - at) return false;
      to.assign(data.begin() + ptrdiff_t(at), data.begin() + ptrdiff_t(at + n));
      at += n;
      return true;
    };
    for (uint32_t i = 0, count = Be32(data.data() + 8); i < count; ++i) {
      Bytes name, bytes;
      if (!field(name) || !field(bytes)) {
        REXLOG_WARN("[menuart] menuart.pack ends early; {} pictures read", out.files.size());
        break;
      }
      out.files[Lower(std::string(name.begin(), name.end()))] = std::move(bytes);
    }
    if (const auto it = out.files.find("colours.txt"); it != out.files.end()) {
      std::istringstream text(std::string(it->second.begin(), it->second.end()));
      for (std::string from, to; text >> from >> to;) {
        out.colours[uint32_t(std::strtoul(from.c_str(), nullptr, 16))] = uint32_t(std::strtoul(to.c_str(), nullptr, 16));
      }
    }
    if (const auto it = out.files.find("layout.txt"); it != out.files.end()) {
      std::istringstream text(std::string(it->second.begin(), it->second.end()));
      for (std::string file, table; text >> file >> table;) {
        const size_t n = table == "VECT" ? 3 : 1;
        Pack::Number number{Lower(file), table, std::vector<float>(n), std::vector<float>(n)};
        for (float& f : number.from) text >> f;
        for (float& f : number.to) text >> f;
        if (text) out.layout.push_back(std::move(number));
      }
    }
    if (const auto it = out.files.find("strings.txt"); it != out.files.end()) {
      std::istringstream text(std::string(it->second.begin(), it->second.end()));
      for (std::string from, to; std::getline(text, from) && std::getline(text, to);) {
        if (to.size() <= from.size()) out.strings.emplace_back(from, to + std::string(from.size() - to.size(), ' '));
      }
    }
    REXLOG_INFO("[menuart] {} files from menuart.pack", out.files.size());
    return out;
  }();
  return pack;
}

// A table of a compiled layout (XUIB), by its tag in the section list; empty when it has none.
std::span<uint8_t> LayoutTable(Bytes& xur, const char* tag) {
  if (xur.size() < 0x40 || std::memcmp(xur.data(), "XUIB", 4) != 0) return {};
  for (size_t at = 8, end = std::min<size_t>(xur.size(), 0x120); at + 12 <= end; ++at) {
    if (std::memcmp(xur.data() + at, tag, 4) != 0) continue;
    const uint32_t offset = Be32(xur.data() + at + 4), bytes = Be32(xur.data() + at + 8);
    if (offset > xur.size() || bytes > xur.size() - offset) return {};
    return {xur.data() + offset, bytes};
  }
  return {};
}

void EditLayout(Bytes& xur, const std::string& name, const Pack& pack) {
  const auto colours = LayoutTable(xur, "COLR");
  for (size_t i = 0; i + 4 <= colours.size(); i += 4) {
    const auto it = pack.colours.find(Be32(&colours[i]));
    if (it != pack.colours.end()) PutBe32(&colours[i], it->second);
  }
  for (const Pack::Number& number : pack.layout) {
    if (number.file != name) continue;
    const auto table = LayoutTable(xur, number.table.c_str());
    const size_t n = number.from.size();
    for (size_t i = 0; i + n * 4 <= table.size(); i += n * 4) {
      bool same = true;
      for (size_t k = 0; k < n; ++k) {
        same = same && std::fabs(std::bit_cast<float>(Be32(&table[i + k * 4])) - number.from[k]) < 0.01f;
      }
      for (size_t k = 0; same && k < n; ++k) PutBe32(&table[i + k * 4], std::bit_cast<uint32_t>(number.to[k]));
    }
  }
}

// A copy of an XUIZ archive with the pack's files for that section in it, or empty when nothing applies.
// XUIZ: magic, version, total size, a zero word, the directory's length, its u16 entry count, then per entry a size,
// an offset from the directory's end and a length-prefixed name.
Bytes BuildPackage(const std::string& section, const uint8_t* package, size_t size) {
  constexpr size_t kHeader = 22;
  const Pack& pack = LoadedPack();
  if (pack.files.empty() || size < kHeader || std::memcmp(package, "XUIZ", 4) != 0 || Be32(package + 4) != 3) return {};
  const size_t data_start = kHeader + size_t(Be32(package + 16));
  const size_t count = (size_t(package[20]) << 8) | package[21];
  if (data_start > size) return {};

  std::map<std::string, const Bytes*> ours;
  const std::string prefix = Lower(section) + "/";
  for (auto it = pack.files.lower_bound(prefix); it != pack.files.end() && it->first.rfind(prefix, 0) == 0; ++it) {
    ours[it->first.substr(prefix.size())] = &it->second;
  }
  if (ours.empty()) return {};

  struct Out {
    std::string name;
    Bytes bytes;
  };
  // With the pack's own music (menu_music.cpp) the title's tunes play as its silent clip, which keeps its timelines
  // running. The short piece Save and Exit ends on is kept.
  const bool own_music = pack.files.count("music.wav") != 0;
  std::vector<size_t> tunes;
  size_t silence = SIZE_MAX;
  std::vector<Out> entries;
  size_t replaced = 0;
  for (size_t i = 0, at = kHeader; i < count; ++i) {
    if (at + 9 > data_start || at + 9 + package[at + 8] > data_start) return {};
    const uint32_t bytes = Be32(package + at), offset = Be32(package + at + 4);
    Out e;
    e.name.assign(reinterpret_cast<const char*>(package + at + 9), package[at + 8]);
    if (offset > size - data_start || bytes > size - data_start - offset) return {};
    at += 9 + size_t(package[at + 8]);
    std::string key = Lower(e.name);
    std::replace(key.begin(), key.end(), '\\', '/');
    if (const auto it = ours.find(key); it != ours.end()) {
      e.bytes = *it->second;
      ours.erase(it);
      ++replaced;
    } else {
      e.bytes.assign(package + data_start + offset, package + data_start + offset + bytes);
      if (key.size() > 4 && key.compare(key.size() - 4, 4, ".xur") == 0) EditLayout(e.bytes, key, pack);
      // String tables are UTF-8 at fixed places, so a new wording is padded to the old one's length.
      if (key.size() > 4 && key.compare(key.size() - 4, 4, ".xus") == 0) {
        for (const auto& [from, to] : pack.strings) {
          const auto found = std::search(e.bytes.begin(), e.bytes.end(), from.begin(), from.end());
          if (found != e.bytes.end()) std::copy(to.begin(), to.end(), found);
        }
      }
    }
    if (key == "silence.xma") silence = entries.size();
    if (own_music && key.size() > 4 && key.compare(key.size() - 4, 4, ".xma") == 0 &&
        key.find("outro_music") == std::string::npos &&
        (key.rfind("avatars2_", 0) == 0 || key.rfind("avatar_steve_burke_", 0) == 0)) {
      tunes.push_back(entries.size());
    }
    entries.push_back(std::move(e));
  }
  if (silence != SIZE_MAX) {
    for (size_t tune : tunes) entries[tune].bytes = entries[silence].bytes;
  }
  const size_t added = ours.size();
  for (const auto& [name, bytes] : ours) entries.push_back({name, *bytes});
  if (entries.size() > 0xFFFF) return {};

  Bytes out(kHeader);
  std::memcpy(out.data(), "XUIZ", 4);
  PutBe32(out.data() + 4, 3);
  uint32_t offset = 0;
  for (const Out& e : entries) {
    const size_t at = out.size();
    out.resize(at + 9);
    PutBe32(out.data() + at, uint32_t(e.bytes.size()));
    PutBe32(out.data() + at + 4, offset);
    out[at + 8] = uint8_t(e.name.size());
    out.insert(out.end(), e.name.begin(), e.name.end());
    offset += uint32_t(e.bytes.size());
  }
  PutBe32(out.data() + 16, uint32_t(out.size() - kHeader));
  out[20] = uint8_t(entries.size() >> 8);
  out[21] = uint8_t(entries.size());
  out.reserve(out.size() + offset);
  for (const Out& e : entries) out.insert(out.end(), e.bytes.begin(), e.bytes.end());
  PutBe32(out.data() + 8, uint32_t(out.size()));
  REXLOG_INFO("[menuart] {}: {} pictures replaced, {} added", section, replaced, added);
  return out;
}

struct Section {
  uint32_t address = 0, size = 0;
};

Section BuildSection(const std::string& name, uint32_t address, uint32_t size) {
  auto* memory = rex::system::kernel_memory();
  const Bytes built = BuildPackage(name, memory->TranslateVirtual<const uint8_t*>(address), size);
  if (built.empty()) return {};
  const uint32_t copy = memory->SystemHeapAlloc(uint32_t(built.size()));
  if (!copy) {
    REXLOG_WARN("[menuart] no guest memory for {} ({} bytes)", name, built.size());
    return {};
  }
  std::memcpy(memory->TranslateVirtual<uint8_t*>(copy), built.data(), built.size());
  return {copy, uint32_t(built.size())};
}

// The title's table of tile pictures: {name, file, tinted}. An unselected tile is made at load time from the selected
// file through a lilac tint; where the pack has a file under the tile's own name, that is used as it is instead.
void PointTilesAtOwnFiles() {
  constexpr uint32_t kTable = 0x92002EF8u, kRows = 193;
  const Pack& pack = LoadedPack();
  auto* memory = rex::system::kernel_memory();
  auto* rows = memory->TranslateVirtual<rex::be<uint32_t>*>(kTable);
  uint32_t changed = 0;
  for (uint32_t i = 0; i < kRows; ++i) {
    const auto* wide = memory->TranslateVirtual<const rex::be<uint16_t>*>(rows[i * 3].get());
    std::string name = "media/";
    for (size_t k = 0; k < 64 && wide[k].get(); ++k) name.push_back(char(wide[k].get()));
    if (!pack.files.count(Lower(name))) continue;
    DWORD protect = 0;
    if (!VirtualProtect(&rows[i * 3], 12, PAGE_READWRITE, &protect)) continue;
    rows[i * 3 + 1] = rows[i * 3].get();
    rows[i * 3 + 2] = 0;
    VirtualProtect(&rows[i * 3], 12, protect, &protect);
    ++changed;
  }
  REXLOG_INFO("[menuart] {} of {} tiles use their own files", changed, kRows);
}

PPCFunc* OriginalExport(const char* name) {
  HMODULE runtime = GetModuleHandleW(L"rexruntimerd.dll");
  if (!runtime) runtime = GetModuleHandleW(L"rexruntime.dll");
  if (!runtime) return nullptr;
  return reinterpret_cast<PPCFunc*>(GetProcAddress(runtime, name));
}

HCURSOR g_cursor = nullptr;
WNDPROC g_window_proc = nullptr;

// SDL answers WM_SETCURSOR with the system arrow, or with none while the pointer is hidden; only the arrow is swapped.
LRESULT CALLBACK CursorProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  const LRESULT result = CallWindowProcW(g_window_proc, hwnd, message, wparam, lparam);
  if (message == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT && GetCursor()) {
    SetCursor(g_cursor);
    return TRUE;
  }
  return result;
}

}  // namespace

const std::vector<uint8_t>* PackFile(const std::string& name) {
  const auto& files = LoadedPack().files;
  const auto it = files.find(Lower(name));
  return it == files.end() ? nullptr : &it->second;
}

void InstallCursor(rex::ui::Window* window) {
  auto* hwnd = window ? static_cast<HWND>(window->GetNativeWindowHandle()) : nullptr;
  if (!hwnd || g_window_proc) return;
  g_cursor = static_cast<HCURSOR>(LoadImageW(GetModuleHandleW(nullptr), L"MENUCURSOR", IMAGE_CURSOR, 0, 0, LR_DEFAULTSIZE));
  if (!g_cursor) {
    REXLOG_WARN("[menuart] the pointer could not be loaded ({})", GetLastError());
    return;
  }
  g_window_proc = reinterpret_cast<WNDPROC>(
      SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&CursorProc)));
}

}  // namespace ae::menu_art

// XexGetModuleSection(hmodule, name, data_ptr, size_ptr)
REX_HOOK_RAW(__imp__XexGetModuleSection) {
  using namespace ae::menu_art;
  const uint32_t name_ptr = ctx.r4.u32, data_ptr = ctx.r5.u32, size_ptr = ctx.r6.u32;
  static PPCFunc* original = OriginalExport("__imp__XexGetModuleSection");
  if (!original) {
    ctx.r3.u64 = 0xC0000225u;  // X_STATUS_NOT_FOUND
    return;
  }
  original(ctx, base);
  if (ctx.r3.s32 < 0 || !name_ptr || !data_ptr || !size_ptr) return;
  auto* memory = rex::system::kernel_memory();
  const std::string name = memory->TranslateVirtual<const char*>(name_ptr);
  auto* data = memory->TranslateVirtual<rex::be<uint32_t>*>(data_ptr);
  auto* size = memory->TranslateVirtual<rex::be<uint32_t>*>(size_ptr);
  static std::mutex mutex;
  static std::map<std::string, Section> sections;
  std::lock_guard lock(mutex);
  auto it = sections.find(name);
  if (it == sections.end()) {
    it = sections.emplace(name, BuildSection(name, data->get(), size->get())).first;
    if (name == "MEDIA" && it->second.address) PointTilesAtOwnFiles();
  }
  if (it->second.address) {
    *data = it->second.address;
    *size = it->second.size;
  }
}
