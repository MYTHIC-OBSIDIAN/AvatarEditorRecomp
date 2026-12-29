// The menus' own artwork: menuart.pack beside the exe, laid over the title's picture packages in memory.
#pragma once

namespace rex::ui {
class Window;
}

namespace ae::menu_art {

// UI thread, once the window exists: the build's pointer instead of the system arrow over the menus.
void InstallCursor(rex::ui::Window* window);

}  // namespace ae::menu_art
