// A test aid: the number of the item being looked at, in the top right corner. On with show_item_numbers set and the closet
// folder holding item_numbers.tsv, one item a line: id, number, name, tab-separated.
#pragma once

namespace rex::ui {
class ImGuiDrawer;
}

namespace ae::item_number {
void Attach(rex::ui::ImGuiDrawer* drawer);  // UI thread
}
