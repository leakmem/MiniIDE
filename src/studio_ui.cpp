#include "studio_ui.h"

#include <cmath>

namespace studio {

void icon(ImDrawList* drawList, Icon type, ImVec2 center, ImU32 color, float size)
{
    const float scale = size / 16.0f;

    auto point = [&](float x, float y) {
        return ImVec2(center.x + x * scale, center.y + y * scale);
    };

    auto drawLine = [&](float x1, float y1, float x2, float y2) {
        drawList->AddLine(point(x1, y1), point(x2, y2), color, 1.5f * scale);
    };

    auto drawRect = [&](float x1, float y1, float x2, float y2) {
        drawList->AddRect(point(x1, y1), point(x2, y2), color, 1.8f * scale,
                          0, 1.5f * scale);
    };

    switch (type) {
    case Icon::brand:
        drawLine(-6, -4, -10, 0);
        drawLine(-10, 0, -6, 4);
        drawLine(6, -4, 10, 0);
        drawLine(10, 0, 6, 4);
        drawLine(2, -7, -2, 7);
        break;

    case Icon::file:
        drawLine(-5, -7, 2, -7);
        drawLine(2, -7, 6, -3);
        drawLine(6, -3, 6, 7);
        drawLine(6, 7, -5, 7);
        drawLine(-5, 7, -5, -7);
        drawLine(2, -7, 2, -3);
        drawLine(2, -3, 6, -3);
        drawLine(-2, 1, 3, 1);
        drawLine(0.5f, -1, 0.5f, 4);
        break;

    case Icon::folder:
        drawLine(-7, -5, -2, -5);
        drawLine(-2, -5, 0, -3);
        drawLine(0, -3, 7, -3);
        drawLine(7, -3, 7, 6);
        drawLine(7, 6, -7, 6);
        drawLine(-7, 6, -7, -5);
        break;

    case Icon::save:
        drawRect(-7, -7, 7, 7);
        drawRect(-3, -7, 3, -2);
        drawRect(-4, 1, 4, 7);
        break;

    case Icon::build:
        drawLine(-6, 6, 3, -3);
        drawLine(-1, -6, 2, -3);
        drawLine(2, -3, 6, 1);
        drawLine(6, 1, 8, -1);
        drawLine(8, -1, 1, -8);
        drawLine(1, -8, -1, -6);
        drawLine(-7, 5, -5, 7);
        break;

    case Icon::play:
        drawList->AddTriangleFilled(point(-4, -7), point(7, 0),
                                    point(-4, 7), color);
        break;

    case Icon::settings:
        drawList->AddCircle(point(0, 0), 5.5f * scale, color, 16, 1.5f * scale);
        drawList->AddCircle(point(0, 0), 2.0f * scale, color, 12, 1.5f * scale);

        for (int i = 0; i < 8; ++i) {
            const float angle = i * 0.785398f;
            drawLine(5.5f * std::cos(angle), 5.5f * std::sin(angle),
                     8.0f * std::cos(angle), 8.0f * std::sin(angle));
        }
        break;

    case Icon::explorer:
        drawRect(-7, -7, 7, 7);
        drawLine(-2, -7, -2, 7);
        break;

    case Icon::terminal:
        drawRect(-7, -6, 7, 6);
        drawLine(-4, -3, -1, 0);
        drawLine(-1, 0, -4, 3);
        drawLine(1, 3, 4, 3);
        break;

    case Icon::chevron:
        drawLine(-3, -2, 0, 2);
        drawLine(0, 2, 3, -2);
        break;

    case Icon::menu:
        drawLine(-6, -4, 6, -4);
        drawLine(-6, 0, 6, 0);
        drawLine(-6, 4, 6, 4);
        break;

    case Icon::search:
        drawList->AddCircle(point(-2, -2), 4.5f * scale, color, 20, 1.5f * scale);
        drawLine(2, 2, 7, 7);
        break;

    case Icon::stop:
        drawList->AddRectFilled(point(-5, -5), point(5, 5), color, 1.5f * scale);
        break;

    case Icon::refresh:
        drawList->PathArcTo(point(0, 0), 6 * scale, 0.2f, 5.5f, 22);
        drawList->PathStroke(color, 0, 1.5f * scale);
        drawLine(4, -7, 7, -4);
        drawLine(7, -4, 3, -3);
        break;

    case Icon::chevronRight:
        drawLine(-2, -4, 2, 0);
        drawLine(2, 0, -2, 4);
        break;

    case Icon::close:
        drawLine(-4, -4, 4, 4);
        drawLine(-4, 4, 4, -4);
        break;
    }
}

bool button(const char* id, Icon glyph, const char* text, const char* hint,
            float width, bool primary, bool selected)
{
    const float height = 32.0f;
    const bool clicked = ImGui::InvisibleButton(id, {width, height});

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    ImU32 fill;

    if (primary) {
        if (held) {
            fill = IM_COL32(46, 111, 205, 255);
        } else if (hovered) {
            fill = IM_COL32(65, 137, 231, 255);
        } else {
            fill = IM_COL32(47, 113, 211, 255);
        }
    } else if (held) {
        fill = IM_COL32(49, 56, 68, 255);
    } else if (hovered) {
        fill = IM_COL32(39, 46, 57, 255);
    } else if (selected) {
        fill = IM_COL32(34, 48, 68, 255);
    } else {
        fill = IM_COL32(26, 31, 40, 255);
    }

    if (ImGui::GetStyle().Alpha < 0.99f) {
        fill = IM_COL32(29, 35, 45, 255);
    }

    drawList->AddRectFilled(min, max, fill, 6.0f);

    if (!primary) {
        const ImU32 border = selected
            ? IM_COL32(71, 116, 181, 255)
            : IM_COL32(49, 57, 69, 255);

        drawList->AddRect(min, max, border, 6.0f);
    }

    ImU32 textColor = primary
        ? IM_COL32(255, 255, 255, 255)
        : IM_COL32(204, 214, 229, 255);

    if (ImGui::GetStyle().Alpha < 0.99f) {
        textColor = ImGui::GetColorU32(ImVec4(0.6f, 0.65f, 0.73f, 1.0f));
    }

    const float iconX = (text && *text) ? 16.0f : width / 2.0f;
    icon(drawList, glyph, {min.x + iconX, min.y + height / 2.0f}, textColor);

    if (text && *text) {
        const float textY = min.y + (height - ImGui::GetFontSize()) / 2.0f;
        drawList->AddText({min.x + 30.0f, textY}, textColor, text);
    }

    if (hovered && hint && *hint) {
        ImGui::SetTooltip("%s", hint);
    }

    return clicked;
}

bool nav(const char* text)
{
    const float width = ImGui::CalcTextSize(text).x + 24.0f;
    const bool clicked = ImGui::InvisibleButton(text, {width, 30.0f});

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const bool hovered = ImGui::IsItemHovered();

    if (hovered || ImGui::IsItemActive()) {
        drawList->AddRectFilled(min, max, IM_COL32(39, 46, 57, 255), 5.0f);
    }

    const ImU32 textColor = hovered
        ? IM_COL32(240, 244, 251, 255)
        : IM_COL32(165, 177, 194, 255);

    drawList->AddText(
        {min.x + 12.0f, min.y + (30.0f - ImGui::GetFontSize()) / 2.0f},
        textColor, text);

    return clicked;
}

void line()
{
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;

    ImGui::GetWindowDrawList()->AddLine(
        position, {position.x + width, position.y}, IM_COL32(42, 49, 61, 255));

    ImGui::Dummy({0, 1});
}

} // namespace studio
