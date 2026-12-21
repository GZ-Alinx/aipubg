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
        ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.42f, 1.0f), "%s", SunZh::Zh("check this"));
    }
}
}

void draw_guide()
{
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(ImVec4(0.39f, 0.82f, 1.0f, 1.0f), "%s", SunZh::Zh("Quick Start (read first)"));
    ImGui::TextWrapped("%s", SunZh::Zh("Default behavior: hold Right Mouse Button to aim. Auto Shoot and Recoil are OFF by default."));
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

    ImGui::TextUnformatted(SunZh::Zh("How to turn on the features"));
    GuideNote("Aim: in game, hold Right Mouse Button. For no-button aiming, open Aim Graph, find Auto aim setting and tick Enabled.");
    GuideNote("Recoil: open Recoil, find Recoil setting and tick Enabled. Hold Right Mouse Button (ADS) and Left Mouse Button (shoot) while firing.");
    GuideNote("Auto Shoot: open Auto Shoot, find Auto shoot setting and tick Enabled.");
    GuideNote("After changing a node, press F4 to reload settings and graphs.");
    ImGui::Separator();

    ImGui::TextUnformatted(SunZh::Zh("If it still has no effect"));
    GuideNote("1. No detection boxes: make sure the model file above is found. Open Vision and double-click Object inference to inspect its status. The model must be yolo26s_pubg.onnx.");
    GuideNote("2. Boxes appear but the crosshair does not move: keep the game in front, hold Right Mouse Button, check that aim pause is off (F3), and open Aim Graph -> Speed curve. If Minimum speed and Maximum speed are both 0.1, try 0.5, then press F4.");
    GuideNote("3. Recoil does not work: enable Recoil setting, and hold both Right Mouse Button and Left Mouse Button while firing.");
    GuideNote("4. Other errors: open Debug and check the red node errors, or send a screenshot of this page and the PowerShell window.");
    GuideNote("To see boxes on screen, open the Vision tab and enable Render overlay. Game overlay is OFF by default.");
    GuideNote("Keys: Home = menu, F2 = exit, F3 = pause aiming, F4 = reload.");
    GuideNote("Read-only help: this tab does not change your settings.");
}
