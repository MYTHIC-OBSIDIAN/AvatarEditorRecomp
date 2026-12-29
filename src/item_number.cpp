#include "item_number.h"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>

#include <imgui.h>

#include "generated/ae/ae_init.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "text_entry.h"
#include "xui_element.h"

REXCVAR_DECLARE(std::string, avatar_closet_dir);
REXCVAR_DECLARE(std::string, game_data_root);
REXCVAR_DEFINE_BOOL(show_item_numbers, false, "Avatar", "Show the highlighted item's number from item_numbers.tsv (test aid)");

namespace ae::item_number {
namespace {

struct Entry {
  std::string number, name;
};
std::unordered_map<std::string, Entry> g_items;  // filled once, before the title runs

std::mutex g_mutex;
uint32_t g_tile = 0;  // the tile that holds the highlight
Entry g_shown;        // its item, empty when it has no number

// The item tiles' own accessor for the id they carry at +1656, in the method table at +116.
constexpr uint32_t kGetItemId = 0x920D9A40u, kItemId = 1656u;

void Highlight(uint32_t tile) {
  Entry entry;
  if (xui::Read32(xui::Read32(tile) + 116) == kGetItemId) {
    if (const auto* id = rex::system::kernel_memory()->TranslateVirtual<const uint8_t*>(tile + kItemId)) {
      char text[40];
      std::snprintf(text, sizeof(text), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", id[0], id[1],
                    id[2], id[3], id[4], id[5], id[6], id[7], id[8], id[9], id[10], id[11], id[12], id[13], id[14], id[15]);
      if (auto it = g_items.find(text); it != g_items.end()) entry = it->second;
    }
  }
  std::lock_guard lock(g_mutex);
  g_tile = tile;
  g_shown = std::move(entry);
}

void Leave(uint32_t tile) {
  std::lock_guard lock(g_mutex);
  if (g_tile != tile) return;
  g_tile = 0;
  g_shown = {};
}

class Label final : public rex::ui::ImGuiDialog {
 public:
  explicit Label(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 private:
  void OnDraw(ImGuiIO& io) override {
    Entry entry;
    {
      std::lock_guard lock(g_mutex);
      entry = g_shown;
    }
    if (entry.number.empty()) return;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    ImFont* font = text_entry::Font();
    const float s = std::min(io.DisplaySize.x / 1280.0f, io.DisplaySize.y / 720.0f);
    const float right = io.DisplaySize.x - (io.DisplaySize.x - 1280.0f * s) / 2 - 28 * s;
    const float top = (io.DisplaySize.y - 720.0f * s) / 2 + 22 * s;
    const ImVec2 number = font->CalcTextSizeA(44 * s, FLT_MAX, 0, entry.number.c_str());
    const ImVec2 name = font->CalcTextSizeA(16 * s, FLT_MAX, 0, entry.name.c_str());
    const float left = right - std::max(number.x, name.x) - 30 * s, bottom = top + 80 * s;
    draw->AddRectFilled({left, top}, {right, bottom}, IM_COL32(22, 36, 61, 240), 5 * s);
    draw->AddRect({left, top}, {right, bottom}, IM_COL32(244, 248, 255, 255), 5 * s, 0, 1.8f * s);
    draw->AddRectFilled({left, top + 14 * s}, {left + 4 * s, bottom - 14 * s}, IM_COL32(232, 98, 44, 255));
    draw->AddText(font, 44 * s, {right - 14 * s - number.x, top + 6 * s}, IM_COL32(244, 248, 255, 255), entry.number.c_str());
    draw->AddText(font, 16 * s, {right - 14 * s - name.x, top + 54 * s}, IM_COL32(180, 196, 220, 255), entry.name.c_str());
  }
};

}  // namespace

void Attach(rex::ui::ImGuiDrawer* drawer) {
  if (!REXCVAR_GET(show_item_numbers)) return;
  std::filesystem::path root = REXCVAR_GET(game_data_root), closet = REXCVAR_GET(avatar_closet_dir);
  if (root.is_relative()) root = rex::filesystem::GetExecutableFolder() / root;
  std::ifstream file((root / (closet.empty() ? std::filesystem::path("closet") : closet)) / "item_numbers.tsv");
  for (std::string line; std::getline(file, line);) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos) continue;
    g_items[line.substr(0, a)] = {line.substr(a + 1, b - a - 1), line.substr(b + 1)};
  }
  if (g_items.empty()) return;
  REXLOG_INFO("[numbers] showing item numbers for {} items", g_items.size());
  new Label(drawer);  // the drawer keeps it until the app closes
}

}  // namespace ae::item_number

REX_EXTERN(__imp__sub_920D8D48);
REX_EXTERN(__imp__sub_920D8A48);
REX_EXTERN(__imp__sub_920DE2C0);

// A tile's methods for taking the highlight, losing it, and going away with its page.
REX_HOOK_RAW(sub_920D8D48) {
  ae::item_number::Highlight(ctx.r3.u32);
  __imp__sub_920D8D48(ctx, base);
}
REX_HOOK_RAW(sub_920D8A48) {
  ae::item_number::Leave(ctx.r3.u32);
  __imp__sub_920D8A48(ctx, base);
}
REX_HOOK_RAW(sub_920DE2C0) {
  ae::item_number::Leave(ctx.r3.u32);
  __imp__sub_920DE2C0(ctx, base);
}
