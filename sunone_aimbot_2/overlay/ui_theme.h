#pragma once

#include "imgui/imgui.h"

// Direction A: Deep Space + Aurora Blue (with the instrument-like numeric
// treatment from Direction B). Every color used by the rebuilt UI lives here.
namespace OverlayTheme
{
constexpr ImU32 WindowBg     = IM_COL32(13, 15, 20, 255);
constexpr ImU32 SidebarBg    = IM_COL32(17, 20, 27, 255);
constexpr ImU32 ContentBg    = IM_COL32(21, 25, 34, 255);
constexpr ImU32 PanelBg      = IM_COL32(25, 30, 40, 255);
constexpr ImU32 InputBg      = IM_COL32(32, 38, 50, 255);
constexpr ImU32 HoverBg      = IM_COL32(39, 46, 59, 255);
constexpr ImU32 ActiveBg     = IM_COL32(47, 56, 72, 255);
constexpr ImU32 Line         = IM_COL32(42, 48, 61, 255);
constexpr ImU32 LineSoft     = IM_COL32(35, 42, 54, 255);
constexpr ImU32 RowLine      = IM_COL32(34, 41, 52, 255);
constexpr ImU32 Track        = IM_COL32(42, 48, 61, 255);
constexpr ImU32 Accent       = IM_COL32(79, 140, 255, 255);
constexpr ImU32 AccentHover  = IM_COL32(104, 160, 255, 255);
constexpr ImU32 AccentActive = IM_COL32(60, 118, 230, 255);
constexpr ImU32 AccentSoft   = IM_COL32(79, 140, 255, 38);
constexpr ImU32 AccentInk    = IM_COL32(6, 17, 31, 255);
constexpr ImU32 Accent2      = IM_COL32(53, 212, 199, 255);
constexpr ImU32 Text         = IM_COL32(240, 243, 248, 255);
constexpr ImU32 Text2        = IM_COL32(160, 169, 186, 255);
constexpr ImU32 Muted        = IM_COL32(137, 148, 168, 255);
constexpr ImU32 Success      = IM_COL32(54, 211, 153, 255);
constexpr ImU32 Warning      = IM_COL32(245, 185, 76, 255);
constexpr ImU32 Error        = IM_COL32(248, 113, 113, 255);
constexpr ImU32 SwitchOff    = IM_COL32(36, 43, 56, 255);
constexpr ImU32 Knob         = IM_COL32(240, 243, 248, 255);

inline ImVec4 ToVec4(ImU32 color)
{
    return ImGui::ColorConvertU32ToFloat4(color);
}

inline ImU32 WithAlpha(ImU32 color, float alpha)
{
    ImVec4 value = ToVec4(color);
    value.w *= alpha;
    return ImGui::ColorConvertFloat4ToU32(value);
}

inline ImU32 Mix(ImU32 a, ImU32 b, float t)
{
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    const ImVec4 av = ToVec4(a);
    const ImVec4 bv = ToVec4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(
        av.x + (bv.x - av.x) * t,
        av.y + (bv.y - av.y) * t,
        av.z + (bv.z - av.z) * t,
        av.w + (bv.w - av.w) * t));
}
}

namespace OverlayFonts
{
extern ImFont* UI;
extern ImFont* Bold;
extern ImFont* Title;
extern ImFont* Mono;
}

// Effective runtime UI scale (config overlay_ui_scale, 1.0 at 100%).
float OverlayRuntimeUiScale();
