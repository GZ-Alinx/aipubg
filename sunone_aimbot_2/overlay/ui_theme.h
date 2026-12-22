#pragma once

#include "imgui/imgui.h"

// DJJ / 大将军 design system (dark titanium + restrained champagne gold).
// Every color used by the rebuilt UI lives here.
namespace OverlayTheme
{
constexpr ImU32 WindowBg     = IM_COL32(16, 17, 19, 255);   // #101113 canvas
constexpr ImU32 SidebarBg    = IM_COL32(25, 27, 31, 255);   // #191B1F surface
constexpr ImU32 ContentBg    = IM_COL32(16, 17, 19, 255);   // canvas
constexpr ImU32 PanelBg      = IM_COL32(25, 27, 31, 255);   // surface
constexpr ImU32 InputBg      = IM_COL32(37, 40, 45, 255);   // #25282D control
constexpr ImU32 HoverBg      = IM_COL32(48, 52, 59, 255);   // #30343B hover
constexpr ImU32 ActiveBg     = IM_COL32(56, 61, 68, 255);
constexpr ImU32 Line         = IM_COL32(52, 56, 63, 255);   // #34383F divider
constexpr ImU32 LineSoft     = IM_COL32(42, 46, 52, 255);
constexpr ImU32 RowLine      = IM_COL32(40, 43, 49, 255);
constexpr ImU32 Track        = IM_COL32(52, 56, 63, 255);
constexpr ImU32 Accent       = IM_COL32(212, 175, 104, 255); // #D4AF68 gold
constexpr ImU32 AccentHover  = IM_COL32(240, 210, 149, 255); // #F0D295 gold-hover
constexpr ImU32 AccentActive = IM_COL32(191, 153, 80, 255);
constexpr ImU32 AccentSoft   = IM_COL32(212, 175, 104, 30);
constexpr ImU32 AccentInk    = IM_COL32(16, 17, 19, 255);   // on-gold
constexpr ImU32 Accent2      = IM_COL32(135, 183, 255, 255); // #87B7FF info
constexpr ImU32 Text         = IM_COL32(240, 242, 245, 255); // #F0F2F5
constexpr ImU32 Text2        = IM_COL32(173, 180, 192, 255); // #ADB4C0
constexpr ImU32 Muted        = IM_COL32(126, 135, 148, 255);
constexpr ImU32 Success      = IM_COL32(82, 211, 161, 255);  // #52D3A1
constexpr ImU32 Warning      = IM_COL32(244, 184, 96, 255);  // #F4B860
constexpr ImU32 Error        = IM_COL32(255, 133, 133, 255); // #FF8585
constexpr ImU32 SwitchOff    = IM_COL32(42, 45, 51, 255);
constexpr ImU32 Knob         = IM_COL32(240, 242, 245, 255);
constexpr ImU32 BorderStrong = IM_COL32(101, 108, 120, 255); // #656C78 input outline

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
