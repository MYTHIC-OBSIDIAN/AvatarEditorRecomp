// Mouse control of the menus, the button hints for the device in hand, and the menus' own layout touches.
#pragma once

#include <cstdint>

#include <rex/ui/window_listener.h>

namespace rex::ui {
class Window;
}

namespace ae::menu_nav {

enum class Device { kController, kKeyboard, kMouse };

// Any thread: what the player last used. The hints follow it.
void NoteDevice(Device device);
Device CurrentDevice();

// Guest thread, once a frame: applies the mouse, the hints and the layout to the menu on screen.
void Tick();

// The hint row's captions; slot 0 A, 1 B, 2 X, 3 Y. text is the title's own, the answer what to show.
uint32_t HintText(int slot, uint32_t text);
// The hint row object and page kind the title last filled it with, to have it filled again.
void NoteHintRow(uint32_t row, uint32_t kind);

// How hard the dragging mouse holds the triggers that turn the avatar, 0-255.
void TurnTriggers(uint8_t& left, uint8_t& right);
int Zoom();  // the wheel on the booth's camera page, as the left stick's height; 0 when it is still

// UI thread.
class MouseFeed : public rex::ui::WindowInputListener {
 public:
  void Attach(rex::ui::Window* window);

 private:
  void OnMouseDown(rex::ui::MouseEvent& e) override;
  void OnMouseMove(rex::ui::MouseEvent& e) override;
  void OnMouseUp(rex::ui::MouseEvent& e) override;
  void OnMouseWheel(rex::ui::MouseEvent& e) override;
  void Place(const rex::ui::MouseEvent& e);

  rex::ui::Window* window_ = nullptr;
};

}  // namespace ae::menu_nav
