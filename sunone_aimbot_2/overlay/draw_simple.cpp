#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include <algorithm>
#include <string>
#include <vector>

#include "imgui/imgui.h"
#include "config.h"
#include "overlay/node_editor.h"
#include "overlay/config_dirty.h"
#include "overlay/ui_sections.h"
#include "nodes/node_graph.h"
#include "zh_cn.h"

extern Config config;
extern std::vector<std::string> key_names;
extern std::vector<const char*> key_names_cstrs;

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
    static float speedDraft=0.02f,lookaheadDraft=0.02f,recoilDraft=1.0f,confidenceDraft=0.90f;
    static int missedDraft=2;
    static auto seenRevision = NodeGraph::service().revision();
    if (NodeGraph::service().revision() != seenRevision)
    {
        // F4, undo/redo, or another editor can replace the workspace while a
        // slider draft is still dirty. Drop stale drafts instead of later
        // overwriting the freshly loaded values.
        seenRevision = NodeGraph::service().revision();
        speedDirty=missedDirty=lookaheadDirty=recoilDirty=confidenceDirty=false;
        savedAt = -100.0;
    }

    ImGui::TextColored(ImVec4(0.95f, 0.69f, 0.26f, 1.0f), "%s", SunZh::Zh("PUBG parameter panel"));
    ImGui::SameLine();
    ImGui::TextDisabled("v0.18.11  %s", SunZh::Zh("Chinese simplified"));
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.49f, 0.82f, 0.42f, 1.0f), "%s", SunZh::Zh("● Loaded"));
    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.55f, 0.44f, 0.26f, 0.65f));
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", SunZh::Zh("Changes are saved automatically. No node graphs needed."));
    ImGui::PopTextWrapPos();
    if (!error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.42f, 1.0f), "%s%s", SunZh::Zh("Value update failed: "), error.c_str());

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
    ImGui::TextDisabled("%s", SunZh::Zh("Off = hold Right Mouse Button to aim"));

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
    ImGui::TextDisabled("%s", SunZh::Zh("If head/body detection switching bothers you, try Body only."));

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
    ImGui::TextDisabled("%s", SunZh::Zh("Keep 0.02-0.05 for stable aim. Higher values can overshoot and shake."));

    bool lockTarget = SimpleInputBool(workspace, NodeGraph::NodeKind::TrackDetections, 1, true);
    if (OverlayUI::CheckboxRow("Lock current target", &lockTarget))
    {
        std::string message;
        report(NodeEditor_SimpleSetInput(-1, kind(NodeGraph::NodeKind::TrackDetections), 1, lockTarget ? 1.0 : 0.0, message), message);
    }
    ImGui::TextDisabled("%s", SunZh::Zh("Prevents switching to another target while holding the aim button."));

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
    ImGui::TextDisabled("%s", SunZh::Zh("How many detection frames a target may be missed before switching."));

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
    ImGui::TextDisabled("%s", SunZh::Zh("Baseline is 0.02. Try 0.01-0.03; large values make moving targets overshoot."));

    bool smoothing = SimpleParameter(workspace, NodeGraph::NodeKind::MotionEstimate, "kalman_enabled", 1) != 0;
    if (OverlayUI::CheckboxRow("Kalman smoothing", &smoothing))
    {
        std::string message;
        report(NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::MotionEstimate), "kalman_enabled", smoothing ? 1.0 : 0.0, message), message);
    }
    ImGui::TextDisabled("%s", SunZh::Zh("Reduces jitter from unstable detection boxes. Recommended ON."));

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
    ImGui::TextDisabled("%s", SunZh::Zh("Lower = more detections (but more false positives)."));

    bool showBoxes = SimpleParameter(workspace, NodeGraph::NodeKind::OverlayOutput, "enabled", 0) != 0;
    if (OverlayUI::CheckboxRow("Show detection boxes on screen", &showBoxes))
    {
        std::string firstMessage, legacyMessage;
        const bool modern = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::OverlayOutput), "enabled", showBoxes ? 1.0 : 0.0, firstMessage);
        const bool legacy = NodeEditor_SimpleSetNumber(-1, kind(NodeGraph::NodeKind::RenderOverlay), "enabled", showBoxes ? 1.0 : 0.0, legacyMessage);
        report(modern || legacy, modern ? legacyMessage : firstMessage);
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
        ImGui::TextDisabled("%s", SunZh::Zh("Hold Aim button to aim. Recoil needs both Recoil trigger buttons held."));
        ImGui::TextDisabled("%s", SunZh::Zh("For full multi-key binding use Hotkeys tab."));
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
    ImGui::TextWrapped("%s", SunZh::Zh("Baseline = your working v0.18.4 values: aim speed 0.02, missed 2, lookahead 0.02, confidence 0.90, recoil ON + strength 1.0, Kalman ON, Lock ON, head preferred, always-on aim and auto shoot OFF."));
    ImGui::TextDisabled("%s", SunZh::Zh("Try small single changes: speed 0.015 / 0.025, missed 3 / 5, lookahead 0.01 / 0.03, confidence 0.85 / 0.92, recoil 0.8 / 1.2."));
    ImGui::TextDisabled("%s", SunZh::Zh("Change one value at a time with the sliders above. Changes apply immediately."));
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
    ImGui::TextDisabled("%s", SunZh::Zh("Changes are already applied live. Saving writes config.ini and node_graphs.ini beside ai.exe."));
}
