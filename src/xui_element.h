// The title's XUI elements read and moved from the host. Everything here runs on the guest thread that owns the menus,
// from the once-a-frame Swap hook.
#pragma once

#include <cstdint>
#include <string>

namespace ae::xui {

// Offsets inside a guest element object, from the accessors at 0x92167A00 on.
enum Field : uint32_t {
  kHandle = 0, kId = 4, kFirstChild = 8, kNext = 16, kParent = 24, kWidth = 28, kHeight = 32, kOpacity = 36,
  kPosition = 40, kScale = 52, kFlags = 180,
};
constexpr uint32_t kVisible = 1u;

struct Rect {
  float left = 0, top = 0, right = 0, bottom = 0;
  bool contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
  float area() const { return (right - left) * (bottom - top); }
};

uint32_t Read32(uint32_t ea);  // 0 for anything that is not mapped guest memory
float ReadFloat(uint32_t ea);
void WriteFloat(uint32_t ea, float value);

uint32_t FromHandle(uint32_t handle);
std::string Name(uint32_t element);
// Focused element of the pad the keyboard and mouse stand in for, or 0.
uint32_t Focused();
bool CanFocus(uint32_t element);
void Focus(uint32_t element);
uint32_t Root(uint32_t element);
// Shown all the way up to the root.
bool Shown(uint32_t element);
// Where it is drawn, in the 1280x720 the scenes are laid out in.
Rect Bounds(uint32_t element);
void SetPosition(uint32_t element, float x, float y);

// A picture element's file, empty when the element is not a picture; the setter takes a name the pack or title has.
std::string ImagePath(uint32_t element);
void SetImagePath(uint32_t element, const std::string& path);

// Text alignment and wrapping bits of a text presenter.
uint32_t TextStyle(uint32_t presenter);
void SetTextStyle(uint32_t presenter, uint32_t style);

// A UTF-16 copy of the text in guest memory that stays valid for good, one per distinct text.
uint32_t GuestText(const std::string& text);

template <typename Visit>  // bool Visit(element, depth); false skips the children
void Walk(uint32_t element, Visit&& visit, int depth = 0) {
  if (!element || depth > 48 || !visit(element, depth)) return;
  int guard = 0;
  for (uint32_t child = Read32(element + kFirstChild); child && guard < 512; child = Read32(child + kNext), ++guard) {
    Walk(child, visit, depth + 1);
  }
}

}  // namespace ae::xui
