// A test aid: the number of the item being looked at, in the top right corner. On only while the closet folder holds
// item_numbers.tsv, one item a line: id, number, name, tab-separated.
#pragma once

namespace rex::ui {
class ImGuiDrawer;
}

namespace ae::item_number {
void Attach(rex::ui::ImGuiDrawer* drawer);  // UI thread
}
