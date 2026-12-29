// The name box for saved outfits: the title's XamShowKeyboardUI drawn to match the menus, for keyboard, mouse and pad.
#pragma once

#include <cstdint>

struct ImFont;
struct ImFontAtlas;
struct ImGuiStyle;

namespace rex::ui {
class Window;
}

namespace ae::text_entry {

// UI thread. The window the box takes its input from.
void Attach(rex::ui::Window* window);
// The menu's typeface and colours for everything drawn over it, the SDK's own panels included.
void AddFonts(ImFontAtlas* atlas);
void SetStyle(ImGuiStyle& style);
ImFont* Font();  // while a frame is being drawn

// A pad press on its way to the title; true when an open box used it. Any thread.
bool TakePad(uint16_t pad_vk, bool down, bool repeat);

}  // namespace ae::text_entry
