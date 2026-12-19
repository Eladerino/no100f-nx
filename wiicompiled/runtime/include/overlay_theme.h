#pragma once

#include <imgui.h>

#include <aurora/aurora.h>

// The look of every in-game ImGui menu (F10 settings, F8 dev menu, prompts): the launcher's haunted-mansion colours,
// Roboto for text, Luckiest Guy for titles, rounded "board" panels and wooden "plank" buttons.
namespace OverlayTheme {

// AuroraConfig::imGuiInitCallback: loads the fonts (scaled for the display) and sets the style.
void Initialize(const AuroraWindowSize* size);

// The display scale the fonts and the style were built for (1 = 100 %).
float Scale();
// v pixels at that scale.
inline float Px(float v) { return v * Scale(); }

ImFont* Body();     // Roboto 17 px: the default font
ImFont* Small();    // Roboto 14 px: hints, footers
ImFont* Heading();  // Luckiest Guy 22 px: section titles, planks
ImFont* Title();    // Luckiest Guy 40 px: panel titles

enum class Colour {
    Ink, Cream, CreamDim, Lime, LimeDeep, Gold, Purple, PurpleDeep, BoardTop, BoardBottom, Field, Good, Warn,
    // The Switch gadget console (below): steel, the LCD readouts, the Scooby-Scope's phosphor and the keypad keys.
    Steel, SteelDeep, SteelLight, Plate, PlateEdge, Lcd, Amber, PanelText, PanelTextBright, Crt, Phosphor, PhosphorDim,
    Bezel, LedGreen, LedRed, KeyRed, KeyAmber, KeyGreen, KeyBlue, KeyPurple, KeyTeal, TitleBlue, TitleNavy,
};
ImU32 Col(Colour colour, float alpha = 1.0f);
ImVec4 Vec(Colour colour, float alpha = 1.0f);
// The colour for key names and titles in text: lime on the PC board, amber on the Switch console.
ImVec4 Accent();

// Text with an outline (the launcher's sign lettering).
void OutlinedText(ImDrawList* list, ImFont* font, ImVec2 pos, ImU32 fill, ImU32 outline, float thickness,
                  const char* text);
// The board behind a panel: rounded, purple gradient, ink edge, a thin lime rim. On Switch: the console's riveted
// steel panel.
void Board(ImDrawList* list, ImVec2 min, ImVec2 max, float rounding);

// A wooden plank button (tabs and big actions): lime when selected/primary, purple otherwise. Gamepad-navigable.
bool Plank(const char* label, bool selected, ImVec2 size);
// A plank that does something rather than choosing a page: dark, with its edge and lettering in `colour`.
bool ActionPlank(const char* label, Colour colour, ImVec2 size);
// A switch for a setting: the knob on the right = on. Returns true when clicked (and flips *value). On Switch: a
// rocker on the right of the row, its label on the left.
bool Toggle(const char* label, bool* value);
// A section title in Luckiest Guy with a lime rule under it.
void SectionTitle(const char* text);
// Dim, wrapped explanation text. On Switch a Hint under a settings row moves to the Scooby-Scope while that row is
// focused, so it stops pushing the rows below it down; any other Hint stays where it is.
void Hint(const char* text);
// A settings row: the label in the left column, then the cursor at the control column with the next item's width
// set. Use "##id" labels on the control.
void RowLabel(const char* label, float labelWidth, float controlWidth);

// A settings row that picks one of `count` labels: "Label##id". `current` is the shown index, or -1 for a value that is
// none of them (then `preview` shows). `aside` is dim text beside the control (the picture size), `disabled` an
// optional mask of labels that can't be picked. Returns the newly picked index, or -1 when nothing changed.
// PC: RowLabel and a combo, as the pages had. Switch: a dial for up to four short labels, else an LCD selector; both
// change with left / right on the D-pad (and A, or a tap) without opening a list.
int Choice(const char* label, int current, const char* const* labels, int count, float labelWidth, float controlWidth,
           const char* preview = nullptr, const char* aside = nullptr, const bool* disabled = nullptr);
// A 0..max slider row ("Label##id"): RowLabel and SliderInt on PC, a console fader on Switch.
bool Fader(const char* label, int* value, int max, const char* format, float labelWidth, float controlWidth);
// Help for the item just drawn: a tooltip while it is hovered on PC, the Scooby-Scope while it is focused on Switch
// (under `heading`, or the last row's label).
void ItemHelp(const char* text, const char* heading = nullptr);

#if defined(__SWITCH__)
// The Switch gadget console: the settings board drawn as the game's own options console. Only the Switch build
// has these (settings_overlay.cpp's console board), so the PC board above stays FrightWorks' own.
// A coloured keypad key (the page tabs), pressed in when selected. `colour` is one of the Key* colours.
bool KeypadKey(const char* label, bool selected, Colour colour, ImVec2 size);
// A round controller button with its letter ("A", "B", "L", "-"), as drawn in the console's footer.
void PadGlyph(ImDrawList* list, ImVec2 centre, float radius, const char* glyph, ImU32 fill);
// The Scooby-Scope: a green CRT with a heading and wrapped text, three lamps under it (red, amber, green; `lamps` has
// bit 0 for red lit, bit 1 amber, bit 2 green) and its name plate.
void ScopeMonitor(ImDrawList* list, ImVec2 min, ImVec2 max, const char* heading, const char* text, unsigned lamps);
// The help a focused row left for the Scope this frame (ItemHelp, or a Hint under a row); false when there is none.
// Taking it clears it for the next frame.
bool TakeScopeHelp(const char** heading, const char** text);
#endif

} // namespace OverlayTheme
