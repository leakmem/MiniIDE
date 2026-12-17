#include "theme.h"

void theme::apply()
{
    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowRounding = 7.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 7.0f;
    style.ScrollbarRounding = 5.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 5.0f;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;

    style.WindowPadding = {12, 10};
    style.FramePadding = {11, 7};
    style.ItemSpacing = {9, 7};
    style.ItemInnerSpacing = {6, 5};
    style.ScrollbarSize = 8.0f;
    style.GrabMinSize = 10.0f;

    ImVec4* colors = style.Colors;

    colors[ImGuiCol_Text] = {0.86f, 0.88f, 0.92f, 1.0f};
    colors[ImGuiCol_TextDisabled] = muted;
    colors[ImGuiCol_WindowBg] = bg;
    colors[ImGuiCol_ChildBg] = panel;
    colors[ImGuiCol_PopupBg] = panel;
    colors[ImGuiCol_MenuBarBg] = bar;

    colors[ImGuiCol_Border] = {0.17f, 0.19f, 0.22f, 1.0f};
    colors[ImGuiCol_Separator] = colors[ImGuiCol_Border];

    colors[ImGuiCol_FrameBg] = {0.15f, 0.17f, 0.20f, 1.0f};
    colors[ImGuiCol_FrameBgHovered] = {0.21f, 0.24f, 0.29f, 1.0f};
    colors[ImGuiCol_FrameBgActive] = {0.24f, 0.28f, 0.34f, 1.0f};

    colors[ImGuiCol_Button] = {0.17f, 0.20f, 0.24f, 1.0f};
    colors[ImGuiCol_ButtonHovered] = {0.23f, 0.28f, 0.35f, 1.0f};
    colors[ImGuiCol_ButtonActive] = {0.28f, 0.34f, 0.42f, 1.0f};

    colors[ImGuiCol_Header] = {0.17f, 0.24f, 0.34f, 1.0f};
    colors[ImGuiCol_HeaderHovered] = {0.19f, 0.27f, 0.38f, 1.0f};
    colors[ImGuiCol_HeaderActive] = {0.21f, 0.31f, 0.43f, 1.0f};

    colors[ImGuiCol_Tab] = bar;
    colors[ImGuiCol_TabHovered] = colors[ImGuiCol_HeaderHovered];
    colors[ImGuiCol_TabSelected] = bg;
    colors[ImGuiCol_TabDimmed] = panel;
    colors[ImGuiCol_TabDimmedSelected] = bg;

    colors[ImGuiCol_TitleBg] = bar;
    colors[ImGuiCol_TitleBgActive] = bar;
    colors[ImGuiCol_CheckMark] = accent;
    colors[ImGuiCol_SliderGrab] = accent;

    colors[ImGuiCol_ScrollbarBg] = bg;
    colors[ImGuiCol_ScrollbarGrab] = colors[ImGuiCol_FrameBgHovered];
    colors[ImGuiCol_TextSelectedBg] = {0.24f, 0.42f, 0.65f, 0.55f};
}

void theme::editor(TextEditor& edit)
{
    auto palette = TextEditor::GetDarkPalette();

    using Color = TextEditor::Color;

    auto setColor = [&](Color element, ImU32 value) {
        palette[static_cast<size_t>(element)] = value;
    };

    setColor(Color::background, IM_COL32(17, 19, 23, 255));
    setColor(Color::text, IM_COL32(216, 222, 232, 255));
    setColor(Color::keyword, IM_COL32(180, 151, 228, 255));
    setColor(Color::declaration, IM_COL32(125, 179, 235, 255));
    setColor(Color::string, IM_COL32(162, 202, 145, 255));
    setColor(Color::comment, IM_COL32(107, 128, 121, 255));
    setColor(Color::number, IM_COL32(225, 181, 125, 255));
    setColor(Color::preprocessor, IM_COL32(225, 167, 122, 255));
    setColor(Color::lineNumber, IM_COL32(100, 110, 125, 255));
    setColor(Color::currentLineNumber, IM_COL32(203, 213, 225, 255));
    setColor(Color::currentLineHighlight, IM_COL32(26, 30, 36, 255));
    setColor(Color::selection, IM_COL32(53, 88, 132, 180));

    edit.SetPalette(palette);
    edit.SetShowWhitespacesEnabled(false);
}
