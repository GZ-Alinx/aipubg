#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <Windows.h>

#include <tchar.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <d3d11.h>
#include <dxgi.h>
#include <dwmapi.h>
#include <dcomp.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <iostream>
#include <chrono>
#include <cmath>
#include <cctype>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include "overlay.h"
#include "overlay/draw_settings.h"
#include "overlay/config_dirty.h"
#include "overlay/node_editor.h"
#include "overlay/window_geometry.h"
#include "overlay/window_controls.h"
#include "overlay/zh_cn.h"
#include "overlay/ui_theme.h"
#include "overlay/ui_sections.h"
#include "overlay/djj_auth.h"
#include "mcp/workflow_host.h"
#include "mcp/application_control.h"
#include "nodes/node_graph.h"
#include "nodes/vision_runtime.h"
#include "nodes/preview_image.h"
#include <opencv2/imgproc.hpp>
#include "runtime/input_state.h"
#include "include/other_tools.h"
#include "config.h"
#include "keycodes.h"
#include "keyboard_listener.h"

#ifdef USE_CUDA
#include "trt_detector.h"
#endif

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d3d11.lib")

ID3D11Device* g_pd3dDevice = NULL;
ID3D11DeviceContext* g_pd3dDeviceContext = NULL;
IDXGISwapChain1* g_pSwapChain = NULL;
IDCompositionDevice* g_dcompDevice = NULL;
IDCompositionTarget* g_dcompTarget = NULL;
IDCompositionVisual* g_dcompVisual = NULL;
ID3D11RenderTargetView* g_mainRenderTargetView = NULL;
HWND g_hwnd = NULL;

namespace OverlayFonts
{
ImFont* UI = nullptr;
ImFont* Bold = nullptr;
ImFont* Title = nullptr;
ImFont* Mono = nullptr;
}

extern Config config;
extern std::mutex configMutex;
bool Overlay_ExportConfigProfile(std::string& message);
bool Overlay_ImportConfigProfile(std::string& message);
extern std::atomic<bool> shouldExit;

bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();

ID3D11BlendState* g_pBlendState = nullptr;

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

const int BASE_OVERLAY_WIDTH = 960;
const int BASE_OVERLAY_HEIGHT = 680;
static const int MIN_EDITOR_OPACITY = 252;

int overlayWidth = 0;
int overlayHeight = 0;

static const int DRAG_BAR_HEIGHT_PX = 46;
static const int RESIZE_BORDER_PX = 6;

static bool g_autoResizeEnabled = true;
static ImGuiStyle g_baseStyle{};
static bool g_baseStyleReady = false;
static float g_runtimeUiScale = -1.0f;
static bool g_overlayVisible = false;
static bool OverlayOwnsForegroundInput()
{
    const HWND foreground=::GetForegroundWindow();
    return g_hwnd&&foreground&&(foreground==g_hwnd||::IsChild(g_hwnd,foreground)||
        ::GetAncestor(foreground,GA_ROOTOWNER)==g_hwnd);
}
static bool g_overlayPreview = false;
static bool g_djjLoginPreview = false;
static bool g_renderingOverlayFrame = false;
static bool g_manualWindowDragActive = false;
static WPARAM g_manualWindowDragHit = HTNOWHERE;
static POINT g_manualWindowDragStartPoint{};
static RECT g_manualWindowDragStartRect{};
static int g_activeOverlayTab = 0;
static int ActiveWorkflowId(){return 0;}
static RECT g_sidebarToggleRect{};
static OverlayWindowControls::Strip g_windowControls;
static bool g_pendingOverlayGeometryDirty = false;
static OverlayWindowGeometry::Presentation g_windowPresentation;
enum class WindowAction { None, Maximize, Fullscreen, Hide, Show, Windowed, SetMaximized, SetFullscreen, Recover };
static int g_agentPause=-1;
static WindowAction g_windowAction = WindowAction::None;
static bool g_applyingWindowMode = false;

std::vector<std::string> key_names;
std::vector<const char*> key_names_cstrs;


static UINT GetDpiForWindowSafe(HWND hwnd);
static RECT GetOverlayWorkArea(HWND hwnd);
static void ClampOverlayToWorkArea(HWND hwnd, int& x, int& y, int& w, int& h);
static void EnsureOverlayInsideWorkArea(HWND hwnd, bool persistGeometry = false);
static bool StoreOverlayWindowGeometry(HWND hwnd, bool markDirty);
static bool ResizeOverlayBackBuffer(UINT width, UINT height);
static HRESULT RenderOverlayFrame(bool allowAutoResize, bool allowConfigSave);
static void ApplyOverlayPresentation(HWND hwnd);
static void ApplyPendingWindowAction();
static void SetOverlayVisible(bool visible);


static inline int ClampInt(int v, int lo, int hi)
{
    return (v < lo) ? lo : (v > hi) ? hi : v;
}

struct OverlayThreadConfigSnapshot
{
    std::vector<std::string> buttonOpenOverlay;
    std::vector<std::string> buttonRestoreOverlay;
    std::vector<std::string> buttonEmergencyStop;
    std::vector<std::string> buttonExit;
    bool excludeFromCapture = true;
};

static OverlayThreadConfigSnapshot SnapshotOverlayThreadConfig()
{
    std::lock_guard<std::mutex> lock(configMutex);
    OverlayThreadConfigSnapshot snapshot;
    snapshot.buttonOpenOverlay = config.button_open_overlay;
    snapshot.buttonRestoreOverlay = config.button_restore_overlay;
    snapshot.buttonEmergencyStop = config.button_emergency_stop;
    snapshot.buttonExit = config.button_exit;
    snapshot.excludeFromCapture = config.overlay_exclude_from_capture;
    return snapshot;
}

static float ComputeRuntimeUiScale()
{
    return std::clamp(config.overlay_ui_scale, 0.85f, 1.35f);
}

static void ApplyRuntimeUiScale()
{
    if (!g_baseStyleReady)
        return;

    const float targetScale = ComputeRuntimeUiScale();
    ImGuiStyle& style = ImGui::GetStyle();
    if (std::fabs(targetScale - g_runtimeUiScale) > 0.01f)
    {
        style = g_baseStyle;
        style.ScaleAllSizes(targetScale);
        g_runtimeUiScale = targetScale;
    }
    style.FontScaleMain = targetScale;
}

float OverlayRuntimeUiScale()
{
    return g_runtimeUiScale > 0.0f ? g_runtimeUiScale : 1.0f;
}

static void TryAutoResizeOverlay(float extraContentWidth)
{
    IM_UNUSED(extraContentWidth);
    if (!g_hwnd || !g_autoResizeEnabled)
        return;

    // Keep the editor size stable. Long model names and combo popups should clip/scroll,
    // not grow the overlay frame across the screen.
}

void Overlay_SetOpacity(int opacity255)
{
    if (!g_hwnd) return;

    opacity255 = ClampInt(opacity255, MIN_EDITOR_OPACITY, 255);

    LONG exStyle = GetWindowLong(g_hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_LAYERED) == 0)
        SetWindowLong(g_hwnd, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);

    SetLayeredWindowAttributes(g_hwnd, 0, (BYTE)opacity255, LWA_ALPHA);
}

static void Overlay_SetDisplayAffinity(HWND hwnd, bool excludeFromCapture)
{
    if (!hwnd)
        return;

    const DWORD wanted = excludeFromCapture ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
    if (SetWindowDisplayAffinity(hwnd, wanted))
        return;

    if (excludeFromCapture)
    {
        const DWORD err = GetLastError();
        std::cerr << "[OverlayUI] SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE) failed, err=" << err
                  << ". Trying WDA_MONITOR fallback." << std::endl;
        if (!SetWindowDisplayAffinity(hwnd, WDA_MONITOR))
        {
            std::cerr << "[OverlayUI] SetWindowDisplayAffinity(WDA_MONITOR) failed, err="
                      << GetLastError() << std::endl;
        }
    }
}

void Overlay_ApplyCaptureExclusion()
{
    Overlay_SetDisplayAffinity(g_hwnd, config.overlay_exclude_from_capture);
}

static inline ImVec4 RGBA(int r, int g, int b, int a = 255)
{
    return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}

static void ApplyTheme_Windows11Dark()
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.Alpha = 1.0f;
    style.DisabledAlpha = 0.46f;

    style.WindowRounding = 12.0f;
    style.ChildRounding = 10.0f;
    style.PopupRounding = 8.0f;
    style.FrameRounding = 7.0f;
    style.TabRounding = 7.0f;
    style.ScrollbarRounding = 99.0f;
    style.GrabRounding = 99.0f;
    style.ImageRounding = 6.0f;

    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.TabBorderSize = 0.0f;

    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 5.0f);
    style.CellPadding = ImVec2(8.0f, 6.0f);
    style.ScrollbarSize = 8.0f;
    style.ScrollbarPadding = 1.0f;
    style.GrabMinSize = 12.0f;
    style.IndentSpacing = 18.0f;
    style.ColumnsMinSpacing = 10.0f;
    style.TabBarBorderSize = 0.0f;
    style.TabBarOverlineSize = 0.0f;
    style.SeparatorSize = 1.0f;
    style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
    style.SelectableTextAlign = ImVec2(0.0f, 0.5f);
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);

    ImVec4* c = style.Colors;
    const auto col = [](ImU32 color) { return OverlayTheme::ToVec4(color); };
    c[ImGuiCol_Text] = col(OverlayTheme::Text);
    c[ImGuiCol_TextDisabled] = col(OverlayTheme::Muted);
    c[ImGuiCol_WindowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg] = col(IM_COL32(24, 30, 41, 252));
    c[ImGuiCol_Border] = col(OverlayTheme::LineSoft);
    c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_FrameBg] = col(OverlayTheme::InputBg);
    c[ImGuiCol_FrameBgHovered] = col(OverlayTheme::HoverBg);
    c[ImGuiCol_FrameBgActive] = col(OverlayTheme::ActiveBg);
    c[ImGuiCol_TitleBg] = col(OverlayTheme::SidebarBg);
    c[ImGuiCol_TitleBgActive] = col(OverlayTheme::SidebarBg);
    c[ImGuiCol_TitleBgCollapsed] = col(OverlayTheme::SidebarBg);
    c[ImGuiCol_MenuBarBg] = col(OverlayTheme::PanelBg);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = col(OverlayTheme::Line);
    c[ImGuiCol_ScrollbarGrabHovered] = col(OverlayTheme::Muted);
    c[ImGuiCol_ScrollbarGrabActive] = col(OverlayTheme::Accent);
    c[ImGuiCol_CheckMark] = col(OverlayTheme::AccentInk);
    c[ImGuiCol_CheckboxSelectedBg] = col(OverlayTheme::Accent);
    c[ImGuiCol_SliderGrab] = col(OverlayTheme::Accent);
    c[ImGuiCol_SliderGrabActive] = col(OverlayTheme::AccentHover);
    c[ImGuiCol_Button] = col(OverlayTheme::InputBg);
    c[ImGuiCol_ButtonHovered] = col(OverlayTheme::HoverBg);
    c[ImGuiCol_ButtonActive] = col(OverlayTheme::ActiveBg);
    c[ImGuiCol_Header] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_HeaderHovered] = col(OverlayTheme::HoverBg);
    c[ImGuiCol_HeaderActive] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_Separator] = col(OverlayTheme::LineSoft);
    c[ImGuiCol_SeparatorHovered] = col(OverlayTheme::Accent);
    c[ImGuiCol_SeparatorActive] = col(OverlayTheme::Accent);
    c[ImGuiCol_Tab] = col(OverlayTheme::PanelBg);
    c[ImGuiCol_TabHovered] = col(OverlayTheme::HoverBg);
    c[ImGuiCol_TabSelected] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_TabSelectedOverline] = col(OverlayTheme::Accent);
    c[ImGuiCol_TabDimmed] = col(OverlayTheme::SidebarBg);
    c[ImGuiCol_TabDimmedSelected] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_TabDimmedSelectedOverline] = col(OverlayTheme::Accent);
    c[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ResizeGripActive] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_InputTextCursor] = col(OverlayTheme::Accent);
    c[ImGuiCol_PlotLines] = col(OverlayTheme::Accent);
    c[ImGuiCol_PlotLinesHovered] = col(OverlayTheme::AccentHover);
    c[ImGuiCol_PlotHistogram] = col(OverlayTheme::Accent2);
    c[ImGuiCol_PlotHistogramHovered] = col(OverlayTheme::AccentHover);
    c[ImGuiCol_TableHeaderBg] = col(OverlayTheme::PanelBg);
    c[ImGuiCol_TableBorderStrong] = col(OverlayTheme::Line);
    c[ImGuiCol_TableBorderLight] = col(OverlayTheme::LineSoft);
    c[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.018f);
    c[ImGuiCol_NavCursor] = col(OverlayTheme::Accent);
    c[ImGuiCol_NavWindowingHighlight] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.45f);
    c[ImGuiCol_TextLink] = col(OverlayTheme::Accent);
    c[ImGuiCol_TextSelectedBg] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_TreeLines] = col(OverlayTheme::Line);
    c[ImGuiCol_DragDropTarget] = col(OverlayTheme::Accent);
    c[ImGuiCol_DragDropTargetBg] = col(OverlayTheme::AccentSoft);
    c[ImGuiCol_UnsavedMarker] = col(OverlayTheme::Warning);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
}

enum class SidebarIconKind
{
    Camera,
    Chip,
    Layers,
    Crosshair,
    Move,
    Curve,
    Spark,
    User,
    Mouse,
    Keyboard,
    Sliders,
    Monitor,
    Palette,
    Image,
    Bars,
    Debug,
    Plus
};

struct OverlayTabItem
{
    const char* label;
    const char* group;
    const char* description;
    void (*draw)();
    SidebarIconKind icon;
};

static const OverlayTabItem kOverlayTabs[] = {
    { "Simple Settings", "Setup", "Aim, recoil, detection and auto shoot parameters on one page.", draw_simple_settings, SidebarIconKind::Sliders },
    { "Input Device",   "Setup", "Mouse backend, device connection and reconnect data.", draw_input_device, SidebarIconKind::Mouse },
    { "Hotkeys",        "Setup", "Bindings for aiming, shooting and runtime actions.", draw_buttons, SidebarIconKind::Keyboard },
    { "Quick Start",    "Help",  "Essential setup and troubleshooting for aiming, Auto Shoot and Recoil.", draw_guide, SidebarIconKind::Debug },
};

// The compact top bar replaces the old vertical sidebar. It intentionally
// mirrors the reference control panel: brand on the left, window controls on
// the right, then a horizontal tab row with an amber underline.
static void DrawTopNavigation()
{
    const float scale = g_runtimeUiScale;
    const float titleHeight = 36.0f * scale;
    const float tabsHeight = 34.0f * scale;
    const ImVec2 window = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowSize().x;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 accent = IM_COL32(242, 177, 62, 255);
    const ImU32 text = IM_COL32(241, 237, 227, 255);
    const ImU32 dim = IM_COL32(154, 151, 142, 255);
    const ImU32 hoverBg = IM_COL32(46, 42, 34, 160);
    const ImU32 selectedBg = IM_COL32(58, 48, 29, 245);

    const float x = window.x + 16.0f * scale;
    const float midY = window.y + titleHeight * 0.5f;
    draw->AddCircleFilled(ImVec2(x + 3.0f * scale, midY), 4.0f * scale, accent, 20);
    const char* brand = "PUBG-ASSIST";
    ImVec2 brandSize = ImGui::CalcTextSize(brand);
    draw->AddText(ImVec2(x + 14.0f * scale, window.y + (titleHeight - brandSize.y) * 0.5f), accent, brand);
    float textX = x + 14.0f * scale + brandSize.x + 10.0f * scale;
    const char* panel = SunZh::Zh("Control Panel");
    ImVec2 panelSize = ImGui::CalcTextSize(panel);
    draw->AddText(ImVec2(textX, window.y + (titleHeight - panelSize.y) * 0.5f), text, panel);
    textX += panelSize.x + 10.0f * scale;
    ImVec2 versionSize = ImGui::CalcTextSize("v0.18.23");
    draw->AddText(ImVec2(textX, window.y + (titleHeight - versionSize.y) * 0.5f), dim, "v0.18.23");

    // Small status at the right of the title line. Emergency stop (F9) and
    // the pause hotkey both make the paused state obvious.
    const bool paused = detectionBuffer.isPaused();
    const char* loaded = SunZh::Zh(paused ? "● Paused" : "● Loaded");
    ImVec2 loadedSize = ImGui::CalcTextSize(loaded);
    const float loadedX = window.x + width - OverlayWindowControls::Width - loadedSize.x - 22.0f * scale;
    if (loadedX > textX + versionSize.x + 12.0f * scale)
        draw->AddText(ImVec2(loadedX, window.y + (titleHeight - loadedSize.y) * 0.5f),
            paused ? IM_COL32(244, 166, 74, 255) : IM_COL32(122, 200, 91, 255), loaded);

    draw->AddLine(ImVec2(window.x + 8.0f * scale, window.y + titleHeight), ImVec2(window.x + width - 8.0f * scale, window.y + titleHeight), IM_COL32(110, 88, 49, 150), 1.0f);

    float tabX = window.x + 12.0f * scale;
    const int tabCount = static_cast<int>(sizeof(kOverlayTabs) / sizeof(kOverlayTabs[0]));
    for (int i = 0; i < tabCount; ++i)
    {
        const char* label = SunZh::Zh(kOverlayTabs[i].label);
        const ImVec2 labelSize = ImGui::CalcTextSize(label);
        const float tabWidth = labelSize.x + 28.0f * scale;
        const ImVec2 tabMin(tabX, window.y + titleHeight);
        const ImVec2 tabMax(tabX + tabWidth, tabMin.y + tabsHeight);
        ImGui::SetCursorScreenPos(tabMin);
        ImGui::PushID(780 + i);
        const bool clicked = ImGui::InvisibleButton("##topnav", ImVec2(tabWidth, tabsHeight));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool selected = g_activeOverlayTab == i;
        if (selected) draw->AddRectFilled(tabMin, ImVec2(tabMax.x, tabMax.y - 2.0f * scale), selectedBg, 6.0f * scale);
        else if (hovered) draw->AddRectFilled(tabMin, ImVec2(tabMax.x, tabMax.y - 2.0f * scale), hoverBg, 6.0f * scale);
        if (selected)
            draw->AddRectFilled(ImVec2(tabMin.x + 8.0f * scale, tabMax.y - 3.0f * scale), ImVec2(tabMax.x - 8.0f * scale, tabMax.y), accent, 1.5f * scale);
        draw->AddText(ImVec2(tabMin.x + (tabWidth - labelSize.x) * 0.5f, tabMin.y + (tabsHeight - labelSize.y) * 0.5f), selected ? text : dim, label);
        if (clicked)
        {
            if (g_activeOverlayTab != i) NodeEditor_EndInteraction();
            g_activeOverlayTab = i;
        }
        tabX += tabWidth + 4.0f * scale;
    }
    draw->AddLine(ImVec2(window.x + 8.0f * scale, window.y + titleHeight + tabsHeight), ImVec2(window.x + width - 8.0f * scale, window.y + titleHeight + tabsHeight), IM_COL32(85, 71, 46, 170), 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(window.x + 6.0f * scale, window.y + titleHeight + tabsHeight + 4.0f * scale));
}

static void DrawMainPanelBackground(const ImVec2& pos, const ImVec2& size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, max, IM_COL32(29, 28, 25, 252), 14.0f);
    draw->AddRectFilledMultiColor(
        ImVec2(pos.x + 1.0f, pos.y + 1.0f),
        ImVec2(max.x - 1.0f, max.y - 1.0f),
        IM_COL32(93, 73, 39, 58),
        IM_COL32(47, 40, 28, 30),
        IM_COL32(19, 19, 17, 80),
        IM_COL32(45, 38, 25, 45));
    draw->AddRect(pos, max, IM_COL32(145, 116, 67, 110), 14.0f, 0, 1.0f);
    draw->AddLine(ImVec2(pos.x + 22.0f, pos.y + 1.0f), ImVec2(std::min(max.x - 22.0f, pos.x + 190.0f), pos.y + 1.0f), IM_COL32(249, 192, 87, 190), 1.4f);
}

static void DrawSidebarIcon(ImDrawList* draw, SidebarIconKind icon, const char* group, const ImVec2& pos, bool selected)
{
    const ImU32 color = selected ? IM_COL32(250, 195, 86, 255) :
        (std::strcmp(group, "Vision") == 0 ? IM_COL32(84, 182, 255, 230) :
         std::strcmp(group, "Aim") == 0 ? IM_COL32(255, 189, 92, 230) :
         std::strcmp(group, "Control") == 0 ? IM_COL32(71, 214, 190, 230) :
         std::strcmp(group, "Visuals") == 0 ? IM_COL32(178, 143, 255, 230) :
         IM_COL32(205, 213, 224, 230));

    const float x = pos.x;
    const float y = pos.y;
    const float s = 18.0f;
    const ImVec2 c(x + s * 0.5f, y + s * 0.5f);
    const float stroke = 1.8f;
    const ImU32 soft = (color & IM_COL32_A_MASK) ? (color & 0x88FFFFFFu) : color;

    switch (icon)
    {
    case SidebarIconKind::Plus:
        draw->AddLine(ImVec2(c.x-5,c.y),ImVec2(c.x+5,c.y),color,stroke);
        draw->AddLine(ImVec2(c.x,c.y-5),ImVec2(c.x,c.y+5),color,stroke);break;
    case SidebarIconKind::Camera:
        draw->AddRect(ImVec2(x + 3.0f, y + 5.5f), ImVec2(x + 15.0f, y + 13.5f), color, 2.5f, 0, stroke);
        draw->AddRectFilled(ImVec2(x + 6.0f, y + 3.8f), ImVec2(x + 10.0f, y + 5.8f), color, 1.0f);
        draw->AddCircle(ImVec2(c.x + 1.0f, c.y + 0.5f), 2.4f, color, 20, stroke);
        break;
    case SidebarIconKind::Chip:
        draw->AddRect(ImVec2(x + 4.5f, y + 4.5f), ImVec2(x + 13.5f, y + 13.5f), color, 2.0f, 0, stroke);
        draw->AddCircleFilled(c, 2.0f, soft, 16);
        for (int i = 0; i < 3; ++i)
        {
            const float p = y + 5.5f + i * 3.5f;
            draw->AddLine(ImVec2(x + 2.0f, p), ImVec2(x + 4.5f, p), color, stroke);
            draw->AddLine(ImVec2(x + 13.5f, p), ImVec2(x + 16.0f, p), color, stroke);
        }
        break;
    case SidebarIconKind::Layers:
    {
        const ImVec2 points[] = { ImVec2(c.x, y + 3.0f), ImVec2(x + 15.0f, y + 7.0f), ImVec2(c.x, y + 11.0f), ImVec2(x + 3.0f, y + 7.0f) };
        draw->AddPolyline(points, 4, color, ImDrawFlags_Closed, stroke);
        draw->AddLine(ImVec2(x + 4.0f, y + 11.5f), ImVec2(c.x, y + 15.0f), color, stroke);
        draw->AddLine(ImVec2(x + 14.0f, y + 11.5f), ImVec2(c.x, y + 15.0f), color, stroke);
        break;
    }
    case SidebarIconKind::Crosshair:
        draw->AddCircle(c, 5.8f, color, 28, stroke);
        draw->AddLine(ImVec2(c.x - 8.0f, c.y), ImVec2(c.x - 4.0f, c.y), color, stroke);
        draw->AddLine(ImVec2(c.x + 4.0f, c.y), ImVec2(c.x + 8.0f, c.y), color, stroke);
        draw->AddLine(ImVec2(c.x, c.y - 8.0f), ImVec2(c.x, c.y - 4.0f), color, stroke);
        draw->AddLine(ImVec2(c.x, c.y + 4.0f), ImVec2(c.x, c.y + 8.0f), color, stroke);
        break;
    case SidebarIconKind::Move:
        draw->AddLine(ImVec2(c.x, y + 3.0f), ImVec2(c.x, y + 15.0f), color, stroke);
        draw->AddLine(ImVec2(x + 3.0f, c.y), ImVec2(x + 15.0f, c.y), color, stroke);
        draw->AddTriangleFilled(ImVec2(c.x, y + 2.0f), ImVec2(c.x - 2.5f, y + 5.0f), ImVec2(c.x + 2.5f, y + 5.0f), color);
        draw->AddTriangleFilled(ImVec2(c.x, y + 16.0f), ImVec2(c.x - 2.5f, y + 13.0f), ImVec2(c.x + 2.5f, y + 13.0f), color);
        break;
    case SidebarIconKind::Curve:
        draw->AddBezierCubic(ImVec2(x + 3.0f, y + 13.5f), ImVec2(x + 6.5f, y + 5.0f), ImVec2(x + 11.5f, y + 14.0f), ImVec2(x + 15.0f, y + 4.0f), color, stroke, 18);
        draw->AddCircleFilled(ImVec2(x + 15.0f, y + 4.0f), 2.0f, color, 12);
        break;
    case SidebarIconKind::Spark:
        draw->AddLine(ImVec2(c.x, y + 3.0f), ImVec2(c.x, y + 15.0f), color, stroke);
        draw->AddLine(ImVec2(x + 3.0f, c.y), ImVec2(x + 15.0f, c.y), color, stroke);
        draw->AddLine(ImVec2(x + 5.0f, y + 5.0f), ImVec2(x + 13.0f, y + 13.0f), color, stroke);
        draw->AddLine(ImVec2(x + 13.0f, y + 5.0f), ImVec2(x + 5.0f, y + 13.0f), color, stroke);
        break;
    case SidebarIconKind::User:
        draw->AddCircle(ImVec2(c.x, y + 6.0f), 3.0f, color, 18, stroke);
        draw->AddBezierCubic(ImVec2(x + 4.0f, y + 15.0f), ImVec2(x + 5.0f, y + 10.5f), ImVec2(x + 13.0f, y + 10.5f), ImVec2(x + 14.0f, y + 15.0f), color, stroke, 14);
        break;
    case SidebarIconKind::Mouse:
        draw->AddRect(ImVec2(x + 5.0f, y + 2.5f), ImVec2(x + 13.0f, y + 15.5f), color, 4.0f, 0, stroke);
        draw->AddLine(ImVec2(c.x, y + 3.0f), ImVec2(c.x, y + 7.0f), color, stroke);
        break;
    case SidebarIconKind::Keyboard:
        draw->AddRect(ImVec2(x + 2.5f, y + 5.0f), ImVec2(x + 15.5f, y + 13.0f), color, 2.0f, 0, stroke);
        for (int i = 0; i < 3; ++i)
            draw->AddCircleFilled(ImVec2(x + 5.0f + i * 4.0f, y + 8.0f), 0.9f, color, 8);
        draw->AddLine(ImVec2(x + 5.0f, y + 11.0f), ImVec2(x + 13.0f, y + 11.0f), color, stroke);
        break;
    case SidebarIconKind::Sliders:
        for (int i = 0; i < 3; ++i)
        {
            const float yy = y + 5.0f + i * 4.0f;
            draw->AddLine(ImVec2(x + 3.0f, yy), ImVec2(x + 15.0f, yy), color, stroke);
            draw->AddCircleFilled(ImVec2(x + 6.0f + i * 3.0f, yy), 1.8f, color, 14);
        }
        break;
    case SidebarIconKind::Monitor:
        draw->AddRect(ImVec2(x + 3.0f, y + 4.0f), ImVec2(x + 15.0f, y + 12.0f), color, 2.0f, 0, stroke);
        draw->AddLine(ImVec2(c.x, y + 12.0f), ImVec2(c.x, y + 15.0f), color, stroke);
        draw->AddLine(ImVec2(x + 6.0f, y + 15.0f), ImVec2(x + 12.0f, y + 15.0f), color, stroke);
        break;
    case SidebarIconKind::Palette:
        draw->AddCircle(c, 6.5f, color, 24, stroke);
        draw->AddCircleFilled(ImVec2(x + 6.0f, y + 7.0f), 1.1f, color, 8);
        draw->AddCircleFilled(ImVec2(x + 9.0f, y + 5.5f), 1.1f, color, 8);
        draw->AddCircleFilled(ImVec2(x + 12.0f, y + 8.0f), 1.1f, color, 8);
        break;
    case SidebarIconKind::Image:
    {
        draw->AddRect(ImVec2(x + 3.0f, y + 4.0f), ImVec2(x + 15.0f, y + 14.0f), color, 2.0f, 0, stroke);
        draw->AddCircleFilled(ImVec2(x + 6.0f, y + 7.0f), 1.3f, color, 10);
        const ImVec2 points[] = { ImVec2(x + 4.0f, y + 13.0f), ImVec2(x + 8.0f, y + 9.0f), ImVec2(x + 11.0f, y + 12.0f), ImVec2(x + 14.0f, y + 9.0f) };
        draw->AddPolyline(points, 4, color, 0, stroke);
        break;
    }
    case SidebarIconKind::Bars:
        draw->AddRectFilled(ImVec2(x + 4.0f, y + 10.0f), ImVec2(x + 6.5f, y + 15.0f), color, 1.0f);
        draw->AddRectFilled(ImVec2(x + 8.0f, y + 6.5f), ImVec2(x + 10.5f, y + 15.0f), color, 1.0f);
        draw->AddRectFilled(ImVec2(x + 12.0f, y + 3.5f), ImVec2(x + 14.5f, y + 15.0f), color, 1.0f);
        break;
    case SidebarIconKind::Debug:
        draw->AddRect(ImVec2(x + 5.0f, y + 5.0f), ImVec2(x + 13.0f, y + 13.5f), color, 3.0f, 0, stroke);
        draw->AddLine(ImVec2(x + 3.0f, y + 8.0f), ImVec2(x + 15.0f, y + 8.0f), color, stroke);
        draw->AddLine(ImVec2(x + 3.0f, y + 11.5f), ImVec2(x + 15.0f, y + 11.5f), color, stroke);
        break;
    }
}

struct SidebarAnimation
{
    bool initialized = false;
    bool targetCollapsed = false;
    double expansion = 1.0, velocity = 0.0;
    std::chrono::steady_clock::time_point updatedAt{};

    float update(bool collapsed)
    {
        const auto now = std::chrono::steady_clock::now();
        const double target = collapsed ? 0.0 : 1.0;
        if (!initialized)
        {
            initialized = true;
            expansion = target;
        }
        else if (expansion != target || velocity != 0.0)
        {
            // Exact critically damped motion stays consistent across frame rates
            // and retains velocity when the user reverses an unfinished transition.
            const double elapsed = std::chrono::duration<double>(now - updatedAt).count();
            constexpr double speed = 30.0;
            const double offset = expansion - target;
            const double impulse = velocity + speed * offset;
            const double decay = std::exp(-speed * elapsed);
            expansion = std::clamp(target + (offset + impulse * elapsed) * decay, 0.0, 1.0);
            velocity = (velocity - speed * impulse * elapsed) * decay;
            if (std::abs(expansion - target) < 0.001 && std::abs(velocity) < 0.03)
            {
                expansion = target;
                velocity = 0.0;
            }
        }
        targetCollapsed = collapsed;
        updatedAt = now;
        return static_cast<float>(expansion);
    }

    bool running() const { return expansion != (targetCollapsed ? 0.0 : 1.0); }
};
static bool WorkflowIconPicker(int& icon)
{
    static const char* names[]={"Camera","Chip","Layers","Crosshair","Movement","Curve","Spark","User","Mouse","Keyboard","Sliders","Monitor","Palette","Image","Bars","Debug"};
    bool changed=false;
    if(ImGui::BeginCombo("Icon",icon<0?"Automatic":names[std::clamp(icon,0,15)],ImGuiComboFlags_HeightLarge))
    {
        if(ImGui::Selectable(SunZh::Zh("Automatic"),icon<0)){icon=-1;changed=true;}
        for(int i=0;i<16;++i)
        {
            ImGui::PushID(i);if(ImGui::Selectable((std::string("     ")+names[i]).c_str(),icon==i)){icon=i;changed=true;}
            const auto pos=ImGui::GetItemRectMin();const float height=ImGui::GetItemRectSize().y;
            DrawSidebarIcon(ImGui::GetWindowDrawList(),static_cast<SidebarIconKind>(i),"Nodes",ImVec2(pos.x+3,pos.y+(height-18)*0.5f),false);ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

static SidebarAnimation g_sidebarAnimation;

static ImU32 SidebarFade(ImU32 color, float opacity)
{
    ImVec4 value = ImGui::ColorConvertU32ToFloat4(color);
    value.w *= opacity;
    return ImGui::ColorConvertFloat4ToU32(value);
}

static bool DrawSidebarHeader(bool collapsed, float expansion)
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float size = 24.0f * g_runtimeUiScale;
    const float offset = width - size - 10.0f * g_runtimeUiScale * (1.0f - expansion);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + offset, pos.y));
    const bool pressed = ImGui::InvisibleButton("##toggle_sidebar", ImVec2(size, size));
    g_sidebarToggleRect = {static_cast<LONG>(std::floor(pos.x + offset)), static_cast<LONG>(std::floor(pos.y)),
        static_cast<LONG>(std::ceil(pos.x + offset + size)), static_cast<LONG>(std::ceil(pos.y + size))};
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (hovered)
        draw->AddRectFilled(ImVec2(pos.x + offset, pos.y), ImVec2(pos.x + offset + size, pos.y + size), IM_COL32(54, 55, 60, 230), 5.0f);
    const ImVec2 center(pos.x + offset + size * 0.5f, pos.y + size * 0.5f);
    const float scale = g_runtimeUiScale;
    const ImU32 color = hovered ? IM_COL32(250, 195, 86, 255) : IM_COL32(177, 187, 199, 255);
    const float angle = expansion * 3.14159265f;
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const auto arrowPoint = [&](float x, float y) {
        return ImVec2(center.x + (x * cosine - y * sine) * scale, center.y + (x * sine + y * cosine) * scale);
    };
    draw->AddLine(arrowPoint(-2.5f, -4.5f), arrowPoint(2.0f, 0.0f), color, 1.6f * scale);
    draw->AddLine(arrowPoint(2.0f, 0.0f), arrowPoint(-2.5f, 4.5f), color, 1.6f * scale);
    if (expansion > 0.001f && offset > 4.0f * scale)
    {
        draw->PushClipRect(pos, ImVec2(pos.x + offset - 4.0f * scale, pos.y + size), true);
        draw->AddText(ImVec2(pos.x, pos.y + (size - ImGui::GetTextLineHeight()) * 0.5f), SidebarFade(IM_COL32(177, 177, 177, 230), expansion * expansion), SunZh::Zh(kOverlayTabs[0].group));
        draw->PopClipRect();
    }
    if (hovered) ImGui::SetTooltip("%s", SunZh::Zh(collapsed ? "Expand sidebar" : "Collapse sidebar"));
    return pressed;
}

static void DrawSidebarGroup(const char* group, float expansion)
{
    ImGui::Dummy(ImVec2(0.0f, 5.0f * g_runtimeUiScale));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 1.0f + (ImGui::GetTextLineHeight() - 1.0f) * expansion;
    const float opacity = expansion * expansion;
    ImGui::Dummy(ImVec2(width, height));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (opacity < 1.0f)
    {
        const float y = pos.y + height * 0.5f;
        draw->AddLine(ImVec2(pos.x + 5.0f * g_runtimeUiScale, y), ImVec2(pos.x + width - 5.0f * g_runtimeUiScale, y), SidebarFade(ImGui::GetColorU32(ImGuiCol_Separator), 1.0f - opacity));
    }
    if (opacity > 0.001f)
    {
        draw->PushClipRect(pos, ImVec2(pos.x + width, pos.y + height), true);
        draw->AddText(pos, SidebarFade(IM_COL32(177, 177, 177, 230), opacity), SunZh::Zh(group));
        draw->PopClipRect();
    }
}

static bool DrawSidebarTabButton(const OverlayTabItem& tab, bool selected, float expansion)
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImGuiStyle& style = ImGui::GetStyle();
    ImVec2 size = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight() + style.ItemSpacing.y * 0.22f);
    if (size.x < 1.0f)
        size.x = 1.0f;

    const std::string id = std::string("##nav_") + tab.label;
    const bool pressed = ImGui::InvisibleButton(id.c_str(), size);
    const bool hovered = ImGui::IsItemHovered();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);

    ImU32 rowBg = IM_COL32(0, 0, 0, 0);
    if (selected)
        rowBg = IM_COL32(76, 58, 28, 235);
    else if (hovered)
        rowBg = IM_COL32(49, 42, 29, 220);

    if (selected || hovered)
        draw->AddRectFilled(pos, max, rowBg, 5.0f);
    if (selected)
    {
        const float markerY0 = pos.y + 7.0f;
        const float markerY1 = max.y - 7.0f;
        draw->AddRectFilled(ImVec2(pos.x + 3.0f, markerY0), ImVec2(pos.x + 6.0f, markerY1), IM_COL32(248, 194, 86, 255), 3.0f);
        draw->AddRect(pos, max, IM_COL32(255, 255, 255, 18), 5.0f, 0, 1.0f);
    }

    const float textY = pos.y + (size.y - ImGui::GetTextLineHeight()) * 0.5f;
    const ImU32 textCol = selected ? IM_COL32(255, 255, 255, 255) : (hovered ? IM_COL32(238, 238, 238, 255) : IM_COL32(202, 202, 202, 240));
    const float closedIconX = (44.0f * g_runtimeUiScale - 18.0f) * 0.5f;
    const float iconX = closedIconX + (style.FramePadding.x + 4.0f - closedIconX) * expansion;
    DrawSidebarIcon(draw, tab.icon, tab.group, ImVec2(pos.x + iconX, pos.y + (size.y - 18.0f) * 0.5f), selected);
    const float textX = pos.x + style.FramePadding.x + 31.0f;
    const float textRight = max.x - 8.0f * g_runtimeUiScale;
    if (expansion > 0.001f && textRight > textX)
    {
        draw->PushClipRect(ImVec2(textX, pos.y), ImVec2(textRight, max.y), true);
        draw->AddText(ImVec2(textX, textY), SidebarFade(textCol, expansion * expansion), SunZh::Zh(tab.label));
        draw->PopClipRect();
    }
    if (hovered && expansion < 0.95f)
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(SunZh::Zh(tab.label));
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
        ImGui::TextDisabled(SunZh::Zh("%s"), SunZh::Zh(tab.description));
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    return pressed;
}


using OverlayUI::S;
using OverlayUI::Glyph;

// ── New Direction-A application shell ─────────────────────────────────────
// The old top tab bar is replaced by a 46px titlebar + 176px left sidebar.
// All pages keep their previous draw functions and config bindings.
static bool g_sidebarCollapsedByUser = false;
static float g_lastSidebarWidth = 176.0f;
static std::string g_shellToast;
static bool g_shellToastError = false;
static double g_shellToastAt = -100.0;

static void ShowShellToast(bool isError, const std::string& message)
{
    g_shellToast = message;
    g_shellToastError = isError;
    g_shellToastAt = ImGui::GetTime();
}

static void DrawBrandLogo(ImDrawList* draw, const ImVec2& topLeft, float size)
{
    // Geometric front-facing war helmet with a centre slit and mirrored J
    // cheek plates (DJJ / 大将军 brand mark, drawn as vectors only).
    const float u = size / 64.0f;
    const auto P = [&](float x, float y) { return ImVec2(topLeft.x + x * u, topLeft.y + y * u); };
    const ImU32 gold = OverlayTheme::Accent;
    const ImU32 dark = OverlayTheme::WindowBg;
    const ImVec2 outer[] = { P(32,4.5f), P(50,12), P(56,29), P(49.5f,47), P(32,59.5f), P(14.5f,47), P(8,29), P(14,12) };
    draw->AddConvexPolyFilled(outer, 8, OverlayTheme::WithAlpha(gold, 0.10f));
    for (int i = 0; i < 8; ++i) draw->AddLine(outer[i], outer[(i + 1) % 8], OverlayTheme::WithAlpha(gold, 0.95f), 2.1f * u);
    const ImVec2 crest[] = { P(32,4.5f), P(38,14.5f), P(32,22), P(26,14.5f) };
    draw->AddConvexPolyFilled(crest, 4, gold);
    const ImVec2 left[] = { P(19,13), P(39.5f,13), P(39.5f,21), P(33,21), P(33,41.5f), P(35,44), P(36,49.5f), P(28,41.5f), P(28,21), P(19,21) };
    draw->AddConvexPolyFilled(left, 10, OverlayTheme::WithAlpha(gold, 0.92f));
    ImVec2 right[10];
    for (int i = 0; i < 10; ++i) right[i] = P(64.0f - (left[i].x - topLeft.x) / u, (left[i].y - topLeft.y) / u);
    draw->AddConvexPolyFilled(right, 10, OverlayTheme::WithAlpha(gold, 0.92f));
    draw->AddLine(P(32,24.5f), P(32,47), dark, 3.6f * u);
    draw->AddLine(P(12,31), P(20,27), OverlayTheme::WithAlpha(OverlayTheme::AccentHover, 0.55f), 1.2f * u);
    draw->AddLine(P(52,31), P(44,27), OverlayTheme::WithAlpha(OverlayTheme::AccentHover, 0.55f), 1.2f * u);
}

static void DrawShellToast(const ImVec2& windowPos, const ImVec2& windowSize)
{
    const double age = ImGui::GetTime() - g_shellToastAt;
    if (g_shellToast.empty() || age < 0.0 || age > 5.0)
        return;
    const float sc = OverlayRuntimeUiScale();
    const float alpha = age > 4.2 ? static_cast<float>((5.0 - age) / 0.8) : 1.0f;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    const float wrap = S(430.0f);
    const ImVec2 textSize = ImGui::CalcTextSize(g_shellToast.c_str(), nullptr, false, wrap);
    const float w = std::min(windowSize.x - 48.0f * sc, std::max(S(220.0f), textSize.x + S(26.0f)));
    const float h = std::max(S(38.0f), textSize.y + S(18.0f));
    const ImVec2 a(windowPos.x + windowSize.x - w - S(20.0f), windowPos.y + windowSize.y - h - S(16.0f));
    const ImVec2 b(a.x + w, a.y + h);
    const ImU32 accent = g_shellToastError ? OverlayTheme::Error : OverlayTheme::Success;
    draw->AddRectFilled(ImVec2(a.x + 2.0f, a.y + 4.0f), ImVec2(b.x + 2.0f, b.y + 4.0f), IM_COL32(0, 0, 0, 78), 9.0f * sc);
    draw->AddRectFilled(a, b, OverlayTheme::WithAlpha(OverlayTheme::PanelBg, 0.98f * alpha), 9.0f * sc);
    draw->AddRect(a, b, OverlayTheme::WithAlpha(accent, 0.55f * alpha), 9.0f * sc, 0, 1.0f);
    draw->AddRectFilled(ImVec2(a.x, a.y + 8.0f * sc), ImVec2(a.x + S(2.5f), b.y - 8.0f * sc), OverlayTheme::WithAlpha(accent, alpha), 2.0f);
    draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(a.x + S(14.0f), a.y + S(9.0f)),
        OverlayTheme::WithAlpha(OverlayTheme::Text, alpha), g_shellToast.c_str());
}

static void DrawWindowChromeButtons(const ImVec2& windowPos, const ImVec2& windowSize, float titleH, float sc, bool exitOnClose = false)
{
    const float bw = S(28.0f), bh = S(27.0f), gap = S(2.0f);
    const float total = bw * 3.0f + gap * 2.0f;
    const float bx = windowPos.x + windowSize.x - S(8.0f) - total;
    const float by = windowPos.y + (titleH - bh) * 0.5f;
    const OverlayWindowGeometry::Mode mode = Overlay_GetWindowMode();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    int action = -1;
    for (int i = 0; i < 3; ++i)
    {
        const ImVec2 a(bx + i * (bw + gap), by);
        const ImVec2 b(a.x + bw, a.y + bh);
        g_windowControls.bounds[i] = ImVec4(a.x, a.y, b.x, b.y);
        ImGui::PushID(900 + i);
        ImGui::SetCursorScreenPos(a);
        const bool clicked = ImGui::InvisibleButton("##chrome", ImVec2(bw, bh));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        if (hovered || clicked)
        {
            const ImU32 hoverBg = i == 2 ? OverlayTheme::WithAlpha(OverlayTheme::Error, 0.22f) : OverlayTheme::HoverBg;
            draw->AddRectFilled(a, b, hoverBg, S(6.0f));
        }
        const ImU32 fg = hovered ? (i == 2 ? OverlayTheme::Error : OverlayTheme::Text) : OverlayTheme::Text2;
        const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
        if (i == 0)
        {
            draw->AddLine(ImVec2(c.x - S(6.0f), c.y), ImVec2(c.x + S(6.0f), c.y), fg, 1.5f);
        }
        else if (i == 1)
        {
            if (mode == OverlayWindowGeometry::Mode::Maximized || mode == OverlayWindowGeometry::Mode::Fullscreen)
            {
                draw->AddRect(ImVec2(c.x - S(3.0f), c.y - S(6.0f)), ImVec2(c.x + S(6.0f), c.y + S(3.0f)), fg, 1.0f, 0, 1.5f);
                draw->AddRect(ImVec2(c.x - S(6.0f), c.y - S(3.0f)), ImVec2(c.x + S(3.0f), c.y + S(6.0f)), fg, 1.0f, 0, 1.5f);
            }
            else
            {
                draw->AddRect(ImVec2(c.x - S(5.5f), c.y - S(5.5f)), ImVec2(c.x + S(5.5f), c.y + S(5.5f)), fg, 1.0f, 0, 1.5f);
            }
        }
        else
        {
            draw->AddLine(ImVec2(c.x - S(5.0f), c.y - S(5.0f)), ImVec2(c.x + S(5.0f), c.y + S(5.0f)), fg, 1.5f);
            draw->AddLine(ImVec2(c.x + S(5.0f), c.y - S(5.0f)), ImVec2(c.x - S(5.0f), c.y + S(5.0f)), fg, 1.5f);
        }
        if (hovered)
        {
            if (i == 0) ImGui::SetTooltip("%s", SunZh::Zh("Hide overlay\nUse the overlay hotkey to show it again."));
            else if (i == 1) ImGui::SetTooltip("%s", SunZh::Zh(mode == OverlayWindowGeometry::Mode::Windowed ? "Maximize window" : "Restore window size"));
            else ImGui::SetTooltip("%s", SunZh::Zh(exitOnClose ? "Exit application" : "Close / hide overlay"));
        }
        if (clicked) action = i;
    }
    if (action == 0)
    {
        if (exitOnClose)
        {
            // Before the main app starts there is no tray/hotkey listener yet;
            // make the login window minimizable via the taskbar instead of
            // leaving an unreachable hidden gate window.
            const LONG_PTR ex = ::GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE);
            ::SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, ex | WS_EX_APPWINDOW);
            ::ShowWindow(g_hwnd, SW_MINIMIZE);
        }
        else Overlay_Hide();
    }
    else if (action == 1) Overlay_ToggleMaximized();
    else if (action == 2)
    {
        if (exitOnClose) shouldExit = true;
        else Overlay_Hide();
    }
}

static float DrawGenericPageHeading(const char* title, const char* description, float x, float y, float width)
{
    const float sc = OverlayRuntimeUiScale();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float left = x + S(22.0f);
    if (OverlayFonts::Title)
        draw->AddText(OverlayFonts::Title, S(21.0f), ImVec2(left, y + S(11.0f)), OverlayTheme::Text, SunZh::Zh(title));
    if (description && description[0])
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.0f), ImVec2(left, y + S(40.0f)), OverlayTheme::Muted, SunZh::Zh(description));
    return S(68.0f);
}

static void DrawApplicationShell(float& contentX, float& contentY, float& contentW, float& contentH)
{
    const float sc = OverlayRuntimeUiScale();
    const ImVec2 wp = ImGui::GetWindowPos();
    const ImVec2 ws = ImGui::GetWindowSize();
    const float titleH = S(46.0f);
    const bool narrow = ws.x < S(880.0f);
    const bool collapsed = narrow || g_sidebarCollapsedByUser;
    const float sidebarW = collapsed ? S(60.0f) : S(176.0f);
    g_lastSidebarWidth = sidebarW;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 wmax(wp.x + ws.x, wp.y + ws.y);
    const float radius = S(12.0f);

    // Rounded shell: base -> content -> sidebar -> titlebar.
    draw->AddRectFilled(wp, wmax, OverlayTheme::WindowBg, radius, ImDrawFlags_RoundCornersAll);
    draw->AddRectFilled(ImVec2(wp.x + sidebarW, wp.y + titleH), wmax, OverlayTheme::ContentBg, radius, ImDrawFlags_RoundCornersBottomRight);
    draw->AddRectFilled(ImVec2(wp.x, wp.y + titleH), ImVec2(wp.x + sidebarW, wmax.y), OverlayTheme::SidebarBg, radius, ImDrawFlags_RoundCornersBottomLeft);
    draw->AddRectFilled(wp, ImVec2(wmax.x, wp.y + titleH), OverlayTheme::SidebarBg, radius, ImDrawFlags_RoundCornersTop);
    draw->AddLine(ImVec2(wp.x + sidebarW, wp.y + titleH), ImVec2(wp.x + sidebarW, wmax.y), OverlayTheme::Line, 1.0f);
    draw->AddLine(ImVec2(wp.x + sidebarW, wp.y + titleH), ImVec2(wmax.x, wp.y + titleH), OverlayTheme::Line, 1.0f);
    // Restrained aurora accent along the top of the content area.
    draw->AddRectFilledMultiColor(ImVec2(wp.x + sidebarW + 1.0f, wp.y),
        ImVec2(wp.x + sidebarW + std::min(ws.x - sidebarW - 1.0f, S(520.0f)), wp.y + S(1.5f)),
        OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.78f), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.0f),
        OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.0f), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.0f));

    // Brand block (title bar, left).
    DrawBrandLogo(draw, ImVec2(wp.x + S(13.0f), wp.y + (titleH - S(23.0f)) * 0.5f), S(23.0f));
    const float brandX = wp.x + S(45.0f);
    draw->AddText(OverlayFonts::Bold ? OverlayFonts::Bold : ImGui::GetFont(), S(12.5f), ImVec2(brandX, wp.y + S(8.0f)),
        OverlayTheme::Text, SunZh::Zh("DJJ Product Name"));
    draw->AddText(OverlayFonts::Mono ? OverlayFonts::Mono : ImGui::GetFont(), S(9.0f), ImVec2(brandX, wp.y + S(25.0f)),
        OverlayTheme::Muted, "v0.18.23  TRAINING PLATFORM");

    // Top-right state + window buttons.
    DrawWindowChromeButtons(wp, ws, titleH, sc);
    const bool paused = detectionBuffer.isPaused();
    const char* state = SunZh::Zh(paused ? "● Paused" : "● Loaded");
    const float stateW = ImGui::CalcTextSize(state).x;
    const float controlsLeft = g_windowControls.bounds[0].x;
    draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.5f),
        ImVec2(controlsLeft - S(15.0f) - stateW, wp.y + (titleH - S(11.5f) * 1.25f) * 0.5f),
        paused ? OverlayTheme::Warning : OverlayTheme::Success, state);

    // Sidebar: console + nav.
    const float navX = wp.x + (collapsed ? S(6.0f) : S(9.0f));
    const float navW = sidebarW - (collapsed ? S(12.0f) : S(18.0f));
    const float navCenterX = wp.x + sidebarW * 0.5f;
    if (!collapsed)
    {
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(10.0f), ImVec2(wp.x + S(16.0f), wp.y + titleH + S(11.0f)),
            OverlayTheme::Muted, SunZh::Zh("Console"));
    }
    const int tabCount = static_cast<int>(sizeof(kOverlayTabs) / sizeof(kOverlayTabs[0]));
    float itemY = wp.y + titleH + S(collapsed ? 12.0f : 30.0f);
    const Glyph navGlyphs[] = { Glyph::Sliders, Glyph::Mouse, Glyph::Keyboard, Glyph::Book };
    for (int i = 0; i < tabCount; ++i)
    {
        const ImVec2 a(navX, itemY);
        const ImVec2 b(navX + navW, itemY + S(36.0f));
        ImGui::PushID(800 + i);
        ImGui::SetCursorScreenPos(a);
        const bool clicked = ImGui::InvisibleButton("##nav", ImVec2(navW, S(36.0f)));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool selected = g_activeOverlayTab == i;
        if (selected)
        {
            draw->AddRectFilled(a, b, OverlayTheme::AccentSoft, S(7.0f));
            draw->AddRectFilled(ImVec2(wp.x + S(1.0f), a.y + S(10.0f)), ImVec2(wp.x + S(3.0f), b.y - S(10.0f)), OverlayTheme::Accent, S(1.0f));
        }
        else if (hovered) draw->AddRectFilled(a, b, OverlayTheme::HoverBg, S(7.0f));
        const ImU32 fg = selected ? OverlayTheme::Accent : hovered ? OverlayTheme::Text : OverlayTheme::Text2;
        if (collapsed)
            OverlayUI::DrawGlyph(draw, navGlyphs[i], ImVec2(navCenterX, (a.y + b.y) * 0.5f), S(18.0f), fg, S(1.7f));
        else
        {
            OverlayUI::DrawGlyph(draw, navGlyphs[i], ImVec2(a.x + S(17.0f), (a.y + b.y) * 0.5f), S(18.0f), fg, S(1.7f));
            draw->AddText(selected && OverlayFonts::Bold ? OverlayFonts::Bold : (OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont()), S(13.0f),
                ImVec2(a.x + S(31.0f), (a.y + b.y) * 0.5f - S(13.0f) * 0.62f), selected ? OverlayTheme::Text : (hovered ? OverlayTheme::Text : OverlayTheme::Text2), SunZh::Zh(kOverlayTabs[i].label));
        }
        if (hovered && collapsed) ImGui::SetTooltip("%s", SunZh::Zh(kOverlayTabs[i].label));
        if (clicked)
        {
            if (g_activeOverlayTab != i) NodeEditor_EndInteraction();
            g_activeOverlayTab = i;
        }
        itemY += S(38.0f);
    }

    // Sidebar bottom: configuration profile card, saved state, collapse.
    const float bottomY = wp.y + ws.y - S(10.0f);
    const float collapseSize = S(22.0f);
    const ImVec2 collapseA(wp.x + sidebarW - S(11.0f) - collapseSize, bottomY - collapseSize);
    if (!collapsed)
    {
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(10.5f), ImVec2(wp.x + S(12.0f), bottomY - S(18.0f)),
            OverlayTheme::Muted, SunZh::Zh("Stable base · 2026-12-22"));
    }
    ImGui::PushID(880);
    ImGui::SetCursorScreenPos(collapseA);
    const bool collapseClicked = ImGui::InvisibleButton("##collapse", ImVec2(collapseSize, collapseSize));
    const bool collapseHovered = ImGui::IsItemHovered();
    ImGui::PopID();
    g_sidebarToggleRect = { static_cast<LONG>(collapseA.x), static_cast<LONG>(collapseA.y), static_cast<LONG>(collapseA.x + collapseSize), static_cast<LONG>(collapseA.y + collapseSize) };
    if (collapseHovered) draw->AddRectFilled(collapseA, ImVec2(collapseA.x + collapseSize, collapseA.y + collapseSize), OverlayTheme::HoverBg, S(5.0f));
    OverlayUI::DrawGlyph(draw, collapsed ? OverlayUI::Glyph::ChevronRight : OverlayUI::Glyph::ChevronLeft,
        ImVec2(collapseA.x + collapseSize * 0.5f, collapseA.y + collapseSize * 0.5f), S(14.0f),
        collapseHovered ? OverlayTheme::Accent : OverlayTheme::Muted, S(1.7f));
    if (collapseHovered) ImGui::SetTooltip("%s", SunZh::Zh(collapsed ? "Expand sidebar" : "Collapse sidebar"));
    if (collapseClicked && !narrow) g_sidebarCollapsedByUser = !g_sidebarCollapsedByUser;

    if (!collapsed)
    {
        const float cardX = wp.x + S(9.0f);
        const float cardW = sidebarW - S(18.0f);
        const float cardH = S(82.0f);
        const float cardY = bottomY - S(24.0f) - cardH - S(8.0f);
        draw->AddRectFilled(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), OverlayTheme::PanelBg, S(9.0f));
        draw->AddRect(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), OverlayTheme::LineSoft, S(9.0f), 0, 1.0f);
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(10.5f), ImVec2(cardX + S(10.0f), cardY + S(7.0f)),
            OverlayTheme::Muted, SunZh::Zh("Configuration profiles"));
        OverlayUI::DrawGlyph(draw, OverlayUI::Glyph::File, ImVec2(cardX + cardW - S(16.0f), cardY + S(14.0f)), S(12.0f), OverlayTheme::Muted, S(1.5f));
        const float gap = S(5.0f);
        const float btnW = (cardW - S(16.0f) - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(cardX + S(8.0f), cardY + S(27.0f)));
        if (OverlayUI::ActionButton("Export profile", OverlayUI::ButtonKind::Secondary, OverlayUI::Glyph::Export, ImVec2(btnW, S(27.0f)), "##profile_export"))
        {
            std::string msg;
            if (Overlay_ExportConfigProfile(msg)) ShowShellToast(false, SunZh::Zh("Configuration exported to the selected file."));
            else if (!msg.empty()) ShowShellToast(true, msg);
        }
        ImGui::SetCursorScreenPos(ImVec2(cardX + S(8.0f) + btnW + gap, cardY + S(27.0f)));
        if (OverlayUI::ActionButton("Import profile", OverlayUI::ButtonKind::Secondary, OverlayUI::Glyph::Import, ImVec2(btnW, S(27.0f)), "##profile_import"))
        {
            std::string msg;
            if (Overlay_ImportConfigProfile(msg)) ShowShellToast(false, SunZh::Zh("Configuration imported and saved."));
            else if (!msg.empty()) ShowShellToast(true, msg);
        }
        OverlayUI::DrawGlyph(draw, OverlayUI::Glyph::Check, ImVec2(cardX + S(16.0f), cardY + S(68.0f)), S(11.0f), OverlayTheme::Success, S(1.8f));
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(10.0f), ImVec2(cardX + S(25.0f), cardY + S(61.0f)),
            OverlayTheme::Muted, SunZh::Zh("Changes auto-saved"));
    }
    else
    {
        // Icon-only profile actions when the sidebar is collapsed.
        const float bx = wp.x + (sidebarW - S(30.0f)) * 0.5f;
        const float by = bottomY - S(24.0f) - S(34.0f) * 2.0f - S(6.0f);
        ImGui::SetCursorScreenPos(ImVec2(bx, by));
        if (OverlayUI::ActionButton("", OverlayUI::ButtonKind::Secondary, OverlayUI::Glyph::Export, ImVec2(S(30.0f), S(30.0f)), "##profile_export_icon"))
        {
            std::string msg;
            if (Overlay_ExportConfigProfile(msg)) ShowShellToast(false, SunZh::Zh("Configuration exported to the selected file."));
            else if (!msg.empty()) ShowShellToast(true, msg);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", SunZh::Zh("Export config..."));
        ImGui::SetCursorScreenPos(ImVec2(bx, by + S(34.0f)));
        if (OverlayUI::ActionButton("", OverlayUI::ButtonKind::Secondary, OverlayUI::Glyph::Import, ImVec2(S(30.0f), S(30.0f)), "##profile_import_icon"))
        {
            std::string msg;
            if (Overlay_ImportConfigProfile(msg)) ShowShellToast(false, SunZh::Zh("Configuration imported and saved."));
            else if (!msg.empty()) ShowShellToast(true, msg);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", SunZh::Zh("Import config..."));
    }

    contentX = wp.x + sidebarW;
    contentY = wp.y + titleH;
    contentW = ws.x - sidebarW;
    contentH = ws.y - titleH;
    ImGui::SetCursorScreenPos(ImVec2(contentX, contentY));
}

static UINT GetDpiForWindowSafe(HWND hwnd)
{
    UINT dpi = 96;
    HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (user32)
    {
        auto pGetDpiForWindow = (UINT(WINAPI*)(HWND))::GetProcAddress(user32, "GetDpiForWindow");
        if (pGetDpiForWindow)
            dpi = pGetDpiForWindow(hwnd);
    }
    return dpi ? dpi : 96;
}

static HMONITOR GetCursorMonitor()
{
    POINT pt{};
    ::GetCursorPos(&pt);
    return ::MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
}

static RECT GetMonitorWorkArea(HMONITOR monitor)
{
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (monitor && ::GetMonitorInfo(monitor, &mi))
        return mi.rcWork;

    RECT work{};
    if (::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0))
        return work;
    work.right = std::max(1, ::GetSystemMetrics(SM_CXSCREEN));
    work.bottom = std::max(1, ::GetSystemMetrics(SM_CYSCREEN));
    return work;
}

static RECT GetOverlayWorkArea(HWND hwnd)
{
    return GetMonitorWorkArea(hwnd ? ::MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : GetCursorMonitor());
}

static OverlayWindowGeometry::Rect GeometryRect(const RECT& rect)
{
    return {static_cast<int>(rect.left), static_cast<int>(rect.top),
        static_cast<int>(rect.right - rect.left), static_cast<int>(rect.bottom - rect.top)};
}

static UINT GetDpiForMonitorSafe(HMONITOR monitor)
{
    return static_cast<UINT>(std::max(1.0f, std::round(ImGui_ImplWin32_GetDpiScaleForMonitor(monitor) * 96)));
}

static OverlayWindowGeometry::Limits GetOverlayWindowLimits(HWND hwnd)
{
    return OverlayWindowGeometry::limits(GeometryRect(GetOverlayWorkArea(hwnd)), GetDpiForWindowSafe(hwnd));
}

static void FitOverlayToMonitor(HMONITOR monitor, UINT dpi, int& x, int& y, int& w, int& h, bool center = false)
{
    const auto fitted = OverlayWindowGeometry::fit({x, y, w, h}, GeometryRect(GetMonitorWorkArea(monitor)), dpi, center);
    x = fitted.x; y = fitted.y; w = fitted.width; h = fitted.height;
}

static void ClampOverlayToWorkArea(HWND hwnd, int& x, int& y, int& w, int& h)
{
    const RECT desired{x, y, x + std::max(1, w), y + std::max(1, h)};
    const auto monitor = ::MonitorFromRect(&desired, MONITOR_DEFAULTTONEAREST);
    const UINT dpi = hwnd && monitor == ::MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) ?
        GetDpiForWindowSafe(hwnd) : GetDpiForMonitorSafe(monitor);
    FitOverlayToMonitor(monitor, dpi, x, y, w, h);
}

static void PlaceOverlayAtStartup(int& x, int& y, int& w, int& h)
{
    const RECT desired{x, y, x + std::max(1, w), y + std::max(1, h)};
    auto monitor = ::MonitorFromRect(&desired, MONITOR_DEFAULTTONULL);
    const bool missingMonitor = monitor == nullptr;
    if (missingMonitor) monitor = GetCursorMonitor();
    const UINT dpi = GetDpiForMonitorSafe(monitor);
    const auto bounds = OverlayWindowGeometry::limits(GeometryRect(GetMonitorWorkArea(monitor)), dpi);
    const bool oversized = w > bounds.available.width || h > bounds.available.height;
    FitOverlayToMonitor(monitor, dpi, x, y, w, h, missingMonitor || oversized);
}

static void ApplyOverlayWindowRect(HWND hwnd, const RECT& desired, UINT dpi)
{
    if (g_windowPresentation.mode != OverlayWindowGeometry::Mode::Windowed)
    {
        ApplyOverlayPresentation(hwnd);
        return;
    }
    int x = desired.left, y = desired.top, w = desired.right - desired.left, h = desired.bottom - desired.top;
    const auto monitor = ::MonitorFromRect(&desired, MONITOR_DEFAULTTONEAREST);
    FitOverlayToMonitor(monitor, dpi, x, y, w, h);
    ::SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_manualWindowDragActive)
    {
        ::GetWindowRect(hwnd, &g_manualWindowDragStartRect);
        ::GetCursorPos(&g_manualWindowDragStartPoint);
    }
    StoreOverlayWindowGeometry(hwnd, true);
}

static void MarkOverlayGeometryDirty()
{
    if (ImGui::GetCurrentContext())
    {
        OverlayConfig_MarkDirty();
    }
    else
    {
        g_pendingOverlayGeometryDirty = true;
    }
}

static bool StoreOverlayWindowGeometry(HWND hwnd, bool markDirty)
{
    if (!hwnd || g_windowPresentation.mode != OverlayWindowGeometry::Mode::Windowed)
        return false;

    RECT wndRect{};
    if (!::GetWindowRect(hwnd, &wndRect))
        return false;

    const int x = wndRect.left;
    const int y = wndRect.top;
    const int w = wndRect.right - wndRect.left;
    const int h = wndRect.bottom - wndRect.top;

    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(configMutex);
        changed = config.overlay_x != x ||
                  config.overlay_y != y ||
                  config.overlay_width != w ||
                  config.overlay_height != h;

        if (changed)
        {
            config.overlay_x = x;
            config.overlay_y = y;
            config.overlay_width = w;
            config.overlay_height = h;
        }
    }

    if (changed && markDirty)
        MarkOverlayGeometryDirty();

    return changed;
}

static void EnsureOverlayInsideWorkArea(HWND hwnd, bool persistGeometry)
{
    if (!hwnd || ::IsIconic(hwnd))
        return;

    if (g_windowPresentation.mode != OverlayWindowGeometry::Mode::Windowed)
    {
        ApplyOverlayPresentation(hwnd);
        return;
    }

    RECT wndRect{};
    if (!::GetWindowRect(hwnd, &wndRect)) return;

    int x = wndRect.left;
    int y = wndRect.top;
    int w = wndRect.right - wndRect.left;
    int h = wndRect.bottom - wndRect.top;
    ClampOverlayToWorkArea(hwnd, x, y, w, h);

    overlayWidth = w;
    overlayHeight = h;

    if (x != wndRect.left || y != wndRect.top || w != wndRect.right - wndRect.left || h != wndRect.bottom - wndRect.top)
        ::SetWindowPos(hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);

    if (persistGeometry)
        StoreOverlayWindowGeometry(hwnd, true);
}

static void ApplyOverlayPresentation(HWND hwnd)
{
    const HMONITOR monitor = ::MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{}; info.cbSize = sizeof(info);
    const RECT work = GetMonitorWorkArea(monitor);
    const RECT screen = ::GetMonitorInfo(monitor, &info) ? info.rcMonitor : work;
    const auto target = g_windowPresentation.bounds(GeometryRect(work), GeometryRect(screen), GetDpiForWindowSafe(hwnd));
    RECT current{};
    if (!::GetWindowRect(hwnd, &current)) return;
    if (current.left == target.x && current.top == target.y &&
        current.right - current.left == target.width && current.bottom - current.top == target.height) return;
    const bool applying = g_applyingWindowMode;
    g_applyingWindowMode = true;
    ::SetWindowPos(hwnd, nullptr, target.x, target.y, target.width, target.height, SWP_NOZORDER | SWP_NOACTIVATE);
    g_applyingWindowMode = applying;
}

static void ApplyPendingWindowAction()
{
    const auto action = g_windowAction; g_windowAction = WindowAction::None;
    if(action==WindowAction::Show){SetOverlayVisible(true);return;}
    if (action == WindowAction::Hide) { SetOverlayVisible(false); return; }
    if (action == WindowAction::Recover)
    {
        // F10 recovery: undo every UI-only reason the console could be missing
        // (hidden from capture, nearly transparent, scaled too large, moved
        // off-screen, maximized/fullscreen) and bring it back to the front.
        NodeEditor_EndInteraction(true);
        {
            std::lock_guard<std::mutex> lock(configMutex);
            config.overlay_exclude_from_capture = false;
            config.overlay_opacity = 255;
            config.overlay_ui_scale = 1.0f;
        }
        Overlay_SetOpacity(255);
        Overlay_SetDisplayAffinity(g_hwnd, false);
        g_activeOverlayTab = 0;
        int recoveredWidth = BASE_OVERLAY_WIDTH;
        int recoveredHeight = BASE_OVERLAY_HEIGHT;
        if (g_hwnd)
        {
            RECT current{};
            if (::GetWindowRect(g_hwnd, &current))
            {
                g_windowPresentation.setMode(OverlayWindowGeometry::Mode::Windowed, GeometryRect(current));
                const auto work = GeometryRect(GetOverlayWorkArea(g_hwnd));
                const auto centered = OverlayWindowGeometry::fit(
                    {0, 0, BASE_OVERLAY_WIDTH, BASE_OVERLAY_HEIGHT}, work,
                    GetDpiForWindowSafe(g_hwnd), true);
                g_windowPresentation.restored = centered;
                recoveredWidth = centered.width;
                recoveredHeight = centered.height;
            }
            g_autoResizeEnabled = false;
            ApplyOverlayPresentation(g_hwnd);
            overlayWidth = recoveredWidth;
            overlayHeight = recoveredHeight;
            StoreOverlayWindowGeometry(g_hwnd, true);
            if (!g_overlayVisible)
            {
                SetOverlayVisible(true);
            }
            else
            {
                ::ShowWindow(g_hwnd, SW_RESTORE);
                ::SetForegroundWindow(g_hwnd);
            }
        }
        OverlayConfig_MarkDirty();
        if (!g_overlayPreview) OverlayConfig_SaveNow();
        return;
    }
    RECT current{};
    if (action == WindowAction::None || !g_hwnd || !::GetWindowRect(g_hwnd, &current)) return;
    NodeEditor_EndInteraction(true);
    if (g_windowPresentation.mode == OverlayWindowGeometry::Mode::Windowed)
        StoreOverlayWindowGeometry(g_hwnd, true);
    if (action == WindowAction::Maximize) g_windowPresentation.toggleMaximized(GeometryRect(current));
    else if(action==WindowAction::Fullscreen) g_windowPresentation.toggleFullscreen(GeometryRect(current));
    else
    {
        const auto desired=action==WindowAction::Windowed?OverlayWindowGeometry::Mode::Windowed:action==WindowAction::SetMaximized?OverlayWindowGeometry::Mode::Maximized:OverlayWindowGeometry::Mode::Fullscreen;
        if(g_windowPresentation.mode==desired)return;
        g_windowPresentation.setMode(desired,GeometryRect(current));
    }
    g_autoResizeEnabled = false;
    ApplyOverlayPresentation(g_hwnd);
    StoreOverlayWindowGeometry(g_hwnd, true);
}

static void SetOverlayVisible(bool visible)
{
    if (!g_hwnd || g_overlayVisible == visible) return;
    g_overlayVisible = visible;
    NodeGraph::service().setTelemetryEnabled(visible);
    if (visible)
    {
        g_autoResizeEnabled = true;
        EnsureOverlayInsideWorkArea(g_hwnd, true);
        ::ShowWindow(g_hwnd, SW_SHOW);
        ::SetForegroundWindow(g_hwnd);
    }
    else
    {
        editorInputCaptured.store(false);
        NodeEditor_EndInteraction();
        NodeEditor_Flush();
        StoreOverlayWindowGeometry(g_hwnd, true);
        if (!g_overlayPreview)
        {
            std::lock_guard<std::mutex> lock(configMutex);
            OverlayConfig_SaveNow();
        }
        ::ShowWindow(g_hwnd, SW_HIDE);
    }
}

bool InitializeBlendState()
{
    D3D11_BLEND_DESC blendDesc;
    ZeroMemory(&blendDesc, sizeof(blendDesc));

    blendDesc.AlphaToCoverageEnable = FALSE;
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    HRESULT hr = g_pd3dDevice->CreateBlendState(&blendDesc, &g_pBlendState);
    if (FAILED(hr))
        return false;

    float blendFactor[4] = { 0.f, 0.f, 0.f, 0.f };
    g_pd3dDeviceContext->OMSetBlendState(g_pBlendState, blendFactor, 0xffffffff);
    return true;
}

bool CreateDeviceD3D(HWND hWnd)
{
    UINT createDeviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_0,
    };

    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        createDeviceFlags,
        featureLevelArray,
        ARRAYSIZE(featureLevelArray),
        D3D11_SDK_VERSION,
        &g_pd3dDevice,
        &featureLevel,
        &g_pd3dDeviceContext);

    if (FAILED(hr))
        return false;

    IDXGIDevice* dxgiDev = nullptr;
    hr = g_pd3dDevice->QueryInterface(IID_PPV_ARGS(&dxgiDev));
    if (FAILED(hr) || !dxgiDev)
        return false;

    IDXGIAdapter* adapter = nullptr;
    hr = dxgiDev->GetAdapter(&adapter);
    if (FAILED(hr) || !adapter)
    {
        dxgiDev->Release();
        return false;
    }

    IDXGIFactory2* factory2 = nullptr;
    {
        IDXGIFactory* baseFactory = nullptr;
        hr = adapter->GetParent(IID_PPV_ARGS(&baseFactory));
        if (FAILED(hr) || !baseFactory)
        {
            adapter->Release();
            dxgiDev->Release();
            return false;
        }
        hr = baseFactory->QueryInterface(IID_PPV_ARGS(&factory2));
        baseFactory->Release();
    }

    if (FAILED(hr) || !factory2)
    {
        adapter->Release();
        dxgiDev->Release();
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 scd = {};
    scd.Width = overlayWidth;
    scd.Height = overlayHeight;
    scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = 2;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    scd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    scd.Scaling = DXGI_SCALING_STRETCH;

    hr = factory2->CreateSwapChainForComposition(
        g_pd3dDevice,
        &scd,
        nullptr,
        &g_pSwapChain);

    factory2->Release();
    adapter->Release();

    if (FAILED(hr) || !g_pSwapChain)
    {
        dxgiDev->Release();
        return false;
    }

    hr = DCompositionCreateDevice(dxgiDev, IID_PPV_ARGS(&g_dcompDevice));
    dxgiDev->Release();
    if (FAILED(hr) || !g_dcompDevice)
        return false;

    hr = g_dcompDevice->CreateTargetForHwnd(hWnd, TRUE, &g_dcompTarget);
    if (FAILED(hr) || !g_dcompTarget)
        return false;

    hr = g_dcompDevice->CreateVisual(&g_dcompVisual);
    if (FAILED(hr) || !g_dcompVisual)
        return false;

    hr = g_dcompVisual->SetContent(g_pSwapChain);
    if (FAILED(hr))
        return false;

    hr = g_dcompTarget->SetRoot(g_dcompVisual);
    if (FAILED(hr))
        return false;

    g_dcompDevice->Commit();

    if (!InitializeBlendState())
        return false;

    CreateRenderTarget();
    return true;
}

void CreateRenderTarget()
{
    ID3D11Texture2D* pBackBuffer = NULL;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget()
{
    if (g_pd3dDeviceContext)
    {
        ID3D11RenderTargetView* nullRenderTarget = nullptr;
        g_pd3dDeviceContext->OMSetRenderTargets(1, &nullRenderTarget, NULL);
    }
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = NULL; }
}

static bool ResizeOverlayBackBuffer(UINT width, UINT height)
{
    if (width == 0 || height == 0)
        return false;

    overlayWidth = static_cast<int>(width);
    overlayHeight = static_cast<int>(height);

    if (!g_pd3dDevice || !g_pSwapChain)
        return true;

    CleanupRenderTarget();
    const HRESULT hr = g_pSwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr))
        return false;

    CreateRenderTarget();
    if (g_dcompDevice)
        g_dcompDevice->Commit();

    return true;
}

void CleanupDeviceD3D()
{
    CleanupRenderTarget();

    if (g_dcompVisual) { g_dcompVisual->Release(); g_dcompVisual = NULL; }
    if (g_dcompTarget) { g_dcompTarget->Release(); g_dcompTarget = NULL; }
    if (g_dcompDevice) { g_dcompDevice->Release(); g_dcompDevice = NULL; }

    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = NULL; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = NULL; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = NULL; }
    if (g_pBlendState) { g_pBlendState->Release(); g_pBlendState = nullptr; }
}

static bool IsOverlayResizeHit(WPARAM hit)
{
    return hit == HTLEFT || hit == HTRIGHT || hit == HTTOP || hit == HTBOTTOM ||
           hit == HTTOPLEFT || hit == HTTOPRIGHT || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT;
}

static bool IsOverlayMoveOrResizeHit(WPARAM hit)
{
    return hit == HTCAPTION || IsOverlayResizeHit(hit);
}

static void BeginManualOverlayWindowDrag(HWND hwnd, WPARAM hit)
{
    if (!hwnd || !IsOverlayMoveOrResizeHit(hit))
        return;

    g_manualWindowDragActive = true;
    g_manualWindowDragHit = hit;
    ::GetCursorPos(&g_manualWindowDragStartPoint);
    ::GetWindowRect(hwnd, &g_manualWindowDragStartRect);
    ::SetCapture(hwnd);

    if (IsOverlayResizeHit(hit))
        g_autoResizeEnabled = false;
}

static void EndManualOverlayWindowDrag(HWND hwnd)
{
    if (!g_manualWindowDragActive)
        return;

    g_manualWindowDragActive = false;
    g_manualWindowDragHit = HTNOWHERE;

    if (::GetCapture() == hwnd)
        ::ReleaseCapture();

    EnsureOverlayInsideWorkArea(hwnd, true);
}

static void UpdateManualOverlayWindowDrag(HWND hwnd)
{
    if (!hwnd || !g_manualWindowDragActive)
        return;

    POINT pt{};
    ::GetCursorPos(&pt);

    const int dx = pt.x - g_manualWindowDragStartPoint.x;
    const int dy = pt.y - g_manualWindowDragStartPoint.y;
    const int startW = g_manualWindowDragStartRect.right - g_manualWindowDragStartRect.left;
    const int startH = g_manualWindowDragStartRect.bottom - g_manualWindowDragStartRect.top;

    int x = g_manualWindowDragStartRect.left;
    int y = g_manualWindowDragStartRect.top;
    int w = startW;
    int h = startH;

    if (g_manualWindowDragHit == HTCAPTION)
    {
        x += dx;
        y += dy;
        ClampOverlayToWorkArea(hwnd, x, y, w, h);
    }
    else
    {
        const auto bounds = GetOverlayWindowLimits(hwnd);
        const int minW = bounds.minWidth, minH = bounds.minHeight;
        const int maxW = bounds.available.width, maxH = bounds.available.height;

        const bool left = g_manualWindowDragHit == HTLEFT ||
                          g_manualWindowDragHit == HTTOPLEFT ||
                          g_manualWindowDragHit == HTBOTTOMLEFT;
        const bool right = g_manualWindowDragHit == HTRIGHT ||
                           g_manualWindowDragHit == HTTOPRIGHT ||
                           g_manualWindowDragHit == HTBOTTOMRIGHT;
        const bool top = g_manualWindowDragHit == HTTOP ||
                         g_manualWindowDragHit == HTTOPLEFT ||
                         g_manualWindowDragHit == HTTOPRIGHT;
        const bool bottom = g_manualWindowDragHit == HTBOTTOM ||
                            g_manualWindowDragHit == HTBOTTOMLEFT ||
                            g_manualWindowDragHit == HTBOTTOMRIGHT;

        if (left)
        {
            w = ClampInt(startW - dx, minW, maxW);
            x = g_manualWindowDragStartRect.right - w;
        }
        else if (right)
        {
            w = ClampInt(startW + dx, minW, maxW);
        }

        if (top)
        {
            h = ClampInt(startH - dy, minH, maxH);
            y = g_manualWindowDragStartRect.bottom - h;
        }
        else if (bottom)
        {
            h = ClampInt(startH + dy, minH, maxH);
        }

        ClampOverlayToWorkArea(hwnd, x, y, w, h);
    }

    ::SetWindowPos(hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if(msg==WM_ACTIVATE)
    {
        if(LOWORD(wParam)==WA_INACTIVE)NodeEditor_EndInteraction();
        editorInputCaptured.store(g_overlayVisible&&LOWORD(wParam)!=WA_INACTIVE);
    }
    else if(msg==WM_DESTROY)
        editorInputCaptured.store(false);
    switch (msg)
    {
        case WM_CLOSE:
            if (!g_overlayPreview && DjjAuth::NeedsGate())
            {
                DjjAuth::RequestExit();
                shouldExit = true;
                return 0;
            }
            Overlay_Hide();
            return 0;
        case WM_SYSCOMMAND:
            if ((wParam & 0xfff0) == SC_CLOSE && !g_overlayPreview && DjjAuth::NeedsGate())
            {
                DjjAuth::RequestExit();
                shouldExit = true;
                return 0;
            }
            if ((wParam & 0xfff0) == SC_MINIMIZE || (wParam & 0xfff0) == SC_CLOSE)
            {
                Overlay_Hide();
                return 0;
            }
            break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (wParam == VK_F11 && !(lParam & (1LL << 30)))
            {
                Overlay_ToggleFullscreen();
                return 0;
            }
            if (g_overlayPreview)
            {
                const auto snapshot = SnapshotOverlayThreadConfig();
                for (const auto& key : snapshot.buttonExit)
                {
                    const int code = KeyCodes::getKeyCode(key);
                    if (code != -1 && static_cast<WPARAM>(code) == wParam)
                    {
                        shouldExit = true;
                        ::PostQuitMessage(0);
                        return 0;
                    }
                }
            }
            break;

        case WM_NCHITTEST:
        {
            POINT pt = { (int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam) };
            ::ScreenToClient(hWnd, &pt);

            RECT rc;
            ::GetClientRect(hWnd, &rc);

            if (g_windowPresentation.mode != OverlayWindowGeometry::Mode::Windowed) return HTCLIENT;
            if (g_windowControls.contains(static_cast<float>(pt.x), static_cast<float>(pt.y))) return HTCLIENT;

            const UINT dpi = GetDpiForWindowSafe(hWnd);
            const int border = ::MulDiv(RESIZE_BORDER_PX, (int)dpi, 96);
            const bool left = pt.x < rc.left + border;
            const bool right = pt.x >= rc.right - border;
            const bool top = pt.y < rc.top + border;
            const bool bottom = pt.y >= rc.bottom - border;

            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bottom && left) return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bottom) return HTBOTTOM;

            if (pt.y >= rc.top && pt.y < rc.top + static_cast<int>(std::lround(DRAG_BAR_HEIGHT_PX * (g_runtimeUiScale > 0.0f ? g_runtimeUiScale : 1.0f))))
            {
                if (::PtInRect(&g_sidebarToggleRect, pt) ||
                    (ActiveWorkflowId()!=0 && NodeEditor_ToolbarContainsPoint(static_cast<float>(pt.x), static_cast<float>(pt.y))))
                    return HTCLIENT;
                return HTCAPTION;
            }

            return HTCLIENT;
        }
        case WM_GETMINMAXINFO:
        {
            MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            const auto bounds = GetOverlayWindowLimits(hWnd);
            mmi->ptMinTrackSize.x = bounds.minWidth;
            mmi->ptMinTrackSize.y = bounds.minHeight;
            mmi->ptMaxTrackSize.x = bounds.available.width;
            mmi->ptMaxTrackSize.y = bounds.available.height;
            if (g_windowPresentation.mode != OverlayWindowGeometry::Mode::Windowed)
            {
                MONITORINFO info{}; info.cbSize = sizeof(info);
                if (::GetMonitorInfo(::MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &info))
                {
                    mmi->ptMaxTrackSize.x = info.rcMonitor.right - info.rcMonitor.left;
                    mmi->ptMaxTrackSize.y = info.rcMonitor.bottom - info.rcMonitor.top;
                }
            }
            return 0;
        }
        case WM_NCLBUTTONDOWN:
            if (IsOverlayMoveOrResizeHit(wParam))
            {
                BeginManualOverlayWindowDrag(hWnd, wParam);
                return 0;
            }
            break;

        case WM_MOUSEMOVE:
            if (g_manualWindowDragActive)
            {
                UpdateManualOverlayWindowDrag(hWnd);
                return 0;
            }
            break;

        case WM_LBUTTONUP:
        case WM_NCLBUTTONUP:
            if (g_manualWindowDragActive)
            {
                EndManualOverlayWindowDrag(hWnd);
                return 0;
            }
            break;

        case WM_CAPTURECHANGED:
            if (g_manualWindowDragActive)
            {
                g_manualWindowDragActive = false;
                g_manualWindowDragHit = HTNOWHERE;
                EnsureOverlayInsideWorkArea(hWnd, true);
                return 0;
            }
            break;
    }

    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_EXITSIZEMOVE:
        g_autoResizeEnabled = false;
        EnsureOverlayInsideWorkArea(hWnd, true);
        return 0;

    case WM_DISPLAYCHANGE:
        EnsureOverlayInsideWorkArea(hWnd, true);
        return 0;

    case WM_SETTINGCHANGE:
        if (wParam == SPI_SETWORKAREA)
        {
            EnsureOverlayInsideWorkArea(hWnd, true);
            return 0;
        }
        return ::DefWindowProc(hWnd, msg, wParam, lParam);

    case WM_DPICHANGED:
        if (lParam) ApplyOverlayWindowRect(hWnd, *reinterpret_cast<const RECT*>(lParam), LOWORD(wParam));
        else EnsureOverlayInsideWorkArea(hWnd, true);
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED)
        {
            const UINT width = (UINT)LOWORD(lParam);
            const UINT height = (UINT)HIWORD(lParam);

            if (ResizeOverlayBackBuffer(width, height) && g_overlayVisible && !g_applyingWindowMode)
                RenderOverlayFrame(false, false);
        }
        return 0;

    case WM_DESTROY:
        shouldExit = true;
        ::PostQuitMessage(0);
        return 0;

    default:
        return ::DefWindowProc(hWnd, msg, wParam, lParam);
    }
}

void SetupImGui()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetStyle().FontScaleMain = 1.0f;
    ImFontConfig fontConfig{};
    fontConfig.OversampleH = 3;
    fontConfig.OversampleV = 2;
    fontConfig.PixelSnapH = true;
    auto loadFont = [&](std::initializer_list<const char*> paths, float size) -> ImFont* {
        for (const char* fontPath : paths)
        {
            ImFontConfig cfg = fontConfig;
            ImFont* font = io.Fonts->AddFontFromFileTTF(fontPath, size, &cfg);
            if (font) return font;
        }
        return nullptr;
    };
    OverlayFonts::UI = loadFont({ "C:\\Windows\\Fonts\\msyh.ttc", "C:\\Windows\\Fonts\\msyh.ttf",
        "C:\\Windows\\Fonts\\simhei.ttf", "C:\\Windows\\Fonts\\simsun.ttc",
        "C:\\Windows\\Fonts\\segoeui.ttf" }, 14.0f);
    OverlayFonts::Bold = loadFont({ "C:\\Windows\\Fonts\\msyhbd.ttc", "C:\\Windows\\Fonts\\msyh.ttf",
        "C:\\Windows\\Fonts\\seguisb.ttf" }, 14.0f);
    OverlayFonts::Title = loadFont({ "C:\\Windows\\Fonts\\msyhbd.ttc", "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\seguisb.ttf" }, 21.0f);
    OverlayFonts::Mono = loadFont({ "C:\\Windows\\Fonts\\consola.ttf", "C:\\Windows\\Fonts\\CascadiaMono.ttf",
        "C:\\Windows\\Fonts\\cour.ttf" }, 12.0f);
    if (!OverlayFonts::UI)
    {
        ImFont* fallback = io.Fonts->AddFontDefault();
        OverlayFonts::UI = fallback;
        OverlayFonts::Bold = fallback;
        OverlayFonts::Title = fallback;
        OverlayFonts::Mono = fallback;
    }
    if (!OverlayFonts::Bold) OverlayFonts::Bold = OverlayFonts::UI;
    if (!OverlayFonts::Title) OverlayFonts::Title = OverlayFonts::Bold;
    if (!OverlayFonts::Mono) OverlayFonts::Mono = OverlayFonts::UI;

    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    ApplyTheme_Windows11Dark();
    g_baseStyle = ImGui::GetStyle();
    g_baseStyleReady = true;
    g_runtimeUiScale = -1.0f;

    if (g_pendingOverlayGeometryDirty)
    {
        g_pendingOverlayGeometryDirty = false;
        OverlayConfig_MarkDirty();
    }
}

bool CreateOverlayWindow()
{
    int overlayX = config.overlay_x;
    int overlayY = config.overlay_y;
    overlayWidth = config.overlay_width > 0 ? config.overlay_width : BASE_OVERLAY_WIDTH;
    overlayHeight = config.overlay_height > 0 ? config.overlay_height : BASE_OVERLAY_HEIGHT;

    PlaceOverlayAtStartup(overlayX, overlayY, overlayWidth, overlayHeight);

    WNDCLASSEX wc = {
        sizeof(WNDCLASSEX),
        CS_CLASSDC,
        WndProc,
        0L,
        0L,
        GetModuleHandle(NULL),
        NULL,
        NULL,
        NULL,
        NULL,
        _T("Chrome"),
        NULL
    };
    ::RegisterClassEx(&wc);

    // The standalone test editor is a normal, discoverable app window.
    const DWORD exStyle = WS_EX_TOPMOST | (g_overlayPreview ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW) | WS_EX_LAYERED;
    const DWORD style = WS_POPUP;

    RECT wr = { overlayX, overlayY, overlayX + overlayWidth, overlayY + overlayHeight };
    ::AdjustWindowRectEx(&wr, style, FALSE, exStyle);

    const int wndW = wr.right - wr.left;
    const int wndH = wr.bottom - wr.top;

    g_hwnd = ::CreateWindowEx(
        exStyle,
        wc.lpszClassName, g_overlayPreview ? _T("Node editor preview") : _T("Chrome"),
        style,
        wr.left, wr.top, wndW, wndH,
        NULL, NULL, wc.hInstance, NULL);

    if (g_hwnd == NULL)
        return false;

    EnsureOverlayInsideWorkArea(g_hwnd, true);

    BOOL dwm = FALSE;
    if (SUCCEEDED(DwmIsCompositionEnabled(&dwm)) && dwm)
    {
        MARGINS m = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(g_hwnd, &m);
    }

    if (config.overlay_opacity < MIN_EDITOR_OPACITY)  config.overlay_opacity = MIN_EDITOR_OPACITY;
    if (config.overlay_opacity >= 256) config.overlay_opacity = 255;

    Overlay_SetOpacity(config.overlay_opacity);

    if (!CreateDeviceD3D(g_hwnd))
    {
        CleanupDeviceD3D();
        ::UnregisterClass(wc.lpszClassName, wc.hInstance);
        return false;
    }

    Overlay_ApplyCaptureExclusion();

    return true;
}


// ── DJJ / 大将军 login & activation gate ──────────────────────────────────
static std::string FormatBeijingTime(const std::string& iso)
{
    if (iso.size() < 16) return iso;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0;
    if (std::sscanf(iso.c_str(), "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) != 5) return iso;
    // Convert UTC to Beijing time (UTC+8); dates without a zone are already server UTC.
    int total = h * 60 + mi + 8 * 60;
    while (total >= 24 * 60)
    {
        total -= 24 * 60;
        ++d;
        static const int monthDays[] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        const bool leap = ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0);
        const int dim = monthDays[(mo >= 1 && mo <= 12) ? mo : 1] + ((mo == 2 && leap) ? 1 : 0);
        if (d > dim) { d = 1; ++mo; if (mo > 12) { mo = 1; ++y; } }
    }
    h = total / 60; mi = total % 60;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d", y, mo, d, h, mi);
    return buf;
}

static const char* GateReasonLabel(const std::string& reason)
{
    if (reason == "expired") return SunZh::Zh("Your training license has expired");
    if (reason == "paused") return SunZh::Zh("Training access is paused");
    if (reason == "revoked") return SunZh::Zh("This license was revoked");
    if (reason == "device_limit") return SunZh::Zh("Device limit reached. Contact an administrator to unbind the old device.");
    if (reason == "device_unbound") return SunZh::Zh("This device is not bound. Please sign in again.");
    if (reason == "account_restricted") return SunZh::Zh("This account is temporarily restricted. Contact an administrator.");
    if (reason == "network") return SunZh::Zh("Cannot reach the authorization service. Check your network and retry.");
    return SunZh::Zh("There is no active training license yet.");
}

static void DrawGateBrandPanel(ImDrawList* draw, const ImVec2& a, const ImVec2& b, float sc)
{
    draw->AddRectFilled(a, b, IM_COL32(19, 21, 24, 255), S(12.0f), ImDrawFlags_RoundCornersLeft);
    // Precise tick grid and concentric reticle arcs: sparse brand decoration only.
    for (float x = a.x + S(24.0f); x < b.x; x += S(32.0f))
        draw->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.045f), 1.0f);
    for (float y = a.y + S(24.0f); y < b.y; y += S(32.0f))
        draw->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.045f), 1.0f);
    const ImVec2 arcCenter(b.x - S(20.0f), b.y - S(36.0f));
    draw->AddCircle(arcCenter, S(190.0f), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.17f), 64, 1.0f);
    draw->AddCircle(arcCenter, S(148.0f), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.12f), 64, 1.0f);
    draw->AddCircle(arcCenter, S(90.0f), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.08f), 48, 1.0f);
    draw->AddLine(ImVec2(a.x, a.y), ImVec2(a.x, b.y), OverlayTheme::Line, 1.0f);
    draw->AddLine(ImVec2(a.x + S(24.0f), a.y + S(24.0f)), ImVec2(b.x - S(8.0f), a.y + S(24.0f)), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.18f), 1.0f);

    const ImVec2 logoPos(a.x + S(28.0f), a.y + S(38.0f));
    DrawBrandLogo(draw, logoPos, S(48.0f));
    const float nameX = logoPos.x + S(60.0f);
    draw->AddText(OverlayFonts::Bold ? OverlayFonts::Bold : ImGui::GetFont(), S(19.0f), ImVec2(nameX, a.y + S(41.0f)), OverlayTheme::Text, SunZh::Zh("DJJ Product Name"));
    draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.0f), ImVec2(nameX, a.y + S(69.0f)), OverlayTheme::Text2, SunZh::Zh("DJJ Training Platform"));

    draw->AddText(OverlayFonts::Mono ? OverlayFonts::Mono : ImGui::GetFont(), S(9.0f), ImVec2(a.x + S(30.0f), b.y - S(174.0f)), OverlayTheme::Accent, "DJJ TRAINING PLATFORM");
    draw->AddText(OverlayFonts::Title ? OverlayFonts::Title : ImGui::GetFont(), S(29.0f), ImVec2(a.x + S(30.0f), b.y - S(150.0f)), OverlayTheme::Text, SunZh::Zh("Every frame, more precise."));
    draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.5f), ImVec2(a.x + S(30.0f), b.y - S(100.0f)), OverlayTheme::Text2, SunZh::Zh("Sign in and continue your training."));
    draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(10.5f), ImVec2(a.x + S(30.0f), b.y - S(40.0f)), OverlayTheme::Muted, SunZh::Zh("Verified by DJJ Authorization Center"));
}

static bool DrawGateTextButton(const char* label, const ImVec2& pos, float width, ImU32 color, const char* id)
{
    ImGui::PushID(id);
    const bool clicked = ImGui::InvisibleButton("##link", ImVec2(width, S(22.0f)));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* f = OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont();
    const float fs = S(11.5f);
    const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0.0f, SunZh::Zh(label));
    draw->AddText(f, fs, ImVec2(pos.x + (width - ts.x) * 0.5f, pos.y + S(3.0f)), hovered ? OverlayTheme::AccentHover : color, SunZh::Zh(label));
    return clicked;
}

static void DrawDjjLoginGateScreen()
{
    DjjAuth::State& auth = DjjAuth::Get();
    const float sc = OverlayRuntimeUiScale();
    const ImVec2 wp = ImGui::GetWindowPos();
    const ImVec2 ws = ImGui::GetWindowSize();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 wmax(wp.x + ws.x, wp.y + ws.y);
    draw->AddRectFilled(wp, wmax, OverlayTheme::WindowBg, S(12.0f), ImDrawFlags_RoundCornersAll);
    // Soft vignette-like corner accents (no heavy gradients).
    draw->AddRectFilledMultiColor(ImVec2(wp.x, wp.y), ImVec2(wp.x + ws.x, wp.y + S(220.0f)), IM_COL32(32, 28, 20, 90), IM_COL32(16, 17, 19, 0), IM_COL32(16, 17, 19, 0), IM_COL32(16, 17, 19, 0));

    const float cardW = std::min(ws.x - S(40.0f), S(880.0f));
    const float cardH = std::min(ws.y - S(82.0f), S(560.0f));
    const ImVec2 ca(wp.x + (ws.x - cardW) * 0.5f, wp.y + (ws.y - cardH) * 0.5f);
    const ImVec2 cb(ca.x + cardW, ca.y + cardH);
    draw->AddRectFilled(ImVec2(ca.x + S(2.0f), ca.y + S(5.0f)), ImVec2(cb.x + S(2.0f), cb.y + S(5.0f)), IM_COL32(0, 0, 0, 70), S(12.0f));
    draw->AddRectFilled(ca, cb, OverlayTheme::SidebarBg, S(12.0f));
    draw->AddRect(ca, cb, OverlayTheme::Line, S(12.0f), 0, 1.0f);
    const float brandW = cardW * 0.40f;
    const ImVec2 brandA(ca.x, ca.y), brandB(ca.x + brandW, cb.y);
    DrawGateBrandPanel(draw, brandA, brandB, sc);

    const float formX = brandA.x + brandW + S(44.0f);
    const float formW = cardW - brandW - S(88.0f);
    float y = ca.y + S(48.0f);

    DrawWindowChromeButtons(wp, ws, S(46.0f), sc, true);

    auto pushFieldStyle = [&]()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(11.0f), S(9.0f)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, OverlayTheme::ToVec4(OverlayTheme::InputBg));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, OverlayTheme::ToVec4(OverlayTheme::HoverBg));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, OverlayTheme::ToVec4(OverlayTheme::ActiveBg));
        ImGui::PushStyleColor(ImGuiCol_Border, OverlayTheme::ToVec4(OverlayTheme::BorderStrong));
    };
    auto popFieldStyle = [&]()
    {
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);
    };
    auto label = [&](const char* key)
    {
        ImGui::SetCursorScreenPos(ImVec2(formX, y));
        ImGui::TextColored(OverlayTheme::ToVec4(OverlayTheme::Text2), "%s", SunZh::Zh(key));
        y += S(22.0f);
    };
    auto errorBlock = [&](const std::string& message)
    {
        if (message.empty()) return;
        ImGui::SetCursorScreenPos(ImVec2(formX, y));
        ImGui::PushStyleColor(ImGuiCol_Text, OverlayTheme::ToVec4(OverlayTheme::Error));
        ImGui::PushTextWrapPos(formX + formW);
        ImGui::TextUnformatted(message.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        y += S(26.0f);
    };
    auto primaryAt = [&](const char* key, float atY, float width, OverlayUI::Glyph glyph = OverlayUI::Glyph::None)
    {
        ImGui::SetCursorScreenPos(ImVec2(formX, atY));
        return OverlayUI::ActionButton(key, OverlayUI::ButtonKind::Primary, glyph, ImVec2(width, S(40.0f)));
    };
    auto secondaryAt = [&](const char* key, const ImVec2& pos, const ImVec2& size, OverlayUI::Glyph glyph = OverlayUI::Glyph::None)
    {
        ImGui::SetCursorScreenPos(pos);
        return OverlayUI::ActionButton(key, OverlayUI::ButtonKind::Secondary, glyph, size);
    };

    static char email[160] = {};
    static char password[128] = {};
    static char code[128] = {};
    static bool remember = false;
    static bool showPassword = false;
    static bool showCreateInfo = false;
    static std::string previewFor;
    static DjjAuth::CardPreview preview;
    static std::string localNote;
    static DjjAuth::State::Phase lastPhase = DjjAuth::State::Phase::Checking;

    const bool phaseChanged = lastPhase != auth.phase;
    if (phaseChanged)
    {
        lastPhase = auth.phase;
        localNote.clear(); preview = {}; previewFor.clear();
        if (auth.phase == DjjAuth::State::Phase::Unauthenticated && email[0] == '\0' && !auth.email.empty())
        { std::strncpy(email, auth.email.c_str(), sizeof(email) - 1); email[sizeof(email) - 1] = '\0'; }
        if (auth.phase == DjjAuth::State::Phase::ActivationRequired) password[0] = '\0';
    }

    if (auth.phase == DjjAuth::State::Phase::Licensed && auth.hasReceipt)
    {
        const DjjAuth::Receipt& r = auth.lastReceipt;
        draw->AddText(OverlayFonts::Mono ? OverlayFonts::Mono : ImGui::GetFont(), S(9.5f), ImVec2(formX, y), OverlayTheme::Accent, "ACTIVATION RECEIPT");
        y += S(18.0f);
        draw->AddText(OverlayFonts::Title ? OverlayFonts::Title : ImGui::GetFont(), S(26.0f), ImVec2(formX, y), OverlayTheme::Text, SunZh::Zh(r.duplicate ? "Activation already recorded" : "Training access updated"));
        y += S(44.0f);
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.5f), ImVec2(formX, y), OverlayTheme::Text2, SunZh::Zh(r.duplicate ? "This code was already redeemed. No extra time was added." : "Your license has been confirmed by the server."));
        y += S(32.0f);
        draw->AddRectFilled(ImVec2(formX, y), ImVec2(formX + formW, y + S(182.0f)), OverlayTheme::Mix(OverlayTheme::PanelBg, OverlayTheme::Success, 0.04f), S(9.0f));
        draw->AddRect(ImVec2(formX, y), ImVec2(formX + formW, y + S(182.0f)), OverlayTheme::WithAlpha(OverlayTheme::Success, 0.30f), S(9.0f), 0, 1.0f);
        const float kx = formX + S(18.0f), vx = formX + S(126.0f);
        const char* keys[] = { "Plan", "New expiry", "Duration", "Receipt number", "Card tail" };
        std::string vals[] = { r.planName.empty() ? auth.planName : r.planName, FormatBeijingTime(r.afterExpiry), std::to_string(r.durationDays) + " " + SunZh::Zh("days"), r.receiptNo, r.duplicate ? (std::string("••••") + r.cardTail) : r.cardTail };
        for (int i = 0; i < 5; ++i)
        {
            draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.0f), ImVec2(kx, y + S(16.0f) + i * S(30.0f)), OverlayTheme::Muted, SunZh::Zh(keys[i]));
            ImFont* valueFont = (i == 0 || i == 2) ? (OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont()) : (OverlayFonts::Mono ? OverlayFonts::Mono : (OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont()));
            draw->AddText(valueFont, S(12.0f), ImVec2(vx, y + S(15.0f) + i * S(31.0f)), i == 1 ? OverlayTheme::Accent : OverlayTheme::Text, vals[i].c_str());
        }
        y += S(204.0f);
        if (primaryAt("Start training", y, formW, OverlayUI::Glyph::ChevronRight))
        {
            DjjAuth::ClearReceipt();
            return;
        }
        y += S(52.0f);
        if (DrawGateTextButton("Sign out", ImVec2(formX, y), formW, OverlayTheme::Muted, "##gate_logout_receipt"))
        {
            DjjAuth::Logout(); password[0] = 0; code[0] = 0; showPassword = false; localNote.clear();
        }
        return;
    }

    if (auth.phase == DjjAuth::State::Phase::Checking)
    {
        draw->AddText(OverlayFonts::Mono ? OverlayFonts::Mono : ImGui::GetFont(), S(9.5f), ImVec2(formX, y), OverlayTheme::Accent, "SESSION CHECK");
        y += S(20.0f);
        draw->AddText(OverlayFonts::Title ? OverlayFonts::Title : ImGui::GetFont(), S(26.0f), ImVec2(formX, y), OverlayTheme::Text, SunZh::Zh("Checking your session..."));
        y += S(48.0f);
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.5f), ImVec2(formX, y), OverlayTheme::Text2, SunZh::Zh("Verifying your saved sign-in with DJJ Authorization Center."));
        y += S(40.0f);
        errorBlock(auth.lastError);
        if (primaryAt("Retry", y, formW, OverlayUI::Glyph::Rotate)) DjjAuth::Refresh();
        y += S(52.0f);
        if (DrawGateTextButton("Exit application", ImVec2(formX, y), formW, OverlayTheme::Muted, "##gate_exit_checking")) DjjAuth::RequestExit();
        return;
    }

    if (auth.phase == DjjAuth::State::Phase::Unauthenticated)
    {
        draw->AddText(OverlayFonts::Bold ? OverlayFonts::Bold : (OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont()), S(10.5f), ImVec2(formX, y), OverlayTheme::Accent, SunZh::Zh("DJJ Training Platform Title"));
        y += S(16.0f);
        draw->AddText(OverlayFonts::Title ? OverlayFonts::Title : ImGui::GetFont(), S(26.0f), ImVec2(formX, y), OverlayTheme::Text, SunZh::Zh("Sign in to DJJ"));
        y += S(38.0f);
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.5f), ImVec2(formX, y), OverlayTheme::Text2, SunZh::Zh("Sign in to continue your training."));
        y += S(32.0f);

        label("Email");
        pushFieldStyle();
        ImGui::SetCursorScreenPos(ImVec2(formX, y));
        ImGui::SetNextItemWidth(formW);
        ImGui::InputTextWithHint("##djj_email", SunZh::Zh("name@example.com"), email, sizeof(email));
        popFieldStyle();
        y += S(48.0f);

        const float passwordLabelY = y;
        label("Password");
        if (DrawGateTextButton(showPassword ? "Hide password" : "Show password", ImVec2(formX + formW - S(76.0f), passwordLabelY - S(2.0f)), S(76.0f), OverlayTheme::Text2, "##toggle_pw")) showPassword = !showPassword;
        pushFieldStyle();
        ImGui::SetCursorScreenPos(ImVec2(formX, y));
        ImGui::SetNextItemWidth(formW);
        const ImGuiInputTextFlags passFlags = (showPassword ? 0 : ImGuiInputTextFlags_Password) | ImGuiInputTextFlags_EnterReturnsTrue;
        const bool passwordEnter = ImGui::InputTextWithHint("##djj_password", SunZh::Zh("Enter password"), password, sizeof(password), passFlags);
        popFieldStyle();
        y += S(38.0f);
        const bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
        if (caps)
        {
            draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.5f), ImVec2(formX, y), OverlayTheme::Warning, SunZh::Zh("Caps Lock is on"));
            y += S(22.0f);
        }
        ImGui::SetCursorScreenPos(ImVec2(formX, y));
        ImGui::Checkbox(SunZh::Zh("Keep me signed in on this device"), &remember);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", SunZh::Zh("Keeps the session on this Windows account. Do not use on a shared computer."));
        y += S(62.0f); // custom Win11 toggle row is 58px tall at 100% scale

        if (!auth.lastError.empty())
        {
            errorBlock(auth.lastError);
        }
        else if (showCreateInfo)
        {
            errorBlock(SunZh::Zh("Accounts are issued by the administrator. Ask your administrator for an account."));
        }
        else if (!localNote.empty()) errorBlock(localNote);

        auto doLogin = [&]()
        {
            DjjAuth::ClearError(); localNote.clear();
            if (email[0] == '\0') { localNote = SunZh::Zh("Please enter your email address."); return; }
            if (password[0] == '\0') { localNote = SunZh::Zh("Please enter your password."); return; }
            DjjAuth::Login(email, password, remember);
        };
        if (primaryAt("Sign in", y, formW, OverlayUI::Glyph::ChevronRight) || passwordEnter)
        {
            doLogin();
            if (auth.phase == DjjAuth::State::Phase::ActivationRequired) { code[0] = 0; preview = {}; previewFor.clear(); }
            return;
        }
        y += S(50.0f);
        if (secondaryAt("Create account", ImVec2(formX, y), ImVec2(S(136.0f), S(34.0f)))) { showCreateInfo = !showCreateInfo; }
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.5f), ImVec2(formX + S(150.0f), y + S(8.0f)), OverlayTheme::Muted, SunZh::Zh("Already have a code? Sign in to redeem."));
        y += S(44.0f);
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.0f), ImVec2(formX, y), OverlayTheme::Muted, SunZh::Zh("Forgot password? Contact an administrator to reset it."));
        y += S(30.0f);
        if (DrawGateTextButton("Exit application", ImVec2(formX, y), formW, OverlayTheme::Muted, "##gate_exit_login")) DjjAuth::RequestExit();
        return;
    }

    // ActivationRequired
    draw->AddText(OverlayFonts::Mono ? OverlayFonts::Mono : ImGui::GetFont(), S(9.5f), ImVec2(formX, y), OverlayTheme::Accent, "TRAINING LICENSE");
    y += S(16.0f);
    draw->AddText(OverlayFonts::Title ? OverlayFonts::Title : ImGui::GetFont(), S(26.0f), ImVec2(formX, y), OverlayTheme::Text, SunZh::Zh("Activate training access"));
    y += S(38.0f);
    const std::string greeting = std::string(SunZh::Zh("Signed in as ")) + (auth.displayName.empty() ? auth.email : auth.displayName);
    draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.0f), ImVec2(formX, y), OverlayTheme::Text2, greeting.c_str());
    y += S(26.0f);
    const std::string reasonText = GateReasonLabel(auth.reason);
    draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.0f), ImVec2(formX, y), auth.reason == "none" || auth.reason.empty() ? OverlayTheme::Muted : OverlayTheme::Warning, reasonText.c_str());
    y += S(26.0f);
    if (!auth.planName.empty())
    {
        const std::string licLine = std::string(SunZh::Zh("Plan: ")) + auth.planName + " · " + SunZh::Zh("Expires: ") + FormatBeijingTime(auth.expiresAt);
        draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.0f), ImVec2(formX, y), OverlayTheme::Muted, licLine.c_str());
        y += S(26.0f);
    }
    y += S(8.0f);

    const bool blocked = auth.reason == "device_limit" || auth.reason == "device_unbound" || auth.reason == "account_restricted";
    if (!blocked)
    {
        label("Activation code");
        pushFieldStyle();
        ImGui::SetCursorScreenPos(ImVec2(formX, y));
        ImGui::SetNextItemWidth(formW - S(142.0f));
        const bool codeEdited = ImGui::InputTextWithHint("##djj_code", "DJJ-XXXXX-XXXXX-XXXXX-XXXXX", code, sizeof(code), ImGuiInputTextFlags_CharsUppercase);
        if (codeEdited) { DjjAuth::ClearError(); localNote.clear(); if (previewFor != code) { preview = {}; } }
        popFieldStyle();
        if (secondaryAt("Paste", ImVec2(formX + formW - S(104.0f), y), ImVec2(S(50.0f), S(34.0f))))
        {
            const char* clip = ImGui::GetClipboardText();
            if (clip) { std::strncpy(code, clip, sizeof(code) - 1); code[sizeof(code) - 1] = '\0'; for (char* p = code; *p; ++p) *p = static_cast<char>(std::toupper(static_cast<unsigned char>(*p))); preview = {}; DjjAuth::ClearError(); }
        }
        if (secondaryAt("Clear", ImVec2(formX + formW - S(48.0f), y), ImVec2(S(48.0f), S(34.0f)))) { code[0] = 0; preview = {}; previewFor.clear(); DjjAuth::ClearError(); }
        y += S(46.0f);
        if (previewFor != code) { preview = {}; }
        if (!preview.valid)
        {
            if (primaryAt("Check activation code", y, formW, OverlayUI::Glyph::None))
            {
                DjjAuth::ClearError(); localNote.clear();
                if (code[0] == '\0') localNote = SunZh::Zh("Please enter an activation code.");
                else if (!DjjAuth::PreviewCode(code, preview)) { /* auth.lastError is shown below */ }
                else
                {
                    previewFor = code;
                    if (!preview.valid) localNote = preview.message;
                }
            }
            y += S(50.0f);
            errorBlock(auth.lastError.empty() ? localNote : auth.lastError);
        }
        else
        {
            draw->AddRectFilled(ImVec2(formX, y), ImVec2(formX + formW, y + S(96.0f)), OverlayTheme::Mix(OverlayTheme::PanelBg, OverlayTheme::Accent, 0.05f), S(8.0f));
            draw->AddRect(ImVec2(formX, y), ImVec2(formX + formW, y + S(96.0f)), OverlayTheme::WithAlpha(OverlayTheme::Accent, 0.30f), S(8.0f), 0, 1.0f);
            draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(12.0f), ImVec2(formX + S(14.0f), y + S(12.0f)), OverlayTheme::Text, (preview.planName + " · " + std::to_string(preview.durationDays) + " " + SunZh::Zh("days")).c_str());
            draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.5f), ImVec2(formX + S(14.0f), y + S(38.0f)), OverlayTheme::Text2, (std::string(SunZh::Zh("Expected expiry: ")) + FormatBeijingTime(preview.expectedExpiry)).c_str());
            draw->AddText(OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont(), S(11.0f), ImVec2(formX + S(14.0f), y + S(62.0f)), OverlayTheme::Muted, (std::string(SunZh::Zh("Card tail: ")) + preview.cardTail + " · " + (preview.isRenewal ? SunZh::Zh("Renews from current expiry") : SunZh::Zh("Starts a new license"))).c_str());
            y += S(108.0f);
            if (primaryAt(preview.isRenewal ? "Confirm renewal" : "Confirm activation", y, formW, OverlayUI::Glyph::Check))
            {
                DjjAuth::ClearError(); localNote.clear();
                DjjAuth::Receipt receipt;
                if (DjjAuth::RedeemCode(code, receipt)) { code[0] = 0; preview = {}; previewFor.clear(); return; }
            }
            y += S(50.0f);
            if (DrawGateTextButton("Change activation code", ImVec2(formX, y), formW, OverlayTheme::Text2, "##change_code")) { preview = {}; previewFor.clear(); }
            y += S(26.0f);
            errorBlock(auth.lastError);
        }
    }
    else
    {
        // Device/account blocks: explain the next step without inviting another code.
        errorBlock(GateReasonLabel(auth.reason));
        if (auth.reason == "device_limit" || auth.reason == "device_unbound")
        {
            if (primaryAt("Sign in again on this device", y, formW, OverlayUI::Glyph::Rotate)) { DjjAuth::Logout(); password[0] = 0; return; }
            y += S(50.0f);
        }
    }
    y = std::max(y, ca.y + cardH - S(56.0f));
    if (DrawGateTextButton("Sign out", ImVec2(formX, y), formW, OverlayTheme::Muted, "##gate_logout")) { DjjAuth::Logout(); password[0] = 0; code[0] = 0; preview = {}; previewFor.clear(); localNote.clear(); }
}

static HRESULT RenderOverlayFrame(bool allowAutoResize, bool allowConfigSave)
{
    if (!g_overlayVisible || !g_pSwapChain || !g_pd3dDeviceContext || !g_mainRenderTargetView ||
        !ImGui::GetCurrentContext() || g_renderingOverlayFrame)
    {
        return S_FALSE;
    }

    const float w = static_cast<float>(overlayWidth);
    const float h = static_cast<float>(overlayHeight);
    if (w <= 0.0f || h <= 0.0f)
        return S_FALSE;

    g_renderingOverlayFrame = true;

    ApplyRuntimeUiScale();

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    NodeEditor_PrepareFrame();
    ImGui::NewFrame();
    editorInputCaptured.store(g_overlayVisible&&OverlayOwnsForegroundInput());


    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
    ImGui::Begin("##editor_root", nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    DjjAuth::Initialize();
    DjjAuth::Tick();
    if (DjjAuth::ExitRequested()) shouldExit = true;
    const bool djjGate = (!g_overlayPreview || g_djjLoginPreview) && (DjjAuth::NeedsGate() || DjjAuth::Get().hasReceipt);
    {
        std::lock_guard<std::mutex> lock(configMutex);
        if (djjGate)
        {
            DrawDjjLoginGateScreen();
        }
        else
        {

        if (g_overlayPreview)
        {
            // Exercise the graph and its live visual state with synthetic
            // observations. No capture, input device or mouse worker exists.
            NodeGraph::Context preview;
            preview.elapsedSeconds = ImGui::GetTime();
            preview.aimHeld = true;
            preview.shootHeld = true;
            preview.zoomHeld = true;
            preview.detectionsAvailable = true;
            preview.captureFps = 120;
            preview.center = {160,160};
            const double t=preview.elapsedSeconds;
            auto frame=std::make_shared<NodeGraph::DetectionFrame>();
            frame->version=static_cast<std::int64_t>(t*120);frame->fresh=true;
            frame->timestampSeconds=t;frame->width=frame->height=320;
            const double x=180+std::sin(t*0.8)*40,y=160+std::cos(t*0.6)*24;
            frame->objects.push_back({x-25,y-40,50,80,0,0.96});
            frame->objects.push_back({x-10,y-46,20,20,1,0.91});
            NodeGraph::Context visionPreview;
            visionPreview.elapsedSeconds=t;visionPreview.center=preview.center;
            visionPreview.captureFps=preview.captureFps;visionPreview.controlActive=true;
            const auto clockTime=std::chrono::steady_clock::now();
            cv::Mat demo(320,320,CV_8UC3,cv::Scalar(35,45,60));
            for(int at=0;at<320;at+=32){cv::line(demo,{at,0},{at,319},{54,64,78});cv::line(demo,{0,at},{319,at},{54,64,78});}
            cv::rectangle(demo,cv::Rect(static_cast<int>(x-25),static_cast<int>(y-40),50,80),cv::Scalar(95,170,220),cv::FILLED);
            const auto image=NodeVision::makeFrame(demo,{},clockTime,0);
            visionPreview.frame=image;
            visionPreview.captureFrame=[image](int,const NodeGraph::Node&){return image;};
            visionPreview.preview=NodeVision::makePreview;
            visionPreview.infer=[frame](int,const NodeGraph::FrameStream& input,const NodeGraph::Node& node){
                auto result=std::make_shared<NodeGraph::DetectionFrame>(*frame);
                result->timestampSeconds=input->timestampSeconds;result->version=input->version;result->generation=input->generation;
                result->modelName=NodeGraph::textParameter(node,"model_path");return result;
            };
            visionPreview.depth=[](int,const NodeGraph::FrameStream& input,const NodeGraph::Node&){
                auto native=std::make_shared<NodeVision::FrameStorage>();native->image=cv::Mat(input->height,input->width,CV_32FC1);
                for(int y=0;y<input->height;++y)for(int x=0;x<input->width;++x)native->image.at<float>(y,x)=static_cast<float>(std::hypot(x-input->width*0.5,y-input->height*0.5));
                auto depth=std::make_shared<NodeGraph::FrameData>(*input);depth->gpu=false;depth->storage=native;return depth;
            };
            visionPreview.depthToMask=[](const NodeGraph::FrameStream& input,const NodeGraph::Node&){
                auto native=std::make_shared<NodeVision::MaskStorage>();native->mask=cv::Mat::zeros(input->height,input->width,CV_8UC1);
                cv::circle(native->mask,{input->width/2,input->height/2},std::min(input->width,input->height)/3,cv::Scalar(255),cv::FILLED);
                auto mask=std::make_shared<NodeGraph::MaskData>();mask->width=input->width;mask->height=input->height;
                mask->version=input->version;mask->generation=input->generation;mask->timestampSeconds=input->timestampSeconds;mask->storage=native;return mask;
            };
            visionPreview.applyMask=[](const NodeGraph::FrameStream& input,const NodeGraph::MaskStream&,const NodeGraph::Node&){return input;};
            visionPreview.filterMask=[](const NodeGraph::DetectionStream& input,const NodeGraph::MaskStream&,const NodeGraph::Node&){return input;};
            // Preview evaluates data flow, never dataset writes or real overlays.
            visionPreview.collect=[](int,const NodeGraph::FrameStream&,const NodeGraph::DetectionStream&,const NodeGraph::Node&){return true;};
            visionPreview.screenshot=[](int,const NodeGraph::FrameStream&,const NodeGraph::Node&){return true;};
            visionPreview.render=[](int,const NodeGraph::FrameStream&,const NodeGraph::DetectionStream&,const NodeGraph::MaskStream&,const NodeGraph::FrameStream&,const NodeGraph::Node&){return true;};
            visionPreview.keyDown=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
            preview.detections=NodeGraph::service().evaluateVision(visionPreview).visionDetections;
            preview.selectTarget = [](int nodeKey,const NodeGraph::DetectionStream& stream,bool,const NodeGraph::Node& node) {
                NodeGraph::TargetData target;
                if(!stream||stream->objects.empty())return target;
                const NodeGraph::Detection* selected=&stream->objects.front();
                for(const auto& item:stream->objects)
                    if(std::hypot(item.x+item.width*0.5-160,item.y+item.height*0.5-160)<
                       std::hypot(selected->x+selected->width*0.5-160,selected->y+selected->height*0.5-160))selected=&item;
                target.x=selected->x;target.y=selected->y;target.width=selected->width;target.height=selected->height;
                target.point={target.x+target.width*0.5,target.y+target.height*0.5};
                target.classId=selected->classId;target.confidence=selected->confidence;target.trackId=nodeKey;
                target.valid=target.observed=target.fresh=true;
                if(node.kind==NodeGraph::NodeKind::Target&&NodeGraph::parameter(node,"legacy_offsets")!=0)
                {
                    const bool head=target.classId==static_cast<int>(NodeGraph::parameter(node,"class_head"));
                    target.point.y=target.y+target.height*NodeGraph::parameter(node,head?"head_y_offset":"body_y_offset");
                    target.pointPrepared=true;
                }
                return target;
            };
            preview.inScope=[](const NodeGraph::TargetData& target,double multiplier,NodeGraph::Point center) {
                return target.valid&&std::abs(target.x+target.width*0.5-center.x)<target.width*multiplier*0.5&&
                       std::abs(target.y+target.height*0.5-center.y)<target.height*multiplier*0.5;
            };
            preview.predict=[t](int,NodeGraph::Point point,const NodeGraph::Node&,double lookahead,bool) {
                return NodeGraph::Point{point.x+std::cos(t*0.8)*32*lookahead,point.y-std::sin(t*0.6)*14.4*lookahead};
            };
            preview.estimateMotion=[t](int,NodeGraph::Point point,const NodeGraph::Node& node,bool reset){
                return NodeGraph::MotionData{point,{std::cos(t*0.8)*32,-std::sin(t*0.6)*14.4},NodeGraph::parameter(node,"kalman_velocity_damping"),!reset,!reset};
            };
            preview.speedCurve=[](NodeGraph::Point point,NodeGraph::Point center,double,const NodeGraph::Node& node) {
                const double distance=std::hypot(point.x-center.x,point.y-center.y);
                const double nearRadius=std::max(0.001,NodeGraph::parameter(node,"near_radius"));
                const double amount=std::clamp(distance/nearRadius,0.0,1.0);
                return NodeGraph::parameter(node,"min_speed")+(NodeGraph::parameter(node,"max_speed")-NodeGraph::parameter(node,"min_speed"))*amount;
            };
            preview.mouseDelta=[](NodeGraph::Point point,double speed,NodeGraph::Point center,const NodeGraph::Node& node) {
                NodeGraph::Movement movement;
                const double sensitivity=NodeGraph::parameter(node,"sens");
                const double yaw=NodeGraph::parameter(node,"yaw"),pitch=NodeGraph::parameter(node,"pitch");
                if(sensitivity<=0||yaw<=0||pitch<=0)return movement;
                movement.steps.push_back({static_cast<int>(std::clamp((point.x-center.x)*NodeGraph::parameter(node,"fov_x")/320*speed/(sensitivity*yaw),-32767.0,32767.0)),
                    static_cast<int>(std::clamp((point.y-center.y)*NodeGraph::parameter(node,"fov_y")/320*speed/(sensitivity*pitch),-32767.0,32767.0))});
                return movement;
            };
            preview.windMotion=[](int,const NodeGraph::Movement& movement,const NodeGraph::Node&) { return movement; };
            preview.motionCompensation=[](NodeGraph::Point point){return point;};
            preview.keyDown=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
            NodeGraph::service().evaluate(preview);
        }

        const int tabCount = static_cast<int>(sizeof(kOverlayTabs) / sizeof(kOverlayTabs[0]));
        if (g_activeOverlayTab < 0 || g_activeOverlayTab >= tabCount)
            g_activeOverlayTab = 0;
        static char workflowName[129]{};
        static int workflowPreset=1,workflowIcon=-1,renameWorkflowId=0;
        static std::string workflowError;
        bool openCreate=false,openRename=false;

        float contentExtraW = 0.0f;
        float contentX = 0.0f, contentY = 0.0f, contentW = 0.0f, contentH = 0.0f;
        DrawApplicationShell(contentX, contentY, contentW, contentH);
        ImGui::SetCursorScreenPos(ImVec2(contentX, contentY));
        if (g_activeOverlayTab == 0)
        {
            draw_simple_settings();
        }
        else if (g_activeOverlayTab < 0)
        {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            ImGui::BeginChild("##options_content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            draw_node_workflow(-g_activeOverlayTab);
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
        }
        else
        {
            const int tabIndex = std::clamp(g_activeOverlayTab, 0, tabCount - 1);
            const float headerH = DrawGenericPageHeading(kOverlayTabs[tabIndex].label, kOverlayTabs[tabIndex].description, contentX, contentY, contentW);
            ImGui::SetCursorScreenPos(ImVec2(contentX, contentY + headerH));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(OverlayUI::S(22.0f), 0.0f));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            ImGui::BeginChild("##options_content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_None);
            kOverlayTabs[tabIndex].draw();
            contentExtraW = ImGui::GetScrollMaxX();
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
        }

        if(openCreate)ImGui::OpenPopup("New workflow");if(openRename)ImGui::OpenPopup("Workflow appearance");
        if(ImGui::BeginPopup("New workflow"))
        {
            if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
            const bool enter=ImGui::InputTextWithHint("##name",SunZh::Zh("Workflow name"),workflowName,sizeof(workflowName),ImGuiInputTextFlags_EnterReturnsTrue);
            const char* presets[]={SunZh::Zh("Empty logic"),SunZh::Zh("Empty vision"),SunZh::Zh("Aim template"),SunZh::Zh("Auto Shoot template"),SunZh::Zh("Recoil template"),SunZh::Zh("Vision template"),SunZh::Zh("Prediction overlay")};
            ImGui::Combo(SunZh::Zh("Start with"),&workflowPreset,presets,7);WorkflowIconPicker(workflowIcon);
            const int kind=workflowPreset==1?3:workflowPreset>=2?workflowPreset-2:0;
            if(ImGui::Button(SunZh::Zh("Create"))||enter){const int id=NodeEditor_CreateWorkflow(workflowName,kind,workflowError,workflowIcon,workflowPreset>=2);if(id>0){g_activeOverlayTab=-id;ImGui::CloseCurrentPopup();}}
            if(!workflowError.empty())ImGui::TextWrapped(SunZh::Zh("%s"),workflowError.c_str());ImGui::EndPopup();
        }
        if(ImGui::BeginPopup("Workflow appearance"))
        {
            if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
            const bool enter=ImGui::InputText("##name",workflowName,sizeof(workflowName),ImGuiInputTextFlags_EnterReturnsTrue);
            const bool nameEdited=ImGui::IsItemDeactivatedAfterEdit();
            const bool iconEdited=WorkflowIconPicker(workflowIcon);
            if(enter||nameEdited||iconEdited)NodeEditor_ConfigureWorkflow(renameWorkflowId,workflowName,workflowIcon,workflowError);
            if(enter&&workflowError.empty())ImGui::CloseCurrentPopup();
            if(ImGui::Button(SunZh::Zh("Done")))ImGui::CloseCurrentPopup();
            if(!workflowError.empty())ImGui::TextWrapped(SunZh::Zh("%s"),workflowError.c_str());ImGui::EndPopup();
        }
        DrawShellToast(ImGui::GetWindowPos(), ImGui::GetWindowSize());
        if (allowAutoResize)
            TryAutoResizeOverlay(contentExtraW);

        if (allowConfigSave)
            OverlayConfig_TrySave();
        }
    }

    ImGui::End();
    const auto& input=ImGui::GetIO();
    const bool uiOwnsInput=ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)||
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)||ImGui::IsAnyItemActive()||
        input.WantCaptureMouse||input.WantCaptureKeyboard||input.WantTextInput;
    editorInputCaptured.store(g_overlayVisible&&OverlayOwnsForegroundInput()&&uiOwnsInput);
    ImGui::Render();

    const float clear_color_with_alpha[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, NULL);
    g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    const HRESULT result = g_pSwapChain->Present(0, 0);
    g_renderingOverlayFrame = false;
    NodeEditor_RunFileActions();
    ApplyPendingWindowAction();
    return result;
}

void OverlayThread()
{
    NodeGraph::service().setTelemetryEnabled(g_overlayPreview);
    if (!CreateOverlayWindow())
    {
        std::cout << "[Overlay] Can't create overlay window!" << std::endl;
        shouldExit = true;
        return;
    }

    SetupImGui();

    bool mcpEnabled=false;
    {std::lock_guard<std::mutex> lock(configMutex);mcpEnabled=config.local_mcp_enabled;}
    if(mcpEnabled)Overlay_StartMcp();else WorkflowMcp::stop();

    // The DJJ login/activation gate is the first screen in normal startup and
    // must be visible immediately (previously the overlay started hidden and
    // only F12 revealed it, leaving first-run users with just the console).
    const bool djjGateAtStartup = !g_overlayPreview && (DjjAuth::NeedsGate() || DjjAuth::Get().hasReceipt);
    SetOverlayVisible(g_overlayPreview || djjGateAtStartup);

    for (const auto& pair : KeyCodes::key_code_map)
        key_names.push_back(pair.first);

    std::sort(key_names.begin(), key_names.end());
    key_names_cstrs.reserve(key_names.size());
    for (const auto& name : key_names)
        key_names_cstrs.push_back(name.c_str());


    MSG msg;
    ZeroMemory(&msg, sizeof(msg));
    OverlayThreadConfigSnapshot overlayCfg = SnapshotOverlayThreadConfig();
    bool lastExcludeFromCapture = overlayCfg.excludeFromCapture;
    bool overlayHotkeyWasDown = false;
    bool restoreHotkeyWasDown = false;
    bool emergencyHotkeyWasDown = false;
    Overlay_SetDisplayAffinity(g_hwnd, lastExcludeFromCapture);

    while (!shouldExit)
    {
        while (::PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
            {
                shouldExit = true;
                break;
            }
        }
        if (shouldExit) break;

        {
            std::lock_guard<std::mutex> lock(configMutex);NodeEditor_ProcessPendingActions();
            if(mcpEnabled!=config.local_mcp_enabled)
            {mcpEnabled=config.local_mcp_enabled;if(mcpEnabled)Overlay_StartMcp();else WorkflowMcp::stop();}
            WorkflowMcp::process();
        }
        if(g_agentPause>=0){detectionBuffer.setPaused(g_agentPause!=0);g_agentPause=-1;}
        ApplyPendingWindowAction();
        overlayCfg = SnapshotOverlayThreadConfig();

        // Preview has no keyboard listener. Keep its configured exit hotkey
        // available while retaining the normal flush and window cleanup path.
        if (g_overlayPreview && isAnyKeyPressedWin32Only(overlayCfg.buttonExit))
        {
            shouldExit = true;
            break;
        }

        if (lastExcludeFromCapture != overlayCfg.excludeFromCapture)
        {
            lastExcludeFromCapture = overlayCfg.excludeFromCapture;
            Overlay_SetDisplayAffinity(g_hwnd, lastExcludeFromCapture);
        }

        const bool overlayHotkeyDown = isAnyKeyPressedWin32Only(overlayCfg.buttonOpenOverlay);
        if (overlayHotkeyDown && !overlayHotkeyWasDown)
        {
            if (!g_overlayVisible)
            {
                // Safety: F12 opening a console that was hidden from screen
                // capture must make it visible again, otherwise reopening
                // looks like "the console disappeared".
                bool repaired = false;
                {
                    std::lock_guard<std::mutex> lock(configMutex);
                    if (config.overlay_exclude_from_capture || config.overlay_opacity < 255)
                    {
                        config.overlay_exclude_from_capture = false;
                        config.overlay_opacity = 255;
                        repaired = true;
                    }
                }
                if (repaired)
                {
                    lastExcludeFromCapture = false;
                    Overlay_SetDisplayAffinity(g_hwnd, false);
                    Overlay_SetOpacity(255);
                    OverlayConfig_MarkDirty();
                }
                SetOverlayVisible(true);
            }
            else
            {
                SetOverlayVisible(false);
            }
        }
        overlayHotkeyWasDown = overlayHotkeyDown;

        // F10 recovery and F9 emergency stop are polled in this thread even
        // while the console is hidden, so they remain available when the UI
        // was hidden from capture or moved off-screen.
        const bool restoreHotkeyDown = isAnyKeyPressedWin32Only(overlayCfg.buttonRestoreOverlay);
        if (restoreHotkeyDown && !restoreHotkeyWasDown)
            Overlay_RecoverConsole();
        restoreHotkeyWasDown = restoreHotkeyDown;

        const bool emergencyHotkeyDown = isAnyKeyPressedWin32Only(overlayCfg.buttonEmergencyStop);
        if (emergencyHotkeyDown && !emergencyHotkeyWasDown)
        {
            detectionBuffer.setPaused(true);
            Overlay_RecoverConsole();
        }
        emergencyHotkeyWasDown = emergencyHotkeyDown;

        editorInputCaptured.store(g_overlayVisible&&OverlayOwnsForegroundInput());

        if (!g_overlayVisible)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        HRESULT result = RenderOverlayFrame(true, !g_overlayPreview);
        if (result == DXGI_STATUS_OCCLUDED || result == DXGI_ERROR_ACCESS_LOST)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    WorkflowMcp::stop();
    NodeEditor_EndInteraction();
    NodeGraph::service().setTelemetryEnabled(false);
    editorInputCaptured.store(false);
    {
        if (!g_overlayPreview) StoreOverlayWindowGeometry(g_hwnd, true);
        std::lock_guard<std::mutex> lock(configMutex);
        if (!g_overlayPreview) OverlayConfig_SaveNow();
    }

    NodeEditor_Flush();
    ModelExport_Shutdown();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(g_hwnd);
    ::UnregisterClass(_T("Chrome"), GetModuleHandle(NULL));
}

void OverlayPreview()
{
    g_overlayPreview = true;
    g_djjLoginPreview = false;
    DjjAuth::SetBypass(true);
    NodeEditor_SetPreview(true);
    config.overlay_exclude_from_capture = false;
    OverlayThread();
}

void OverlayLoginPreview()
{
    g_overlayPreview = true;
    g_djjLoginPreview = true;
    DjjAuth::SetPreviewLogin(true);
    NodeEditor_SetPreview(true);
    config.overlay_exclude_from_capture = false;
    OverlayThread();
}

OverlayWindowGeometry::Mode Overlay_GetWindowMode() { return g_windowPresentation.mode; }
void Overlay_ToggleMaximized() { g_windowAction = WindowAction::Maximize; }
void Overlay_ToggleFullscreen() { g_windowAction = WindowAction::Fullscreen; }
void Overlay_Hide() { g_windowAction = WindowAction::Hide; }
void Overlay_RecoverConsole() { g_windowAction = WindowAction::Recover; }
AgentApplicationState Overlay_AgentState()
{
    AgentApplicationState state;state.visible=g_overlayVisible;state.preview=g_overlayPreview;state.paused=detectionBuffer.isPaused();state.workflow=ActiveWorkflowId();
    state.windowMode=g_windowPresentation.mode==OverlayWindowGeometry::Mode::Windowed?"windowed":g_windowPresentation.mode==OverlayWindowGeometry::Mode::Maximized?"maximized":"fullscreen";
    const char* tabs[]={"settings","input","hotkeys","guide"};
    state.tab=state.workflow?"workflow":tabs[std::clamp(g_activeOverlayTab,0,3)];return state;
}
bool Overlay_AgentAction(const std::string& action,const std::string& tab,std::string& error)
{
    if(action=="show")g_windowAction=WindowAction::Show;
    else if(action=="hide")g_windowAction=WindowAction::Hide;
    else if(action=="windowed")g_windowAction=WindowAction::Windowed;
    else if(action=="maximized")g_windowAction=WindowAction::SetMaximized;
    else if(action=="fullscreen")g_windowAction=WindowAction::SetFullscreen;
    else if(action=="pause"||action=="resume")g_agentPause=action=="pause"?1:0;
    else if(action=="reconnect_input")input_method_changed=true;
    else if(action=="select_tab")
    {
        const std::vector<std::string> tabs={"settings","input","hotkeys","guide"};const auto found=std::find(tabs.begin(),tabs.end(),tab);
        if(found==tabs.end()){error="Unknown application tab. Use get_application.tabs.";return false;}
        NodeEditor_EndInteraction();g_activeOverlayTab=static_cast<int>(found-tabs.begin());
    }
    else{error="Unknown application action.";return false;}return true;
}
void Overlay_ApplicationSettingsChanged(const Config& before)
{
    if(!config.sameInputDeviceSettings(before))input_method_changed=true;
    if(config.overlay_opacity!=before.overlay_opacity)Overlay_SetOpacity(config.overlay_opacity);
    OverlayConfig_MarkDirty();
}
bool Overlay_StartMcp()
{
    return WorkflowMcp::start([](const std::string& request){return NodeEditor_McpCall(request,g_overlayVisible&&
        (ImGui::IsAnyItemActive()||ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)));});
}

int APIENTRY _tWinMain(_In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPTSTR    lpCmdLine,
    _In_ int       nCmdShow)
{
    std::thread overlay(OverlayThread);
    overlay.join();
    return 0;
}


void Overlay_OpenGraphNode(int graph,int node)
{
    const auto workspace=NodeGraph::service().workspace();if(graph<0||graph>=static_cast<int>(workspace.graphs.size()))return;
    const int workflow=NodeGraph::workflowId(workspace.graphs[graph],graph);g_activeOverlayTab=workflow<=4?workflow-1:-workflow;
    if(node>0)NodeEditor_FocusNode(graph,node);
}
