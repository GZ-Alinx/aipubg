#ifndef OVERLAY_UI_SECTIONS_H
#define OVERLAY_UI_SECTIONS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#include "imgui/imgui.h"
#include "zh_cn.h"
#include "overlay/ui_theme.h"

namespace OverlayUI
{
inline float S(float value) noexcept { return value * std::max(0.5f, OverlayRuntimeUiScale()); }
inline float UiScale() noexcept { return std::max(0.5f, OverlayRuntimeUiScale()); }

struct SettingRow
{
    ImVec2 min;
    ImVec2 max;
    float controlWidth;
};

enum class Glyph
{
    None, Sliders, Mouse, Keyboard, Book, Crosshair, Target, Recoil, Scan, Scope, Layers, Bolt,
    Monitor, Shield, Trigger, File, Import, Export, Check, Rotate, ChevronLeft, ChevronRight, ChevronDown
};

enum class ButtonKind { Primary, Secondary, Ghost, Danger };

inline void DrawGlyph(ImDrawList* draw, Glyph glyph, const ImVec2& center, float size, ImU32 color, float thickness = 1.7f)
{
    if (!draw || glyph == Glyph::None) return;
    const float u = size / 18.0f;
    const auto P = [&](float x, float y) { return ImVec2(center.x + x * u, center.y + y * u); };
    const float a = std::max(1.0f, thickness);
    switch (glyph)
    {
    case Glyph::Sliders:
        for (int i = 0; i < 3; ++i)
        {
            const float y = -5.0f + i * 5.0f;
            const float k = -4.0f + i * 4.0f;
            draw->AddLine(P(-7.0f, y), P(7.0f, y), color, a);
            draw->AddCircleFilled(P(k, y), 1.8f * u, color, 10);
        }
        break;
    case Glyph::Mouse:
        draw->AddRect(P(-5.0f, -8.0f), P(5.0f, 8.0f), color, 4.5f * u, 0, a);
        draw->AddLine(P(0.0f, -8.0f), P(0.0f, -3.0f), color, a);
        break;
    case Glyph::Keyboard:
        draw->AddRect(P(-8.0f, -5.5f), P(8.0f, 5.5f), color, 2.0f * u, 0, a);
        for (int i = 0; i < 4; ++i) draw->AddCircleFilled(P(-5.0f + i * 3.2f, -2.0f), 0.7f * u, color, 6);
        for (int i = 0; i < 3; ++i) draw->AddCircleFilled(P(-4.0f + i * 4.0f, 2.2f), 0.7f * u, color, 6);
        draw->AddLine(P(-5.0f, 4.0f), P(5.0f, 4.0f), color, a);
        break;
    case Glyph::Book:
        draw->AddLine(P(0.0f, -5.0f), P(0.0f, 7.0f), color, a);
        draw->AddLine(P(0.0f, -5.0f), P(-7.0f, -6.5f), color, a);
        draw->AddLine(P(-7.0f, -6.5f), P(-7.0f, 6.0f), color, a);
        draw->AddLine(P(-7.0f, 6.0f), P(0.0f, 7.0f), color, a);
        draw->AddLine(P(0.0f, -5.0f), P(7.0f, -6.5f), color, a);
        draw->AddLine(P(7.0f, -6.5f), P(7.0f, 6.0f), color, a);
        draw->AddLine(P(7.0f, 6.0f), P(0.0f, 7.0f), color, a);
        break;
    case Glyph::Crosshair:
        draw->AddCircle(center, 6.2f * u, color, 28, a);
        draw->AddLine(P(-8.5f, 0.0f), P(-4.0f, 0.0f), color, a);
        draw->AddLine(P(4.0f, 0.0f), P(8.5f, 0.0f), color, a);
        draw->AddLine(P(0.0f, -8.5f), P(0.0f, -4.0f), color, a);
        draw->AddLine(P(0.0f, 4.0f), P(0.0f, 8.5f), color, a);
        draw->AddCircleFilled(center, 1.0f * u, color, 8);
        break;
    case Glyph::Target:
        draw->AddCircle(center, 7.2f * u, color, 28, a);
        draw->AddCircle(center, 3.2f * u, color, 24, a);
        draw->AddLine(P(-8.8f, 0.0f), P(-5.2f, 0.0f), color, a);
        draw->AddLine(P(5.2f, 0.0f), P(8.8f, 0.0f), color, a);
        draw->AddLine(P(0.0f, -8.8f), P(0.0f, -5.2f), color, a);
        draw->AddLine(P(0.0f, 5.2f), P(0.0f, 8.8f), color, a);
        break;
    case Glyph::Recoil:
        draw->AddLine(P(-6.0f, 7.0f), P(-6.0f, 1.0f), color, 2.0f * a);
        draw->AddLine(P(-2.0f, 7.0f), P(-2.0f, -4.0f), color, 2.0f * a);
        draw->AddLine(P(2.0f, 7.0f), P(2.0f, 0.0f), color, 2.0f * a);
        draw->AddLine(P(6.0f, 7.0f), P(6.0f, -6.0f), color, 2.0f * a);
        break;
    case Glyph::Scan:
        draw->AddLine(P(-7.0f, -4.0f), P(-7.0f, -6.5f), color, a);
        draw->AddLine(P(-7.0f, -6.5f), P(-4.0f, -6.5f), color, a);
        draw->AddLine(P(4.0f, -6.5f), P(7.0f, -6.5f), color, a);
        draw->AddLine(P(7.0f, -6.5f), P(7.0f, -4.0f), color, a);
        draw->AddLine(P(7.0f, 4.0f), P(7.0f, 6.5f), color, a);
        draw->AddLine(P(7.0f, 6.5f), P(4.0f, 6.5f), color, a);
        draw->AddLine(P(-4.0f, 6.5f), P(-7.0f, 6.5f), color, a);
        draw->AddLine(P(-7.0f, 6.5f), P(-7.0f, 4.0f), color, a);
        draw->AddCircle(center, 3.0f * u, color, 20, a);
        draw->AddLine(P(2.0f, 2.0f), P(6.0f, 6.0f), color, a);
        break;
    case Glyph::Scope:
        draw->AddCircle(center, 7.0f * u, color, 28, a);
        draw->AddLine(P(-9.0f, 0.0f), P(9.0f, 0.0f), color, a);
        draw->AddLine(P(0.0f, -9.0f), P(0.0f, 9.0f), color, a);
        draw->AddCircle(center, 2.0f * u, color, 16, a);
        break;
    case Glyph::Layers:
        draw->AddLine(P(-7.0f, -3.0f), P(0.0f, -7.0f), color, a);
        draw->AddLine(P(0.0f, -7.0f), P(7.0f, -3.0f), color, a);
        draw->AddLine(P(-7.0f, 0.0f), P(0.0f, 4.0f), color, a);
        draw->AddLine(P(0.0f, 4.0f), P(7.0f, 0.0f), color, a);
        draw->AddLine(P(-7.0f, 4.0f), P(0.0f, 8.0f), color, a);
        draw->AddLine(P(0.0f, 8.0f), P(7.0f, 4.0f), color, a);
        break;
    case Glyph::Bolt:
        draw->AddLine(P(1.5f, -9.0f), P(-5.5f, 1.0f), color, a);
        draw->AddLine(P(-5.5f, 1.0f), P(0.0f, 1.0f), color, a);
        draw->AddLine(P(0.0f, 1.0f), P(-1.5f, 9.0f), color, a);
        draw->AddLine(P(-1.5f, 9.0f), P(5.5f, -1.0f), color, a);
        draw->AddLine(P(5.5f, -1.0f), P(0.0f, -1.0f), color, a);
        draw->AddLine(P(0.0f, -1.0f), P(1.5f, -9.0f), color, a);
        break;
    case Glyph::Monitor:
        draw->AddRect(P(-8.0f, -6.5f), P(8.0f, 5.0f), color, 1.8f * u, 0, a);
        draw->AddLine(P(0.0f, 5.0f), P(0.0f, 8.0f), color, a);
        draw->AddLine(P(-4.5f, 8.0f), P(4.5f, 8.0f), color, a);
        break;
    case Glyph::Shield:
        draw->AddLine(P(0.0f, -8.5f), P(7.0f, -6.0f), color, a);
        draw->AddLine(P(7.0f, -6.0f), P(6.2f, 2.0f), color, a);
        draw->AddLine(P(6.2f, 2.0f), P(0.0f, 8.5f), color, a);
        draw->AddLine(P(0.0f, 8.5f), P(-6.2f, 2.0f), color, a);
        draw->AddLine(P(-6.2f, 2.0f), P(-7.0f, -6.0f), color, a);
        draw->AddLine(P(-7.0f, -6.0f), P(0.0f, -8.5f), color, a);
        draw->AddLine(P(-3.0f, 0.0f), P(-0.6f, 2.6f), color, a);
        draw->AddLine(P(-0.6f, 2.6f), P(3.5f, -2.0f), color, a);
        break;
    case Glyph::Trigger:
        draw->AddRect(P(-5.0f, -8.0f), P(5.0f, 8.0f), color, 4.5f * u, 0, a);
        draw->AddLine(P(0.0f, -8.0f), P(0.0f, -3.0f), color, a);
        break;
    case Glyph::File:
        draw->AddLine(P(-5.0f, -8.0f), P(2.0f, -8.0f), color, a);
        draw->AddLine(P(2.0f, -8.0f), P(6.0f, -4.0f), color, a);
        draw->AddLine(P(6.0f, -4.0f), P(6.0f, 8.0f), color, a);
        draw->AddLine(P(6.0f, 8.0f), P(-5.0f, 8.0f), color, a);
        draw->AddLine(P(-5.0f, 8.0f), P(-5.0f, -8.0f), color, a);
        draw->AddLine(P(2.0f, -8.0f), P(2.0f, -4.0f), color, a);
        draw->AddLine(P(2.0f, -4.0f), P(6.0f, -4.0f), color, a);
        break;
    case Glyph::Import:
        draw->AddLine(P(0.0f, -7.0f), P(0.0f, 3.0f), color, a);
        draw->AddLine(P(-4.0f, -1.0f), P(0.0f, 3.0f), color, a);
        draw->AddLine(P(4.0f, -1.0f), P(0.0f, 3.0f), color, a);
        draw->AddLine(P(-7.0f, 4.0f), P(-7.0f, 7.0f), color, a);
        draw->AddLine(P(-7.0f, 7.0f), P(7.0f, 7.0f), color, a);
        draw->AddLine(P(7.0f, 7.0f), P(7.0f, 4.0f), color, a);
        break;
    case Glyph::Export:
        draw->AddLine(P(0.0f, 3.0f), P(0.0f, -7.0f), color, a);
        draw->AddLine(P(-4.0f, -3.0f), P(0.0f, -7.0f), color, a);
        draw->AddLine(P(4.0f, -3.0f), P(0.0f, -7.0f), color, a);
        draw->AddLine(P(-7.0f, 4.0f), P(-7.0f, 7.0f), color, a);
        draw->AddLine(P(-7.0f, 7.0f), P(7.0f, 7.0f), color, a);
        draw->AddLine(P(7.0f, 7.0f), P(7.0f, 4.0f), color, a);
        break;
    case Glyph::Check:
        draw->AddLine(P(-6.0f, 0.5f), P(-2.0f, 4.5f), color, std::max(1.7f, thickness));
        draw->AddLine(P(-2.0f, 4.5f), P(6.5f, -4.5f), color, std::max(1.7f, thickness));
        break;
    case Glyph::Rotate:
        draw->PathArcTo(center, 6.6f * u, 0.6f, 5.5f, 22);
        draw->PathStroke(color, 0, a);
        draw->AddLine(P(-3.0f, -8.5f), P(0.0f, -8.0f), color, a);
        draw->AddLine(P(0.0f, -8.0f), P(1.5f, -5.0f), color, a);
        break;
    case Glyph::ChevronLeft:
        draw->AddLine(P(2.5f, -5.0f), P(-2.5f, 0.0f), color, a);
        draw->AddLine(P(-2.5f, 0.0f), P(2.5f, 5.0f), color, a);
        break;
    case Glyph::ChevronRight:
        draw->AddLine(P(-2.5f, -5.0f), P(2.5f, 0.0f), color, a);
        draw->AddLine(P(2.5f, 0.0f), P(-2.5f, 5.0f), color, a);
        break;
    case Glyph::ChevronDown:
        draw->AddLine(P(-5.0f, -2.5f), P(0.0f, 2.5f), color, a);
        draw->AddLine(P(0.0f, 2.5f), P(5.0f, -2.5f), color, a);
        break;
    default: break;
    }
}

inline float AnimateFloat(const char* id, float target, float speed = 16.0f, float initial = 0.0f) noexcept
{
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float* value = storage->GetFloatRef(ImGui::GetID(id), initial);
    const float dt = std::min(ImGui::GetIO().DeltaTime, 1.0f / 15.0f);
    const float step = 1.0f - std::exp(-speed * dt);
    *value += (target - *value) * step;
    if (std::abs(*value - target) < 0.001f) *value = target;
    return *value;
}

inline ImU32 LerpColor(ImU32 a, ImU32 b, float t) noexcept { return OverlayTheme::Mix(a, b, t); }

inline void SplitHint(const char* display, std::string& main, std::string& hint)
{
    main = display ? display : "";
    const size_t pipe = main.find('|');
    if (pipe == std::string::npos) { hint.clear(); return; }
    hint = main.substr(pipe + 1);
    main.erase(pipe);
}

inline void DrawHintLabel(ImDrawList* draw, const std::string& main, const std::string& hint, ImVec2 start, float centerY, ImU32 mainColor, ImU32 hintColor)
{
    ImFont* font = ImGui::GetFont();
    if (!font) return;
    const float size = ImGui::GetFontSize();
    const ImVec2 mainSize = ImGui::CalcTextSize(main.c_str());
    draw->AddText(font, size, ImVec2(start.x, centerY - mainSize.y * 0.5f), mainColor, main.c_str());
    if (!hint.empty())
    {
        const float hintSize = size * 0.84f;
        const ImVec2 hintExtent = font->CalcTextSizeA(hintSize, FLT_MAX, 0.0f, hint.c_str());
        draw->AddText(font, hintSize, ImVec2(start.x + mainSize.x + S(6.0f), centerY - hintExtent.y * 0.5f + S(0.6f)), hintColor, hint.c_str());
    }
}

inline float RowHover(const ImVec2& min, const ImVec2& max)
{
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseHoveringRect(min, max, false);
    return AnimateFloat("##row_hover", hovered ? 1.0f : 0.0f, 18.0f, 0.0f);
}

inline void DrawRowDecor(ImDrawList* draw, const ImVec2& min, const ImVec2& max, float hover)
{
    if (hover > 0.01f)
        draw->AddRectFilled(ImVec2(min.x + S(4.0f), min.y + S(1.0f)), ImVec2(max.x - S(4.0f), max.y - S(1.0f)),
            OverlayTheme::Mix(OverlayTheme::PanelBg, OverlayTheme::HoverBg, hover * 0.7f), S(6.0f));
    draw->AddLine(ImVec2(min.x + S(12.0f), max.y - 1.0f), ImVec2(max.x - S(12.0f), max.y - 1.0f),
        OverlayTheme::WithAlpha(OverlayTheme::RowLine, 0.86f), 1.0f);
}

inline void DrawRowLabels(ImDrawList* draw, const char* label, const ImVec2& min, const ImVec2& max)
{
    std::string main, hint;
    SplitHint(SunZh::Zh(label), main, hint);
    const float y = min.y + (max.y - min.y) * 0.5f;
    DrawHintLabel(draw, main, hint, ImVec2(min.x + S(12.0f), min.y), y, OverlayTheme::Text, OverlayTheme::Muted);
}

inline bool IsRowHovered(const ImVec2& min, const ImVec2& max)
{
    return ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(min, max, false);
}

// ── Shared generic row (kept API-compatible for other pages) ──────────────
inline SettingRow BeginSettingRow(const char* label, float height = 40.0f, float controlRatio = 0.44f) noexcept
{
    ImGui::PushID(label);
    const float h = S(height);
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 rowMax(rowMin.x + avail, rowMin.y + h);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float hover = RowHover(rowMin, rowMax);
    DrawRowDecor(draw, rowMin, rowMax, hover);
    DrawRowLabels(draw, label, rowMin, rowMax);

    const float cw = std::clamp(avail * std::clamp(controlRatio, 0.08f, 0.70f), S(64.0f), std::min(S(320.0f), avail - S(54.0f)));
    const float cy = rowMin.y + (h - ImGui::GetFrameHeight()) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(rowMax.x - cw - S(12.0f), cy));
    ImGui::SetNextItemWidth(cw);
    return { rowMin, rowMax, cw };
}

inline void EndSettingRow(const SettingRow& row) noexcept
{
    ImGui::SetCursorScreenPos(row.min);
    ImGui::Dummy(ImVec2(row.max.x - row.min.x, row.max.y - row.min.y));
    ImGui::PopID();
}

inline bool DrawSwitch(const char* id, bool value, const ImVec2& topLeft, float width = 36.0f, float height = 20.0f)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float w = S(width), h = S(height);
    const ImVec2 a = topLeft;
    const ImVec2 b(a.x + w, a.y + h);
    float* anim = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID(id), value ? 1.0f : 0.0f);
    const float dt = std::min(ImGui::GetIO().DeltaTime, 1.0f / 15.0f);
    *anim += ((value ? 1.0f : 0.0f) - *anim) * (1.0f - std::exp(-18.0f * dt));
    if (std::abs(*anim - (value ? 1.0f : 0.0f)) < 0.002f) *anim = value ? 1.0f : 0.0f;
    const float t = *anim;
    const ImU32 bg = OverlayTheme::Mix(OverlayTheme::SwitchOff, OverlayTheme::Accent, t);
    draw->AddRectFilled(a, b, bg, h * 0.5f);
    draw->AddRect(a, b, OverlayTheme::Mix(OverlayTheme::Line, OverlayTheme::Accent, t), h * 0.5f, 0, 1.0f);
    const float knobR = (h - S(6.0f)) * 0.5f;
    const float kx = a.x + S(3.0f) + knobR + t * (w - S(6.0f) - knobR * 2.0f);
    const ImVec2 kc(kx, a.y + h * 0.5f);
    draw->AddCircleFilled(kc, knobR + S(0.6f), OverlayTheme::WithAlpha(IM_COL32(0, 0, 0, 85), 1.0f), 20);
    draw->AddCircleFilled(kc, knobR, OverlayTheme::Knob, 20);
    return *anim;
}

inline bool CheckboxRow(const char* label, bool* value, const char* id = "##value") noexcept
{
    if (!value) return false;
    ImGui::PushID(label);
    const float h = S(40.0f);
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 rowMax(rowMin.x + avail, rowMin.y + h);
    ImGui::SetCursorScreenPos(rowMin);
    const bool clicked = ImGui::InvisibleButton(id && id[0] ? id : "##toggle", ImVec2(avail, h));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float hover = RowHover(rowMin, rowMax);
    DrawRowDecor(draw, rowMin, rowMax, hover);
    DrawRowLabels(draw, label, rowMin, rowMax);
    const float w = S(36.0f), sh = S(20.0f);
    DrawSwitch("##switch", *value, ImVec2(rowMax.x - S(12.0f) - w, rowMin.y + (h - sh) * 0.5f));
    if (hovered)
        draw->AddRect(ImVec2(rowMin.x + S(4.0f), rowMin.y + S(1.0f)), ImVec2(rowMax.x - S(4.0f), rowMax.y - S(1.0f)),
            OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.20f), S(6.0f), 0, 1.0f);
    ImGui::SetCursorScreenPos(rowMin);
    ImGui::Dummy(ImVec2(avail, h));
    ImGui::PopID();
    bool changed = false;
    if (clicked) { *value = !*value; changed = true; }
    return changed;
}

struct SliderBlockResult { bool changed = false; bool finished = false; };

inline SliderBlockResult DrawSliderBlock(const char* label, float* value, float minValue, float maxValue, const char* format, bool integer, const ImVec2& pos, float width, float height)
{
    SliderBlockResult result;
    if (!value) return result;
    *value = std::clamp(*value, minValue, maxValue);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float h = std::max(S(38.0f), height);
    const float inputH = S(22.0f);
    const float inputW = S(46.0f);
    const ImVec2 rowMin(pos.x, pos.y);
    const ImVec2 rowMax(pos.x + width, pos.y + h);

    std::string main, hint;
    SplitHint(SunZh::Zh(label), main, hint);
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    const ImVec2 mainSize = ImGui::CalcTextSize(main.c_str());
    const float labelY = rowMin.y + S(6.0f) + std::max(0.0f, (inputH - mainSize.y) * 0.5f);
    draw->AddText(font, fs, ImVec2(rowMin.x, labelY), OverlayTheme::Text, main.c_str());
    if (!hint.empty())
    {
        const float hs = fs * 0.84f;
        const ImVec2 hintSize = font->CalcTextSizeA(hs, FLT_MAX, 0.0f, hint.c_str());
        draw->AddText(font, hs, ImVec2(rowMin.x + mainSize.x + S(6.0f), labelY + (mainSize.y - hintSize.y) * 0.5f), OverlayTheme::Muted, hint.c_str());
    }

    // Inline numeric input (direct typing is supported).
    bool numChanged = false;
    bool numFinished = false;
    ImGui::PushID("##number");
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(5.0f), S(3.0f)));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(5.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, OverlayTheme::ToVec4(OverlayTheme::InputBg));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, OverlayTheme::ToVec4(OverlayTheme::HoverBg));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, OverlayTheme::ToVec4(OverlayTheme::ActiveBg));
    ImGui::PushStyleColor(ImGuiCol_Border, OverlayTheme::ToVec4(OverlayTheme::LineSoft));
    ImGui::SetCursorScreenPos(ImVec2(rowMax.x - inputW, rowMin.y + S(2.0f)));
    ImGui::SetNextItemWidth(inputW);
    if (integer)
    {
        int iv = static_cast<int>(std::lround(*value));
        if (ImGui::InputInt("##num", &iv, 0, 0))
        {
            *value = static_cast<float>(std::clamp(iv, static_cast<int>(std::ceil(minValue)), static_cast<int>(std::floor(maxValue))));
            numChanged = true;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) numFinished = true;
    }
    else
    {
        float fv = *value;
        if (ImGui::InputFloat("##num", &fv, 0.0f, 0.0f, format))
        {
            *value = std::clamp(fv, minValue, maxValue);
            numChanged = true;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) numFinished = true;
    }
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    ImGui::PopID();

    result.changed = numChanged;
    result.finished = numFinished;

    // Track
    const float trackY = rowMax.y - S(14.0f);
    const float trackX = rowMin.x;
    const float trackW = std::max(8.0f, width);
    ImGui::PushID("##slider");
    ImGui::SetCursorScreenPos(ImVec2(trackX, trackY - S(8.0f)));
    const bool clicked = ImGui::InvisibleButton("##track", ImVec2(trackW, S(18.0f)));
    const bool active = ImGui::IsItemActive();
    const bool hovered = ImGui::IsItemHovered();
    const bool released = ImGui::IsItemDeactivated();
    if (active)
    {
        const float mouseX = ImGui::GetIO().MousePos.x;
        const float t = std::clamp((mouseX - trackX) / trackW, 0.0f, 1.0f);
        float next = minValue + t * (maxValue - minValue);
        if (integer) next = std::round(next);
        next = std::clamp(next, minValue, maxValue);
        if (std::abs(next - *value) > (integer ? 0.0f : 1e-6f))
        {
            *value = next;
            result.changed = true;
        }
    }
    if (released) result.finished = true;
    ImGui::PopID();

    const float t = std::clamp((*value - minValue) / std::max(1e-6f, maxValue - minValue), 0.0f, 1.0f);
    const float cy = trackY;
    const ImVec2 a(trackX, cy - S(2.0f));
    const ImVec2 b(trackX + trackW, cy + S(2.0f));
    draw->AddRectFilled(a, b, OverlayTheme::Track, S(2.0f));
    // Instrument ticks (fine, low contrast) — borrowed from Direction B.
    for (int i = 0; i <= 10; ++i)
    {
        const float tx = trackX + trackW * (static_cast<float>(i) / 10.0f);
        draw->AddLine(ImVec2(tx, cy + S(6.0f)), ImVec2(tx, cy + S(9.0f)), OverlayTheme::WithAlpha(OverlayTheme::Line, 0.50f), 1.0f);
    }
    draw->AddRectFilled(a, ImVec2(trackX + trackW * t, cy + S(2.0f)), OverlayTheme::Accent, S(2.0f));
    const ImVec2 kc(trackX + trackW * t, cy);
    const float kr = (active || hovered) ? S(7.0f) : S(6.0f);
    draw->AddCircleFilled(kc, kr + S(2.0f), OverlayTheme::PanelBg, 22);
    draw->AddCircleFilled(kc, kr, OverlayTheme::Accent, 22);
    if (active) draw->AddCircle(kc, kr + S(3.0f), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.35f), 22, 1.0f);
    return result;
}

inline bool SliderFloatRow(const char* label, float* value, float minValue, float maxValue, const char* format = "%.3f", const char* id = "##value", bool* finished = nullptr) noexcept
{
    if (!value) return false;
    ImGui::PushID(label);
    const float h = S(46.0f);
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 rowMax(rowMin.x + avail, rowMin.y + h);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float hover = RowHover(rowMin, rowMax);
    DrawRowDecor(draw, rowMin, rowMax, hover);
    const SliderBlockResult result = DrawSliderBlock(label, value, minValue, maxValue, format, false, ImVec2(rowMin.x + S(12.0f), rowMin.y), avail - S(24.0f), h);
    if (finished) *finished = result.finished;
    ImGui::SetCursorScreenPos(rowMin);
    ImGui::Dummy(ImVec2(avail, h));
    ImGui::PopID();
    return result.changed;
}

inline bool SliderIntRow(const char* label, int* value, int minValue, int maxValue, const char* format = "%d", const char* id = "##value", bool* finished = nullptr) noexcept
{
    if (!value) return false;
    float f = static_cast<float>(*value);
    ImGui::PushID(label);
    const float h = S(46.0f);
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 rowMax(rowMin.x + avail, rowMin.y + h);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float hover = RowHover(rowMin, rowMax);
    DrawRowDecor(draw, rowMin, rowMax, hover);
    const SliderBlockResult result = DrawSliderBlock(label, &f, static_cast<float>(minValue), static_cast<float>(maxValue), format, true, ImVec2(rowMin.x + S(12.0f), rowMin.y), avail - S(24.0f), h);
    *value = std::clamp(static_cast<int>(std::lround(f)), minValue, maxValue);
    if (finished) *finished = result.finished;
    ImGui::SetCursorScreenPos(rowMin);
    ImGui::Dummy(ImVec2(avail, h));
    ImGui::PopID();
    return result.changed;
}

inline bool DualSliderFloatRow(const char* labelA, float* a, float minA, float maxA, const char* fmtA,
    const char* labelB, float* b, float minB, float maxB, const char* fmtB,
    bool* finishedA = nullptr, bool* finishedB = nullptr) noexcept
{
    if (!a || !b) return false;
    ImGui::PushID(labelA);
    const float h = S(48.0f);
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 rowMax(rowMin.x + avail, rowMin.y + h);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float hover = RowHover(rowMin, rowMax);
    DrawRowDecor(draw, rowMin, rowMax, hover);
    const float gap = S(16.0f);
    const float half = std::max(S(60.0f), (avail - S(24.0f) - gap) * 0.5f);
    ImGui::PushID("##left");
    const SliderBlockResult ra = DrawSliderBlock(labelA, a, minA, maxA, fmtA, false, ImVec2(rowMin.x + S(12.0f), rowMin.y), half, h);
    ImGui::PopID();
    ImGui::PushID("##right");
    const SliderBlockResult rb = DrawSliderBlock(labelB, b, minB, maxB, fmtB, false, ImVec2(rowMin.x + S(12.0f) + half + gap, rowMin.y), half, h);
    ImGui::PopID();
    if (finishedA) *finishedA = ra.finished;
    if (finishedB) *finishedB = rb.finished;
    ImGui::SetCursorScreenPos(rowMin);
    ImGui::Dummy(ImVec2(avail, h));
    ImGui::PopID();
    return ra.changed || rb.changed;
}

inline bool InputTextRow(const char* label, char* buffer, size_t bufferSize, ImGuiInputTextFlags flags = 0, const char* id = "##value") noexcept
{
    const SettingRow row = BeginSettingRow(label);
    const bool changed = ImGui::InputText(id, buffer, bufferSize, flags);
    EndSettingRow(row);
    return changed;
}

inline bool InputIntRow(const char* label, int* value, int step = 1, int stepFast = 100, ImGuiInputTextFlags flags = 0, const char* id = "##value") noexcept
{
    const SettingRow row = BeginSettingRow(label);
    const bool changed = ImGui::InputInt(id, value, step, stepFast, flags);
    EndSettingRow(row);
    return changed;
}

inline bool ButtonRow(const char* label, const char* buttonText, const char* id = nullptr) noexcept
{
    ImGui::PushID(id ? id : label);
    const SettingRow row = BeginSettingRow(label);
    const bool clicked = ImGui::Button(SunZh::Zh(buttonText), ImVec2(row.controlWidth, 0.0f));
    EndSettingRow(row);
    ImGui::PopID();
    return clicked;
}

inline bool ComboRow(const char* label, int* currentItem, const char* const items[], int itemsCount, const char* id = "##value") noexcept
{
    const SettingRow row = BeginSettingRow(label, 40.0f, 0.42f);
    const bool changed = ImGui::Combo(id, currentItem, items, itemsCount);
    EndSettingRow(row);
    return changed;
}

inline void TextRow(const char* text, ImU32 color = OverlayTheme::Muted, float height = 32.0f) noexcept
{
    const char* displayText = SunZh::Zh(text);
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float h = S(height);
    const ImVec2 rowMin = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 size = ImGui::CalcTextSize(displayText);
    draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(rowMin.x + S(12.0f), rowMin.y + (h - size.y) * 0.5f), color, displayText);
    ImGui::Dummy(ImVec2(avail, h));
}

// ── Group panels ─────────────────────────────────────────────────────────
inline bool BeginSectionEx(const char* label, const char* meta = nullptr, Glyph glyph = Glyph::None, const char* id = nullptr, bool metaWarn = false, float fixedWidth = 0.0f)
{
    ImGui::PushID(id ? id : label);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(10.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, OverlayTheme::ToVec4(OverlayTheme::PanelBg));
    ImGui::PushStyleColor(ImGuiCol_Border, OverlayTheme::ToVec4(OverlayTheme::LineSoft));
    ImGui::BeginChild("##group_panel", ImVec2(fixedWidth > 0.0f ? fixedWidth : 0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings);

    ImVec2 pos = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowSize().x;
    const float headerH = S(34.0f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    // Header background is the panel itself; draw a very light tinted strip.
    draw->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + headerH), OverlayTheme::Mix(OverlayTheme::PanelBg, OverlayTheme::ContentBg, 0.25f));
    draw->AddLine(ImVec2(pos.x + 1.0f, pos.y + headerH - 0.5f), ImVec2(pos.x + width - 1.0f, pos.y + headerH - 0.5f), OverlayTheme::WithAlpha(OverlayTheme::LineSoft, 0.95f), 1.0f);

    const ImVec2 glyphCenter(pos.x + S(20.0f), pos.y + headerH * 0.5f);
    if (glyph != Glyph::None)
        DrawGlyph(draw, glyph, glyphCenter, S(14.0f), OverlayTheme::Accent, S(1.7f));
    else
        draw->AddRectFilled(ImVec2(pos.x + S(14.0f), pos.y + headerH * 0.5f - S(5.0f)), ImVec2(pos.x + S(16.5f), pos.y + headerH * 0.5f + S(5.0f)), OverlayTheme::Accent, S(1.0f));

    std::string main, hint;
    SplitHint(SunZh::Zh(label), main, hint);
    const float titleX = pos.x + S(glyph != Glyph::None ? 32.0f : 24.0f);
    const ImVec2 titleSize = ImGui::CalcTextSize(main.c_str());
    draw->AddText(OverlayFonts::Bold, S(14.0f), ImVec2(titleX, pos.y + (headerH - S(14.0f) * 1.25f) * 0.5f), OverlayTheme::Text, main.c_str());

    if (meta && meta[0])
    {
        bool cjk = false;
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(meta); *p; ++p) if (*p >= 0x80) { cjk = true; break; }
        const float ms = S(cjk ? 10.5f : 9.5f);
        ImFont* mf = (!cjk && OverlayFonts::Mono) ? OverlayFonts::Mono : (OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont());
        const ImVec2 metaSize = mf->CalcTextSizeA(ms, FLT_MAX, 0.0f, meta);
        const float mx = pos.x + width - S(12.0f) - metaSize.x;
        const float my = pos.y + (headerH - metaSize.y) * 0.5f;
        if (metaWarn)
            draw->AddCircleFilled(ImVec2(mx - S(8.0f), pos.y + headerH * 0.5f), S(2.3f), OverlayTheme::Warning, 12);
        draw->AddText(mf, ms, ImVec2(mx, my), metaWarn ? OverlayTheme::Text2 : OverlayTheme::Muted, meta);
    }

    ImGui::Dummy(ImVec2(width, headerH));
    return true;
}

inline bool BeginSection(const char* label, const char* id = nullptr, bool defaultOpen = true) noexcept
{
    IM_UNUSED(defaultOpen);
    return BeginSectionEx(label, nullptr, Glyph::None, id);
}

inline void EndSection() noexcept
{
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
    ImGui::PopID();
    ImGui::Dummy(ImVec2(0.0f, S(10.0f)));
}

inline bool BeginSubsection(const char* label, bool defaultOpen = true) noexcept
{
    IM_UNUSED(defaultOpen);
    ImGui::PushID(label);
    ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
    ImGui::TextColored(OverlayTheme::ToVec4(OverlayTheme::Text2), "%s", SunZh::Zh(label));
    return true;
}

inline void EndSubsection() noexcept { ImGui::PopID(); ImGui::Dummy(ImVec2(0.0f, S(4.0f))); }

inline void BeginBodyGroup(bool subsection = false) noexcept
{
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(6.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, OverlayTheme::ToVec4(OverlayTheme::InputBg));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, OverlayTheme::ToVec4(OverlayTheme::HoverBg));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, OverlayTheme::ToVec4(OverlayTheme::ActiveBg));
    IM_UNUSED(subsection);
}

inline void EndBodyGroup(bool subsection = false) noexcept
{
    IM_UNUSED(subsection);
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    ImGui::EndGroup();
}

inline void DrawBodyFrame(const ImVec2& min, const ImVec2& max, bool subsection = false) noexcept
{
    IM_UNUSED(min); IM_UNUSED(max); IM_UNUSED(subsection);
}

inline void DrawSectionHeader(const char* label, bool subsection = false) noexcept
{
    IM_UNUSED(subsection);
    ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
    ImGui::TextColored(OverlayTheme::ToVec4(OverlayTheme::Text2), "%s", SunZh::Zh(label));
    ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
}

// ── Buttons ───────────────────────────────────────────────────────────────
inline ImVec2 ButtonMeasure(const char* label, Glyph icon = Glyph::None, float height = 31.0f, float paddingX = 11.0f)
{
    const ImVec2 text = ImGui::CalcTextSize(SunZh::Zh(label));
    const float iconW = icon == Glyph::None ? 0.0f : S(14.0f) + S(5.0f);
    return ImVec2(std::ceil(text.x + iconW + S(paddingX) * 2.0f), S(height));
}

inline bool ActionButton(const char* label, ButtonKind kind = ButtonKind::Secondary, Glyph icon = Glyph::None, ImVec2 size = ImVec2(0.0f, 0.0f), const char* id = nullptr)
{
    if (size.x <= 0.0f) size = ButtonMeasure(label, icon);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    ImGui::PushID(id ? id : label);
    const bool clicked = ImGui::InvisibleButton("##btn", size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImGui::PopID();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImU32 bg = OverlayTheme::PanelBg, border = OverlayTheme::LineSoft, fg = OverlayTheme::Text2;
    if (kind == ButtonKind::Primary) { bg = held ? OverlayTheme::AccentActive : hovered ? OverlayTheme::AccentHover : OverlayTheme::Accent; border = bg; fg = OverlayTheme::AccentInk; }
    else if (kind == ButtonKind::Secondary) { bg = held ? OverlayTheme::ActiveBg : hovered ? OverlayTheme::HoverBg : OverlayTheme::PanelBg; border = hovered ? OverlayTheme::Line : OverlayTheme::LineSoft; fg = hovered ? OverlayTheme::Text : OverlayTheme::Text2; }
    else if (kind == ButtonKind::Danger) { bg = held ? OverlayTheme::Error : hovered ? OverlayTheme::WithAlpha(OverlayTheme::Error, 0.80f) : OverlayTheme::WithAlpha(OverlayTheme::Error, 0.18f); border = OverlayTheme::WithAlpha(OverlayTheme::Error, 0.55f); fg = hovered || held ? OverlayTheme::WindowBg : OverlayTheme::Error; }
    else { bg = hovered ? OverlayTheme::HoverBg : IM_COL32(0, 0, 0, 0); border = IM_COL32(0, 0, 0, 0); fg = hovered ? OverlayTheme::Text : OverlayTheme::Text2; }
    draw->AddRectFilled(pos, max, bg, S(7.0f));
    if (border != bg) draw->AddRect(pos, max, border, S(7.0f), 0, 1.0f);
    const char* display = SunZh::Zh(label);
    const ImVec2 text = ImGui::CalcTextSize(display);
    const float iconW = icon == Glyph::None ? 0.0f : S(14.0f) + S(5.0f);
    const float total = text.x + iconW;
    const float x = pos.x + (size.x - total) * 0.5f;
    const float cy = pos.y + size.y * 0.5f;
    if (icon != Glyph::None)
    {
        DrawGlyph(draw, icon, ImVec2(x + S(7.0f), cy), S(14.0f), fg, S(1.6f));
        draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(x + iconW, cy - text.y * 0.5f), fg, display);
    }
    else draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(x, cy - text.y * 0.5f), fg, display);
    return clicked;
}

inline bool PrimaryButton(const char* label, ImVec2 size = ImVec2(0.0f, 0.0f), Glyph icon = Glyph::None)
{
    return ActionButton(label, ButtonKind::Primary, icon, size);
}

inline bool SecondaryButton(const char* label, ImVec2 size = ImVec2(0.0f, 0.0f), Glyph icon = Glyph::None)
{
    return ActionButton(label, ButtonKind::Secondary, icon, size);
}

} // namespace OverlayUI

#endif // OVERLAY_UI_SECTIONS_H
