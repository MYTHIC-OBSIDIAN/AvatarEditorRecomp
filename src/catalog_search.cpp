// catalog_search.cpp: the item finder's input side. See the header.
#include "catalog_search.h"

#include <atomic>
#include <cstdio>
#include <vector>

#include <rex/kernel/xam/avatar_search.h>
#include "kernel/xam/marketplace.h"
#include <rex/logging.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/windowed_app_context.h>

#include "menu_nav.h"
#include "search_state.h"

namespace ae_search {

namespace {
// Above the ImGui drawer and the input drivers, which register low.
constexpr size_t kTopmost = ~size_t(0);
constexpr size_t kMaxQuery = 96;
std::atomic<int> g_store_page{0};
std::atomic<bool> g_games_reload{false};
}  // namespace

void SetStorePage(StorePage page) { g_store_page.store(int(page), std::memory_order_relaxed); }
StorePage CurrentStorePage() { return StorePage(g_store_page.load(std::memory_order_relaxed)); }
bool ConsumeGamesReloadRequest() { return g_games_reload.exchange(false); }

Controller& Get() {
  static Controller controller;
  return controller;
}

void Controller::Attach(rex::ui::Window* window) {
  window_ = window;
  if (window_) {
    window_->AddInputListener(this, kTopmost);
  }
}

void Controller::Detach() {
  if (window_) {
    if (open_) {
      window_->SetTextInputActive(false);
    }
    window_->RemoveInputListener(this);
    window_ = nullptr;
  }
  open_ = false;
}

// The heading line: query and match count, then a few names for the strip.
void Controller::Push() {
  std::vector<std::string> lines;
  // The game list lives on the server, so there is no local match list.
  if (!query_.empty() && store_mode_) {
    // The server counts store matches; nothing to show until it has answered.
    const int total = rex::kernel::xam::MarketplaceFilterMatches();
    if (applied_ && total >= 0) {
      char head[64];
      std::snprintf(head, sizeof(head), "%d match%s", total, total == 1 ? "" : "es");
      lines.emplace_back(head);
    }
  } else if (!query_.empty()) {
    std::vector<rex::kernel::xam::AvatarCatalogMatch> matches;
    const uint32_t total = rex::kernel::xam::QueryAvatarCatalog(query_, 8, matches);
    char head[64];
    std::snprintf(head, sizeof(head), "%u match%s", total, total == 1 ? "" : "es");
    lines.emplace_back(head);
    for (auto& m : matches) {
      lines.emplace_back(m.from_closet ? m.name + "  (closet)" : m.name);
    }
    if (total > matches.size()) {
      lines.emplace_back("...");
    }
  }
  std::vector<const char*> line_ptrs;
  line_ptrs.reserve(lines.size());
  for (const auto& s : lines) line_ptrs.push_back(s.c_str());
  const std::string shown = letter_ ? query_ + "[" + letter_ + "]" : query_;
  SetSearchOverlay(open_, open_ ? shown.c_str() : query_.c_str(), line_ptrs.data(), int(line_ptrs.size()));
}

void Controller::Toggle() {
  // A catalog grid or a store page can be searched; elsewhere the key does
  // nothing. A store page filters on the server, a grid in the local catalog.
  if (!open_) {
    const StorePage page = CurrentStorePage();
    const bool items = rex::kernel::xam::GetAvatarCatalogSearchScope() >= 0;
    if (!items && page == StorePage::kNone) {
      return;
    }
    store_mode_ = page != StorePage::kNone;
    games_list_ = page == StorePage::kGamesList;
  }
  open_ = !open_;
  letter_ = 0;
  // The title tick clears an applied filter when the user leaves the page it
  // was applied in; pick that up here.
  const bool live =
      store_mode_ ? !(games_list_ ? rex::kernel::xam::MarketplaceGamesFilter()
                                  : rex::kernel::xam::MarketplaceItemFilter()).empty()
                  : !rex::kernel::xam::GetAvatarCatalogSearch().empty();
  if (applied_ && !live) {
    applied_ = false;
  }
  // A fresh box, unless a filter is live: then it opens prefilled for editing.
  if (open_ && !applied_) {
    query_.clear();
  }
  if (window_) {
    window_->SetTextInputActive(open_);
  }
  Push();
}

// Enter arms the filter and asks the tick for the rebuild that re-populates
// the page. An empty query, or Esc, clears.
void Controller::Apply(bool clear) {
  if (clear) {
    query_.clear();
  }
  const bool arming = !query_.empty();
  if (arming && !store_mode_) {
    // Nothing to show for it: the box stays open to be put right.
    std::vector<rex::kernel::xam::AvatarCatalogMatch> matches;
    if (!rex::kernel::xam::QueryAvatarCatalog(query_, 1, matches)) {
      Push();
      return;
    }
  }
  const bool was_armed = applied_;
  applied_ = arming;
  SetSearchApplied(arming);
  if (store_mode_) {
    if (games_list_) {
      rex::kernel::xam::SetMarketplaceGamesFilter(query_);
    } else {
      rex::kernel::xam::SetMarketplaceItemFilter(query_);
    }
    if (arming || was_armed) {
      g_games_reload.store(true);
    }
  } else {
    rex::kernel::xam::SetAvatarCatalogSearch(query_);
    if (arming || was_armed) {
      RequestCatalogRebuild();
    }
  }
  open_ = false;
  if (window_) {
    window_->SetTextInputActive(false);
  }
  Push();
}

bool Controller::TakePad(uint16_t pad_vk, bool down, bool repeat) {
  using rex::ui::VirtualKey;
  if (!window_ || !down) return false;
  const bool opens = pad_vk == uint16_t(VirtualKey::kXInputPadY) && rex::kernel::xam::GetAvatarCatalogSearchScope() >= 0;
  if (!open_ && !opens) return false;
  // Only the letters repeat: a held Y or F would open and shut the box over and over.
  if (!repeat || pad_vk >= uint16_t(VirtualKey::kXInputPadDpadUp)) window_->app_context().CallInUIThread([this, pad_vk] { Spell(pad_vk); });
  return true;
}

// UI thread. The box itself, and spelling with a pad while it is open.
void Controller::Spell(uint16_t pad_vk) {
  using rex::ui::VirtualKey;
  static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -'";
  constexpr int kCount = int(sizeof(kLetters)) - 1;
  if (!open_) {
    Toggle();
    if (open_ && ae::menu_nav::CurrentDevice() == ae::menu_nav::Device::kController) letter_ = 'A';
    opening_ = ae::menu_nav::CurrentDevice() == ae::menu_nav::Device::kKeyboard;
    Push();
    return;
  }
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
      if (letter_ && query_.size() < kMaxQuery) query_.push_back(letter_);
      break;
    case VirtualKey::kXInputPadDpadLeft:
    case VirtualKey::kXInputPadLThumbLeft:
      if (!query_.empty()) query_.pop_back();
      break;
    case VirtualKey::kXInputPadA:
      // The letter being chosen counts, so a word ends without an extra press.
      if (letter_ && query_.size() < kMaxQuery) query_.push_back(letter_);
      letter_ = 0;
      Apply(false);
      return;
    case VirtualKey::kXInputPadB:
    case VirtualKey::kXInputPadY:
      letter_ = 0;
      Apply(true);
      return;
    default:
      return;
  }
  Push();
}

void Controller::OnKeyDown(rex::ui::KeyEvent& e) {
  using rex::ui::VirtualKey;
  if (!open_) return;
  letter_ = 0;
  switch (e.virtual_key()) {
    case VirtualKey::kReturn:
      Apply(false);
      break;
    case VirtualKey::kEscape:
      Apply(true);
      break;
    case VirtualKey::kBack:
      if (!query_.empty()) {
        query_.pop_back();
        Push();
      }
      break;
    default:
      break;
  }
  // Whatever it was, it was typing: nothing below gets to treat it as a pad.
  e.set_handled(true);
}

// Left unhandled, so the pad drivers learn of the release.
void Controller::OnKeyUp(rex::ui::KeyEvent&) { opening_ = false; }

void Controller::OnKeyChar(rex::ui::KeyEvent& e) {
  if (!open_) {
    return;
  }
  const uint32_t ch = uint32_t(e.virtual_key());  // the codepoint rides here
  if (!opening_ && ch >= 0x20 && ch < 0x7F && query_.size() < kMaxQuery) {
    query_.push_back(char(ch));
    Push();
  }
  e.set_handled(true);
}

}  // namespace ae_search
