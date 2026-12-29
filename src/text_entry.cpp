#include "text_entry.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>

#include <imgui.h>

#include <rex/hook.h>
#include <rex/kernel/xam/private.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/string.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xtypes.h>
#include <rex/thread.h>
#include <rex/types.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>
#include <rex/ui/windowed_app_context.h>

#include "menu_art.h"
#include "menu_nav.h"

namespace ae::text_entry {
namespace {

using rex::ui::VirtualKey;
using ae::menu_nav::Device;

constexpr float kSceneWidth = 1280.0f, kSceneHeight = 720.0f;
constexpr size_t kTopmost = ~size_t(0);

rex::ui::Window* g_window = nullptr;
ImFont* g_font = nullptr;
class Box;
Box* g_box = nullptr;                // UI thread
std::atomic<bool> g_open{false};

struct Answer {
  std::u16string text;
  bool cancelled = true;
};

constexpr ImU32 Rgba(uint32_t rgb, float alpha = 1.0f) {
  return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, int(alpha * 255));
}
constexpr uint32_t kWhite = 0xF4F8FF, kPale = 0xB4C4DC, kPanel = 0x16243D, kWell = 0x080F1D, kEdge = 0x66799B, kGlow = 0x9CC8FF,
                   kOrange = 0xE8622C;

class Box final : public rex::ui::ImGuiDialog, public rex::ui::WindowInputListener {
 public:
  Box(rex::ui::ImGuiDrawer* drawer, std::u16string title, std::u16string description, std::u16string text, size_t limit,
      std::shared_ptr<Answer> answer)
      : ImGuiDialog(drawer),
        title_(rex::string::to_utf8(title)),
        description_(rex::string::to_utf8(description)),
        text_(std::move(text)),
        limit_(limit),
        answer_(std::move(answer)) {
    if (text_.size() > limit_) text_.resize(limit_);
    caret_ = text_.size();
    suggested_ = !text_.empty();
    g_box = this;
    g_open = true;
    g_window->AddInputListener(this, kTopmost);
    g_window->SetTextInputActive(true);
    if (ae::menu_nav::CurrentDevice() == Device::kController) letter_ = 'A';
  }

  ~Box() override {
    if (g_box == this) g_box = nullptr;
    g_open = false;
    g_window->SetTextInputActive(false);
    g_window->RemoveInputListener(this);
  }

  // Up and down pick a letter, right adds it, left takes one back, A saves and B leaves.
  void Pad(uint16_t pad_vk) {
    static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -'";
    constexpr int kCount = int(sizeof(kLetters)) - 1;
    int at = 0;
    for (int i = 0; i < kCount; ++i) {
      if (kLetters[i] == letter_) at = i;
    }
    switch (VirtualKey(pad_vk)) {
      case VirtualKey::kXInputPadDpadUp:
      case VirtualKey::kXInputPadLThumbUp:
        letter_ = kLetters[letter_ ? (at + kCount - 1) % kCount : 0];
        break;
      case VirtualKey::kXInputPadDpadDown:
      case VirtualKey::kXInputPadLThumbDown:
        letter_ = kLetters[letter_ ? (at + 1) % kCount : 0];
        break;
      case VirtualKey::kXInputPadDpadRight:
      case VirtualKey::kXInputPadLThumbRight:
        Insert(char16_t(letter_ ? letter_ : 'A'));
        break;
      case VirtualKey::kXInputPadDpadLeft:
      case VirtualKey::kXInputPadLThumbLeft:
        Erase();
        break;
      case VirtualKey::kXInputPadA:
        Finish(false);
        break;
      case VirtualKey::kXInputPadB:
        Finish(true);
        break;
      default:
        break;
    }
  }

 private:
  struct Hit {
    ImVec2 from, to;
    bool holds(float x, float y) const { return x >= from.x && x < to.x && y >= from.y && y < to.y; }
  };

  // The title's own suggestion goes as a whole, the way selected text does.
  bool DropSuggestion() {
    if (!suggested_) return false;
    suggested_ = false;
    text_.clear();
    caret_ = 0;
    return true;
  }
  void Insert(char16_t c) {
    DropSuggestion();
    if (text_.size() >= limit_) return;
    text_.insert(text_.begin() + ptrdiff_t(caret_), c);
    ++caret_;
  }
  void Erase() {
    if (DropSuggestion()) return;
    if (!caret_) return;
    text_.erase(--caret_, 1);
  }
  void Finish(bool cancelled) {
    if (done_) return;
    done_ = true;
    answer_->cancelled = cancelled;
    if (!cancelled) answer_->text = text_;
    Close();
  }

  void OnKeyDown(rex::ui::KeyEvent& e) override {
    e.set_handled(true);
    ae::menu_nav::NoteDevice(Device::kKeyboard);
    letter_ = 0;
    // The press that opened the box may still be held; only a fresh one answers it.
    const bool fresh = !e.prev_state();
    switch (e.virtual_key()) {
      case VirtualKey::kReturn:
        if (fresh) Finish(false);
        break;
      case VirtualKey::kEscape:
        if (fresh) Finish(true);
        break;
      case VirtualKey::kBack: Erase(); break;
      case VirtualKey::kDelete:
        if (!DropSuggestion() && caret_ < text_.size()) text_.erase(caret_, 1);
        break;
      case VirtualKey::kLeft:
        suggested_ = false;
        if (caret_) --caret_;
        break;
      case VirtualKey::kRight:
        suggested_ = false;
        caret_ = std::min(caret_ + 1, text_.size());
        break;
      case VirtualKey::kHome:
      case VirtualKey::kEnd:
        suggested_ = false;
        caret_ = e.virtual_key() == VirtualKey::kHome ? 0 : text_.size();
        break;
      default: break;
    }
  }
  void OnKeyChar(rex::ui::KeyEvent& e) override {
    e.set_handled(true);
    const uint32_t c = uint32_t(e.virtual_key());  // the codepoint rides here
    if (c >= 0x20 && c != 0x7F && c < 0x100) Insert(char16_t(c));
  }
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    e.set_handled(true);
    mouse_x_ = float(e.x());
    mouse_y_ = float(e.y());
  }
  void OnMouseDown(rex::ui::MouseEvent& e) override {
    OnMouseMove(e);
    if (e.button() == rex::ui::MouseEvent::Button::kRight) Finish(true);
    if (e.button() != rex::ui::MouseEvent::Button::kLeft) return;
    if (save_.holds(mouse_x_, mouse_y_)) Finish(false);
    if (cancel_.holds(mouse_x_, mouse_y_)) Finish(true);
  }
  void OnMouseWheel(rex::ui::MouseEvent& e) override { e.set_handled(true); }

  // The menus' panel: rounded, its top edge stepping up near the right and sloping to the corner.
  static std::vector<ImVec2> Outline(ImVec2 a, ImVec2 b, float r, float tab) {
    std::vector<ImVec2> p;
    const auto corner = [&](float cx, float cy, float from) {
      for (int i = 0; i <= 6; ++i) {
        const float t = (from + 90.0f * float(i) / 6) * 3.14159265f / 180.0f;
        p.push_back({cx + r * std::cos(t), cy + r * std::sin(t)});
      }
    };
    const float step = a.x + (b.x - a.x) * 0.64f;
    corner(a.x + r, a.y + tab + r, 180);
    for (int i = 0; i <= 8; ++i) {
      const float t = float(i) / 8;
      p.push_back({step + tab * 3 * t, a.y + tab * (1 - t * t * (3 - 2 * t))});
    }
    corner(b.x - r, a.y + tab * 0.45f + r, 270);
    corner(b.x - r, b.y - r, 0);
    corner(a.x + r, b.y - r, 90);
    return p;
  }

  void OnDraw(ImGuiIO& io) override {
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    ImFont* font = g_font ? g_font : ImGui::GetFont();
    const float s = std::min(io.DisplaySize.x / kSceneWidth, io.DisplaySize.y / kSceneHeight);
    const ImVec2 origin{(io.DisplaySize.x - kSceneWidth * s) / 2, (io.DisplaySize.y - kSceneHeight * s) / 2};
    const auto at = [&](float x, float y) { return ImVec2(origin.x + x * s, origin.y + y * s); };
    const auto words = [&](float x, float y, float size, ImU32 colour, const std::string& text, float wrap = 0) {
      draw->AddText(font, size * s, at(x, y), colour, text.c_str(), nullptr, wrap * s);
    };
    const auto width = [&](const std::string& text, float size) {
      return font->CalcTextSizeA(size * s, FLT_MAX, 0, text.c_str()).x / s;
    };
    draw->AddRectFilled({0, 0}, io.DisplaySize, Rgba(0x050A14, 0.74f));

    constexpr float kLeft = 340, kRight = 940, kTop = 236, kBottom = 480, kPad = 34;
    const auto outline = Outline(at(kLeft, kTop), at(kRight, kBottom), 9 * s, 10 * s);
    const int n = int(outline.size());
    for (int i = 5; i > 0; --i) draw->AddPolyline(outline.data(), n, Rgba(kGlow, 0.07f), ImDrawFlags_Closed, (2.5f + float(i) * 3.0f) * s);
    draw->AddConcavePolyFilled(outline.data(), n, Rgba(kPanel, 0.98f));
    draw->AddPolyline(outline.data(), n, Rgba(kWhite), ImDrawFlags_Closed, 2.6f * s);

    draw->AddRectFilled(at(kLeft + 16, kTop + 30), at(kLeft + 20, kTop + 58), Rgba(kOrange));
    words(kLeft + kPad, kTop + 29, 25, Rgba(kWhite), title_.empty() ? "Enter a name" : title_);
    words(kLeft + kPad, kTop + 68, 18, Rgba(kPale), description_, kRight - kLeft - 2 * kPad);

    // The field, scrolled so the caret stays in it.
    const ImVec2 field_a = at(kLeft + kPad, kTop + 122), field_b = at(kRight - kPad, kTop + 166);
    draw->AddRectFilled(field_a, field_b, Rgba(kWell), 4 * s);
    draw->AddRect(field_a, field_b, Rgba(kEdge), 4 * s, 0, 1.4f * s);
    constexpr float kText = 23;
    const std::string before = rex::string::to_utf8(text_.substr(0, caret_)), after = rex::string::to_utf8(text_.substr(caret_));
    const std::string choice = letter_ ? std::string(1, letter_ == ' ' ? '_' : letter_) : std::string();
    const float room = kRight - kLeft - 2 * kPad - 28, before_w = width(before, kText);
    const float scroll = std::max(0.0f, before_w + 24 - room);
    const float x = kLeft + kPad + 14 - scroll, y = kTop + 132;
    draw->PushClipRect({field_a.x + 6 * s, field_a.y}, {field_b.x - 6 * s, field_b.y}, true);
    if (suggested_) draw->AddRectFilled(at(x - 3, y - 2), at(x + before_w + 3, y + 26), Rgba(0x3F7CC0, 0.6f), 3 * s);
    words(x, y, kText, Rgba(kWhite), before);
    float caret_x = x + before_w;
    if (!choice.empty()) {
      const float w = width(choice, kText) + 10;
      draw->AddRectFilled(at(caret_x + 2, y - 3), at(caret_x + 2 + w, y + 27), Rgba(0x2C69AD), 3 * s);
      words(caret_x + 7, y, kText, Rgba(kWhite), choice);
      caret_x += w + 4;
    } else if (std::fmod(ImGui::GetTime(), 1.0) < 0.6) {
      draw->AddRectFilled(at(caret_x + 1, y), at(caret_x + 3, y + 25), Rgba(kGlow));
    }
    words(caret_x, y, kText, Rgba(kWhite), after);
    draw->PopClipRect();
    const std::string count = std::to_string(text_.size()) + " / " + std::to_string(limit_);
    words(kRight - kPad - width(count, 15), kTop + 172, 15, Rgba(kPale, 0.8f), count);
    const bool pad = ae::menu_nav::CurrentDevice() == Device::kController;
    if (pad) words(kLeft + kPad, kTop + 172, 15, Rgba(kPale, 0.8f), "Up / down: choose a letter   Right: add   Left: delete");

    // The two answers, each a button hint that can be clicked.
    float hint_x = kLeft + kPad;
    const auto hint = [&](const char* key, uint32_t colour, const char* caption, Hit& hit) {
      constexpr float kY = kTop + 200, kHigh = 26;
      const float key_w = pad ? kHigh : width(key, 15) + 16, total = key_w + 8 + width(caption, 20);
      hit = {at(hint_x - 6, kY - 5), at(hint_x + total + 10, kY + kHigh + 5)};
      const bool over = hit.holds(mouse_x_, mouse_y_);
      if (over) draw->AddRectFilled(hit.from, hit.to, Rgba(0x3F7CC0, 0.55f), 4 * s);
      if (pad) {
        draw->AddCircleFilled(at(hint_x + kHigh / 2, kY + kHigh / 2), kHigh / 2 * s, Rgba(colour));
        words(hint_x + (kHigh - width(key, 19)) / 2, kY + 3, 19, Rgba(0x10151C), key);
      } else {
        draw->AddRectFilled(at(hint_x, kY), at(hint_x + key_w, kY + kHigh), Rgba(0x0C121C), 4 * s);
        draw->AddRect(at(hint_x, kY), at(hint_x + key_w, kY + kHigh), Rgba(0xB9C2C9), 4 * s, 0, 1.6f * s);
        words(hint_x + 8, kY + 5, 15, Rgba(kWhite), key);
      }
      words(hint_x + key_w + 8, kY + 2, 20, Rgba(kWhite), caption);
      hint_x += total + 30;
    };
    hint(pad ? "A" : "Enter", 0x6A8F1E, "Save", save_);
    hint(pad ? "B" : "Esc", 0xB03A2A, "Cancel", cancel_);
  }

  std::string title_, description_;
  std::u16string text_;
  size_t caret_ = 0, limit_;
  char letter_ = 0;  // the one a pad is choosing, 0 while a keyboard types
  bool done_ = false, suggested_ = false;
  float mouse_x_ = -1, mouse_y_ = -1;
  Hit save_{}, cancel_{};
  std::shared_ptr<Answer> answer_;
};

}  // namespace

void Attach(rex::ui::Window* window) { g_window = window; }

ImFont* Font() { return g_font ? g_font : ImGui::GetFont(); }

void AddFonts(ImFontAtlas* atlas) {
  const auto* file = ae::menu_art::PackFile("ui.ttf");
  if (!file) return;
  static const ImWchar kRange[] = {0x20, 0xFF, 0};
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  const float screen = float(std::max(GetSystemMetrics(SM_CYSCREEN), 720)) / kSceneHeight;
  void* data = const_cast<uint8_t*>(file->data());
  // One at the box's own size on this screen, one for the SDK's panels.
  g_font = atlas->AddFontFromMemoryTTF(data, int(file->size()), 25.0f * screen, &config, kRange);
  ImGui::GetIO().FontDefault = atlas->AddFontFromMemoryTTF(data, int(file->size()), 15.0f * std::max(1.0f, screen * 0.7f), &config, kRange);
}

void SetStyle(ImGuiStyle& style) {
  const auto set = [&](ImGuiCol slot, uint32_t rgb, float alpha = 1.0f) { style.Colors[slot] = ImGui::ColorConvertU32ToFloat4(Rgba(rgb, alpha)); };
  style.WindowRounding = style.ChildRounding = style.PopupRounding = 6;
  style.FrameRounding = style.GrabRounding = style.ScrollbarRounding = style.TabRounding = 3;
  style.WindowPadding = {14, 12};
  style.FramePadding = {8, 5};
  style.WindowBorderSize = 1.5f;
  set(ImGuiCol_Text, kWhite); set(ImGuiCol_TextDisabled, 0x8FA0BD);
  set(ImGuiCol_WindowBg, 0x101A2D, 0.97f); set(ImGuiCol_PopupBg, kPanel, 0.98f); set(ImGuiCol_Border, kEdge);
  set(ImGuiCol_FrameBg, kWell); set(ImGuiCol_FrameBgHovered, 0x1D3050); set(ImGuiCol_FrameBgActive, 0x253C60);
  set(ImGuiCol_TitleBg, 0x172339); set(ImGuiCol_TitleBgCollapsed, 0x172339); set(ImGuiCol_TitleBgActive, 0x38557F);
  set(ImGuiCol_MenuBarBg, 0x172339); set(ImGuiCol_ScrollbarBg, kWell, 0.6f); set(ImGuiCol_ScrollbarGrab, 0x38557F);
  set(ImGuiCol_ScrollbarGrabHovered, 0x6F8FBD); set(ImGuiCol_ScrollbarGrabActive, kGlow); set(ImGuiCol_CheckMark, kOrange);
  set(ImGuiCol_SliderGrab, 0x6F8FBD); set(ImGuiCol_SliderGrabActive, kOrange); set(ImGuiCol_Button, 0x253C60);
  set(ImGuiCol_ButtonHovered, 0x3F7CC0); set(ImGuiCol_ButtonActive, 0x2C69AD); set(ImGuiCol_Header, 0x253C60);
  set(ImGuiCol_HeaderHovered, 0x38557F); set(ImGuiCol_HeaderActive, 0x3F7CC0); set(ImGuiCol_Separator, 0x41557A);
  set(ImGuiCol_SeparatorHovered, kGlow); set(ImGuiCol_SeparatorActive, kGlow); set(ImGuiCol_Tab, 0x172339);
  set(ImGuiCol_TabHovered, 0x3F7CC0); set(ImGuiCol_TabSelected, 0x38557F); set(ImGuiCol_TabDimmed, 0x172339);
  set(ImGuiCol_TabDimmedSelected, 0x253C60); set(ImGuiCol_PlotLines, kGlow); set(ImGuiCol_PlotHistogram, kOrange);
  set(ImGuiCol_TextSelectedBg, 0x3F7CC0, 0.5f); set(ImGuiCol_ModalWindowDimBg, 0x050A14, 0.74f);
}

bool TakePad(uint16_t pad_vk, bool down, bool repeat) {
  if (!g_open || !down) return false;
  const bool moves = pad_vk >= uint16_t(VirtualKey::kXInputPadDpadUp);
  if ((!repeat || moves) && g_window) {
    g_window->app_context().CallInUIThread([pad_vk] {
      if (g_box) g_box->Pad(pad_vk);
    });
  }
  return true;
}

}  // namespace ae::text_entry

namespace rex::kernel::xam {

// In place of the runtime's, which draws a plain window. Its contract is kept: the call completes through the
// overlapped with X_ERROR_SUCCESS, and a cancelled box says so in the extended error.
u32 AeShowKeyboardUI_entry(u32 user_index, u32 flags, mapped_wstring default_text, mapped_wstring title,
                           mapped_wstring description, mapped_wstring buffer, u32 buffer_length, mapped_void overlapped) {
  using namespace ae::text_entry;
  if (!buffer || !overlapped) return X_ERROR_INVALID_PARAMETER;
  const auto read = [](mapped_wstring& text) {
    return text ? rex::memory::load_and_swap<std::u16string>(REX_KERNEL_MEMORY()->TranslateVirtual(text.guest_address()))
                : std::u16string();
  };
  const std::u16string title_text = read(title), description_text = read(description), text = read(default_text);
  const size_t limit = buffer_length > 1 ? size_t(buffer_length) - 1 : 0;
  auto run = [=](uint32_t& extended_error, uint32_t& length) mutable -> X_RESULT {
    auto answer = std::make_shared<Answer>();
    rex::thread::Fence closed;
    auto* drawer = REX_KERNEL_STATE()->emulator()->imgui_drawer();
    const bool shown = drawer && g_window && g_window->app_context().CallInUIThreadSynchronous([&] {
      (new Box(drawer, title_text, description_text, text, limit, answer))->Then(&closed);
    });
    if (shown) closed.Wait();
    length = 0;
    extended_error = answer->cancelled ? X_ERROR_CANCELLED : X_ERROR_SUCCESS;
    if (!answer->cancelled) rex::string::copy_and_swap_truncating(buffer, answer->text, buffer_length);
    return X_ERROR_SUCCESS;
  };
  constexpr uint32_t kSystemUi = 0x9;  // XN_SYS_UI
  REX_KERNEL_STATE()->CompleteOverlappedDeferredEx(
      run, overlapped.guest_address(), [] { REX_KERNEL_STATE()->BroadcastNotification(kSystemUi, true); },
      [] {
        rex::thread::Sleep(std::chrono::milliseconds(100));
        REX_KERNEL_STATE()->BroadcastNotification(kSystemUi, false);
      });
  return X_ERROR_IO_PENDING;
}

}  // namespace rex::kernel::xam

REX_EXPORT(__imp__XamShowKeyboardUI, rex::kernel::xam::AeShowKeyboardUI_entry)
