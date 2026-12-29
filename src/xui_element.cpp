#include "xui_element.h"

#include <algorithm>
#include <cstring>
#include <map>

#include "generated/ae/ae_init.h"

#include <rex/hook.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/system/xmemory.h>

namespace ae::xui {
namespace {

rex::memory::Memory* Mem() { return rex::system::kernel_memory(); }

uint8_t* Base() {
  static uint8_t* base = rex::system::kernel_state()->memory()->virtual_membase();
  return base;
}

// Guest scratch for the out-parameters of the calls below.
uint32_t Scratch() {
  static const uint32_t ea = Mem()->SystemHeapAlloc(256);
  return ea;
}

uint32_t ScratchWord(uint32_t ea) { return Mem()->TranslateVirtual<const rex::be<uint32_t>*>(ea)->get(); }

float AsFloat(uint32_t bits) {
  float out;
  std::memcpy(&out, &bits, 4);
  return out;
}

std::string ReadText(uint32_t ea) {
  std::string out;
  if (ea < 0x10000) return out;
  const auto* wide = Mem()->TranslateVirtual<const rex::be<uint16_t>*>(ea);
  for (int i = 0; wide && i < 120 && wide[i].get(); ++i) out.push_back(wide[i].get() < 128 ? char(wide[i].get()) : '?');
  return out;
}

template <typename Setup>
uint32_t Call(PPCFunc* function, Setup&& setup) {
  PPCContext ctx = *rex::runtime::current_ppc_context();
  ctx.r1.u32 -= 0x200;
  setup(ctx);
  function(ctx, Base());
  return ctx.r3.u32;
}

}  // namespace

uint32_t Read32(uint32_t ea) {
  if (ea < 0x10000) return 0;
  // Elements live in the title's heaps and image; anything else in these fields is not a pointer.
  if (!((ea >= 0x40000000u && ea < 0x60000000u) || (ea >= 0x82000000u && ea < 0xA0000000u))) return 0;
  const auto* p = Mem()->TranslateVirtual<const rex::be<uint32_t>*>(ea);
  return p ? p->get() : 0;
}

float ReadFloat(uint32_t ea) { return AsFloat(Read32(ea)); }

void WriteFloat(uint32_t ea, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, 4);
  *Mem()->TranslateVirtual<rex::be<uint32_t>*>(ea) = bits;
}

uint32_t FromHandle(uint32_t handle) {
  if (!handle) return 0;
  return Call(sub_92166F00, [&](PPCContext& c) { c.r3.u64 = handle; });
}

std::string Name(uint32_t element) { return ReadText(Read32(element + kId)); }

// The focus is either one for every user (255) or one per pad. Setting the kind that is not in use drops the other, and
// the menu answers that by going back to its first tile.
static uint32_t FocusUser() {
  for (uint32_t user : {255u, 0u, 1u, 2u, 3u}) {
    if (Call(sub_921670C8, [&](PPCContext& c) { c.r3.u64 = user; })) return user;
  }
  return 255u;
}

uint32_t Focused() {
  const uint32_t user = FocusUser();
  return FromHandle(Call(sub_921670C8, [&](PPCContext& c) { c.r3.u64 = user; }));
}

bool CanFocus(uint32_t element) {
  const uint32_t out = Scratch();
  *Mem()->TranslateVirtual<uint32_t*>(out) = 0;
  const uint32_t result = Call(sub_9216A6C8, [&](PPCContext& c) {
    c.r3.u64 = Read32(element + kHandle);
    c.r4.u64 = out;
  });
  return int32_t(result) >= 0 && ScratchWord(out);
}

void Focus(uint32_t element) {
  const uint32_t user = FocusUser();
  Call(sub_9216EC18, [&](PPCContext& c) {
    c.r3.u64 = Read32(element + kHandle);
    c.r4.u64 = user;
  });
}

uint32_t Root(uint32_t element) {
  for (int guard = 0; guard < 64; ++guard) {
    const uint32_t parent = Read32(element + kParent);
    if (!parent) break;
    element = parent;
  }
  return element;
}

bool Shown(uint32_t element) {
  for (int guard = 0; element && guard < 64; element = Read32(element + kParent), ++guard) {
    if (!(Read32(element + kFlags) & kVisible) || ReadFloat(element + kOpacity) < 0.05f) return false;
  }
  return true;
}

Rect Bounds(uint32_t element) {
  const uint32_t matrix = Scratch() + 64;
  Call(sub_92180D68, [&](PPCContext& c) {
    c.r3.u64 = element;
    c.r4.u64 = matrix;
  });
  float m[16];
  for (int i = 0; i < 16; ++i) m[i] = AsFloat(ScratchWord(matrix + uint32_t(i) * 4));
  const float w = ReadFloat(element + kWidth), h = ReadFloat(element + kHeight);
  Rect r{1e9f, 1e9f, -1e9f, -1e9f};
  for (int corner = 0; corner < 4; ++corner) {
    const float x = corner & 1 ? w : 0.0f, y = corner & 2 ? h : 0.0f;
    float d = x * m[3] + y * m[7] + m[15];
    if (d < 1e-4f && d > -1e-4f) d = 1.0f;
    const float px = (x * m[0] + y * m[4] + m[12]) / d, py = (x * m[1] + y * m[5] + m[13]) / d;
    r = {std::min(r.left, px), std::min(r.top, py), std::max(r.right, px), std::max(r.bottom, py)};
  }
  return r;
}

void SetPosition(uint32_t element, float x, float y) {
  const uint32_t v = Scratch();
  WriteFloat(v, x);
  WriteFloat(v + 4, y);
  WriteFloat(v + 8, ReadFloat(element + kPosition + 8));
  Call(sub_92184698, [&](PPCContext& c) {
    c.r3.u64 = element;
    c.r4.u64 = v;
  });
}

std::string ImagePath(uint32_t element) {
  constexpr uint32_t kImageClass = 0x9457EA1Cu;
  const uint32_t out = Scratch();
  *Mem()->TranslateVirtual<uint32_t*>(out) = 0;
  Call(sub_92158990, [&](PPCContext& c) {
    c.r3.u64 = Read32(element + kHandle);
    c.r4.u64 = Read32(kImageClass);
    c.r5.u64 = out;
  });
  const uint32_t object = ScratchWord(out);
  return object ? ReadText(Read32(object + 4)) : std::string();
}

void SetImagePath(uint32_t element, const std::string& path) {
  Call(sub_9216BF18, [&](PPCContext& c) {
    c.r3.u64 = Read32(element + kHandle);
    c.r4.u64 = GuestText(path);
  });
}

uint32_t TextStyle(uint32_t presenter) {
  return Call(sub_9216B268, [&](PPCContext& c) { c.r3.u64 = Read32(presenter + kHandle); });
}

void SetTextStyle(uint32_t presenter, uint32_t style) {
  Call(sub_9216B200, [&](PPCContext& c) {
    c.r3.u64 = Read32(presenter + kHandle);
    c.r4.u64 = style;
  });
}

uint32_t GuestText(const std::string& text) {
  static std::map<std::string, uint32_t> texts;
  auto it = texts.find(text);
  if (it != texts.end()) return it->second;
  const uint32_t ea = Mem()->SystemHeapAlloc(uint32_t(text.size() + 1) * 2);
  auto* wide = Mem()->TranslateVirtual<rex::be<uint16_t>*>(ea);
  for (size_t i = 0; i < text.size(); ++i) wide[i] = uint8_t(text[i]);
  wide[text.size()] = 0;
  return texts[text] = ea;
}

}  // namespace ae::xui
