#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

#include "imgui/imgui.h"
#include "config.h"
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
extern std::atomic<int> g_scope_auto_4x_active;
extern std::atomic<int> g_scope_auto_confidence_pct;
extern std::vector<std::string> key_names;
extern std::vector<const char*> key_names_cstrs;
void Overlay_SetOpacity(int opacity255);
void Overlay_ApplyCaptureExclusion();
void Overlay_RecoverConsole();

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

}

void draw_simple_settings()
{
    const auto workspace = NodeGraph::service().workspace();
    const auto kind = [](NodeGraph::NodeKind value) { return static_cast<int>(value); };
    static std::string error;
    static double savedAt = -100.0;
    static bool speedDirty=false,missedDirty=false,lookaheadDirty=false,recoilDirty=false,confidenceDirty=false;
    static bool bodyOffsetDirty=false,headOffsetDirty=false;
    static float speedDraft=0.02f,lookaheadDraft=0.02f,recoilDraft=1.0f,confidenceDraft=0.90f;
    static float bodyOffsetDraft=0.15f,headOffsetDraft=0.05f;
    static int missedDraft=2;
    static auto seenRevision = NodeGraph::service().revision();
    if (NodeGraph::service().revision() != seenRevision)
    {
        // F4, undo/redo, or another editor can replace the workspace while a
        // slider draft is still dirty. Drop stale drafts instead of later
        // overwriting the freshly loaded values.
        seenRevision = NodeGraph::service().revision();
        speedDirty=missedDirty=lookaheadDirty=recoilDirty=confidenceDirty=false;
        bodyOffsetDirty=headOffsetDirty=false;
        savedAt = -100.0;
    }

    if (!error.empty())
    {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.42f, 1.0f), "%s%s", SunZh::Zh("Value update failed: "), error.c_str());
        ImGui::PopTextWrapPos();
    }

    const auto report = [&](bool ok, const std::string& message)
    {
        savedAt = -100.0;
        if (ok) error.clear();
        else error = message.empty() ? SunZh::Zh("No matching node found. Run Quick Start / F4 reload first.") : message;
    };

    SimpleSection("Aim assist");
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
    const char* aimParts[] = {
        SunZh::Zh("Body only (optional)"),
        SunZh::Zh("Head only"),
        SunZh::Zh("Head preferred (v0.18.4 baseline)"),
        SunZh::Zh("Both classes (no preference)")
    };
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

    if (!speedDirty) speedDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::SpeedCurve, "max_speed", 0.02), 0.01, 0.5));
    bool speedFinished = false;
    const bool speedChanged = OverlayUI::SliderFloatRow("Aim speed (per-frame correction ratio)", &speedDraft, 0.01f, 0.5f, "%.2f", "##value", &speedFinished);
    if (speedChanged) speedDirty = true;
    if (speedFinished && speedDirty)
    {
        std::string message;
        const bool ok = NodeEditor_SimpleSetNumberPair(-1, kind(NodeGraph::NodeKind::SpeedCurve), "min_speed", speedDraft, "max_speed", speedDraft, message);
        report(ok, message);
        if (ok) speedDirty = false;
    }

    int deadzone = std::clamp(config.aim_deadzone_px, 1, 50);
    if (OverlayUI::SliderIntRow("Aim dead zone (px)", &deadzone, 1, 50))
    {
        config.aim_deadzone_px = deadzone;
        OverlayConfig_MarkDirty();
    }
    float aimSpeedX = std::clamp(config.aim_speed_x_multiplier, 0.2f, 3.0f);
    if (OverlayUI::SliderFloatRow("Aim speed left/right multiplier", &aimSpeedX, 0.2f, 3.0f, "%.2f", "##value"))
    {
        config.aim_speed_x_multiplier = aimSpeedX;
        OverlayConfig_MarkDirty();
    }
    float aimSpeedY = std::clamp(config.aim_speed_y_multiplier, 0.2f, 3.0f);
    if (OverlayUI::SliderFloatRow("Aim speed up/down multiplier", &aimSpeedY, 0.2f, 3.0f, "%.2f", "##value"))
    {
        config.aim_speed_y_multiplier = aimSpeedY;
        OverlayConfig_MarkDirty();
    }

    if (!bodyOffsetDirty) bodyOffsetDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::TargetAnchor, "body_y_offset", config.body_y_offset), 0.0, 1.0));
    bool bodyOffsetFinished = false;
    const bool bodyOffsetChanged = OverlayUI::SliderFloatRow("Body aim-point Y offset", &bodyOffsetDraft, 0.0f, 1.0f, "%.2f", "##value", &bodyOffsetFinished);
    if (bodyOffsetChanged) bodyOffsetDirty = true;
    if (bodyOffsetFinished && bodyOffsetDirty)
    {
        std::string message;
        const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TargetAnchor), "body_y_offset", bodyOffsetDraft, message);
        report(ok, message);
        if (ok) bodyOffsetDirty = false;
    }
    if (!headOffsetDirty) headOffsetDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::TargetAnchor, "head_y_offset", config.head_y_offset), 0.0, 1.0));
    bool headOffsetFinished = false;
    const bool headOffsetChanged = OverlayUI::SliderFloatRow("Head aim-point Y offset", &headOffsetDraft, 0.0f, 1.0f, "%.2f", "##value", &headOffsetFinished);
    if (headOffsetChanged) headOffsetDirty = true;
    if (headOffsetFinished && headOffsetDirty)
    {
        std::string message;
        const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TargetAnchor), "head_y_offset", headOffsetDraft, message);
        report(ok, message);
        if (ok) headOffsetDirty = false;
    }

    bool lockTarget = SimpleInputBool(workspace, NodeGraph::NodeKind::TrackDetections, 1, true);
    if (OverlayUI::CheckboxRow("Lock current target", &lockTarget))
    {
        std::string message;
        report(NodeEditor_SimpleSetInput(-1, kind(NodeGraph::NodeKind::TrackDetections), 1, lockTarget ? 1.0 : 0.0, message), message);
    }

    if (!missedDirty) missedDraft = static_cast<int>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::TrackDetections, "max_missed_frames", 2), 1.0, 30.0));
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

    if (!lookaheadDirty) lookaheadDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::PredictionTime, "lookahead", 0.02), 0.0, 0.1));
    bool lookaheadFinished = false;
    const bool lookaheadChanged = OverlayUI::SliderFloatRow("Prediction lookahead (seconds)", &lookaheadDraft, 0.0f, 0.1f, "%.2f", "##value", &lookaheadFinished);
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

    SimpleSection("Recoil");
    bool recoilEnabled = SimpleParameter(workspace, NodeGraph::NodeKind::RecoilEnabled, "enabled", 0) != 0;
    if (OverlayUI::CheckboxRow("Enable recoil compensation", &recoilEnabled))
    {
        std::string message;
        report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilEnabled), "enabled", recoilEnabled ? 1.0 : 0.0, message), message);
    }
    if (!recoilDirty) recoilDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::RecoilStrength, "strength", 1.0), 0.0, 50.0));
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
    float recoilHold = std::clamp(config.recoil_target_hold_sec, 0.0f, 10.0f);
    if (OverlayUI::SliderFloatRow("Recoil hold after target loss (seconds)", &recoilHold, 0.0f, 10.0f, "%.1f", "##value"))
    {
        config.recoil_target_hold_sec = recoilHold;
        OverlayConfig_MarkDirty();
    }

    SimpleSection("Recognition");
    if (!confidenceDirty) confidenceDraft = static_cast<float>(std::clamp(SimpleParameter(workspace, NodeGraph::NodeKind::FilterConfidence, "threshold", 0.90), 0.05, 0.95));
    bool confidenceFinished = false;
    const bool confidenceChanged = OverlayUI::SliderFloatRow("Confidence threshold", &confidenceDraft, 0.05f, 0.95f, "%.2f", "##value", &confidenceFinished);
    if (confidenceChanged) confidenceDirty = true;
    if (confidenceFinished && confidenceDirty)
    {
        std::string message;
        const bool ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterConfidence), "threshold", confidenceDraft, message);
        report(ok, message);
        if (ok) confidenceDirty = false;
    }

    bool showBoxes = SimpleParameter(workspace, NodeGraph::NodeKind::OverlayOutput, "enabled", 0) != 0;
    if (OverlayUI::CheckboxRow("Show detection boxes on screen", &showBoxes))
    {
        std::string firstMessage, legacyMessage;
        const bool modern = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::OverlayOutput), "enabled", showBoxes ? 1.0 : 0.0, firstMessage);
        const bool legacy = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RenderOverlay), "enabled", showBoxes ? 1.0 : 0.0, legacyMessage);
        report(modern || legacy, modern ? legacyMessage : firstMessage);
    }

    SimpleSection("Weapon & scope");
    bool weaponAuto = config.weapon_auto_recognize;
    if (OverlayUI::CheckboxRow("Auto-recognize weapon from HUD icon", &weaponAuto))
    {
        config.weapon_auto_recognize = weaponAuto;
        OverlayConfig_MarkDirty();
    }
    int weaponProfile = std::clamp(config.weapon_profile, 0, 4);
    const char* weaponProfiles[] = {SunZh::Zh("Auto"), SunZh::Zh("Auto rifle"), SunZh::Zh("DMR"), SunZh::Zh("Bolt-action"), SunZh::Zh("Other")};
    if (OverlayUI::ComboRow("Weapon profile", &weaponProfile, weaponProfiles, 5))
    {
        config.weapon_profile = weaponProfile;
        OverlayConfig_MarkDirty();
    }
    int scopeIndex = std::clamp(config.scope_profile, 1, 6) - 1;
    const char* scopeItems[] = {SunZh::Zh("1x (red dot/holo)"), "2x", "3x", "4x", "6x", "8x"};
    if (OverlayUI::ComboRow("Scope profile (manual; 4x can auto)", &scopeIndex, scopeItems, 6))
    {
        config.scope_profile = scopeIndex + 1;
        OverlayConfig_MarkDirty();
    }
    bool scopeAuto4x = config.scope_auto_4x_enabled;
    if (OverlayUI::CheckboxRow("Auto-detect 4x scope during ADS", &scopeAuto4x))
    {
        config.scope_auto_4x_enabled = scopeAuto4x;
        OverlayConfig_MarkDirty();
    }
    int scopeConfidencePct = static_cast<int>(std::lround(std::clamp(config.scope_auto_4x_confidence, 0.5f, 0.999f) * 100.0f));
    if (OverlayUI::SliderIntRow("Scope auto confidence (%)", &scopeConfidencePct, 50, 99))
    {
        config.scope_auto_4x_confidence = static_cast<float>(scopeConfidencePct) / 100.0f;
        OverlayConfig_MarkDirty();
    }
    if (!config.scope_auto_4x_enabled)
        ImGui::TextDisabled("%s", SunZh::Zh("Scope auto: off"));
    else if (g_scope_auto_4x_active.load())
        ImGui::TextDisabled("%s (%d%%)", SunZh::Zh("Scope auto: 4x detected"), g_scope_auto_confidence_pct.load());
    else if (g_scope_auto_confidence_pct.load() > 0)
        ImGui::TextDisabled("%s (%d%%)", SunZh::Zh("Scope auto: waiting for 4x"), g_scope_auto_confidence_pct.load());
    else
        ImGui::TextDisabled("%s", SunZh::Zh("Scope auto: waiting for 4x"));
    ImGui::TextDisabled("%s", SunZh::Zh("3x and other scopes use the manual Scope profile."));
    int confidencePct = static_cast<int>(std::lround(std::clamp(config.weapon_confidence_threshold, 0.5f, 1.0f) * 100.0f));
    if (OverlayUI::SliderIntRow("Weapon recognition confidence (%)", &confidencePct, 50, 100))
    {
        config.weapon_confidence_threshold = static_cast<float>(confidencePct) / 100.0f;
        OverlayConfig_MarkDirty();
    }
    const int detectedClass = g_weapon_class_detected.load();
    const int detectedPct = g_weapon_confidence_pct.load();
    if (detectedClass >= 0 && detectedClass < 4)
    {
        const char* classNames[] = {SunZh::Zh("Auto rifle"), SunZh::Zh("DMR"), SunZh::Zh("Bolt-action"), SunZh::Zh("Other")};
        ImGui::TextDisabled("%s: %s  %d%%", SunZh::Zh("HUD weapon read"), classNames[detectedClass], detectedPct);
    }
    else
        ImGui::TextDisabled("%s", SunZh::Zh("HUD weapon read: not recognized"));
    float scope2x = std::clamp(config.scope_recoil_2x, 0.0f, 10.0f);
    if (OverlayUI::SliderFloatRow("2x scope recoil multiplier", &scope2x, 0.0f, 10.0f, "%.2f", "##value"))
    {
        config.scope_recoil_2x = scope2x;
        OverlayConfig_MarkDirty();
    }
    float scope3x = std::clamp(config.scope_recoil_3x, 0.0f, 10.0f);
    if (OverlayUI::SliderFloatRow("3x scope recoil multiplier", &scope3x, 0.0f, 10.0f, "%.2f", "##value"))
    {
        config.scope_recoil_3x = scope3x;
        OverlayConfig_MarkDirty();
    }
    float scope4x = std::clamp(config.scope_recoil_4x, 0.0f, 10.0f);
    if (OverlayUI::SliderFloatRow("4x scope recoil multiplier", &scope4x, 0.0f, 10.0f, "%.2f", "##value"))
    {
        config.scope_recoil_4x = scope4x;
        OverlayConfig_MarkDirty();
    }
    float scope6x = std::clamp(config.scope_recoil_6x, 0.0f, 10.0f);
    if (OverlayUI::SliderFloatRow("6x scope recoil multiplier", &scope6x, 0.0f, 10.0f, "%.2f", "##value"))
    {
        config.scope_recoil_6x = scope6x;
        OverlayConfig_MarkDirty();
    }
    float scope8x = std::clamp(config.scope_recoil_8x, 0.0f, 10.0f);
    if (OverlayUI::SliderFloatRow("8x scope recoil multiplier", &scope8x, 0.0f, 10.0f, "%.2f", "##value"))
    {
        config.scope_recoil_8x = scope8x;
        OverlayConfig_MarkDirty();
    }
    float dmrRecoil = std::clamp(config.weapon_recoil_dmr, 0.0f, 5.0f);
    if (OverlayUI::SliderFloatRow("DMR recoil multiplier", &dmrRecoil, 0.0f, 5.0f, "%.2f", "##value"))
    {
        config.weapon_recoil_dmr = dmrRecoil;
        OverlayConfig_MarkDirty();
    }
    float boltRecoil = std::clamp(config.weapon_recoil_bolt, 0.0f, 5.0f);
    if (OverlayUI::SliderFloatRow("Bolt-action recoil multiplier", &boltRecoil, 0.0f, 5.0f, "%.2f", "##value"))
    {
        config.weapon_recoil_bolt = boltRecoil;
        OverlayConfig_MarkDirty();
    }
    float dmrAim = std::clamp(config.aim_speed_dmr_multiplier, 0.2f, 3.0f);
    if (OverlayUI::SliderFloatRow("DMR aim speed multiplier", &dmrAim, 0.2f, 3.0f, "%.2f", "##value"))
    {
        config.aim_speed_dmr_multiplier = dmrAim;
        OverlayConfig_MarkDirty();
    }
    float boltAim = std::clamp(config.aim_speed_bolt_multiplier, 0.2f, 3.0f);
    if (OverlayUI::SliderFloatRow("Bolt-action aim speed multiplier", &boltAim, 0.2f, 3.0f, "%.2f", "##value"))
    {
        config.aim_speed_bolt_multiplier = boltAim;
        OverlayConfig_MarkDirty();
    }

    SimpleSection("Ammo guard");
    bool ammoGuard = config.ammo_guard_enabled;
    if (OverlayUI::CheckboxRow("Pause aim + recoil when the magazine is empty (screen HUD)", &ammoGuard))
    {
        config.ammo_guard_enabled = ammoGuard;
        OverlayConfig_MarkDirty();
    }

    SimpleSection("Display");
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

    SimpleSection("Safety");
    bool foregroundOnly = config.safety_foreground_only;
    if (OverlayUI::CheckboxRow("Only output when PUBG is the foreground game", &foregroundOnly))
    {
        config.safety_foreground_only = foregroundOnly;
        OverlayConfig_MarkDirty();
    }
    if (OverlayUI::ButtonRow("Recover console", "Recover now (also recenter)", "##recover_console"))
        Overlay_RecoverConsole();
    const std::string recoveryKeys = config.joinStrings(config.button_restore_overlay, " + ");
    ImGui::TextDisabled("%s: %s", SunZh::Zh("Console recovery key"), recoveryKeys.c_str());
    if (detectionBuffer.isPaused())
    {
        ImGui::TextColored(ImVec4(1.0f, 0.58f, 0.36f, 1.0f), "%s", SunZh::Zh("Paused: aim/recoil output is off. Press F3 to resume."));
        if (OverlayUI::ButtonRow("Paused", "Resume output", "##resume_output"))
            detectionBuffer.setPaused(false);
    }

    SimpleSection("Auto shoot");
    bool autoShoot = SimpleParameter(workspace, NodeGraph::NodeKind::AutoShootEnabled, "enabled", 0) != 0;
    if (OverlayUI::CheckboxRow("Enable auto shoot", &autoShoot))
    {
        std::string message;
        report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoShootEnabled), "enabled", autoShoot ? 1.0 : 0.0, message), message);
    }

    SimpleSection("Trigger buttons");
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

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.26f, 0.15f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.42f, 0.34f, 0.19f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.53f, 0.42f, 0.23f, 1.0f));
    if (ImGui::Button(SunZh::Zh("Restore the working v0.18.4 PUBG baseline"), ImVec2(-1.0f, 0.0f)))
    {
        std::string message;
        bool ok = NodeEditor_SimpleSetNumberPair(-1, kind(NodeGraph::NodeKind::SpeedCurve), "min_speed", 0.02, "max_speed", 0.02, message);
        if (ok) ok = NodeEditor_SimpleSetInput(-1, kind(NodeGraph::NodeKind::TrackDetections), 1, 1.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::TrackDetections), "max_missed_frames", 2.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PredictionTime), "lookahead", 0.02, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::MotionEstimate), "kalman_enabled", 1.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterConfidence), "threshold", 0.90, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilEnabled), "enabled", 1.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RecoilStrength), "strength", 1.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoAimEnabled), "enabled", 0.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::AutoShootEnabled), "enabled", 0.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterClasses), "class_a", config.class_player, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterClasses), "class_b", config.class_head, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::FilterClasses), "class_b_enabled", 1.0, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PreferClass), "class_id", config.class_head, message);
        if (ok) ok = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::PreferClass), "enabled", 1.0, message);
        report(ok, message);
        if (ok) { speedDirty=missedDirty=lookaheadDirty=recoilDirty=confidenceDirty=false; }
    }
    ImGui::PopStyleColor(3);
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.27f, 0.55f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.34f, 0.66f, 0.31f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.43f, 0.19f, 1.0f));
    if (ImGui::Button(SunZh::Zh("Apply & Save configuration"), ImVec2(-1.0f, 0.0f)))
    {
        std::string saveError;
        const bool graphsSaved = NodeEditor_SaveNow(saveError);
        if (graphsSaved && OverlayConfig_SaveNow())
        {
            savedAt = ImGui::GetTime();
            error.clear();
        }
        else if (graphsSaved)
        {
            error = SunZh::Zh("Could not save config.ini. Check that the file is not read-only and try Apply & Save again.");
        }
        else
        {
            error = saveError;
        }
    }
    ImGui::PopStyleColor(3);
    if (ImGui::GetTime() - savedAt < 4.0)
        ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.55f, 1.0f), "%s", SunZh::Zh("Saved. This configuration will be loaded at next launch."));
}
