#pragma once
#include <imgui.h>
#include <TextEditor.h>
namespace theme {
    inline constexpr ImVec4 bg{0.063f, 0.078f, 0.102f, 1};
    inline constexpr ImVec4 panel{0.088f, 0.105f, 0.133f, 1};
    inline constexpr ImVec4 bar{0.106f, 0.125f, 0.157f, 1};
    inline constexpr ImVec4 muted{0.55f, 0.60f, 0.67f, 1};
    inline constexpr ImVec4 accent{0.35f, 0.60f, 0.94f, 1};
    inline constexpr ImVec4 good{0.43f, 0.77f, 0.62f, 1};
    inline constexpr ImVec4 bad{0.94f, 0.47f, 0.46f, 1};
    void apply();
    void editor(TextEditor& edit);
}
