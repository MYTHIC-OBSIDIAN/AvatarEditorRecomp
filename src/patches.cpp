// Guest-side patches for running outside the console environment.

#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>
#include <string>

#include "generated/ae/ae_init.h"
#include "kernel/xam/avatars/closet.h"
#include "kernel/xam/marketplace.h"
#include "menu_music.h"

#include <rex/cvar.h>
#include <rex/kernel/xam/avatar_search.h>
#include <rex/kernel/xam/tile_icon.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/types.h>

// The save flow polls a GamerPicManager op that isn't available offline;
// r3 == 0 doubles as the idle result.
bool AE_GuardNullOpActive(PPCRegister& r3) {
  return r3.u32 == 0;
}

// Guest memory access for the marketplace hooks.
namespace {

std::string MktGuestAnsi(uint32_t addr, size_t cap = 96) {
  const auto* p = rex::system::kernel_memory()->TranslateVirtual<const char*>(addr);
  if (!p) return "?";
  std::string s;
  for (size_t i = 0; i < cap && p[i]; ++i) s.push_back(p[i]);
  return s;
}

uint32_t MktGuestU32(uint32_t addr) {
  const auto* p = rex::system::kernel_memory()->TranslateVirtual<const rex::be<uint32_t>*>(addr);
  return p ? p->get() : 0xDEADBEEFu;
}

// A guest address that is safe to follow. Anything outside the mapped ranges
// is junk the guest is about to fault on, and reading it here would take the
// host down first.
bool MktPlausible(uint32_t addr) {
  return (addr >= 0x82000000u && addr < 0xA0000000u) ||
         (addr >= 0x40000000u && addr < 0x60000000u);
}

void MktGuestWriteU32(uint32_t addr, uint32_t value) {
  auto* p = rex::system::kernel_memory()->TranslateVirtual<rex::be<uint32_t>*>(addr);
  if (p) *p = value;
}

}  // namespace

// The main menu: creator, closet, store, save and exit, awards, photo booth, start over, and an empty eighth slot.
constexpr uint32_t kMainMenuVtable = 0x9201037Cu;
// The slots shown, four to a row: features, style and awards over photo booth, new avatar and save and exit. Slot 7 has
// no button and leaves the first row's last place empty.
constexpr int32_t kMenuSlots[] = {0, 1, 4, 7, 5, 6, 3};

// Change My Style and its Accessories page show a tile only for what there is something of. Grid channels as in
// xam_avatar.cpp's kChannelMap; the outfits page and an accessories page with anything on it always stay.
constexpr uint32_t kStyleVtable = 0x9200F48Cu, kAccessoryVtable = 0x9200F0D0u;
constexpr int kAccessories = -1, kOutfits = -2;
constexpr int kStyleChannels[] = {13, 16, kAccessories, 22, 14, 15, 23, kOutfits};
constexpr int kAccessoryChannels[] = {18, 19, 17, 21, 20};

bool HasTile(int channel) {
  constexpr uint32_t kAvatarBody = 0x922E5FA8u;  // 0 male, 1 female
  const uint32_t body = MktGuestU32(kAvatarBody) == 1 ? 2u : 1u;
  if (channel == kOutfits) return true;
  if (channel != kAccessories) return rex::kernel::xam::WardrobeHasChannel(channel, body);
  for (int each : kAccessoryChannels) {
    if (rex::kernel::xam::WardrobeHasChannel(each, body)) return true;
  }
  return false;
}

template <size_t N>
uint32_t CountTiles(const int (&channels)[N]) {
  uint32_t count = 0;
  for (int channel : channels) count += HasTile(channel);
  return count;
}

// The slot of the index-th tile on show; past the last, one the menu's own bounds check turns away.
template <size_t N>
int64_t TileSlot(const int (&channels)[N], int32_t index) {
  if (index < 0) return index;
  for (size_t slot = 0; slot < N; ++slot) {
    if (HasTile(channels[slot]) && index-- == 0) return int64_t(slot);
  }
  return int64_t(N);
}

bool AE_MenuButtonCount(PPCRegister& r3) {
  const uint32_t vtable = r3.u32 ? MktGuestU32(r3.u32) : 0;
  if (vtable == kMainMenuVtable) {
    r3.u64 = std::size(kMenuSlots);
  } else if (vtable == kStyleVtable) {
    r3.u64 = CountTiles(kStyleChannels);
  } else {
    return false;
  }
  return true;
}

bool AE_AccessoryCount(PPCRegister& r3) {
  if (!r3.u32 || MktGuestU32(r3.u32) != kAccessoryVtable) return false;
  r3.u64 = CountTiles(kAccessoryChannels);
  return true;
}

void AE_StyleButtonAt(PPCRegister& r4) { r4.s64 = TileSlot(kStyleChannels, r4.s32); }
void AE_AccessoryButtonAt(PPCRegister& r4) { r4.s64 = TileSlot(kAccessoryChannels, r4.s32); }

// Past the last slot the menu's own bounds check answers with no button. The search below follows every answer, so it
// gets the first button, which it has already looked at, in place of the gap.
bool g_searching_menu = false;
void AE_MenuButtonAt(PPCRegister& r4) {
  if (r4.s32 >= 0) r4.s64 = r4.s32 < int32_t(std::size(kMenuSlots)) ? kMenuSlots[r4.s32] : 7;
  if (g_searching_menu && r4.s32 == 7) r4.s64 = 0;
}

// sub_920ED918(navigator, page) goes back to the main menu with the button for that page picked, as after a gamer
// picture is saved.
REX_EXTERN(__imp__sub_920ED918);
REX_HOOK_RAW(sub_920ED918) {
  g_searching_menu = true;
  __imp__sub_920ED918(ctx, base);
  g_searching_menu = false;
}

// sub_920B10E0 picks the button legend's four captions; the fourth is Y. Caption 260 is "Avatar Marketplace" and 235
// the empty one, which hides its glyph as well.
void AE_LegendCaptions(PPCRegister& r25) {
  constexpr uint32_t kMarketplace = 260, kNone = 235;
  if (r25.u32 == kMarketplace) r25.u64 = kNone;
}

// sub_920D4970: the item-metadata fetch state machine. Its first argument is
// the fetcher object taken from the registry's own first field, and state 0
// calls straight through that object's vtable+8.
// The fetchers seen so far, by request name: a fetcher caches its last result
// (state 2 at +12) and answers a repeat of the same name and dims from it, so
// a re-entered page never asks the server again. Resetting the state makes it.
static std::mutex g_mkt_fetcher_mu;
static std::map<std::string, uint32_t> g_mkt_fetchers;

void MktResetFetchers(const char* prefix) {
  std::lock_guard<std::mutex> lock(g_mkt_fetcher_mu);
  for (const auto& [name, fetcher] : g_mkt_fetchers) {
    if (name.compare(0, std::strlen(prefix), prefix) != 0 || !MktPlausible(fetcher)) continue;
    if (MktGuestU32(fetcher + 12) == 1) continue;  // in flight, leave it
    MktGuestWriteU32(fetcher + 12, 0);
    REXKRNL_DEBUG("[xuisearch] fetcher '{}' reset", name);
  }
}

void AE_MktItemFetch(PPCRegister& r3, PPCRegister& r4) {
  const uint32_t fetcher = r3.u32;
  if (MktPlausible(fetcher) && MktPlausible(r4.u32)) {
    std::lock_guard<std::mutex> lock(g_mkt_fetcher_mu);
    g_mkt_fetchers[MktGuestAnsi(r4.u32, 96)] = fetcher;
  }
}

// The FindGameOffers formatter (sub_922042D8) is the store's only nine-
// argument printf: its sixth vararg, the RatingIds tail, goes in the first
// stack slot. The title stores the significant word at slot+0 (0x54), but
// the host CRT shim reads the slot as a be<u64> and truncates, taking the
// word at 0x58 - whatever the UI code last left there, usually an eased
// float that then gets chased as a string pointer. Mirror the word into the
// low half before the call so both conventions read the same pointer.
void AE_MktRatingArgFix(PPCRegister& r1) {
  MktGuestWriteU32(r1.u32 + 0x58, MktGuestU32(r1.u32 + 0x54));
}

// The purchase-history manager lives at unk_945065F0; the class is shared
// with other resource managers, so both hooks leave those alone.
constexpr uint32_t kMktOwnershipObject = 0x945065F0u;

bool AE_MktOwnStatus(PPCRegister& r3) {
  if (r3.u32 != kMktOwnershipObject) {
    return false;
  }
  r3.u32 = 0;  // S_OK: the history is complete as far as the store is concerned
  return true;
}

bool AE_MktOwnContains(PPCRegister& r3, PPCRegister& r4) {
  if (r3.u32 != kMktOwnershipObject) {
    return false;
  }
  // Owned means installed: the closet holds it, whether it came with the
  // closet or was bought below.
  const auto* id =
      rex::system::kernel_memory()->TranslateVirtual<const rex::avatars::AssetId*>(r4.u32);
  r3.u32 = id && rex::avatars::GetCloset().Find(*id) != nullptr ? 1u : 0u;
  return true;
}

// The Purchase button. The overlay it used to open was a system UI, so the
// sale completes here: the tile's item (its 216-byte record starts with the
// id at +704) is downloaded into the closet and the generation word is bumped
// so every tile re-asks whether it is owned.
void AE_MktPurchase(PPCRegister& r3) {
  const uint32_t tile = r3.u32;
  const auto* id =
      rex::system::kernel_memory()->TranslateVirtual<const rex::avatars::AssetId*>(tile + 704);
  if (!id || id->is_zero()) {
    return;
  }
  if (rex::avatars::GetCloset().Find(*id)) {
    REXKRNL_INFO("[mkt-buy] {} is already in the closet", id->to_string());
    return;
  }
  if (!rex::kernel::xam::MarketplaceInstallItem(*id)) {
    REXKRNL_WARN("[mkt-buy] {} could not be downloaded from the marketplace server",
                 id->to_string());
    return;
  }
  MktGuestWriteU32(0x9452E398u, MktGuestU32(0x9452E398u) + 1u);
  // The console raised XN_LIVE_CONTENT_INSTALLED when a download landed; the
  // editor re-enumerates its assets on it (sub_920B8C40), so the wardrobe updates.
  REX_KERNEL_STATE()->BroadcastNotification(0x02000007u, 0);
  REXKRNL_INFO("[mkt-buy] {} bought and installed (tile {:#x})", id->to_string(), tile);
}

// Seeds the store's item generation word (App+0x2248508) so tiles leave
// their busy state and try the hovered item on through sub_920DEB08.
void AE_MktHoverTryOn(PPCRegister& r3) {
  static std::atomic<bool> seeded{false};
  if (seeded.exchange(true)) {
    return;
  }
  MktGuestWriteU32(0x9452E398u, 1u);
  REXKRNL_DEBUG("[mkt-wear] hover try-on enabled (generation seeded) tile={:#x}", r3.u32);
}

bool AE_MktNoParentalGate(PPCRegister& r3) {
  r3.u32 = 0;  // not restricted
  return true;
}

// Grid tiles need the 128px icon; the awards highlight box draws at native
// size and only has room for 64px.
void AE_TileSizeHint(PPCRegister& r3) {
  auto* mem = rex::system::kernel_memory();
  const auto* p = mem->TranslateVirtual<const uint8_t*>(r3.u32 - 36);
  if (!p) {
    return;
  }
  char name[8] = {};
  for (int i = 0; i < 7; i++) {
    const uint8_t hi = p[i * 2], lo = p[i * 2 + 1];
    if (hi || lo < 0x20 || lo >= 0x7F) {
      break;
    }
    name[i] = char(lo);
  }
  rex::kernel::xam::SetTileSizeHint(std::strncmp(name, "PREVIEW", 7) == 0 ? 128u : 64u);
}

// The 16KB icon buffer is too small for 128px PNGs; the type 15 path
// already uses 64KB.
void AE_TileBufferSize(PPCRegister& r11) {
  if (r11.u32 == 0x4000) {
    r11.u32 = 0x10000;
  }
}

// The Y button outside the photo booth: both handlers only ever open the store.
REX_HOOK_RAW(sub_920CC700) { ctx.r3.u64 = 0; }
REX_HOOK_RAW(sub_920CF8E8) { ctx.r3.u64 = 0; }

// sub_920A6BD0(tunes, fade) picks which set of tunes the title plays next. Set 3 is the piece Save and Exit ends on, so
// the pack's own music makes way for it.
REX_EXTERN(__imp__sub_920A6BD0);
REX_HOOK_RAW(sub_920A6BD0) {
  if (ctx.r3.u32 == 3) ae::menu_music::FadeOut();
  __imp__sub_920A6BD0(ctx, base);
}

// sub_920AF358(texture, out) makes the lilac copy the item strips beside a page are drawn from. The strips are faded
// already, so they show the item's own colours: the same texture, held once more for its new owner.
REX_HOOK_RAW(sub_920AF358) {
  auto* memory = rex::system::kernel_memory();
  const uint32_t texture = ctx.r3.u32, out = ctx.r4.u32;
  if (texture) {
    // D3DResource's reference count, the big-endian word at +4 that its AddRef and Release work on.
    auto* count = reinterpret_cast<std::atomic<uint32_t>*>(memory->TranslateVirtual<uint8_t*>(texture + 4));
    uint32_t seen = count->load();
    while (!count->compare_exchange_weak(seen, __builtin_bswap32(__builtin_bswap32(seen) + 1))) {
    }
  }
  *memory->TranslateVirtual<rex::be<uint32_t>*>(out) = texture;
  ctx.r3.u64 = 0;
}

// sub_920B4690(texture, ...) turns a finished pose or backdrop tile into a PNG on a worker. Leaving the gamer picture
// page while tiles are still being made clears the texture under it, so the worker gets a failure and moves on.
REX_EXTERN(__imp__sub_920B4690);
REX_HOOK_RAW(sub_920B4690) {
  if (!ctx.r3.u32) {
    ctx.r3.s64 = int32_t(0x80004005u);
    return;
  }
  __imp__sub_920B4690(ctx, base);
}

// sub_92210030(catalog, id, categories) says whether an item is still to be had; My Outfits leaves out an outfit with
// one that is not. The console's own clothes are kept off the lists but every avatar can wear them, so they count.
REX_EXTERN(__imp__sub_92210030);
REX_HOOK_RAW(sub_92210030) {
  const auto* id = rex::system::kernel_memory()->TranslateVirtual<const rex::avatars::AssetId*>(ctx.r4.u32);
  if (id && rex::avatars::IsStockPackId(*id)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_92210030(ctx, base);
}
