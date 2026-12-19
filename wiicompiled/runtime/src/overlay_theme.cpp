#include "overlay_theme.h"

#include <aurora/aurora.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

// runtime/assets/fonts, embedded by runtime/cmake/embed_fonts.cmake.
extern const unsigned char kFont_LuckiestGuyRegular[];
extern const std::size_t kFont_LuckiestGuyRegularSize;
extern const unsigned char kFont_RobotoMedium[];
extern const std::size_t kFont_RobotoMediumSize;

namespace OverlayTheme {
namespace {

float g_scale = 1.0f;
ImFont* g_body = nullptr;
ImFont* g_small = nullptr;
ImFont* g_heading = nullptr;
ImFont* g_title = nullptr;
ImFont* g_keycap = nullptr;  // Switch: Luckiest Guy 17 px for the console's keys and buttons

// launcher/Theme.cs, so the game's menus and the launcher look like one thing.
constexpr ImU32 kColours[] = {
    IM_COL32(0x12, 0x0A, 0x1C, 255),  // Ink
    IM_COL32(0xF6, 0xE7, 0xB8, 255),  // Cream
    IM_COL32(0xC9, 0xBC, 0x98, 255),  // CreamDim
    IM_COL32(0xC8, 0xE6, 0x4A, 255),  // Lime
    IM_COL32(0x9C, 0xB8, 0x34, 255),  // LimeDeep
    IM_COL32(0xFF, 0xD4, 0x6B, 255),  // Gold
    IM_COL32(0x6E, 0x42, 0xAC, 255),  // Purple
    IM_COL32(0x46, 0x25, 0x7C, 255),  // PurpleDeep
    IM_COL32(0x2A, 0x19, 0x46, 255),  // BoardTop
    IM_COL32(0x1B, 0x10, 0x30, 255),  // BoardBottom
    IM_COL32(0x13, 0x0A, 0x24, 255),  // Field
    IM_COL32(0xA6, 0xE3, 0x7E, 255),  // Good
    IM_COL32(0xF4, 0xA8, 0x5E, 255),  // Warn
    // The Switch gadget console: the colours of the Dec 15 mockup.
    IM_COL32(0x6B, 0x74, 0x82, 255),  // Steel
    IM_COL32(0x3E, 0x45, 0x50, 255),  // SteelDeep
    IM_COL32(0x9A, 0xA3, 0xB0, 255),  // SteelLight
    IM_COL32(0x2E, 0x33, 0x3C, 255),  // Plate
    IM_COL32(0x18, 0x1A, 0x1E, 255),  // PlateEdge
    IM_COL32(0x18, 0x1A, 0x1E, 255),  // Lcd
    IM_COL32(0xFF, 0xD2, 0x50, 255),  // Amber
    IM_COL32(0xD6, 0xDC, 0xE4, 255),  // PanelText
    IM_COL32(0xF0, 0xF4, 0xF8, 255),  // PanelTextBright
    IM_COL32(0x0E, 0x2A, 0x16, 255),  // Crt
    IM_COL32(0x7C, 0xF0, 0x8E, 255),  // Phosphor
    IM_COL32(0x96, 0xEB, 0xA0, 255),  // PhosphorDim
    IM_COL32(0x1C, 0x1E, 0x22, 255),  // Bezel
    IM_COL32(0x4C, 0xB8, 0x4A, 255),  // LedGreen
    IM_COL32(0xE0, 0x3E, 0x3E, 255),  // LedRed
    IM_COL32(0xE0, 0x3E, 0x3E, 255),  // KeyRed
    IM_COL32(0xF2, 0xB8, 0x2E, 255),  // KeyAmber
    IM_COL32(0x4C, 0xB8, 0x4A, 255),  // KeyGreen
    IM_COL32(0x3A, 0x8F, 0xD8, 255),  // KeyBlue
    IM_COL32(0xB0, 0x5C, 0xD6, 255),  // KeyPurple
    IM_COL32(0x3F, 0xB8, 0xAF, 255),  // KeyTeal
    IM_COL32(0x8F, 0xC6, 0xF0, 255),  // TitleBlue
    IM_COL32(0x12, 0x1E, 0x34, 255),  // TitleNavy
};
static_assert(sizeof(kColours) / sizeof(kColours[0]) == static_cast<std::size_t>(Colour::TitleNavy) + 1,
              "one colour per Colour");

ImU32 Darken(ImU32 c, float amount) {
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
    v.x *= 1.0f - amount;
    v.y *= 1.0f - amount;
    v.z *= 1.0f - amount;
    return ImGui::ColorConvertFloat4ToU32(v);
}

ImU32 Lighten(ImU32 c, float amount) {
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
    v.x += (1.0f - v.x) * amount;
    v.y += (1.0f - v.y) * amount;
    v.z += (1.0f - v.z) * amount;
    return ImGui::ColorConvertFloat4ToU32(v);
}

ImFont* AddFont(const unsigned char* data, std::size_t size, float pixels) {
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;  // static data
    config.OversampleH = 2;
    config.OversampleV = 2;
    config.PixelSnapH = false;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), static_cast<int>(size),
                                                     std::round(pixels * g_scale), &config);
}

void SetStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    style.WindowPadding = ImVec2(14, 12);
    style.FramePadding = ImVec2(10, 6);
    style.CellPadding = ImVec2(8, 4);
    style.ItemSpacing = ImVec2(10, 8);
    style.ItemInnerSpacing = ImVec2(8, 6);
    style.IndentSpacing = 22;
    style.ScrollbarSize = 14;
    style.GrabMinSize = 14;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 0;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 0;
    style.TabBorderSize = 0;
    style.TabBarBorderSize = 2;
    style.TabBarOverlineSize = 2;
    style.WindowRounding = 12;
    style.ChildRounding = 8;
    style.FrameRounding = 7;
    style.PopupRounding = 8;
    style.ScrollbarRounding = 9;
    style.GrabRounding = 6;
    style.TabRounding = 7;
    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.SeparatorTextBorderSize = 2;
    style.SeparatorTextPadding = ImVec2(14, 4);
    style.DisabledAlpha = 0.45f;

    ImVec4* c = style.Colors;
    const auto v = [](Colour colour, float alpha = 1.0f) { return Vec(colour, alpha); };
    c[ImGuiCol_Text] = v(Colour::Cream);
    c[ImGuiCol_TextDisabled] = v(Colour::CreamDim, 0.78f);
    c[ImGuiCol_WindowBg] = v(Colour::BoardBottom, 0.96f);
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = v(Colour::BoardBottom, 0.98f);
    c[ImGuiCol_Border] = v(Colour::Purple, 0.55f);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = v(Colour::Field);
    c[ImGuiCol_FrameBgHovered] = ImGui::ColorConvertU32ToFloat4(IM_COL32(0x2A, 0x1A, 0x48, 255));
    c[ImGuiCol_FrameBgActive] = ImGui::ColorConvertU32ToFloat4(IM_COL32(0x3A, 0x25, 0x60, 255));
    c[ImGuiCol_TitleBg] = v(Colour::Ink);
    c[ImGuiCol_TitleBgActive] = v(Colour::PurpleDeep);
    c[ImGuiCol_TitleBgCollapsed] = v(Colour::Ink, 0.8f);
    c[ImGuiCol_MenuBarBg] = v(Colour::BoardTop);
    c[ImGuiCol_ScrollbarBg] = v(Colour::Ink, 0.35f);
    c[ImGuiCol_ScrollbarGrab] = v(Colour::PurpleDeep);
    c[ImGuiCol_ScrollbarGrabHovered] = v(Colour::Purple);
    c[ImGuiCol_ScrollbarGrabActive] = v(Colour::Lime, 0.8f);
    c[ImGuiCol_CheckMark] = v(Colour::Lime);
    c[ImGuiCol_SliderGrab] = v(Colour::Lime);
    c[ImGuiCol_SliderGrabActive] = v(Colour::Gold);
    c[ImGuiCol_Button] = v(Colour::Purple);
    c[ImGuiCol_ButtonHovered] = ImGui::ColorConvertU32ToFloat4(Lighten(Col(Colour::Purple), 0.18f));
    c[ImGuiCol_ButtonActive] = v(Colour::PurpleDeep);
    c[ImGuiCol_Header] = v(Colour::Purple, 0.55f);
    c[ImGuiCol_HeaderHovered] = v(Colour::Purple, 0.85f);
    c[ImGuiCol_HeaderActive] = v(Colour::LimeDeep, 0.85f);
    c[ImGuiCol_Separator] = v(Colour::PurpleDeep);
    c[ImGuiCol_SeparatorHovered] = v(Colour::Purple);
    c[ImGuiCol_SeparatorActive] = v(Colour::Lime);
    c[ImGuiCol_ResizeGrip] = v(Colour::Purple, 0.35f);
    c[ImGuiCol_ResizeGripHovered] = v(Colour::Purple, 0.8f);
    c[ImGuiCol_ResizeGripActive] = v(Colour::Lime);
    c[ImGuiCol_Tab] = v(Colour::PurpleDeep);
    c[ImGuiCol_TabHovered] = v(Colour::Purple);
    c[ImGuiCol_TabSelected] = v(Colour::Purple);
    c[ImGuiCol_TabSelectedOverline] = v(Colour::Lime);
    c[ImGuiCol_TabDimmed] = v(Colour::PurpleDeep, 0.8f);
    c[ImGuiCol_TabDimmedSelected] = v(Colour::Purple, 0.8f);
    c[ImGuiCol_TabDimmedSelectedOverline] = v(Colour::LimeDeep, 0.6f);
    c[ImGuiCol_PlotLines] = v(Colour::Lime);
    c[ImGuiCol_PlotLinesHovered] = v(Colour::Gold);
    c[ImGuiCol_PlotHistogram] = v(Colour::Lime);
    c[ImGuiCol_PlotHistogramHovered] = v(Colour::Gold);
    c[ImGuiCol_TableHeaderBg] = v(Colour::PurpleDeep);
    c[ImGuiCol_TableBorderStrong] = v(Colour::Purple, 0.6f);
    c[ImGuiCol_TableBorderLight] = v(Colour::PurpleDeep, 0.6f);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = v(Colour::Cream, 0.04f);
    c[ImGuiCol_TextLink] = v(Colour::Lime);
    c[ImGuiCol_TextSelectedBg] = v(Colour::Purple, 0.6f);
    c[ImGuiCol_DragDropTarget] = v(Colour::Gold);
    c[ImGuiCol_NavCursor] = v(Colour::Lime);
    c[ImGuiCol_NavWindowingHighlight] = v(Colour::Lime, 0.7f);
    c[ImGuiCol_NavWindowingDimBg] = v(Colour::Ink, 0.5f);
    c[ImGuiCol_ModalWindowDimBg] = v(Colour::Ink, 0.6f);
#if defined(__SWITCH__)
    // The gadget console: steel and LCD instead of the purple board. The board's own drawing (Board, the planks, the
    // rows) is in the Switch branches below; these cover what ImGui draws itself (lists, buttons, prompts).
    const auto rgb = [](int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); };
    c[ImGuiCol_Text] = v(Colour::PanelText);
    c[ImGuiCol_TextDisabled] = rgb(0x96, 0x9C, 0xA6);
    c[ImGuiCol_WindowBg] = rgb(0x28, 0x2C, 0x34, 0.97f);
    c[ImGuiCol_PopupBg] = rgb(0x22, 0x25, 0x2B, 0.98f);
    c[ImGuiCol_Border] = v(Colour::PlateEdge);
    c[ImGuiCol_FrameBg] = v(Colour::Lcd);
    c[ImGuiCol_FrameBgHovered] = rgb(0x24, 0x27, 0x2D);
    c[ImGuiCol_FrameBgActive] = rgb(0x30, 0x34, 0x3C);
    c[ImGuiCol_ScrollbarBg] = rgb(0, 0, 0, 0.25f);
    c[ImGuiCol_ScrollbarGrab] = v(Colour::Steel);
    c[ImGuiCol_ScrollbarGrabHovered] = v(Colour::SteelLight);
    c[ImGuiCol_ScrollbarGrabActive] = v(Colour::Amber);
    c[ImGuiCol_CheckMark] = v(Colour::Amber);
    c[ImGuiCol_SliderGrab] = v(Colour::Amber);
    c[ImGuiCol_SliderGrabActive] = v(Colour::PanelTextBright);
    c[ImGuiCol_Button] = v(Colour::SteelDeep);
    c[ImGuiCol_ButtonHovered] = v(Colour::Steel);
    c[ImGuiCol_ButtonActive] = v(Colour::PlateEdge);
    c[ImGuiCol_Header] = v(Colour::Amber, 0.22f);
    c[ImGuiCol_HeaderHovered] = v(Colour::Amber, 0.36f);
    c[ImGuiCol_HeaderActive] = v(Colour::Amber, 0.5f);
    c[ImGuiCol_Separator] = v(Colour::PlateEdge);
    c[ImGuiCol_SeparatorHovered] = v(Colour::Steel);
    c[ImGuiCol_SeparatorActive] = v(Colour::Amber);
    c[ImGuiCol_TableHeaderBg] = v(Colour::SteelDeep);
    c[ImGuiCol_TableBorderStrong] = v(Colour::PlateEdge);
    c[ImGuiCol_TableBorderLight] = v(Colour::PlateEdge, 0.6f);
    c[ImGuiCol_TableRowBgAlt] = rgb(0xFF, 0xFF, 0xFF, 0.03f);
    c[ImGuiCol_TextLink] = v(Colour::Amber);
    c[ImGuiCol_TextSelectedBg] = v(Colour::Amber, 0.35f);
    c[ImGuiCol_NavCursor] = v(Colour::Amber);
    c[ImGuiCol_NavWindowingHighlight] = v(Colour::Amber, 0.7f);
    style.FrameRounding = 5;
    style.GrabRounding = 4;
#endif
    style.ScaleAllSizes(g_scale);
}

} // namespace

void Initialize(const AuroraWindowSize* size) {
    g_scale = size != nullptr && size->scale > 0.0f ? std::clamp(size->scale, 1.0f, 3.0f) : 1.0f;
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    g_body = AddFont(kFont_RobotoMedium, kFont_RobotoMediumSize, 17.0f);
    g_small = AddFont(kFont_RobotoMedium, kFont_RobotoMediumSize, 14.0f);
    g_heading = AddFont(kFont_LuckiestGuyRegular, kFont_LuckiestGuyRegularSize, 22.0f);
    g_title = AddFont(kFont_LuckiestGuyRegular, kFont_LuckiestGuyRegularSize, 40.0f);
#if defined(__SWITCH__)
    g_keycap = AddFont(kFont_LuckiestGuyRegular, kFont_LuckiestGuyRegularSize, 17.0f);
#endif
    io.FontDefault = g_body;
    SetStyle();
}

float Scale() { return g_scale; }
ImFont* Body() { return g_body; }
ImFont* Small() { return g_small != nullptr ? g_small : ImGui::GetFont(); }
ImFont* Heading() { return g_heading != nullptr ? g_heading : ImGui::GetFont(); }
ImFont* Title() { return g_title != nullptr ? g_title : ImGui::GetFont(); }

ImU32 Col(Colour colour, float alpha) {
    const ImU32 c = kColours[static_cast<int>(colour)];
    const auto a = static_cast<ImU32>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    return (c & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

ImVec4 Vec(Colour colour, float alpha) { return ImGui::ColorConvertU32ToFloat4(Col(colour, alpha)); }

ImVec4 Accent() {
#if defined(__SWITCH__)
    return Vec(Colour::Amber);
#else
    return Vec(Colour::Lime);
#endif
}

#if defined(__SWITCH__)
// The Switch gadget console's shared pieces. Rows are whole items (label and control together), so a focused row
// lights up end to end and a tap anywhere on it acts, which is what makes them work with the D-pad and the
// touchscreen alike.
namespace console {

ImFont* Keycap() { return g_keycap != nullptr ? g_keycap : Heading(); }

// The last settings row, for a Hint after it (which then goes to the Scope) and the Scope's heading.
std::string g_rowLabel;
ImGuiID g_rowItem = 0;
bool g_rowLabelFresh = false;  // a RowLabel row: its control is ImGui's own, so its ID is only known after it
// The Scope's text for this frame, and the frame it was set in.
std::string g_scopeHeading;
std::string g_scopeText;
int g_scopeFrame = -1;

std::string Upper(const char* begin, const char* end) {
    std::string text(begin, end);
    for (char& ch : text) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return text;
}

void SetScope(const std::string& heading, const char* text) {
    g_scopeHeading = heading;
    g_scopeText = text;
    g_scopeFrame = ImGui::GetFrameCount();
}

void Rivet(ImDrawList* list, ImVec2 c) {
    list->AddCircleFilled(c, Px(5), Col(Colour::SteelLight));
    list->AddCircle(c, Px(5), Col(Colour::SteelDeep), 0, Px(1));
    list->AddCircleFilled(ImVec2(c.x - Px(1.2f), c.y - Px(1.5f)), Px(1.8f), IM_COL32(0xE6, 0xEB, 0xF0, 255));
}

// A rounded rect filled top to bottom.
void Gradient(ImDrawList* list, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom, float rounding) {
    const int start = list->VtxBuffer.Size;
    list->AddRectFilled(a, b, top, rounding);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, start, list->VtxBuffer.Size, a, ImVec2(a.x, b.y), top, bottom);
}

struct Row {
    ImRect bb;
    ImGuiID id = 0;
    bool hovered = false;
    bool held = false;
    bool pressed = false;
    bool focused = false;   // the D-pad's cursor is on it
    bool disabled = false;
};

// Adds a settings row as one item (`height` tall, the window's full width) and draws its back: lit when the cursor
// or the finger is on it. The label is drawn by the caller, so it can sit where the control leaves room.
bool BeginRow(const char* label, float height, Row& row) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    ImGuiContext& g = *GImGui;
    row.id = window->GetID(label);
    const ImVec2 pos = window->DC.CursorPos;
    const float width = ImGui::GetContentRegionAvail().x;
    row.bb = ImRect(pos, ImVec2(pos.x + width, pos.y + height));
    ImGui::ItemSize(row.bb.GetSize());
    if (!ImGui::ItemAdd(row.bb, row.id)) return false;
    row.disabled = (g.LastItemData.ItemFlags & ImGuiItemFlags_Disabled) != 0;
    row.pressed = ImGui::ButtonBehavior(row.bb, row.id, &row.hovered, &row.held);
    row.focused = g.NavId == row.id && g.NavCursorVisible && !row.disabled;
    ImDrawList* list = window->DrawList;
    if (row.focused || (row.hovered && !row.disabled)) {
        list->AddRectFilled(row.bb.Min, row.bb.Max, IM_COL32(0x40, 0x48, 0x56, 255), Px(8));
        if (row.focused) {
            list->AddRect(row.bb.Min, row.bb.Max, Col(Colour::Amber), Px(8), 0, Px(2.5f));
            const float y = row.bb.GetCenter().y;
            list->AddTriangleFilled(ImVec2(row.bb.Min.x + Px(3), y - Px(6)), ImVec2(row.bb.Min.x + Px(3), y + Px(6)),
                                    ImVec2(row.bb.Min.x + Px(10), y), Col(Colour::Amber));
        }
    }
    g_rowLabel = Upper(label, ImGui::FindRenderedTextEnd(label));
    g_rowItem = row.id;
    g_rowLabelFresh = false;
    return true;
}

void RowText(const Row& row, const char* label) {
    ImDrawList* list = ImGui::GetWindowDrawList();
    ImFont* font = Body();
    const char* end = ImGui::FindRenderedTextEnd(label);
    const ImU32 colour = row.disabled ? Col(Colour::PanelText, 0.45f)
                         : row.focused ? Col(Colour::PanelTextBright)
                                       : Col(Colour::PanelText);
    list->AddText(font, font->FontSize, ImVec2(row.bb.Min.x + Px(16), row.bb.GetCenter().y - font->FontSize * 0.5f),
                  colour, label, end);
}

// Left / right on the D-pad (or the arrow keys) for the focused row: -1, +1 or 0, with key repeat. The row owns those
// keys while it is focused, so the D-pad changes the value instead of hopping to a row beside it.
int Step(const Row& row) {
    ImGuiContext& g = *GImGui;
    if (g.NavId != row.id || row.disabled || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return 0;
    for (const ImGuiKey key : {ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight, ImGuiKey_LeftArrow, ImGuiKey_RightArrow})
        ImGui::SetKeyOwner(key, row.id);
    constexpr ImGuiInputFlags kRepeat = ImGuiInputFlags_Repeat;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, kRepeat, row.id) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow, kRepeat, row.id))
        return -1;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, kRepeat, row.id) || ImGui::IsKeyPressed(ImGuiKey_RightArrow, kRepeat, row.id))
        return 1;
    return 0;
}

// The next index from `from` in `direction` that can be picked; `wrap` goes round the end (A, a tap), the D-pad stops.
int NextIndex(int from, int direction, int count, const bool* disabled, bool wrap) {
    int index = from;
    for (int tries = 0; tries < count; ++tries) {
        index += direction;
        if (index < 0 || index >= count) {
            if (!wrap) return from;
            index = (index + count) % count;
        }
        if (disabled == nullptr || !disabled[index]) return index;
    }
    return from;
}

// An LCD readout with left / right arrows: the value in amber, centred.
// `alpha` dims a row that is turned off.
ImU32 Fade(ImU32 c, float alpha) {
    const float a = static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * alpha;
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a + 0.5f) << IM_COL32_A_SHIFT);
}

void Selector(ImDrawList* list, ImRect bb, const char* value, bool canLeft, bool canRight, bool lit, float alpha) {
    list->AddRectFilled(bb.Min, bb.Max, Col(Colour::Lcd), Px(5));
    list->AddRect(bb.Min, bb.Max, lit ? Col(Colour::Amber, 0.7f) : IM_COL32(0x0E, 0x0F, 0x12, 255), Px(5), 0, Px(2));
    ImFont* font = Body();
    const float arrow = Px(5);
    const float cy = bb.GetCenter().y;
    const ImU32 on = Fade(Col(Colour::Amber), alpha);
    const ImU32 off = IM_COL32(0x4A, 0x4E, 0x56, 255);
    const float lx = bb.Min.x + Px(12);
    const float rx = bb.Max.x - Px(12);
    list->AddTriangleFilled(ImVec2(lx - arrow, cy), ImVec2(lx + arrow * 0.6f, cy - arrow), ImVec2(lx + arrow * 0.6f, cy + arrow),
                            canLeft ? on : off);
    list->AddTriangleFilled(ImVec2(rx + arrow, cy), ImVec2(rx - arrow * 0.6f, cy - arrow), ImVec2(rx - arrow * 0.6f, cy + arrow),
                            canRight ? on : off);
    const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, value);
    const float room = bb.GetWidth() - Px(44);
    const ImVec2 at(std::round(bb.GetCenter().x - std::min(size.x, room) * 0.5f), std::round(cy - size.y * 0.5f));
    const ImVec4 clip(bb.Min.x + Px(22), bb.Min.y, bb.Max.x - Px(22), bb.Max.y);
    list->AddText(font, font->FontSize, at, on, value, nullptr, 0.0f, &clip);
}

// A rotary switch: an engraved scale of the labels, the picked one lit with an LED over it, and the knob on the right
// pointing at it.
void Dial(ImDrawList* list, ImRect bb, const char* const* labels, int count, int current, const bool* disabled, bool lit,
          float alpha) {
    ImFont* font = Small();
    const float knobR = bb.GetHeight() * 0.42f;
    const ImVec2 knob(bb.Max.x - knobR - Px(2), bb.GetCenter().y);
    // The scale, right to left so it ends at the knob.
    float x = knob.x - knobR - Px(12);
    for (int i = count - 1; i >= 0; --i) {
        const std::string text = Upper(labels[i], labels[i] + std::strlen(labels[i]));
        const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, text.c_str());
        x -= size.x;
        const bool picked = i == current;
        const bool off = disabled != nullptr && disabled[i];
        const ImU32 colour = Fade(picked ? Col(Colour::Amber) : off ? IM_COL32(0x5A, 0x60, 0x6A, 255) : IM_COL32(0xA8, 0xB0, 0xBC, 255), alpha);
        const float ty = bb.GetCenter().y + Px(3);
        list->AddText(font, font->FontSize, ImVec2(std::round(x), std::round(ty - size.y * 0.5f + Px(2))), colour, text.c_str());
        const ImVec2 led(x + size.x * 0.5f, bb.GetCenter().y - Px(10));
        list->AddCircleFilled(led, Px(3), picked ? Fade(Col(Colour::Amber), alpha) : IM_COL32(0x20, 0x22, 0x27, 255));
        if (picked && lit) list->AddCircle(led, Px(5), Col(Colour::Amber, 0.35f), 0, Px(2));
        x -= Px(14);
    }
    list->AddCircleFilled(ImVec2(knob.x, knob.y + Px(2)), knobR, IM_COL32(0x14, 0x16, 0x1A, 160));
    list->AddCircleFilled(knob, knobR, IM_COL32(0x28, 0x2C, 0x34, 255));
    list->AddCircleFilled(knob, knobR - Px(4), IM_COL32(0x46, 0x4C, 0x58, 255));
    list->AddCircle(knob, knobR, IM_COL32(0x14, 0x15, 0x1A, 255), 0, Px(2));
    // -135 degrees (first) to +135 (last), measured from straight up.
    const float t = count > 1 ? static_cast<float>(std::max(current, 0)) / static_cast<float>(count - 1) : 0.5f;
    const float angle = (-135.0f + 270.0f * t) * 3.14159265f / 180.0f;
    const ImVec2 tip(knob.x + std::sin(angle) * (knobR - Px(5)), knob.y - std::cos(angle) * (knobR - Px(5)));
    list->AddLine(knob, tip, Fade(Col(Colour::Amber), alpha), Px(3.5f));
    list->AddCircleFilled(knob, Px(2.5f), IM_COL32(0x14, 0x15, 0x1A, 255));
}

// The dial fits a few short labels; anything longer reads better on the LCD.
bool FitsDial(const char* const* labels, int count) {
    if (count < 2 || count > 4) return false;
    for (int i = 0; i < count; ++i)
        if (std::strlen(labels[i]) > 7) return false;
    return true;
}

} // namespace console
#endif

void OutlinedText(ImDrawList* list, ImFont* font, ImVec2 pos, ImU32 fill, ImU32 outline, float thickness,
                  const char* text) {
    const float size = font->FontSize;
    if (thickness > 0.0f) {
        constexpr int kSteps = 12;
        for (int i = 0; i < kSteps; ++i) {
            const float a = static_cast<float>(i) * 6.2831853f / kSteps;
            list->AddText(font, size, ImVec2(pos.x + std::cos(a) * thickness, pos.y + std::sin(a) * thickness), outline,
                          text);
        }
    }
    list->AddText(font, size, pos, fill, text);
}

void Board(ImDrawList* list, ImVec2 min, ImVec2 max, float rounding) {
#if defined(__SWITCH__)
    // The console: a riveted steel panel, darker towards the bottom, with faint brushing across it.
    for (int i = 3; i >= 1; --i) {
        const float grow = Px(4.0f * static_cast<float>(i));
        list->AddRectFilled(ImVec2(min.x - grow, min.y - grow + Px(6)), ImVec2(max.x + grow, max.y + grow + Px(6)),
                            IM_COL32(0, 0, 0, 34), rounding + grow);
    }
    console::Gradient(list, min, max, Col(Colour::Steel), Darken(Col(Colour::Steel), 0.35f), rounding);
    for (float y = min.y + Px(6); y < max.y - Px(6); y += Px(4))
        list->AddLine(ImVec2(min.x + Px(8), y), ImVec2(max.x - Px(8), y), IM_COL32(255, 255, 255, 6), Px(1));
    list->AddRect(min, max, IM_COL32(0x1C, 0x1E, 0x24, 255), rounding, 0, Px(5));
    list->AddRect(ImVec2(min.x + Px(4), min.y + Px(4)), ImVec2(max.x - Px(4), max.y - Px(4)), IM_COL32(255, 255, 255, 30),
                  std::max(0.0f, rounding - Px(4)), 0, Px(1));
    for (const float x : {min.x + Px(18), max.x - Px(18)})
        for (const float y : {min.y + Px(18), max.y - Px(18)}) console::Rivet(list, ImVec2(x, y));
    return;
#endif
    // Drop shadow, then the gradient body, then the edges.
    for (int i = 3; i >= 1; --i) {
        const float grow = Px(4.0f * static_cast<float>(i));
        list->AddRectFilled(ImVec2(min.x - grow, min.y - grow + Px(6)), ImVec2(max.x + grow, max.y + grow + Px(6)),
                            Col(Colour::Ink, 0.12f), rounding + grow);
    }
    const int start = list->VtxBuffer.Size;
    list->AddRectFilled(min, max, Col(Colour::BoardTop), rounding);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, start, list->VtxBuffer.Size, min, ImVec2(min.x, max.y),
                                                  Col(Colour::BoardTop), Col(Colour::BoardBottom));
    list->AddRect(min, max, Col(Colour::Ink), rounding, 0, Px(3));
    list->AddRect(ImVec2(min.x + Px(3), min.y + Px(3)), ImVec2(max.x - Px(3), max.y - Px(3)),
                  Col(Colour::Lime, 0.35f), std::max(0.0f, rounding - Px(3)), 0, Px(1));
}

namespace {
// `lettering` 0 = ink without an outline, for the light planks.
bool DrawPlank(const char* label, ImVec2 size, ImU32 top, ImU32 bottom, ImU32 edge, ImU32 lettering) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    const ImGuiID id = window->GetID(label);
    const ImVec2 pos = window->DC.CursorPos;
    const ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::ItemSize(size);
    if (!ImGui::ItemAdd(bb, id)) return false;
    bool hovered = false, held = false;
    const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
    const bool disabled = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;

    ImDrawList* list = window->DrawList;
#if defined(__SWITCH__)
    // A console push button: a steel face, its lettering in `lettering` (or ink on a lit face), with the plank's
    // colours as its face when it is the picked one.
    {
        ImVec2 a = bb.Min, b = bb.Max;
        if (held) {
            a.y += Px(2);
            b.y += Px(2);
        }
        const float rounding = Px(8);
        const bool lit = lettering == 0;
        list->AddRectFilled(ImVec2(bb.Min.x, bb.Min.y + Px(4)), ImVec2(bb.Max.x, bb.Max.y + Px(4)), IM_COL32(0x16, 0x18, 0x1C, 255),
                            rounding);
        ImU32 faceTop = lit ? Col(Colour::Amber) : Col(Colour::SteelDeep);
        ImU32 faceBottom = lit ? Darken(Col(Colour::Amber), 0.25f) : Darken(Col(Colour::SteelDeep), 0.3f);
        if (hovered && !disabled) {
            faceTop = Lighten(faceTop, 0.15f);
            faceBottom = Lighten(faceBottom, 0.15f);
        }
        console::Gradient(list, a, b, faceTop, faceBottom, rounding);
        list->AddRect(a, b, IM_COL32(0x14, 0x15, 0x1A, 255), rounding, 0, Px(2));
        if (!lit && edge == lettering) {
            // An action button's LED strip, in its colour.
            list->AddRectFilled(ImVec2(a.x + Px(8), a.y + Px(7)), ImVec2(a.x + Px(12), b.y - Px(7)), lettering, Px(2));
        }
        (void)top;
        (void)bottom;
        (void)edge;
        const char* end = ImGui::FindRenderedTextEnd(label);
        ImFont* font = console::Keycap();
        const ImVec2 textSize = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, label, end);
        const ImVec2 textPos(std::round((a.x + b.x - textSize.x) * 0.5f + (lit ? 0.0f : Px(4))),
                             std::round((a.y + b.y - textSize.y) * 0.5f + Px(1)));
        const std::string text(label, end);
        list->AddText(font, font->FontSize, textPos, lit ? Col(Colour::Ink) : Col(Colour::PanelTextBright), text.c_str());
        ImGui::RenderNavCursor(bb, id);
        return pressed;
    }
#endif
    if (hovered && !disabled) {
        top = Lighten(top, 0.2f);
        bottom = Lighten(bottom, 0.2f);
    }
    ImVec2 a = bb.Min, b = bb.Max;
    if (held) {
        a.y += Px(1);
        b.y += Px(1);
    }
    const float rounding = Px(7);
    const int start = list->VtxBuffer.Size;
    list->AddRectFilled(a, b, top, rounding);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, start, list->VtxBuffer.Size, a, ImVec2(a.x, b.y), top, bottom);
    // Wood grain: two faint lines across the plank.
    for (int i = 1; i < 3; ++i) {
        const float y = a.y + (b.y - a.y) * static_cast<float>(i) / 3.0f;
        list->AddLine(ImVec2(a.x + Px(10), y), ImVec2(b.x - Px(10), y + Px(1)), Col(Colour::Ink, 0.16f), Px(1));
    }
    list->AddRect(a, b, edge, rounding, 0, Px(2));
    // Nails.
    const float nail = Px(2.2f);
    for (const float x : {a.x + Px(9), b.x - Px(9)})
        list->AddCircleFilled(ImVec2(x, (a.y + b.y) * 0.5f), nail, Col(Colour::Ink, 0.55f));

    const char* end = ImGui::FindRenderedTextEnd(label);
    ImFont* font = Heading();
    const ImVec2 textSize = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, label, end);
    const ImVec2 textPos(std::round((a.x + b.x - textSize.x) * 0.5f), std::round((a.y + b.y - textSize.y) * 0.5f + Px(1)));
    std::string text(label, end);
    if (lettering == 0) {
        list->AddText(font, font->FontSize, textPos, Col(Colour::Ink), text.c_str());
    } else {
        OutlinedText(list, font, textPos, lettering, Col(Colour::Ink), Px(2), text.c_str());
    }
    ImGui::RenderNavCursor(bb, id);
    return pressed;
}
} // namespace

bool Plank(const char* label, bool selected, ImVec2 size) {
    return selected ? DrawPlank(label, size, Col(Colour::Lime), Col(Colour::LimeDeep), Col(Colour::Ink), 0)
                    : DrawPlank(label, size, Col(Colour::Purple), Col(Colour::PurpleDeep), Col(Colour::Ink), Col(Colour::Cream));
}

bool ActionPlank(const char* label, Colour colour, ImVec2 size) {
    return DrawPlank(label, size, Col(Colour::BoardTop), Col(Colour::Field), Col(colour), Col(colour));
}

bool Toggle(const char* label, bool* value) {
#if defined(__SWITCH__)
    {
        // A rocker on the right of the row: its lit half (green ON, red OFF) carries its word.
        console::Row row;
        if (!console::BeginRow(label, ImGui::GetFrameHeight() + Px(12), row)) return false;
        console::RowText(row, label);
        bool flip = row.pressed;
        if (const int step = console::Step(row); step != 0 && (step > 0) != *value) flip = true;
        if (flip) {
            *value = !*value;
            ImGui::MarkItemEdited(row.id);
        }
        ImDrawList* list = ImGui::GetWindowDrawList();
        const float w = Px(76), h = Px(30);
        const ImVec2 a(row.bb.Max.x - Px(10) - w, row.bb.GetCenter().y - h * 0.5f);
        const ImVec2 b(a.x + w, a.y + h);
        list->AddRectFilled(a, b, IM_COL32(0x1E, 0x20, 0x26, 255), Px(6));
        list->AddRect(a, b, IM_COL32(0x0F, 0x10, 0x14, 255), Px(6), 0, Px(2));
        const float mid = (a.x + b.x) * 0.5f;
        ImFont* font = Small();
        const auto word = [&](const char* text, float left, float right, ImU32 colour) {
            const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, text);
            list->AddText(font, font->FontSize, ImVec2(std::round((left + right - size.x) * 0.5f), std::round(row.bb.GetCenter().y - size.y * 0.5f)),
                          colour, text);
        };
        const ImU32 dim = IM_COL32(0x70, 0x76, 0x80, 255);
        const float alpha = row.disabled ? 0.45f : 1.0f;
        if (*value) {
            console::Gradient(list, ImVec2(mid, a.y + Px(3)), ImVec2(b.x - Px(3), b.y - Px(3)), Col(Colour::LedGreen, alpha),
                              Darken(Col(Colour::LedGreen, alpha), 0.25f), Px(4));
            word("OFF", a.x, mid, dim);
            word("ON", mid, b.x, IM_COL32(255, 255, 255, 255));
        } else {
            console::Gradient(list, ImVec2(a.x + Px(3), a.y + Px(3)), ImVec2(mid, b.y - Px(3)), Col(Colour::LedRed, alpha),
                              Darken(Col(Colour::LedRed, alpha), 0.25f), Px(4));
            word("OFF", a.x, mid, IM_COL32(255, 255, 255, 255));
            word("ON", mid, b.x, dim);
        }
        return flip;
    }
#endif
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImGuiID id = window->GetID(label);
    const char* end = ImGui::FindRenderedTextEnd(label);
    const ImVec2 labelSize = ImGui::CalcTextSize(label, end, true);
    const float height = ImGui::GetFrameHeight() * 0.8f;
    const float width = height * 1.9f;
    const ImVec2 pos = window->DC.CursorPos;
    const float frame = ImGui::GetFrameHeight();
    const ImRect bb(pos, ImVec2(pos.x + width + (labelSize.x > 0 ? style.ItemInnerSpacing.x + labelSize.x : 0.0f),
                                pos.y + frame));
    ImGui::ItemSize(bb, style.FramePadding.y);
    if (!ImGui::ItemAdd(bb, id)) return false;
    bool hovered = false, held = false;
    const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
    if (pressed) {
        *value = !*value;
        ImGui::MarkItemEdited(id);
    }
    const float t = *value ? 1.0f : 0.0f;
    ImDrawList* list = window->DrawList;
    const ImVec2 a(pos.x, pos.y + (frame - height) * 0.5f);
    const ImVec2 b(a.x + width, a.y + height);
    ImU32 track = *value ? Col(Colour::LimeDeep) : Col(Colour::Field);
    if (hovered) track = Lighten(track, 0.12f);
    list->AddRectFilled(a, b, track, height * 0.5f);
    list->AddRect(a, b, *value ? Col(Colour::Lime) : Col(Colour::Purple, 0.8f), height * 0.5f, 0, Px(1.5f));
    const float r = height * 0.5f - Px(3);
    const ImVec2 knob(a.x + height * 0.5f + t * (width - height), a.y + height * 0.5f);
    list->AddCircleFilled(knob, r, *value ? Col(Colour::Cream) : Col(Colour::CreamDim, 0.85f));
    ImGui::RenderNavCursor(ImRect(a, b), id);
    if (labelSize.x > 0.0f)
        ImGui::RenderText(ImVec2(b.x + style.ItemInnerSpacing.x, pos.y + style.FramePadding.y), label, end);
    return pressed;
}

void SectionTitle(const char* text) {
#if defined(__SWITCH__)
    {
        // Stencilled amber caps with a rule, like the labels printed on the console.
        console::g_rowLabelFresh = false;
        ImGui::Dummy(ImVec2(0, Px(6)));
        ImFont* font = Heading();
        const std::string caps = console::Upper(text, text + std::strlen(text));
        ImDrawList* list = ImGui::GetWindowDrawList();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        list->AddText(font, font->FontSize, ImVec2(at.x + Px(4), at.y + Px(1)), IM_COL32(0, 0, 0, 90), caps.c_str());
        list->AddText(font, font->FontSize, ImVec2(at.x + Px(3), at.y), Col(Colour::Amber), caps.c_str());
        const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
        const float y = at.y + font->FontSize + Px(4);
        list->AddLine(ImVec2(at.x, y), ImVec2(right, y), Col(Colour::Amber, 0.45f), Px(2));
        ImGui::Dummy(ImVec2(0, font->FontSize + Px(10)));
        return;
    }
#endif
    ImGui::Dummy(ImVec2(0, Px(4)));
    ImGui::PushFont(Heading());
    ImGui::PushStyleColor(ImGuiCol_Text, Vec(Colour::Lime));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImDrawList* list = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    const float y = max.y + Px(2);
    list->AddLine(ImVec2(min.x, y), ImVec2(right, y), Col(Colour::Purple, 0.7f), Px(2));
    list->AddLine(ImVec2(min.x, y), ImVec2(std::min(right, min.x + Px(60)), y), Col(Colour::Lime), Px(2));
    ImGui::Dummy(ImVec2(0, Px(4)));
}

void Hint(const char* text) {
#if defined(__SWITCH__)
    {
        // A Hint under a settings row is that row's help: it goes on the Scope while the row is focused. One under a
        // row that can't be focused (turned off) stays where it is, so the reason it is off stays in view.
        const ImGuiContext& g = *GImGui;
        const ImGuiID last = g.LastItemData.ID;
        const bool rowItem = last != 0 && (last == console::g_rowItem || console::g_rowLabelFresh);
        const bool disabled = (g.LastItemData.ItemFlags & ImGuiItemFlags_Disabled) != 0;
        if (rowItem && !disabled) {
            if (ImGui::IsItemFocused() || ImGui::IsItemHovered()) console::SetScope(console::g_rowLabel, text);
            return;
        }
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0xA8, 0xB0, 0xBC, 255));
        ImGui::PushFont(Small());
        ImGui::Indent(Px(16));
        ImGui::TextWrapped("%s", text);
        ImGui::Unindent(Px(16));
        ImGui::PopFont();
        ImGui::PopStyleColor();
        return;
    }
#endif
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void RowLabel(const char* label, float labelWidth, float controlWidth) {
#if defined(__SWITCH__)
    {
        // The rows that keep ImGui's own control (a long list): the label inset like the console's rows, the control
        // against the right edge with them.
        ImGui::AlignTextToFramePadding();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Px(16));
        ImGui::TextUnformatted(label);
        ImGui::SameLine(std::max(labelWidth, ImGui::GetContentRegionMax().x - Px(10) - controlWidth));
        ImGui::SetNextItemWidth(controlWidth);
        console::g_rowLabel = console::Upper(label, label + std::strlen(label));
        console::g_rowLabelFresh = true;
        return;
    }
#endif
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(labelWidth);
    ImGui::SetNextItemWidth(controlWidth);
}

int Choice(const char* label, int current, const char* const* labels, int count, float labelWidth, float controlWidth,
           const char* preview, const char* aside, const bool* disabled) {
#if defined(__SWITCH__)
    (void)labelWidth;
    const bool dial = console::FitsDial(labels, count);
    console::Row row;
    if (!console::BeginRow(label, dial ? Px(48) : ImGui::GetFrameHeight() + Px(12), row)) return -1;
    console::RowText(row, label);
    int picked = -1;
    const int step = console::Step(row);
    const int from = current >= 0 ? current : 0;
    if (step != 0) picked = console::NextIndex(from, step, count, disabled, false);
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float right = row.bb.Max.x - Px(10);
    ImRect control(ImVec2(right - controlWidth, row.bb.Min.y + Px(6)), ImVec2(right, row.bb.Max.y - Px(6)));
    if (row.pressed) {
        // A on the row, or a tap on the right half of the control, goes on; a tap on its left half goes back.
        const bool tapLeft = GImGui->NavActivatePressedId != row.id &&
                             ImGui::GetIO().MousePos.x < control.GetCenter().x && control.Contains(ImGui::GetIO().MousePos);
        picked = console::NextIndex(from, tapLeft ? -1 : 1, count, disabled, !tapLeft);
    }
    if (picked == current) picked = -1;
    const int shown = picked >= 0 ? picked : current;
    if (dial) {
        console::Dial(list, control, labels, count, shown, disabled, row.focused, row.disabled ? 0.4f : 1.0f);
    } else {
        const char* value = shown >= 0 ? labels[shown] : (preview != nullptr ? preview : "Custom");
        console::Selector(list, control, value, console::NextIndex(from, -1, count, disabled, false) != from,
                          console::NextIndex(from, 1, count, disabled, false) != from, row.focused, row.disabled ? 0.4f : 1.0f);
    }
    if (aside != nullptr) {
        ImFont* font = Small();
        const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, aside);
        list->AddText(font, font->FontSize, ImVec2(control.Min.x - Px(10) - size.x, row.bb.GetCenter().y - size.y * 0.5f),
                      IM_COL32(0x96, 0x9C, 0xA6, 255), aside);
    }
    if (picked >= 0) ImGui::MarkItemEdited(row.id);
    return picked;
#else
    const char* id = ImGui::FindRenderedTextEnd(label);
    // The label keeps full strength inside a BeginDisabled, as when the pages drew it before BeginDisabled.
    const ImGuiContext& g = *GImGui;
    const bool inDisabled = g.DisabledStackSize > 0;
    if (inDisabled) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g.DisabledAlphaBackup);
    RowLabel(std::string(label, id).c_str(), labelWidth, controlWidth);
    if (inDisabled) ImGui::PopStyleVar();
    const char* shown = current >= 0 ? labels[current] : (preview != nullptr ? preview : "Custom");
    int picked = -1;
    if (ImGui::BeginCombo(id, shown)) {
        for (int i = 0; i < count; ++i) {
            const bool selected = i == current;
            ImGui::BeginDisabled(disabled != nullptr && disabled[i]);
            if (ImGui::Selectable(labels[i], selected) && !selected) picked = i;
            ImGui::EndDisabled();
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (aside != nullptr) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", aside);
    }
    return picked;
#endif
}

bool Fader(const char* label, int* value, int max, const char* format, float labelWidth, float controlWidth) {
#if defined(__SWITCH__)
    (void)labelWidth;
    console::Row row;
    if (!console::BeginRow(label, ImGui::GetFrameHeight() + Px(12), row)) return false;
    console::RowText(row, label);
    const int before = *value;
    // 5 % a press: 21 stops from silent to full, the same feel as the game's own volume knobs.
    if (const int step = console::Step(row); step != 0) *value = std::clamp((*value / 5 + step) * 5, 0, max);
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float right = row.bb.Max.x - Px(10);
    char text[32];
    std::snprintf(text, sizeof(text), format, *value);
    ImFont* font = Body();
    const float readout = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, "100%").x + Px(12);
    const ImRect groove(ImVec2(right - controlWidth, row.bb.GetCenter().y - Px(4)),
                        ImVec2(right - readout - Px(10), row.bb.GetCenter().y + Px(4)));
    // A finger or the mouse on the groove sets the value where it is.
    const ImRect reach(ImVec2(groove.Min.x - Px(8), row.bb.Min.y), ImVec2(groove.Max.x + Px(8), row.bb.Max.y));
    if (row.held && GImGui->ActiveIdSource == ImGuiInputSource_Mouse && reach.Contains(ImGui::GetIO().MouseClickedPos[0])) {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - groove.Min.x) / groove.GetWidth(), 0.0f, 1.0f);
        *value = static_cast<int>(std::lround(t * static_cast<float>(max)));
    }
    list->AddRectFilled(groove.Min, groove.Max, Col(Colour::Lcd), Px(4));
    const float t = static_cast<float>(*value) / static_cast<float>(std::max(1, max));
    const float x = groove.Min.x + groove.GetWidth() * t;
    list->AddRectFilled(groove.Min, ImVec2(x, groove.Max.y), Col(Colour::Amber, row.focused ? 0.95f : 0.7f), Px(4));
    for (int tick = 0; tick <= 10; ++tick) {
        const float tx = groove.Min.x + groove.GetWidth() * static_cast<float>(tick) / 10.0f;
        list->AddLine(ImVec2(tx, groove.Max.y + Px(3)), ImVec2(tx, groove.Max.y + Px(tick % 5 == 0 ? 8 : 5)),
                      IM_COL32(0x88, 0x90, 0x9C, 255), Px(1));
    }
    // The fader cap: a ridged steel block.
    const ImRect cap(ImVec2(x - Px(7), row.bb.GetCenter().y - Px(11)), ImVec2(x + Px(7), row.bb.GetCenter().y + Px(11)));
    console::Gradient(list, cap.Min, cap.Max, Col(Colour::SteelLight), Col(Colour::SteelDeep), Px(3));
    list->AddRect(cap.Min, cap.Max, IM_COL32(0x14, 0x15, 0x1A, 255), Px(3), 0, Px(1.5f));
    list->AddLine(ImVec2(cap.Min.x + Px(3), cap.GetCenter().y), ImVec2(cap.Max.x - Px(3), cap.GetCenter().y),
                  row.focused ? Col(Colour::Amber) : IM_COL32(0x20, 0x22, 0x27, 255), Px(2));
    const ImRect lcd(ImVec2(right - readout, row.bb.Min.y + Px(8)), ImVec2(right, row.bb.Max.y - Px(8)));
    list->AddRectFilled(lcd.Min, lcd.Max, Col(Colour::Lcd), Px(4));
    const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, text);
    list->AddText(font, font->FontSize, ImVec2(lcd.Max.x - Px(6) - size.x, lcd.GetCenter().y - size.y * 0.5f),
                  Col(Colour::Amber), text);
    const bool changed = *value != before;
    if (changed) ImGui::MarkItemEdited(row.id);
    return changed;
#else
    const char* id = ImGui::FindRenderedTextEnd(label);
    RowLabel(std::string(label, id).c_str(), labelWidth, controlWidth);
    return ImGui::SliderInt(id, value, 0, max, format);
#endif
}

void ItemHelp(const char* text, const char* heading) {
#if defined(__SWITCH__)
    if (ImGui::IsItemFocused() || ImGui::IsItemHovered())
        console::SetScope(heading != nullptr ? console::Upper(heading, heading + std::strlen(heading)) : console::g_rowLabel, text);
#else
    (void)heading;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
#endif
}

#if defined(__SWITCH__)
bool KeypadKey(const char* label, bool selected, Colour colour, ImVec2 size) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;
    const ImGuiID id = window->GetID(label);
    const ImVec2 pos = window->DC.CursorPos;
    const ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::ItemSize(size);
    if (!ImGui::ItemAdd(bb, id)) return false;
    bool hovered = false, held = false;
    const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
    ImDrawList* list = window->DrawList;
    ImU32 face = Col(colour);
    if (hovered && !selected) face = Lighten(face, 0.15f);
    // A key that is down sits lower on its base, like the game's keypad.
    const float travel = Px(selected || held ? 4 : 0);
    const float rounding = Px(7);
    list->AddRectFilled(ImVec2(bb.Min.x, bb.Min.y + Px(5)), ImVec2(bb.Max.x, bb.Max.y + Px(5)), Darken(Col(colour), 0.55f),
                        rounding);
    const ImVec2 a(bb.Min.x, bb.Min.y + travel), b(bb.Max.x, bb.Max.y + travel);
    list->AddRectFilled(a, b, face, rounding);
    list->AddRectFilled(ImVec2(a.x + Px(3), a.y + Px(2)), ImVec2(b.x - Px(3), a.y + (b.y - a.y) * 0.45f),
                        IM_COL32(255, 255, 255, 40), rounding * 0.7f);
    list->AddRect(a, b, selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(0x14, 0x14, 0x18, 255), rounding, 0,
                  Px(selected ? 3.0f : 2.0f));
    const char* end = ImGui::FindRenderedTextEnd(label);
    ImFont* font = console::Keycap();
    const ImVec2 textSize = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, label, end);
    const ImVec2 at(std::round((a.x + b.x - textSize.x) * 0.5f), std::round((a.y + b.y - textSize.y) * 0.5f + Px(1)));
    const std::string text(label, end);
    if (selected) {
        OutlinedText(list, font, at, IM_COL32(255, 255, 255, 255), Darken(Col(colour), 0.6f), Px(1.5f), text.c_str());
    } else {
        list->AddText(font, font->FontSize, at, IM_COL32(0x19, 0x14, 0x1E, 255), text.c_str());
    }
    ImGui::RenderNavCursor(ImRect(a, b), id);
    return pressed;
}

void PadGlyph(ImDrawList* list, ImVec2 centre, float radius, const char* glyph, ImU32 fill) {
    list->AddCircleFilled(ImVec2(centre.x, centre.y + Px(1.5f)), radius, IM_COL32(0, 0, 0, 90));
    list->AddCircleFilled(centre, radius, fill);
    list->AddCircle(centre, radius, IM_COL32(0x14, 0x14, 0x18, 255), 0, Px(1.5f));
    if (std::strcmp(glyph, "-") == 0) {
        // Minus as the pad prints it: a bar, which a hyphen in the font is too small to read as.
        list->AddLine(ImVec2(centre.x - radius * 0.45f, centre.y), ImVec2(centre.x + radius * 0.45f, centre.y),
                      IM_COL32(255, 255, 255, 255), Px(2.5f));
        return;
    }
    ImFont* font = Small();
    const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, glyph);
    list->AddText(font, font->FontSize, ImVec2(std::round(centre.x - size.x * 0.5f), std::round(centre.y - size.y * 0.5f)),
                  IM_COL32(255, 255, 255, 255), glyph);
}

void ScopeMonitor(ImDrawList* list, ImVec2 min, ImVec2 max, const char* heading, const char* text, unsigned lamps) {
    const float plate = Px(34);  // the strip under the screen: lamps and the name
    list->AddRectFilled(ImVec2(min.x, min.y + Px(4)), ImVec2(max.x, max.y + Px(4)), IM_COL32(0, 0, 0, 70), Px(22));
    list->AddRectFilled(min, max, Col(Colour::Bezel), Px(22));
    list->AddRect(min, max, IM_COL32(0x0E, 0x0F, 0x12, 255), Px(22), 0, Px(4));
    const ImVec2 s0(min.x + Px(16), min.y + Px(16));
    const ImVec2 s1(max.x - Px(16), max.y - plate - Px(10));
    list->AddRectFilled(s0, s1, Col(Colour::Crt), Px(26));
    // A soft glow in the middle of the tube: a fan whose centre is lit and whose rim fades out.
    {
        const ImVec2 c((s0.x + s1.x) * 0.5f, (s0.y + s1.y) * 0.5f);
        const float rx = (s1.x - s0.x) * 0.48f, ry = (s1.y - s0.y) * 0.48f;
        constexpr int kSegments = 48;
        list->PrimReserve(kSegments * 3, kSegments + 1);
        const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
        const ImDrawIdx base = static_cast<ImDrawIdx>(list->_VtxCurrentIdx);
        list->PrimWriteVtx(c, uv, Col(Colour::Phosphor, 0.11f));
        for (int i = 0; i < kSegments; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / kSegments;
            list->PrimWriteVtx(ImVec2(c.x + std::cos(a) * rx, c.y + std::sin(a) * ry), uv, Col(Colour::Phosphor, 0.0f));
        }
        for (int i = 0; i < kSegments; ++i) {
            list->PrimWriteIdx(base);
            list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + i));
            list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + (i + 1) % kSegments));
        }
    }
    for (float y = s0.y + Px(2); y < s1.y - Px(2); y += Px(3))
        list->AddLine(ImVec2(s0.x + Px(4), y), ImVec2(s1.x - Px(4), y), IM_COL32(0, 0, 0, 55), Px(1));
    // The tube's edge, darker where the glass curves away.
    list->AddRect(ImVec2(s0.x + Px(2), s0.y + Px(2)), ImVec2(s1.x - Px(2), s1.y - Px(2)), IM_COL32(0, 0, 0, 70), Px(24), 0, Px(6));
    const ImVec4 clip(s0.x, s0.y, s1.x, s1.y);
    const float pad = Px(18);
    ImFont* body = Body();
    ImFont* small = Small();
    float y = s0.y + Px(16);
    if (heading != nullptr && heading[0] != '\0') {
        list->AddText(body, body->FontSize, ImVec2(s0.x + pad, y), Col(Colour::Phosphor), heading, nullptr, 0.0f, &clip);
        y += body->FontSize + Px(8);
    }
    if (text != nullptr && text[0] != '\0') {
        list->AddText(small, small->FontSize + Px(1), ImVec2(s0.x + pad, y), Col(Colour::PhosphorDim), text, nullptr,
                      s1.x - s0.x - pad * 2, &clip);
    }
    const float ly = max.y - plate * 0.5f - Px(6);
    const std::array<std::pair<ImU32, bool>, 3> lights = {{
        {Col(Colour::LedRed), (lamps & 1u) != 0}, {Col(Colour::KeyAmber), (lamps & 2u) != 0}, {Col(Colour::LedGreen), (lamps & 4u) != 0},
    }};
    for (size_t i = 0; i < lights.size(); ++i) {
        const ImVec2 c(min.x + Px(30) + Px(28) * static_cast<float>(i), ly);
        const auto [colour, on] = lights[i];
        list->AddCircleFilled(c, Px(8), on ? colour : Darken(colour, 0.7f));
        if (on) list->AddCircle(c, Px(11), (colour & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 70), 0, Px(3));
        list->AddCircleFilled(ImVec2(c.x - Px(2.5f), c.y - Px(2.5f)), Px(2.2f), IM_COL32(255, 255, 255, on ? 120 : 40));
    }
    ImFont* name = console::Keycap();
    const char* label = "SCOOBY-SCOPE";
    const ImVec2 size = name->CalcTextSizeA(name->FontSize, FLT_MAX, 0.0f, label);
    list->AddText(name, name->FontSize, ImVec2(max.x - Px(20) - size.x, ly - size.y * 0.5f), IM_COL32(0xD2, 0xD6, 0xDC, 255),
                  label);
}

bool TakeScopeHelp(const char** heading, const char** text) {
    if (console::g_scopeFrame != ImGui::GetFrameCount()) return false;
    console::g_scopeFrame = -1;
    *heading = console::g_scopeHeading.c_str();
    *text = console::g_scopeText.c_str();
    return true;
}
#endif

} // namespace OverlayTheme
