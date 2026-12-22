#define WIN32_LEAN_AND_MEAN
#define _WINSOCKAPI_
#include <winsock2.h>
#include <Windows.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>

#include "imgui/imgui.h"
#include "sunone_aimbot_2.h"
#include "overlay.h"
#include "overlay/config_dirty.h"
#include "overlay/ui_sections.h"
#include "nodes/node_graph.h"

void draw_overlay()
{
    constexpr int kMinReadableOpacity = 252;

    if (OverlayUI::BeginSection("Visual", "overlay_section_visual"))
    {
        {
            const auto row = OverlayUI::BeginSettingRow("Overlay Opacity");
            int prev_opacity = config.overlay_opacity;
            if (ImGui::SliderInt("##overlay_opacity_slider", &config.overlay_opacity, kMinReadableOpacity, 255))
            {
                if (config.overlay_opacity < kMinReadableOpacity) config.overlay_opacity = kMinReadableOpacity;
                if (config.overlay_opacity > 255) config.overlay_opacity = 255;

                Overlay_SetOpacity(config.overlay_opacity);

                if (config.overlay_opacity != prev_opacity)
                    OverlayConfig_MarkDirty();
            }
            OverlayUI::EndSettingRow(row);
        }

        float ui_scale = std::clamp(config.overlay_ui_scale, 0.85f, 1.35f);
        if (ui_scale != config.overlay_ui_scale)
            config.overlay_ui_scale = ui_scale;

        {
            const auto row = OverlayUI::BeginSettingRow("UI Fine Scale");
            if (ImGui::SliderFloat("##overlay_ui_scale_slider", &ui_scale, 0.85f, 1.35f, "%.2f"))
            {
                config.overlay_ui_scale = ui_scale;
                OverlayConfig_MarkDirty();
            }
            OverlayUI::EndSettingRow(row);
        }

        {
            const auto row = OverlayUI::BeginSettingRow("Hide Overlays From Recording");
            if (ImGui::Checkbox("##hide_overlay_from_recording", &config.overlay_exclude_from_capture))
            {
                Overlay_ApplyCaptureExclusion();
                OverlayConfig_MarkDirty();
            }
            OverlayUI::EndSettingRow(row);
        }

        OverlayUI::EndSection();
    }
}

namespace
{
void GuideNote(const char* text)
{
    ImGui::Bullet();
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextWrapped("%s", SunZh::Zh(text));
    ImGui::PopTextWrapPos();
}

void GuideStatus(const char* label, const char* value, bool okay)
{
    ImGui::Text("%s: %s", SunZh::Zh(label), value);
    if (!okay)
    {
        ImGui::SameLine();
        ImGui::TextColored(OverlayTheme::ToVec4(OverlayTheme::Error), "%s", SunZh::Zh("check this"));
    }
}
}

void draw_guide()
{
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(OverlayTheme::ToVec4(OverlayTheme::Accent), "%s", SunZh::Zh("Quick Start (read first)"));
    ImGui::TextWrapped("%s", SunZh::Zh("Defaults: hold Right Mouse Button to aim. Recoil is ON; detection boxes are OFF by default (toggle them in Recognition). Auto Shoot is OFF."));
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    ImGui::TextUnformatted(SunZh::Zh("Status at a glance"));

    std::error_code ec;
    std::filesystem::path modelPath = std::filesystem::u8path(config.ai_model);
    bool modelFound = !modelPath.empty() && std::filesystem::exists(modelPath, ec);
    if (!modelFound && !modelPath.empty())
        modelFound = std::filesystem::exists(std::filesystem::path("models") / modelPath, ec);
    const std::string modelLabel = config.ai_model + "  (" + SunZh::Zh(modelFound ? "found" : "missing") + ")";
    GuideStatus("Model file", modelLabel.c_str(), modelFound);
    GuideStatus("Input method", config.input_method.c_str(), true);

    bool aimSwitchSeen = false;
    bool aimSwitchOn = false;
    bool recoilSwitchSeen = false;
    bool recoilSwitchOn = false;
    const auto guideWorkspace = NodeGraph::service().workspace();
    for (const auto& graph : guideWorkspace.graphs)
    {
        if (!graph.enabled)
            continue;
        for (const auto& node : graph.nodes)
        {
            if (node.kind == NodeGraph::NodeKind::AutoAimEnabled)
            {
                aimSwitchSeen = true;
                aimSwitchOn = aimSwitchOn || NodeGraph::parameter(node, "enabled") != 0.0;
            }
            else if (node.kind == NodeGraph::NodeKind::RecoilEnabled)
            {
                recoilSwitchSeen = true;
                recoilSwitchOn = recoilSwitchOn || NodeGraph::parameter(node, "enabled") != 0.0;
            }
        }
    }
    GuideStatus("Always-on aim switch", SunZh::Zh(!aimSwitchSeen ? "not found" : aimSwitchOn ? "enabled" : "disabled"), aimSwitchSeen);
    GuideStatus("Recoil switch", SunZh::Zh(!recoilSwitchSeen ? "not found" : recoilSwitchOn ? "enabled" : "disabled"), recoilSwitchSeen);

    const auto guideTelemetry = NodeGraph::service().telemetry();
    const bool hasTelemetry = guideTelemetry.sampledAt.time_since_epoch().count() != 0;
    const std::size_t detectionCount = guideTelemetry.actions.visionDetections ? guideTelemetry.actions.visionDetections->objects.size() : 0;
    ImGui::Text("%s: %zu", SunZh::Zh("Latest detections"), detectionCount);
    if (!hasTelemetry)
        ImGui::TextDisabled("%s", SunZh::Zh("No telemetry sample yet. Close this menu, enter the game, then reopen this menu."));
    ImGui::TextDisabled("%s", SunZh::Zh("Aiming is paused while this menu has focus. Use this number only to check whether inference sees targets."));
    ImGui::Separator();

    ImGui::TextUnformatted(SunZh::Zh("How to use this build"));
    GuideNote("Aim: hold the Aim trigger button (default Right Mouse Button). For no-button aiming, tick Always-on aim at the top of Basic Settings.");
    GuideNote("Recoil: tick Enable recoil compensation, then hold BOTH the Recoil trigger - zoom/ADS button and the Recoil trigger - fire button (defaults: Right + Left Mouse Button) while firing.");
    GuideNote("Auto Shoot: tick Enable auto shoot. It still needs an active Aim target and the fire trigger.");
    GuideNote("All controls are in Basic Settings. Slider changes apply when you release the mouse. Click Apply & save at the top right to save immediately.");
    ImGui::Separator();

    ImGui::TextUnformatted(SunZh::Zh("If it does not work"));
    GuideNote("1. No detection boxes: make sure Model file above says found and Show detection boxes on screen is ticked. The model must be yolo26s_pubg.onnx.");
    GuideNote("2. Boxes appear but the crosshair does not move: close this menu, keep the game in front, hold the Aim trigger button, check pause is off (F3), and check Aim speed is above 0 (stable baseline 0.03).");
    GuideNote("3. Recoil does not work: Enable recoil compensation must be ON and both recoil trigger buttons must be held. Check Recoil strength is above 0 (stable baseline 1.4).");
    GuideNote("4. Other problems: open the PowerShell window and send its error lines, or send a screenshot of this page.");
    GuideNote("Trigger buttons: change Aim trigger button, Recoil trigger - zoom/ADS button and Recoil trigger - fire button in the Auto shoot & trigger buttons group of Basic Settings. For multi-key bindings use the Hotkeys tab.");
    GuideNote("Keys: F12 = open/close GUI, F2 = exit, F3 = pause aiming, F4 = reload graphs from disk.");
    GuideNote("Safety keys: F10 restores the console (forces it visible in screen capture and recenters the window); F9 pauses all output and brings the console back. Rebind F9/F10 on the Hotkeys tab. Press F3 or Resume output to continue.");
    GuideNote("Safety: Only output when PUBG is the foreground game is ON by default. If aiming stops while the game is in front, turn it off in Basic Settings > Safety.");
    GuideNote("Read-only help: this tab does not change your settings.");
}
