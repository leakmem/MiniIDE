#pragma once
#include <imgui.h>

namespace studio {
enum class Icon { brand, file, folder, save, build, play, settings, explorer, terminal, chevron, menu, close, search, stop, refresh, chevronRight };
void icon(ImDrawList* dl, Icon type, ImVec2 center, ImU32 color, float size = 16);
bool button(const char* id, Icon glyph, const char* text, const char* hint, float width, bool primary = false, bool selected = false);
bool nav(const char* text);
void line();
}
