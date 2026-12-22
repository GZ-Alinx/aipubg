#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include <commdlg.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "imgui/imgui.h"
#include "config.h"
#include "runtime/recoil_profiles.h"
#include "detection_buffer.h"
#include "overlay/node_editor.h"
#include "overlay/config_dirty.h"
#include "overlay/ui_sections.h"
#include "nodes/node_graph.h"
#include "zh_cn.h"

extern Config config;
extern DetectionBuffer detectionBuffer;
extern std::atomic<int> g_weapon_class_detected;
extern std::atomic<int> g_weapon_confidence_pct;
extern std::atomic<int> g_weapon_hud_margin_pct;
extern std::atomic<const char*> g_weapon_hud_code;
extern std::atomic<bool> g_recoil_pattern_active;
extern std::atomic<const char*> g_recoil_pattern_code;
extern std::vector<std::string> key_names;
extern std::vector<const char*> key_names_cstrs;
extern HWND g_hwnd;
void Overlay_SetOpacity(int opacity255);
void Overlay_ApplyCaptureExclusion();
void Overlay_RecoverConsole();
void Overlay_ApplicationSettingsChanged(const Config& before);

namespace
{
const NodeGraph::Node* SimpleFirstNode(const NodeGraph::Workspace& workspace, NodeGraph::NodeKind kind)
{
    for (const auto& graph : workspace.graphs)
        for (const auto& node : graph.nodes)
            if (node.kind == kind)
                return &node;
    return nullptr;
}

double SimpleParameter(const NodeGraph::Workspace& workspace, NodeGraph::NodeKind kind, const char* key, double fallback)
{
    const auto* node = SimpleFirstNode(workspace, kind);
    if (!node)
        return fallback;
    const auto found = node->parameters.find(key);
    return found == node->parameters.end() ? fallback : found->second;
}

bool SimpleInputBool(const NodeGraph::Workspace& workspace, NodeGraph::NodeKind kind, int input, bool fallback)
{
    const auto* node = SimpleFirstNode(workspace, kind);
    if (!node)
        return fallback;
    const auto found = node->inputValues.find(input);
    return found == node->inputValues.end() ? fallback : found->second != 0.0;
}

void SimpleSection(const char* text)
{
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.69f, 0.26f, 1.0f));
    ImGui::SeparatorText(SunZh::Zh(text));
    ImGui::PopStyleColor();
}


// One portable profile bundles config.ini (all scalar application settings)
// and node_graphs.ini (aim/recoil/detection graph tuning). Both are needed:
// e.g. aim speed / lookahead / recoil strength live in the node graph.
constexpr const char* kProfileConfigBegin = "<PUBG_ASSIST_CONFIG_BEGIN>";
constexpr const char* kProfileConfigEnd = "<PUBG_ASSIST_CONFIG_END>";
constexpr const char* kProfileGraphBegin = "<PUBG_ASSIST_GRAPH_BEGIN>";
constexpr const char* kProfileGraphEnd = "<PUBG_ASSIST_GRAPH_END>";

std::string NormalizeProfileText(std::string text)
{
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);
    return text;
}

bool ExtractProfileBlock(const std::string& data, const char* begin, const char* end, std::string& out)
{
    const std::string beginMarker(begin), endMarker(end);
    const size_t b = data.find(beginMarker);
    if (b == std::string::npos) return false;
    size_t start = b + beginMarker.size();
    while (start < data.size() && (data[start] == '\n' || data[start] == ' ' || data[start] == '\t')) ++start;
    const size_t e = data.find(endMarker, start);
    if (e == std::string::npos) return false;
    size_t finish = e;
    while (finish > start && (data[finish - 1] == '\n' || data[finish - 1] == ' ' || data[finish - 1] == '\t')) --finish;
    out = data.substr(start, finish - start);
    return !out.empty();
}

bool ExportConfigProfile(std::string& message)
{
    wchar_t filename[32768] = L"pubg_assist_stable_profile.pubgprofile";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_hwnd;
    dialog.lpstrFile = filename;
    dialog.nMaxFile = static_cast<DWORD>(std::size(filename));
    dialog.lpstrFilter = L"PUBG Assist config profile (*.pubgprofile)\0*.pubgprofile\0Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0\0";
    dialog.lpstrDefExt = L"pubgprofile";
    dialog.lpstrTitle = L"Export PUBG-ASSIST config";
    dialog.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&dialog))
    {
        if (CommDlgExtendedError()) message = SunZh::Zh("Could not open the file picker.");
        return false;
    }
    std::string graphText, graphError;
    if (!NodeEditor_ExportWorkspaceText(graphText, graphError))
    {
        message = SunZh::Zh("Could not read current node graph: ") + graphError;
        return false;
    }
    const std::filesystem::path tempConfig = L".pubg_assist_profile_config.tmp";
    if (!config.saveConfig(tempConfig.string()))
    {
        message = SunZh::Zh("Could not serialize current config.");
        return false;
    }
    std::ifstream configFile(tempConfig, std::ios::binary);
    if (!configFile)
    {
        std::error_code ec; std::filesystem::remove(tempConfig, ec);
        message = SunZh::Zh("Could not read exported config.");
        return false;
    }
    std::string configText((std::istreambuf_iterator<char>(configFile)), std::istreambuf_iterator<char>());
    configFile.close();
    { std::error_code ec; std::filesystem::remove(tempConfig, ec); }
    configText = NormalizeProfileText(std::move(configText));
    graphText = NormalizeProfileText(std::move(graphText));
    std::string profile = "# PUBG-ASSIST CONFIG PROFILE v1\n"
        "# This file contains config.ini settings and node graph parameters.\n"
        + std::string(kProfileConfigBegin) + "\n" + configText + "\n" + kProfileConfigEnd + "\n"
        + std::string(kProfileGraphBegin) + "\n" + graphText + "\n" + kProfileGraphEnd + "\n";
    std::ofstream output(std::filesystem::path(filename), std::ios::binary | std::ios::trunc);
    if (!output || !output.write(profile.data(), static_cast<std::streamsize>(profile.size())))
    {
        message = SunZh::Zh("Could not write the selected profile file.");
        return false;
    }
    message.clear();
    return true;
}

bool ImportConfigProfile(std::string& message)
{
    wchar_t filename[32768] = L"";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_hwnd;
    dialog.lpstrFile = filename;
    dialog.nMaxFile = static_cast<DWORD>(std::size(filename));
    dialog.lpstrFilter = L"PUBG Assist config profile (*.pubgprofile)\0*.pubgprofile\0Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0\0";
    dialog.lpstrTitle = L"Import PUBG-ASSIST config";
    dialog.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    if (!GetOpenFileNameW(&dialog))
    {
        if (CommDlgExtendedError()) message = SunZh::Zh("Could not open the file picker.");
        return false;
    }
    std::ifstream input(std::filesystem::path(filename), std::ios::binary | std::ios::ate);
    if (!input || input.tellg() < 0 || input.tellg() > static_cast<std::streamoff>(16 * 1024 * 1024))
    {
        message = SunZh::Zh("Could not read the selected profile file.");
        return false;
    }
    std::string data(static_cast<size_t>(input.tellg()), '\0');
    input.seekg(0);
    if (!data.empty() && !input.read(data.data(), static_cast<std::streamsize>(data.size())))
    {
        message = SunZh::Zh("Could not read the selected profile file.");
        return false;
    }
    data = NormalizeProfileText(std::move(data));
    std::string configText, graphText;
    if (!ExtractProfileBlock(data, kProfileConfigBegin, kProfileConfigEnd, configText) ||
        !ExtractProfileBlock(data, kProfileGraphBegin, kProfileGraphEnd, graphText))
    {
        message = SunZh::Zh("Not a valid PUBG-ASSIST config profile.");
        return false;
    }
    const std::filesystem::path tempConfig = L".pubg_assist_profile_import.tmp";
    {
        std::ofstream out(tempConfig, std::ios::binary | std::ios::trunc);
        if (!out || !out.write(configText.data(), static_cast<std::streamsize>(configText.size())))
        {
            message = SunZh::Zh("Could not stage the configuration for import.");
            return false;
        }
    }
    Config candidate = config;
    const bool configOk = candidate.loadConfig(tempConfig.string());
    { std::error_code ec; std::filesystem::remove(tempConfig, ec); }
    if (!configOk)
    {
        message = SunZh::Zh("Could not load configuration from this profile.");
        return false;
    }
    // Best-effort backup of the two files that a restore can overwrite.
    std::error_code backupError;
    if (std::filesystem::is_regular_file("config.ini", backupError))
        std::filesystem::copy_file("config.ini", "config.before_import.ini", std::filesystem::copy_options::overwrite_existing, backupError);
    if (std::filesystem::is_regular_file("node_graphs.ini", backupError))
        std::filesystem::copy_file("node_graphs.ini", "node_graphs.before_import.ini", std::filesystem::copy_options::overwrite_existing, backupError);

    std::string graphError;
    if (!NodeEditor_ImportWorkspaceText(graphText, graphError))
    {
        message = SunZh::Zh("Could not import the node graph from this profile: ") + graphError;
        return false;
    }
    const Config before = config;
    const std::string originalConfigPath = before.getConfigPath();
    config = candidate;
    config.setConfigPath(originalConfigPath);
    Overlay_ApplicationSettingsChanged(before);
    Overlay_ApplyCaptureExclusion();
    std::string saveError;
    const bool graphSaved = NodeEditor_SaveNow(saveError);
    const bool configSaved = OverlayConfig_SaveNow();
    if (!graphSaved || !configSaved)
    {
        message = SunZh::Zh("Config imported but could not be saved. Check files are not read-only and press Apply & Save.");
        return false;
    }
    message.clear();
    return true;
}

}

namespace
{
bool ApplyStableBaseline(std::string& message)
{
    const Config before = config;
    const auto kind = [](NodeGraph::NodeKind value) { return static_cast<int>(value); };
    bool ok = NodeEditor_SimpleSetNumberPair(-1, kind(NodeGraph::NodeKind::SpeedCurve), "min_speed", 0.03, "max_speed", 0.03, message);
    if (ok) ok = NodeEditor_SimpleSetInput(-1, kind(NodeGraph::NodeKind::TrackDetections), 1, 1.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TrackDetections), "max_missed_frames", 1.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PredictionTime), "lookahead", 0.10, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::MotionEstimate), "kalman_enabled", 1.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterConfidence), "threshold", 0.90, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilEnabled), "enabled", 1.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilStrength), "strength", 1.4, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoAimEnabled), "enabled", 0.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoShootEnabled), "enabled", 0.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterClasses), "class_a", config.class_player, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterClasses), "class_b", config.class_head, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterClasses), "class_b_enabled", 0.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PreferClass), "class_id", config.class_head, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PreferClass), "enabled", 0.0, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TargetAnchor), "body_y_offset", 0.43731778860092163, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TargetAnchor), "head_y_offset", 0.27, message);
    if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::OverlayOutput), "enabled", 0.0, message);
    if (!ok) return false;
    // Snapshot values from the 2026-12-22 stable setup. The node graph is set
    // above; keep the config mirror and runtime-only fields in sync.
    config.disable_headshot = true;
    config.body_y_offset = 0.43731778860092163f;
    config.head_y_offset = 0.27f;
    config.auto_aim = false;
    config.tracker_enabled = true;
    config.ammo_guard_enabled = true;
    config.safety_foreground_only = true;
    config.minSpeedMultiplier = 0.03f;
    config.maxSpeedMultiplier = 0.03f;
    config.aim_deadzone_px = 8;
    config.aim_speed_x_multiplier = 1.34f;
    config.aim_speed_y_multiplier = 1.20f;
    config.aim_speed_dmr_multiplier = 1.0f;
    config.aim_speed_bolt_multiplier = 1.0f;
    config.weapon_auto_recognize = true;
    config.weapon_confidence_threshold = 0.90f;
    config.weapon_profile = 0;
    config.scope_profile = 1;
    config.scope_recoil_2x = 1.69f;
    config.scope_recoil_3x = 2.46f;
    config.scope_recoil_4x = 3.27f;
    config.scope_recoil_6x = 4.90f;
    config.scope_recoil_8x = 6.50f;
    config.weapon_recoil_dmr = 1.0f;
    config.weapon_recoil_bolt = 1.0f;
    config.predictionInterval = 0.10f;
    config.kalman_enabled = true;
    config.easynorecoil = true;
    config.easynorecoilstrength = 1.4f;
    config.recoil_target_hold_sec = 0.3f;
    config.recoil_pattern_enabled = true;
    config.recoil_pattern_strength = 1.0f;
    config.recoil_follow_aim = false;
    config.recoil_game_ads_sensitivity = 50.0f;
    config.recoil_game_scope_sensitivity = 50.0f;
    config.recoil_game_vertical_multiplier = 1.0f;
    config.confidence_threshold = 0.90f;
    config.auto_shoot = false;
    config.game_overlay_enabled = false;
    config.game_overlay_draw_boxes = false;
    config.overlay_opacity = 255;
    config.overlay_ui_scale = 1.0f;
    config.overlay_exclude_from_capture = false;
    config.overlay_x = 10;
    config.overlay_y = 147;
    config.button_targeting = {"RightMouseButton"};
    config.button_zoom = {"RightMouseButton"};
    config.button_shoot = {"LeftMouseButton"};
    config.button_restore_overlay = {"F10"};
    config.button_emergency_stop = {"F9"};
    Overlay_ApplicationSettingsChanged(before);
    Overlay_ApplyCaptureExclusion();
    return true;
}
}

bool Overlay_ExportConfigProfile(std::string& message)
{
    return ExportConfigProfile(message);
}

bool Overlay_ImportConfigProfile(std::string& message)
{
    return ImportConfigProfile(message);
}

void draw_simple_settings()
{
    const auto workspace = NodeGraph::service().workspace();
    const auto kind = [](NodeGraph::NodeKind value) { return static_cast<int>(value); };
    const float sc = OverlayRuntimeUiScale();
    const auto px = [sc](float v) { return v * sc; };

    static std::string error;
    static double savedAt = -100.0;
    static bool speedDirty = false, missedDirty = false, lookaheadDirty = false, recoilDirty = false, confidenceDirty = false;
    static bool bodyOffsetDirty = false, headOffsetDirty = false;
    static float speedDraft = 0.03f, lookaheadDraft = 0.01f, recoilDraft = 1.4f, confidenceDraft = 0.90f;
    static float bodyOffsetDraft = 0.27f, headOffsetDraft = 0.27f;
    static int missedDraft = 7;
    static auto seenRevision = NodeGraph::service().revision();
    if (NodeGraph::service().revision() != seenRevision)
    {
        // F4, undo/redo, profile import or another editor can replace the
        // workspace while a draft is still dirty. Drop stale drafts.
        seenRevision = NodeGraph::service().revision();
        speedDirty = missedDirty = lookaheadDirty = recoilDirty = confidenceDirty = false;
        bodyOffsetDirty = headOffsetDirty = false;
        savedAt = -100.0;
        error.clear();
    }

    const auto report = [&](bool ok, const std::string& message)
    {
        savedAt = -100.0;
        if (ok) error.clear();
        else error = message.empty() ? SunZh::Zh("No matching node found. Run Quick Start / F4 reload first.") : message;
    };

    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    const ImVec2 areaMin = ImGui::GetCursorScreenPos();
    const float areaW = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float areaH = std::max(1.0f, windowPos.y + windowSize.y - areaMin.y);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // ── Page heading ─────────────────────────────────────────────────────
    const float pageLeft = areaMin.x + px(22.0f);
    if (OverlayFonts::Title)
        draw->AddText(OverlayFonts::Title, px(21.0f), ImVec2(pageLeft, areaMin.y + px(11.0f)),
            OverlayTheme::Text, SunZh::Zh("Simple Settings"));
    const char* subtitle = SunZh::Zh("Adjust aim, recoil, recognition and interface behavior.");
    if (OverlayFonts::UI)
        draw->AddText(OverlayFonts::UI, px(12.0f), ImVec2(pageLeft, areaMin.y + px(39.0f)), OverlayTheme::Muted, subtitle);
    if (areaW >= px(700.0f))
    {
        ImFont* subFont = OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont();
        const ImVec2 subSize = subFont->CalcTextSizeA(px(12.0f), FLT_MAX, 0.0f, subtitle);
        const char* preset = SunZh::Zh("Stable base");
        ImFont* presetFont = OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont();
        const ImVec2 presetSize = presetFont->CalcTextSizeA(px(10.0f), FLT_MAX, 0.0f, preset);
        const float chipX = pageLeft + subSize.x + px(9.0f);
        const float chipY = areaMin.y + px(37.0f);
        const float chipW = presetSize.x + px(26.0f);
        draw->AddRectFilled(ImVec2(chipX, chipY), ImVec2(chipX + chipW, chipY + px(20.0f)), OverlayTheme::PanelBg, px(5.0f));
        draw->AddRect(ImVec2(chipX, chipY), ImVec2(chipX + chipW, chipY + px(20.0f)), OverlayTheme::LineSoft, px(5.0f), 0, 1.0f);
        draw->AddCircleFilled(ImVec2(chipX + px(8.0f), chipY + px(10.0f)), px(2.0f), OverlayTheme::Accent, 10);
        draw->AddText(presetFont, px(10.0f), ImVec2(chipX + px(14.0f), chipY + (px(20.0f) - presetSize.y) * 0.5f), OverlayTheme::Text2, preset);
    }

    const ImVec2 restoreSize = OverlayUI::ButtonMeasure("Restore stable baseline", OverlayUI::Glyph::Rotate);
    const ImVec2 applySize = OverlayUI::ButtonMeasure("Apply & save", OverlayUI::Glyph::Check);
    const float actionGap = px(6.0f);
    const float actionX = areaMin.x + areaW - px(22.0f) - restoreSize.x - actionGap - applySize.x;
    const float actionY = areaMin.y + px(10.0f);
    ImGui::SetCursorScreenPos(ImVec2(actionX, actionY));
    if (OverlayUI::ActionButton("Restore stable baseline", OverlayUI::ButtonKind::Secondary, OverlayUI::Glyph::Rotate, restoreSize, "##restore_baseline"))
    {
        std::string message;
        const bool ok = ApplyStableBaseline(message);
        report(ok, message);
        if (ok)
        {
            speedDirty = missedDirty = lookaheadDirty = recoilDirty = confidenceDirty = bodyOffsetDirty = headOffsetDirty = false;
            std::string saveError;
            if (NodeEditor_SaveNow(saveError) && OverlayConfig_SaveNow()) savedAt = ImGui::GetTime();
            else { error = saveError.empty() ? SunZh::Zh("Could not save configuration.") : saveError; savedAt = -100.0; }
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(actionX + restoreSize.x + actionGap, actionY));
    if (OverlayUI::ActionButton("Apply & save", OverlayUI::ButtonKind::Primary, OverlayUI::Glyph::Check, applySize, "##apply_save"))
    {
        std::string saveError;
        const bool graphsSaved = NodeEditor_SaveNow(saveError);
        if (graphsSaved && OverlayConfig_SaveNow()) { savedAt = ImGui::GetTime(); error.clear(); }
        else if (graphsSaved) error = SunZh::Zh("Could not save config.ini. Check that the file is not read-only and try Apply & Save again.");
        else error = saveError;
    }
    if (savedAt > 0.0 && ImGui::GetTime() - savedAt < 4.0)
    {
        const char* saved = SunZh::Zh("Saved");
        ImFont* f = OverlayFonts::UI ? OverlayFonts::UI : ImGui::GetFont();
        const ImVec2 sz = f->CalcTextSizeA(px(10.5f), FLT_MAX, 0.0f, saved);
        draw->AddText(f, px(10.5f), ImVec2(actionX + restoreSize.x + actionGap + applySize.x - sz.x, actionY + px(36.0f)), OverlayTheme::Success, saved);
    }

    // ── Scrollable body ──────────────────────────────────────────────────
    const float headerH = px(68.0f);
    ImGui::SetCursorScreenPos(ImVec2(areaMin.x, areaMin.y + headerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(22.0f), px(0.0f)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
    ImGui::BeginChild("##simple_scroll", ImVec2(0.0f, std::max(1.0f, areaH - headerH)), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    if (!error.empty())
    {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(OverlayTheme::ToVec4(OverlayTheme::Error), "%s%s", SunZh::Zh("Value update failed: "), error.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.0f, px(4.0f)));
    }

    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float gap = px(10.0f);
    const bool singleColumn = avail < px(640.0f);
    const float colW = singleColumn ? avail : std::max(1.0f, (avail - gap) * 0.5f);

    // Aim assist block.
    const auto drawAim = [&]()
    {
        OverlayUI::BeginSectionEx("Aim", "01 / AIM", OverlayUI::Glyph::Crosshair, "##aim", false, colW);
        bool alwaysAim = SimpleParameter(workspace, NodeGraph::NodeKind::AutoAimEnabled, "enabled", 0) != 0;
        if (OverlayUI::CheckboxRow("Always-on aim (no Right Click needed)", &alwaysAim))
        {
            std::string message;
            report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoAimEnabled), "enabled", alwaysAim ? 1.0 : 0.0, message), message);
        }

        int aimPart = 3;
        if (SimpleParameter(workspace, NodeGraph::NodeKind::FilterClasses, "class_b_enabled", 1) == 0)
            aimPart = static_cast<int>(SimpleParameter(workspace, NodeGraph::NodeKind::FilterClasses, "class_a", config.class_player)) == config.class_head ? 1 : 0;
        else if (SimpleParameter(workspace, NodeGraph::NodeKind::PreferClass, "enabled", 0) != 0 &&
                 static_cast<int>(SimpleParameter(workspace, NodeGraph::NodeKind::PreferClass, "class_id", config.class_head)) == config.class_head)
            aimPart = 2;
        const char* aimParts[] = { SunZh::Zh("Body only (optional)"), SunZh::Zh("Head only"),
            SunZh::Zh("Head preferred (v0.18.4 baseline)"), SunZh::Zh("Both classes (no preference)") };
        if (OverlayUI::ComboRow("Aim part", &aimPart, aimParts, 4))
        {
            std::string message;
            bool ok = true;
            const int filterKind = kind(NodeGraph::NodeKind::FilterClasses);
            const int preferKind = kind(NodeGraph::NodeKind::PreferClass);
            if (aimPart == 0)
            {
                ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_a", config.class_player, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_b_enabled", 0.0, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, preferKind, "enabled", 0.0, message);
            }
            else if (aimPart == 1)
            {
                ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_a", config.class_head, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_b_enabled", 0.0, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, preferKind, "enabled", 0.0, message);
            }
            else if (aimPart == 2)
            {
                ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_a", config.class_player, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_b", config.class_head, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_b_enabled", 1.0, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, preferKind, "class_id", config.class_head, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, preferKind, "enabled", 1.0, message);
            }
            else
            {
                ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_a", config.class_player, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_b", config.class_head, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, filterKind, "class_b_enabled", 1.0, message);
                if (ok) ok = NodeEditor_SimpleSetNumber(-1, preferKind, "enabled", 0.0, message);
            }
            report(ok, message);
        }

        if (!speedDirty) speedDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::SpeedCurve, "max_speed", 0.03), 0.01, 0.5));
        bool speedFinished = false;
        const bool speedChanged = OverlayUI::SliderFloatRow("Aim speed|per-frame correction ratio", &speedDraft, 0.01f, 0.5f, "%.2f", "##value", &speedFinished);
        if (speedChanged) speedDirty = true;
        if (speedFinished && speedDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumberPair(-1, kind(NodeGraph::NodeKind::SpeedCurve), "min_speed", speedDraft, "max_speed", speedDraft, message);
            report(ok, message);
            if (ok) speedDirty = false;
        }

        int deadzone = std::clamp(config.aim_deadzone_px, 1, 50);
        if (OverlayUI::SliderIntRow("Aim dead zone|px", &deadzone, 1, 50))
        {
            config.aim_deadzone_px = deadzone;
            OverlayConfig_MarkDirty();
        }
        float aimSpeedX = std::clamp(config.aim_speed_x_multiplier, 0.2f, 3.0f);
        float aimSpeedY = std::clamp(config.aim_speed_y_multiplier, 0.2f, 3.0f);
        if (OverlayUI::DualSliderFloatRow("Left/right speed multiplier", &aimSpeedX, 0.2f, 3.0f, "%.2f",
                "Up/down speed multiplier", &aimSpeedY, 0.2f, 3.0f, "%.2f"))
        {
            config.aim_speed_x_multiplier = aimSpeedX;
            config.aim_speed_y_multiplier = aimSpeedY;
            OverlayConfig_MarkDirty();
        }

        if (!bodyOffsetDirty) bodyOffsetDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::TargetAnchor, "body_y_offset", config.body_y_offset), 0.0, 1.0));
        if (!headOffsetDirty) headOffsetDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::TargetAnchor, "head_y_offset", config.head_y_offset), 0.0, 1.0));
        bool bodyFinished = false, headFinished = false;
        const float prevBody = bodyOffsetDraft, prevHead = headOffsetDraft;
        const bool offsetsChanged = OverlayUI::DualSliderFloatRow("Body offset Y", &bodyOffsetDraft, 0.0f, 1.0f, "%.2f",
            "Head offset Y", &headOffsetDraft, 0.0f, 1.0f, "%.2f", &bodyFinished, &headFinished);
        if (offsetsChanged)
        {
            if (std::abs(bodyOffsetDraft - prevBody) > 1e-6f) bodyOffsetDirty = true;
            if (std::abs(headOffsetDraft - prevHead) > 1e-6f) headOffsetDirty = true;
        }
        if (bodyFinished && bodyOffsetDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TargetAnchor), "body_y_offset", bodyOffsetDraft, message);
            report(ok, message);
            if (ok) bodyOffsetDirty = false;
        }
        if (headFinished && headOffsetDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TargetAnchor), "head_y_offset", headOffsetDraft, message);
            report(ok, message);
            if (ok) headOffsetDirty = false;
        }
        OverlayUI::EndSection();
    };

    // Tracking / prediction block.
    const auto drawTracking = [&]()
    {
        OverlayUI::BeginSectionEx("Tracking & prediction", "02 / TRACK", OverlayUI::Glyph::Target, "##tracking", false, colW);
        if (!lookaheadDirty) lookaheadDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::PredictionTime, "lookahead", 0.01), 0.0, 0.1));
        bool lookaheadFinished = false;
        const bool lookaheadChanged = OverlayUI::SliderFloatRow("Prediction lookahead|seconds", &lookaheadDraft, 0.0f, 0.1f, "%.2f", "##value", &lookaheadFinished);
        if (lookaheadChanged) lookaheadDirty = true;
        if (lookaheadFinished && lookaheadDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PredictionTime), "lookahead", lookaheadDraft, message);
            report(ok, message);
            if (ok) lookaheadDirty = false;
        }

        bool smoothing = SimpleParameter(workspace, NodeGraph::NodeKind::MotionEstimate, "kalman_enabled", 1) != 0;
        if (OverlayUI::CheckboxRow("Kalman smoothing", &smoothing))
        {
            std::string message;
            report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::MotionEstimate), "kalman_enabled", smoothing ? 1.0 : 0.0, message), message);
        }
        bool lockTarget = SimpleInputBool(workspace, NodeGraph::NodeKind::TrackDetections, 1, true);
        if (OverlayUI::CheckboxRow("Lock current target", &lockTarget))
        {
            std::string message;
            report(NodeEditor_SimpleSetInput(-1, kind(NodeGraph::NodeKind::TrackDetections), 1, lockTarget ? 1.0 : 0.0, message), message);
        }
        if (!missedDirty) missedDraft = static_cast<int>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::TrackDetections, "max_missed_frames", 7), 1.0, 30.0));
        bool missedFinished = false;
        const bool missedChanged = OverlayUI::SliderIntRow("Max missed frames", &missedDraft, 1, 30, "%d", "##value", &missedFinished);
        if (missedChanged) missedDirty = true;
        if (missedFinished && missedDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TrackDetections), "max_missed_frames", missedDraft, message);
            report(ok, message);
            if (ok) missedDirty = false;
        }
        OverlayUI::EndSection();
    };

    const auto drawAmmo = [&]()
    {
        OverlayUI::BeginSectionEx("Ammo guard", "AMMO", OverlayUI::Glyph::Bolt, "##ammo_guard", false, colW);
        bool ammoGuard = config.ammo_guard_enabled;
        if (OverlayUI::CheckboxRow("Pause aim + recoil when the magazine is empty (screen HUD)", &ammoGuard))
        {
            config.ammo_guard_enabled = ammoGuard;
            OverlayConfig_MarkDirty();
        }
        OverlayUI::EndSection();
    };

    const auto drawDisplay = [&]()
    {
        OverlayUI::BeginSectionEx("Display", "UI", OverlayUI::Glyph::Monitor, "##display", false, colW);
        int uiOpacity = std::clamp(config.overlay_opacity, 252, 255);
        if (OverlayUI::SliderIntRow("UI opacity", &uiOpacity, 252, 255))
        {
            config.overlay_opacity = uiOpacity;
            Overlay_SetOpacity(uiOpacity);
            OverlayConfig_MarkDirty();
        }
        float uiScale = std::clamp(config.overlay_ui_scale, 0.85f, 1.35f);
        if (OverlayUI::SliderFloatRow("UI scale", &uiScale, 0.85f, 1.35f, "%.2f", "##value"))
        {
            config.overlay_ui_scale = uiScale;
            OverlayConfig_MarkDirty();
        }
        bool visibleInCapture = !config.overlay_exclude_from_capture;
        if (OverlayUI::CheckboxRow("Show UI in screen capture / cloud desktop", &visibleInCapture))
        {
            config.overlay_exclude_from_capture = !visibleInCapture;
            Overlay_ApplyCaptureExclusion();
            OverlayConfig_MarkDirty();
        }
        OverlayUI::EndSection();
    };

    const auto drawSafety = [&]()
    {
        OverlayUI::BeginSectionEx("Safety", "SAFETY", OverlayUI::Glyph::Shield, "##safety", false, colW);
        bool foregroundOnly = config.safety_foreground_only;
        if (OverlayUI::CheckboxRow("Only output when PUBG is the foreground game", &foregroundOnly))
        {
            config.safety_foreground_only = foregroundOnly;
            OverlayConfig_MarkDirty();
        }
        if (OverlayUI::ButtonRow("Recover console", "Recover now (also recenter)", "##recover_console"))
            Overlay_RecoverConsole();
        const std::string recoveryKeys = config.joinStrings(config.button_restore_overlay, " + ");
        const std::string recoveryLine = std::string(SunZh::Zh("Console recovery key")) + ": " + recoveryKeys;
        OverlayUI::TextRow(recoveryLine.c_str(), OverlayTheme::Muted, 30.0f);
        if (detectionBuffer.isPaused())
        {
            OverlayUI::TextRow(SunZh::Zh("Paused: aim/recoil output is off. Press F3 to resume."), OverlayTheme::Warning, 30.0f);
            if (OverlayUI::ButtonRow("Paused", "Resume output", "##resume_output"))
                detectionBuffer.setPaused(false);
        }
        OverlayUI::EndSection();
    };

    const auto drawRecoil = [&]()
    {
        OverlayUI::BeginSectionEx("Recoil", "03 / RECOIL", OverlayUI::Glyph::Recoil, "##recoil", false, colW);
        bool recoilEnabled = SimpleParameter(workspace, NodeGraph::NodeKind::RecoilEnabled, "enabled", 0) != 0;
        if (OverlayUI::CheckboxRow("Enable recoil compensation", &recoilEnabled))
        {
            std::string message;
            report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilEnabled), "enabled", recoilEnabled ? 1.0 : 0.0, message), message);
        }
        if (!recoilDirty) recoilDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::RecoilStrength, "strength", 1.4), 0.0, 50.0));
        bool recoilFinished = false;
        const bool recoilChanged = OverlayUI::SliderFloatRow("Recoil strength", &recoilDraft, 0.0f, 50.0f, "%.1f", "##value", &recoilFinished);
        if (recoilChanged) recoilDirty = true;
        if (recoilFinished && recoilDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilStrength), "strength", recoilDraft, message);
            report(ok, message);
            if (ok) recoilDirty = false;
        }
        OverlayUI::TextRow(SunZh::Zh("Default recoil strength is only used when the recognized gun has no per-weapon profile; per-gun guns ignore it completely."), OverlayTheme::Muted, 42.0f);
        float recoilHold = std::clamp(config.recoil_target_hold_sec, 0.0f, 10.0f);
        if (OverlayUI::SliderFloatRow("Recoil hold after target loss|seconds", &recoilHold, 0.0f, 10.0f, "%.1f", "##value"))
        {
            config.recoil_target_hold_sec = recoilHold;
            OverlayConfig_MarkDirty();
        }
        bool patternEnabled = config.recoil_pattern_enabled;
        if (OverlayUI::CheckboxRow("Per-weapon recoil patterns", &patternEnabled))
        {
            config.recoil_pattern_enabled = patternEnabled;
            OverlayConfig_MarkDirty();
        }
        if (patternEnabled)
        {
            float patternStrength = std::clamp(config.recoil_pattern_strength, 0.25f, 2.5f);
            if (OverlayUI::SliderFloatRow("Pattern strength", &patternStrength, 0.25f, 2.5f, "%.2f", "##pattern"))
            {
                config.recoil_pattern_strength = patternStrength;
                OverlayConfig_MarkDirty();
            }
            bool followAim = config.recoil_follow_aim;
            if (OverlayUI::CheckboxRow("Recoil follows aim assist (off = always-on)", &followAim))
            {
                config.recoil_follow_aim = followAim;
                OverlayConfig_MarkDirty();
            }
            OverlayUI::TextRow(SunZh::Zh("Switches automatically from the HUD weapon code; per-gun data is built in."), OverlayTheme::Muted, 42.0f);
            const char* hudCode = g_weapon_hud_code.load(std::memory_order_relaxed);
            const char* activeCode = g_recoil_pattern_code.load(std::memory_order_relaxed);
            const bool patternFiring = g_recoil_pattern_active.load(std::memory_order_relaxed);
            std::string profileStatus;
            const RecoilProfiles::Profile* hudProfile = (hudCode && *hudCode) ? RecoilProfiles::Find(hudCode) : nullptr;
            bool profileOk = false;
            if (hudProfile)
            {
                profileStatus = std::string(SunZh::Zh("Current recoil profile: ")) +
                    ((activeCode && *activeCode) ? activeCode : hudProfile->code);
                profileStatus += patternFiring ? SunZh::Zh(" · firing") : SunZh::Zh(" · ready");
                profileOk = true;
            }
            else if (hudCode && *hudCode)
            {
                profileStatus = std::string(SunZh::Zh("HUD weapon has no per-gun profile: ")) + hudCode +
                    SunZh::Zh(" — using fixed fallback");
            }
            else profileStatus = SunZh::Zh("Waiting for HUD weapon recognition — check the console [WeaponHUD] log");
            OverlayUI::TextRow(profileStatus.c_str(), profileOk ? OverlayTheme::Success : OverlayTheme::Warning, 28.0f);
            OverlayUI::TextRow(SunZh::Zh("Built-in data; only adjust pattern strength (the ratio)."), OverlayTheme::Muted, 42.0f);
        }
        OverlayUI::EndSection();
    };

    const auto drawRecognition = [&]()
    {
        OverlayUI::BeginSectionEx("Recognition", "04 / RECOGNITION", OverlayUI::Glyph::Scan, "##recognition", false, colW);
        const char* hudCode = g_weapon_hud_code.load(std::memory_order_relaxed);
        const int hudSimPct = g_weapon_confidence_pct.load(std::memory_order_relaxed);
        const int hudMarginPct = g_weapon_hud_margin_pct.load(std::memory_order_relaxed);
        std::string hudLine;
        if (hudCode && *hudCode)
            hudLine = std::string(SunZh::Zh("HUD read: ")) + hudCode + "  " +
                std::to_string(hudSimPct) + SunZh::Zh("% similarity · margin ") + std::to_string(hudMarginPct) + "%";
        else
            hudLine = SunZh::Zh("HUD read: not recognized yet (built-in cosine-margin gate)");
        OverlayUI::TextRow(hudLine.c_str(), (hudCode && *hudCode) ? OverlayTheme::Success : OverlayTheme::Warning, 28.0f);
        OverlayUI::TextRow(SunZh::Zh("Recognition parameters are built in (margin >= 0.08). No confidence slider needed."), OverlayTheme::Muted, 42.0f);
        bool showBoxes = SimpleParameter(workspace, NodeGraph::NodeKind::OverlayOutput, "enabled", 0) != 0;
        if (OverlayUI::CheckboxRow("Show detection boxes on screen", &showBoxes))
        {
            std::string firstMessage, legacyMessage;
            const bool modern = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::OverlayOutput), "enabled", showBoxes ? 1.0 : 0.0, firstMessage);
            const bool legacy = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RenderOverlay), "enabled", showBoxes ? 1.0 : 0.0, legacyMessage);
            report(modern || legacy, modern ? legacyMessage : firstMessage);
        }
        bool weaponAuto = config.weapon_auto_recognize;
        if (OverlayUI::CheckboxRow("Auto-recognize weapon from HUD icon", &weaponAuto))
        {
            config.weapon_auto_recognize = weaponAuto;
            OverlayConfig_MarkDirty();
        }
        int confidencePct = static_cast<int>(std::lround(std::clamp(config.weapon_confidence_threshold, 0.5f, 1.0f) * 100.0f));
        if (OverlayUI::SliderIntRow("Weapon recognition confidence|%", &confidencePct, 50, 100))
        {
            config.weapon_confidence_threshold = static_cast<float>(confidencePct) / 100.0f;
            OverlayConfig_MarkDirty();
        }
        OverlayUI::EndSection();
    };

    const auto drawWeapon = [&]()
    {
        const int detectedClass = g_weapon_class_detected.load();
        const int detectedPct = g_weapon_confidence_pct.load();
        const int hudMarginPct = g_weapon_hud_margin_pct.load();
        const char* hudCode = g_weapon_hud_code.load();
        std::string hudMeta;
        bool hudWarn = false;
        if (hudCode && *hudCode && detectedClass >= 0 && detectedClass < 4)
        {
            const char* classNames[] = { SunZh::Zh("Auto rifle"), SunZh::Zh("DMR"), SunZh::Zh("Bolt-action"), SunZh::Zh("Other") };
            hudMeta = std::string(hudCode) + "  " + classNames[detectedClass] + "  " + std::to_string(detectedPct) + "%  margin " + std::to_string(hudMarginPct) + "%";
        }
        else hudMeta = SunZh::Zh("HUD weapon read: not recognized");
        OverlayUI::BeginSectionEx("Weapon & scope", hudMeta.c_str(), OverlayUI::Glyph::Scope, "##weapon_scope", hudWarn, colW);
        int weaponProfile = std::clamp(config.weapon_profile, 0, 4);
        const char* weaponProfiles[] = { SunZh::Zh("Auto"), SunZh::Zh("Auto rifle"), SunZh::Zh("DMR"), SunZh::Zh("Bolt-action"), SunZh::Zh("Other") };
        if (OverlayUI::ComboRow("Weapon profile", &weaponProfile, weaponProfiles, 5))
        {
            config.weapon_profile = weaponProfile;
            OverlayConfig_MarkDirty();
        }
        int scopeIndex = std::clamp(config.scope_profile, 1, 6) - 1;
        const char* scopeItems[] = { SunZh::Zh("1x (red dot/holo)"), "2x", "3x", "4x", "6x", "8x" };
        if (OverlayUI::ComboRow("Scope profile (match the scope in use)", &scopeIndex, scopeItems, 6))
        {
            config.scope_profile = scopeIndex + 1;
            OverlayConfig_MarkDirty();
        }
        OverlayUI::EndSection();
    };

    const auto drawMagnification = [&]()
    {
        OverlayUI::BeginSectionEx("Magnification & weapon multipliers", "MAGNIFICATION", OverlayUI::Glyph::Layers, "##magnification", false, colW);
        float s2 = std::clamp(config.scope_recoil_2x, 0.0f, 10.0f), s3 = std::clamp(config.scope_recoil_3x, 0.0f, 10.0f);
        if (OverlayUI::DualSliderFloatRow("2x scope recoil multiplier", &s2, 0.0f, 10.0f, "%.2f", "3x scope recoil multiplier", &s3, 0.0f, 10.0f, "%.2f"))
        {
            config.scope_recoil_2x = s2; config.scope_recoil_3x = s3; OverlayConfig_MarkDirty();
        }
        float s4 = std::clamp(config.scope_recoil_4x, 0.0f, 10.0f), s6 = std::clamp(config.scope_recoil_6x, 0.0f, 10.0f);
        if (OverlayUI::DualSliderFloatRow("4x scope recoil multiplier", &s4, 0.0f, 10.0f, "%.2f", "6x scope recoil multiplier", &s6, 0.0f, 10.0f, "%.2f"))
        {
            config.scope_recoil_4x = s4; config.scope_recoil_6x = s6; OverlayConfig_MarkDirty();
        }
        float s8 = std::clamp(config.scope_recoil_8x, 0.0f, 10.0f);
        if (OverlayUI::SliderFloatRow("8x scope recoil multiplier", &s8, 0.0f, 10.0f, "%.2f", "##value"))
        {
            config.scope_recoil_8x = s8; OverlayConfig_MarkDirty();
        }
        float dmrRecoil = std::clamp(config.weapon_recoil_dmr, 0.0f, 5.0f), boltRecoil = std::clamp(config.weapon_recoil_bolt, 0.0f, 5.0f);
        if (OverlayUI::DualSliderFloatRow("DMR recoil multiplier", &dmrRecoil, 0.0f, 5.0f, "%.2f", "Bolt-action recoil multiplier", &boltRecoil, 0.0f, 5.0f, "%.2f"))
        {
            config.weapon_recoil_dmr = dmrRecoil; config.weapon_recoil_bolt = boltRecoil; OverlayConfig_MarkDirty();
        }
        float dmrAim = std::clamp(config.aim_speed_dmr_multiplier, 0.2f, 3.0f), boltAim = std::clamp(config.aim_speed_bolt_multiplier, 0.2f, 3.0f);
        if (OverlayUI::DualSliderFloatRow("DMR aim speed multiplier", &dmrAim, 0.2f, 3.0f, "%.2f", "Bolt-action aim speed multiplier", &boltAim, 0.2f, 3.0f, "%.2f"))
        {
            config.aim_speed_dmr_multiplier = dmrAim; config.aim_speed_bolt_multiplier = boltAim; OverlayConfig_MarkDirty();
        }
        OverlayUI::EndSection();
    };

    const auto drawAutoShoot = [&]()
    {
        OverlayUI::BeginSectionEx("Auto shoot & trigger buttons", "TRIGGER", OverlayUI::Glyph::Trigger, "##auto_shoot", false, colW);
        bool autoShoot = SimpleParameter(workspace, NodeGraph::NodeKind::AutoShootEnabled, "enabled", 0) != 0;
        if (OverlayUI::CheckboxRow("Enable auto shoot", &autoShoot))
        {
            std::string message;
            report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoShootEnabled), "enabled", autoShoot ? 1.0 : 0.0, message), message);
        }
        if (!key_names.empty() && key_names.size() == key_names_cstrs.size())
        {
            std::vector<const char*> keyNamesZh;
            keyNamesZh.reserve(key_names.size());
            for (const auto& keyName : key_names) keyNamesZh.push_back(SunZh::Zh(keyName.c_str()));
            const int noneKey = static_cast<int>(std::find(key_names.begin(), key_names.end(), std::string("None")) - key_names.begin());
            const auto bindingIndex = [noneKey](const std::vector<std::string>& bindings)
            {
                for (const auto& binding : bindings)
                {
                    const auto found = std::find(key_names.begin(), key_names.end(), binding);
                    if (found != key_names.end() && *found != "None") return static_cast<int>(found - key_names.begin());
                }
                return noneKey < static_cast<int>(key_names.size()) ? noneKey : 0;
            };
            int aimKey = bindingIndex(config.button_targeting);
            if (OverlayUI::ComboRow("Aim trigger button", &aimKey, keyNamesZh.data(), static_cast<int>(keyNamesZh.size())))
            {
                config.button_targeting = { key_names[aimKey] };
                OverlayConfig_MarkDirty();
            }
            int zoomKey = bindingIndex(config.button_zoom);
            if (OverlayUI::ComboRow("Recoil trigger - zoom/ADS button", &zoomKey, keyNamesZh.data(), static_cast<int>(keyNamesZh.size())))
            {
                config.button_zoom = { key_names[zoomKey] };
                OverlayConfig_MarkDirty();
            }
            int shootKey = bindingIndex(config.button_shoot);
            if (OverlayUI::ComboRow("Recoil trigger - fire button", &shootKey, keyNamesZh.data(), static_cast<int>(keyNamesZh.size())))
            {
                config.button_shoot = { key_names[shootKey] };
                OverlayConfig_MarkDirty();
            }
        }
        OverlayUI::EndSection();
    };

    const auto drawDetectionArea = [&]()
    {
        OverlayUI::BeginSectionEx("Person detection area", "05 / DETECTION AREA", OverlayUI::Glyph::Scan, "##detection_area", false, colW);
        static bool areaDirty = false;
        static int areaDraft = 320;
        if (!areaDirty)
            areaDraft = static_cast<int>(std::lround(std::clamp(
                SimpleParameter(workspace, NodeGraph::NodeKind::CaptureSource, "detection_resolution", config.detection_resolution), 240.0, 1280.0)));
        bool finished = false;
        const bool changed = OverlayUI::SliderIntRow("Detection area size|px", &areaDraft, 240, 1280, "%d", "##value", &finished);
        if (changed) areaDirty = true;
        if (finished && areaDirty)
        {
            std::string message;
            const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::CaptureSource), "detection_resolution", static_cast<double>(areaDraft), message);
            report(ok, message);
            if (ok) areaDirty = false;
        }
        OverlayUI::TextRow(SunZh::Zh("Centered square capture area. Larger = sees more of the screen, but targets get smaller. Default 320; try 480–960."), OverlayTheme::Muted, 42.0f);
        OverlayUI::EndSection();
    };

    if (singleColumn)
    {
        drawAim();
        drawTracking();
        drawDetectionArea();
        drawRecoil();
        drawRecognition();
        drawWeapon();
        drawAmmo();
        drawMagnification();
        drawDisplay();
        drawSafety();
        drawAutoShoot();
    }
    else
    {
        ImGui::BeginGroup();
        drawAim();
        drawTracking();
        drawDetectionArea();
        drawAmmo();
        drawDisplay();
        drawSafety();
        ImGui::EndGroup();
        ImGui::SameLine(0.0f, gap);
        ImGui::BeginGroup();
        drawRecoil();
        drawRecognition();
        drawWeapon();
        drawMagnification();
        drawAutoShoot();
        ImGui::EndGroup();
    }

    ImGui::EndChild();
}
