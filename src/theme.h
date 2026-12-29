// Menu themes: the colour of the editor's menus and the picture behind the avatar, picked in avatareditor.toml.
#pragma once

#include <string>

namespace ae::theme {

// Steps to the next built-in theme and writes it to the config file; the menus are drawn in it from the next launch.
void Next();

// Any thread: "Avatar Editor", and the picked theme once Next has changed it.
std::string WindowTitle();

}  // namespace ae::theme
