// catalog_search.h: the item finder's input side, opened with Y on the pad or
// its key. Typed text becomes the catalog filter and the heading's status
// line; while the box is open the listener sits topmost so keys never reach
// the pad drivers. A pad spells letter by letter: up and down pick one, right
// adds it, left takes one back, A applies and B clears.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

namespace ae_search {

class Controller : public rex::ui::WindowInputListener {
 public:
  // Registers on the window above every other listener.
  void Attach(rex::ui::Window* window);
  void Detach();

  bool open() const { return open_; }
  // A pad press on its way to the title; true when the finder used it. Any thread.
  bool TakePad(uint16_t pad_vk, bool down, bool repeat);
  // Re-post the overlay; the tick calls it when a store match count arrives.
  void Refresh() { Push(); }

  void OnKeyDown(rex::ui::KeyEvent& e) override;
  void OnKeyUp(rex::ui::KeyEvent& e) override;
  void OnKeyChar(rex::ui::KeyEvent& e) override;

 private:
  void Toggle();
  void Apply(bool clear);
  void Push();
  void Spell(uint16_t pad_vk);

  rex::ui::Window* window_ = nullptr;
  std::atomic<bool> open_{false};
  bool opening_ = false;  // the key that opened the box is still held
  char letter_ = 0;  // the one a pad is choosing, 0 while a keyboard types
  bool applied_ = false;
  bool store_mode_ = false;  // the box was opened on a store page
  bool games_list_ = false;  // ...and that page is the Game Styles list
  std::string query_;
};

Controller& Get();

// The open store page, reported per frame by the title tick: the Game Styles
// list filters through FindGames, an item page through FindGameOffers, and
// Enter has the tick re-enter the page so the list is fetched again.
enum class StorePage { kNone, kGamesList, kItems };
void SetStorePage(StorePage page);
StorePage CurrentStorePage();
bool ConsumeGamesReloadRequest();

}  // namespace ae_search
