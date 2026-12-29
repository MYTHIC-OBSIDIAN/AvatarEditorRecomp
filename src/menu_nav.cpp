#include "menu_nav.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include "generated/ae/ae_init.h"

#include <rex/hook.h>
#include <rex/kernel/xam/avatar_search.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/window.h>

#include "catalog_search.h"
#include "input_hooks.h"
#include "xui_element.h"

namespace ae::menu_nav {
namespace {

using Clock = std::chrono::steady_clock;
using rex::ui::VirtualKey;
using xui::Rect;

constexpr float kSceneWidth = 1280.0f, kSceneHeight = 720.0f;

std::atomic<Device> g_device{Device::kController};

// What the UI thread saw since the last frame.
struct MouseState {
  float x = -1, y = -1;
  bool moved = false, left_pressed = false, right_pressed = false, left_down = false;
  int wheel = 0;
  float drag = 0;
};
std::mutex g_mouse_mutex;
MouseState g_mouse;

std::atomic<int> g_turn{0};  // -255..255, left trigger to right trigger
std::atomic<int> g_zoom{0};  // left stick, down (closer) to up (further)
constexpr Rect kTakePicture{740, 40, 1010, 112};  // the booth panel's tab
std::atomic<uint32_t> g_hint_row{0}, g_hint_kind{0};

void Press(VirtualKey pad) { ae_input::PressPad(uint16_t(pad)); }

bool StartsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

// The parts of the menu on screen the code below works on, gathered in one walk.
struct Screen {
  struct Button {
    uint32_t element;
    Rect at;
  };
  std::vector<Button> buttons;           // every ItemButton that takes the focus
  std::vector<uint32_t> titles, pictures;
  uint32_t legend = 0, page_left = 0, page_right = 0, left_strip = 0, right_strip = 0;
  uint32_t turn_hint_left = 0, turn_hint_right = 0;
  uint32_t camera = 0, camera_title = 0, emote_hint = 0, picture_glow = 0;  // the gamer picture booth's Advanced Mode
};

Screen Gather(uint32_t root) {
  Screen s;
  xui::Walk(root, [&](uint32_t e, int) {
    if (!(xui::Read32(e + xui::kFlags) & xui::kVisible)) return false;
    const std::string name = xui::Name(e);
    if (StartsWith(name, "ItemButton")) {
      // A focused tile sits inside a holder of the same name; the inner one replaces it.
      const Rect at = xui::Bounds(e);
      if (!s.buttons.empty() && xui::Read32(e + xui::kParent) == s.buttons.back().element) s.buttons.pop_back();
      s.buttons.push_back({e, at});
    } else if (name == "Category name") {
      s.titles.push_back(e);
    } else if (name == "Legend") {
      s.legend = e;
    } else if (name == "left handle") {
      s.page_left = e;
    } else if (name == "right handle") {
      s.page_right = e;
    } else if (name == "LeftOffscreenItems") {
      s.left_strip = e;
    } else if (name == "RightOffscreenItems") {
      s.right_strip = e;
    } else if (name == "LegendTriggers") {
      for (uint32_t c = xui::Read32(e + xui::kFirstChild); c; c = xui::Read32(c + xui::kNext)) {
        const std::string side = xui::Name(c);
        if (side == "LT") s.turn_hint_left = c;
        if (side == "RT") s.turn_hint_right = c;
      }
    } else if (name == "camera back") {
      s.camera = e;
    } else if (name == "Category name1") {
      s.camera_title = e;
    } else if (name == "RB light") {
      s.picture_glow = e;
    } else if (name == "RB button1") {  // named so, but it is the emote's LB
      s.emote_hint = e;
    }
    if (name == "Button_Image" || name == "Button_Highlight" || StartsWith(name, "XuiImage") || StartsWith(name, "legend") ||
        StartsWith(name, "Legend") || name == "camera back" || name == "D Pad" || name == "Left Thumbstick" ||
        name == "RB button1" || name == "LT button" || name == "RT button") {
      s.pictures.push_back(e);
    }
    return true;
  });
  std::erase_if(s.buttons, [](const Screen::Button& b) { return !xui::Shown(b.element) || !xui::CanFocus(b.element); });
  return s;
}

// ---- Layout -------------------------------------------------------------------------------------------------------

// Moves an element so its top left corner is drawn at x, y; its parents may be scaled.
void PlaceAt(uint32_t element, float x, float y) {
  const Rect at = xui::Bounds(element);
  const uint32_t parent = xui::Read32(element + xui::kParent);
  const Rect outer = xui::Bounds(parent);
  const float pw = xui::ReadFloat(parent + xui::kWidth), ph = xui::ReadFloat(parent + xui::kHeight);
  if (pw <= 0 || ph <= 0 || outer.right <= outer.left || outer.bottom <= outer.top) return;
  const float dx = (x - at.left) * pw / (outer.right - outer.left), dy = (y - at.top) * ph / (outer.bottom - outer.top);
  if (std::fabs(dx) < 0.4f && std::fabs(dy) < 0.4f) return;
  xui::SetPosition(element, xui::ReadFloat(element + xui::kPosition) + dx, xui::ReadFloat(element + xui::kPosition + 4) + dy);
}

void Layout(const Screen& s) {
  // The page title, centred in the notch at the top of the background.
  constexpr float kNotchX = 383.0f, kNotchY = 27.0f;
  constexpr uint32_t kAlignMask = 0x700u, kAlignCentre = 0x400u;
  for (uint32_t title : s.titles) {
    const Rect at = xui::Bounds(title);
    PlaceAt(title, kNotchX - (at.right - at.left) / 2, kNotchY - (at.bottom - at.top) / 2);
    xui::Walk(title, [&](uint32_t e, int) {
      if (xui::Name(e) == "XuiTextPresenter1") {
        const uint32_t style = xui::TextStyle(e);
        if ((style & kAlignMask) != kAlignCentre) xui::SetTextStyle(e, (style & ~kAlignMask) | kAlignCentre);
      }
      return true;
    });
  }
  // The booth's panel has the page title over again.
  if (s.camera && s.camera_title) xui::WriteFloat(s.camera_title + xui::kOpacity, 0);
  // The hint row, lower and further right than the title draws it. The title places the row itself every frame, so its
  // holder moves instead.
  if (s.legend) {
    constexpr float kRight = 22.0f, kDown = 28.0f;
    PlaceAt(xui::Read32(s.legend + xui::kParent), kRight, kDown);
  }
}

// ---- Hints --------------------------------------------------------------------------------------------------------

struct Glyph {
  const char* controller;  // the title's picture
  const char* keyboard;
  const char* mouse;
};
constexpr Glyph kGlyphs[] = {
    {"Legend_A.png", "Key_Enter.png", "Mouse_Left.png"}, {"Legend_B.png", "Key_Esc.png", "Mouse_Right.png"},
    {"Legend_X.png", "Key_X.png", "Key_X.png"},          {"Legend_Y.png", "Key_F.png", "Key_F.png"},
    {"legend_LT.png", "Key_Comma.png", "Key_Comma.png"}, {"legend_RT.png", "Key_Period.png", "Key_Period.png"},
    {"legend_LB.png", "Key_PgUp.png", "Key_PgUp.png"},   {"legend_RB.png", "Key_PgDn.png", "Key_PgDn.png"},
    {"legend_DPad.png", "Key_Arrows.png", "Key_Arrows.png"}, {"legend_LThumbstick.png", "Key_Zoom.png", "Key_Zoom.png"},
    {"camera_back.png", "camera_back_keys.png", "camera_back_keys.png"},  // Take Picture's RB is part of the panel
};

const char* GlyphFor(const Glyph& g, Device device) {
  return device == Device::kKeyboard ? g.keyboard : device == Device::kMouse ? g.mouse : g.controller;
}

void Hints(const Screen& s, Device device) {
  const auto within = [](uint32_t e, uint32_t group) {
    for (int guard = 0; group && e && guard < 8; e = xui::Read32(e + xui::kParent), ++guard) {
      if (e == group) return true;
    }
    return false;
  };
  for (uint32_t picture : s.pictures) {
    const std::string path = xui::ImagePath(picture);
    if (path.empty()) continue;
    if (xui::Name(picture) == "Button_Highlight") {
      // The glow behind a pressed trigger has the trigger's shape, so it only goes with the pad's own pictures.
      if (within(picture, s.turn_hint_left) || within(picture, s.turn_hint_right)) {
        const char* want = device == Device::kController ? "trigger_glow.png" : "Blank.png";
        if (path != want) xui::SetImagePath(picture, want);
      }
      continue;
    }
    for (const Glyph& g : kGlyphs) {
      if (path != g.controller && path != g.keyboard && path != g.mouse && path != "Mouse_Drag.png" && path != "Blank.png") continue;
      std::string want = GlyphFor(g, device);
      const bool left = within(picture, s.turn_hint_left), right = within(picture, s.turn_hint_right);
      // Turning the avatar is one drag of the mouse, so the two trigger hints become one between them.
      if (left || right) {
        const Glyph& trigger = kGlyphs[left ? 4 : 5];
        want = device == Device::kMouse ? (left ? "Mouse_Drag.png" : "Blank.png") : GlyphFor(trigger, device);
      } else if (path == "Mouse_Drag.png" || path == "Blank.png") {
        break;
      }
      if (path != want) xui::SetImagePath(picture, want);
      break;
    }
  }
  if (s.picture_glow) {
    // The light behind Take Picture has RB's shape; it waits above the screen while a key is shown there.
    static uint32_t element = 0;
    static float home = 0;
    const float x = xui::ReadFloat(s.picture_glow + xui::kPosition), y = xui::ReadFloat(s.picture_glow + xui::kPosition + 4);
    if (element != s.picture_glow) element = s.picture_glow, home = y;
    const float want = device == Device::kController ? home : home - 500;
    if (std::fabs(want - y) > 0.5f) xui::SetPosition(s.picture_glow, x, want);
  }
  if (s.turn_hint_left && s.turn_hint_right) {
    // Where the left hint sits in the layout, and between the two for the one mouse hint, clear of the arrows.
    constexpr float kLeftX = 80.0f, kDrop = 14.0f;
    const float x = xui::ReadFloat(s.turn_hint_left + xui::kPosition), y = xui::ReadFloat(s.turn_hint_left + xui::kPosition + 4);
    const float other_x = xui::ReadFloat(s.turn_hint_right + xui::kPosition), other_y = xui::ReadFloat(s.turn_hint_right + xui::kPosition + 4);
    const bool mouse = device == Device::kMouse;
    const float want_x = mouse ? (kLeftX + other_x) / 2 : kLeftX, want_y = mouse ? other_y + kDrop : other_y;
    if (std::fabs(want_x - x) > 0.5f || std::fabs(want_y - y) > 0.5f) xui::SetPosition(s.turn_hint_left, want_x, want_y);
  }
}

// ---- Mouse --------------------------------------------------------------------------------------------------------

const Screen::Button* ButtonAt(const Screen& s, float x, float y) {
  // The last drawn is on top.
  for (auto it = s.buttons.rbegin(); it != s.buttons.rend(); ++it) {
    if (it->at.contains(x, y)) return &*it;
  }
  return nullptr;
}

// Turns a page the way the pad does: from the tile at that edge, one step outward.
void TurnPage(const Screen& s, bool forward) {
  const uint32_t handle = forward ? s.page_right : s.page_left;
  if (!handle || s.buttons.empty()) return;
  const Screen::Button* edge = &s.buttons.front();
  for (const auto& b : s.buttons) {
    if (forward ? b.at.left > edge->at.left + 1 : b.at.left < edge->at.left - 1) edge = &b;
  }
  if (xui::Focused() != edge->element) xui::Focus(edge->element);
  Press(forward ? VirtualKey::kXInputPadDpadRight : VirtualKey::kXInputPadDpadLeft);
}

// The hint under the pointer as the pad button it names, or 0. Each hint reaches to the next one.
uint16_t HintAt(const Screen& s, float x, float y) {
  if (!s.legend) return 0;
  struct Hint {
    float left;
    uint16_t pad;
  };
  std::vector<Hint> hints;
  float top = 0, bottom = 0;
  for (uint32_t c = xui::Read32(s.legend + xui::kFirstChild); c; c = xui::Read32(c + xui::kNext)) {
    const std::string name = xui::Name(c);
    const uint16_t pad = name == "AButton"   ? uint16_t(VirtualKey::kXInputPadA)
                         : name == "BButton" ? uint16_t(VirtualKey::kXInputPadB)
                         : name == "XButton" ? uint16_t(VirtualKey::kXInputPadX)
                         : name == "YButton" ? uint16_t(VirtualKey::kXInputPadY)
                                             : uint16_t(0);
    const uint32_t images = xui::Read32(c + xui::kFirstChild);
    if (!pad || !images || !xui::Shown(images)) continue;
    const Rect at = xui::Bounds(c);
    hints.push_back({at.left, pad});
    top = at.top - 6;
    bottom = at.bottom + 6;
  }
  if (hints.empty() || y < top || y >= bottom) return 0;
  std::sort(hints.begin(), hints.end(), [](const Hint& a, const Hint& b) { return a.left < b.left; });
  constexpr float kLastWidth = 110.0f;
  for (size_t i = 0; i < hints.size(); ++i) {
    const float right = i + 1 < hints.size() ? hints[i + 1].left - 8 : hints[i].left + kLastWidth;
    if (x >= hints[i].left - 12 && x < right) return hints[i].pad;
  }
  return 0;
}

// The height and width sliders: the handle walks toward the pointer while the button is held on the rail.
uint32_t SliderHandle(uint32_t button) {
  uint32_t handle = 0;
  xui::Walk(button, [&](uint32_t e, int) {
    if (xui::Name(e) == "clasp") handle = e;
    return !handle;
  });
  return handle;
}

void Mouse(const Screen& s) {
  static uint32_t dragged_slider = 0;
  static Clock::time_point last_step{};
  static bool turning = false;
  MouseState m;
  {
    std::lock_guard lock(g_mouse_mutex);
    m = g_mouse;
    g_mouse.moved = g_mouse.left_pressed = g_mouse.right_pressed = false;
    g_mouse.wheel = 0;
    g_mouse.drag = 0;
  }
  if (!m.left_down) dragged_slider = 0, turning = false;

  const Screen::Button* over = ButtonAt(s, m.x, m.y);
  const bool aiming = m.left_pressed || (m.moved && !m.left_down);
  if (over && aiming && xui::Focused() != over->element) xui::Focus(over->element);
  if (m.left_pressed) {
    const auto inside = [&](uint32_t e) { return e && xui::Shown(e) && xui::Bounds(e).contains(m.x, m.y); };
    if (over) {
      if (SliderHandle(over->element)) {
        dragged_slider = over->element;
      } else {
        Press(VirtualKey::kXInputPadA);
      }
    } else if (const uint16_t pad = HintAt(s, m.x, m.y)) {
      ae_input::PressPad(pad);
    } else if (s.camera && inside(s.emote_hint)) {
      Press(VirtualKey::kXInputPadLShoulder);
    } else if (s.camera && kTakePicture.contains(m.x, m.y)) {
      Press(VirtualKey::kXInputPadRShoulder);
    } else if (inside(s.page_right) || inside(s.right_strip)) {
      TurnPage(s, true);
    } else if (inside(s.page_left) || inside(s.left_strip)) {
      TurnPage(s, false);
    } else {
      turning = true;
    }
  }
  if (m.right_pressed) Press(VirtualKey::kXInputPadB);
  static int zoom_frames = 0;
  if (m.wheel && s.camera) {
    g_zoom.store(m.wheel > 0 ? -32767 : 32767, std::memory_order_relaxed);
    zoom_frames = 8;
  } else if (m.wheel) {
    TurnPage(s, m.wheel < 0);
  } else if (zoom_frames && !--zoom_frames) {
    g_zoom.store(0, std::memory_order_relaxed);
  }

  if (dragged_slider) {
    if (const uint32_t handle = SliderHandle(dragged_slider)) {
      // The handle glides from stop to stop, so each step waits for the last to land; the stops' spacing is learnt on
      // the way and keeps it from hopping back and forth over the pointer.
      static float last_at = 0, stop_at = 0, spacing = 0;
      static int still = 0;
      const Rect at = xui::Bounds(handle);
      const bool upright = at.right - at.left > at.bottom - at.top;  // the handle lies across its rail
      const float now_at = upright ? (at.top + at.bottom) / 2 : (at.left + at.right) / 2;
      still = std::fabs(now_at - last_at) < 0.3f ? still + 1 : 0;
      last_at = now_at;
      const float off = (upright ? m.y : m.x) - now_at;
      if (still >= 3 && Clock::now() - last_step > std::chrono::milliseconds(90)) {
        if (std::fabs(now_at - stop_at) > 1.0f && std::fabs(now_at - stop_at) < 90.0f) spacing = std::fabs(now_at - stop_at);
        stop_at = now_at;
        if (std::fabs(off) > std::max(9.0f, spacing * 0.6f)) {
          Press(upright ? (off < 0 ? VirtualKey::kXInputPadDpadUp : VirtualKey::kXInputPadDpadDown)
                        : (off < 0 ? VirtualKey::kXInputPadDpadLeft : VirtualKey::kXInputPadDpadRight));
          last_step = Clock::now();
        }
      }
    }
  }

  // The avatar turns with the drag and coasts to a stop over a few frames.
  static float turn = 0;
  turn = turning && m.drag != 0 ? std::clamp(m.drag * 26.0f, -255.0f, 255.0f) : turn * 0.7f;
  g_turn.store(std::fabs(turn) < 24 ? 0 : int(turn), std::memory_order_relaxed);
}

}  // namespace

void NoteDevice(Device device) { g_device.store(device, std::memory_order_relaxed); }
Device CurrentDevice() { return g_device.load(std::memory_order_relaxed); }

void NoteHintRow(uint32_t row, uint32_t kind) {
  g_hint_row.store(row, std::memory_order_relaxed);
  g_hint_kind.store(kind, std::memory_order_relaxed);
}

uint32_t HintText(int slot, uint32_t text) {
  if (ae_search::Get().open()) {
    return slot == 0 ? xui::GuestText("Search") : slot == 1 ? xui::GuestText(CurrentDevice() == Device::kController
                                                    ? "Clear      Up / down: letter    Right: add    Left: delete"
                                                    : "Clear") : xui::GuestText("");
  }
  if (slot == 3 && rex::kernel::xam::GetAvatarCatalogSearchScope() >= 0) return xui::GuestText("Search");
  return text;
}

void TurnTriggers(uint8_t& left, uint8_t& right) {
  const int turn = g_turn.load(std::memory_order_relaxed);
  if (turn < 0) left = uint8_t(std::max<int>(left, -turn));
  if (turn > 0) right = uint8_t(std::max<int>(right, turn));
}

int Zoom() { return g_zoom.load(std::memory_order_relaxed); }

void Tick() {
  const uint32_t focused = xui::Focused();
  if (!focused) return;
  const Screen screen = Gather(xui::Root(focused));
  const Device device = CurrentDevice();
  Layout(screen);
  Hints(screen, device);
  Mouse(screen);

  // The hint row is filled when a page opens; the search hint depends on things that settle after that.
  const int state = (ae_search::Get().open() ? device == Device::kController ? 2000 : 1000 : 0) + rex::kernel::xam::GetAvatarCatalogSearchScope();
  static int shown_state = -2;
  const uint32_t row = g_hint_row.load(std::memory_order_relaxed);
  if (row && state != shown_state) {
    shown_state = state;
    PPCContext ctx = *rex::runtime::current_ppc_context();
    ctx.r1.u32 -= 0x200;
    ctx.r3.u64 = row;
    ctx.r4.u64 = g_hint_kind.load(std::memory_order_relaxed);
    sub_920B10E0(ctx, rex::system::kernel_state()->memory()->virtual_membase());
  }
}

// ---- UI thread ----------------------------------------------------------------------------------------------------

void MouseFeed::Attach(rex::ui::Window* window) {
  window_ = window;
  if (window_) window_->AddInputListener(this, 0);
}

// Window pixels to the scene's 1280x720, which is letterboxed into the window.
void MouseFeed::Place(const rex::ui::MouseEvent& e) {
  const float w = float(window_->GetActualPhysicalWidth()), h = float(window_->GetActualPhysicalHeight());
  if (w <= 0 || h <= 0) return;
  const float scale = std::min(w / kSceneWidth, h / kSceneHeight);
  g_mouse.x = (float(e.x()) - (w - kSceneWidth * scale) / 2) / scale;
  g_mouse.y = (float(e.y()) - (h - kSceneHeight * scale) / 2) / scale;
}

void MouseFeed::OnMouseMove(rex::ui::MouseEvent& e) {
  std::lock_guard lock(g_mouse_mutex);
  const float x = g_mouse.x, y = g_mouse.y;
  Place(e);
  if (x == g_mouse.x && y == g_mouse.y) return;
  g_mouse.moved = true;
  if (g_mouse.left_down) g_mouse.drag += g_mouse.x - x;
  // A nudged desk is not a change of device.
  if (std::fabs(x - g_mouse.x) + std::fabs(y - g_mouse.y) > 1.5f) NoteDevice(Device::kMouse);
}

void MouseFeed::OnMouseDown(rex::ui::MouseEvent& e) {
  NoteDevice(Device::kMouse);
  std::lock_guard lock(g_mouse_mutex);
  Place(e);
  if (e.button() == rex::ui::MouseEvent::Button::kLeft) g_mouse.left_pressed = g_mouse.left_down = true;
  if (e.button() == rex::ui::MouseEvent::Button::kRight) g_mouse.right_pressed = true;
}

void MouseFeed::OnMouseUp(rex::ui::MouseEvent& e) {
  std::lock_guard lock(g_mouse_mutex);
  if (e.button() == rex::ui::MouseEvent::Button::kLeft) g_mouse.left_down = false;
}

void MouseFeed::OnMouseWheel(rex::ui::MouseEvent& e) {
  NoteDevice(Device::kMouse);
  std::lock_guard lock(g_mouse_mutex);
  g_mouse.wheel = e.scroll_y();
}

}  // namespace ae::menu_nav

// The title's captions for the hint row, each as it is about to be set.
void AE_HintRow(PPCRegister& r3, PPCRegister& r4) { ae::menu_nav::NoteHintRow(r3.u32, r4.u32); }
void AE_HintTextA(PPCRegister& r5) { r5.u64 = ae::menu_nav::HintText(0, r5.u32); }
void AE_HintTextB(PPCRegister& r5) { r5.u64 = ae::menu_nav::HintText(1, r5.u32); }
void AE_HintTextX(PPCRegister& r5) { r5.u64 = ae::menu_nav::HintText(2, r5.u32); }
void AE_HintTextY(PPCRegister& r5) { r5.u64 = ae::menu_nav::HintText(3, r5.u32); }
