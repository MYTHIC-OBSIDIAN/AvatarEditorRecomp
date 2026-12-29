// The menus' own artwork: menuart.pack beside the exe, laid over the title's picture packages in memory.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace rex::ui {
class Window;
}

namespace ae::menu_art {

// A file of the pack by name, or null.
const std::vector<uint8_t>* PackFile(const std::string& name);

// UI thread, once the window exists: the build's pointer instead of the system arrow over the menus.
void InstallCursor(rex::ui::Window* window);

}  // namespace ae::menu_art
