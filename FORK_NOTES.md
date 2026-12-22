# PUBG fork notes (based on SunOner/sunone_aimbot_2, MIT)

Base commit: 03059d5ed2bc2b30f0140b48c01b8992b3e46ffd (2026-11-06).
License: MIT, see LICENSE. This copy is reproducible by cloning:
https://github.com/SunOner/sunone_aimbot_2

Changes only:
- added `models/yolo26s_pubg.onnx` from NotAlley233/PUBG-AiAim (model metadata AGPL-3.0)
- default `ai_model` = yolo26s_pubg.onnx
- default class_layout for that model: class_player=1 (body), class_head=0 (head)
- default confidence_threshold=0.35

Build (DML, no CUDA/TensorRT SDK changes needed):
1. Install this repo on Windows with VS Build Tools C++ workload, CMake, Windows SDK.
2. Run `powershell -ExecutionPolicy Bypass -File .\build_dml.ps1` or `.\build_dml.bat` following its prompts.
3. The build wrapper downloads OpenCV/DirectML dependencies if missing.
4. After build, copy `models\yolo26s_pubg.onnx` to `build\dml\Release\models\` if the wrapper did not copy it.
5. Run `build\dml\Release\ai.exe` from that folder. F12 opens overlay, F2 exits.

This fork has NOT yet been compiled or run by the assistant. It is an upstream-code test candidate, not a production build.


## v0.17.3-v0.17.5 build fixes (Windows OK reported by user)
- Vendored `sunone_aimbot_2/modules/SimpleIni.h` and `modules/serial`.
- Fixed `std::numeric_limits<size_t>::max()` macro collision without changing node/API names.
- User confirmed v0.17.5 compiled successfully with DirectML.

## v0.18.0 simplified-Chinese overlay
- Added `sunone_aimbot_2/overlay/zh_cn.h` containing display-only UTF-8 translations.
- Main sidebar tabs, settings rows, node titles, pin labels, categories and key menu items are shown in Chinese.
- Instance names / config keys / workflow names saved on disk are unchanged (translation happens only at render time).
- Overlay now prefers Microsoft YaHei (`msyh.ttc`) so Chinese glyphs are in the ImGui font atlas; falls back to English fonts when unavailable.


## v0.18.1 in-app quick start / diagnostics
- Added a new `Quick Start (read first)` sidebar tab (Chinese: `使用提示（必读）`) under Help.
- Shows live readiness: model file found/missing, active mouse input method, whether the always-on aim / recoil node switches are enabled, and the latest detection count from telemetry.
- Explains how to enable Aim, Auto Shoot and Recoil, plus ordered no-effect troubleshooting and the default hotkeys.
- Read-only guidance; it does not change any config or graph setting.


## v0.18.2 offline bundle
- Bundled the exact OpenCV 4.13.0 DML runtime (include + Release world lib/DLL + FFmpeg DLL) and the four restored NuGet packages plus nuget.exe.
- Added `BUILD_AND_RUN.bat` and `README_中文.txt` at repo root.
- Extract the whole folder to a fresh location, double-click BUILD_AND_RUN.bat, wait for the first compile, then F12 opens the Chinese menu with the guide tab.


## v0.18.3 simplified UI
- Replaced the node-graph tabs, Add workflow, System/Export/Stats/Debug and Overlay tabs in the sidebar with only:
  Simple Settings, Input Device, Hotkeys, Quick Start.
- Simple Settings exposes direct controls that edit the real nodes via a validated/undoable/autosaved API:
  always-on aim, aim speed, target lock, max missed frames, prediction lookahead, Kalman smoothing,
  recoil enable/strength, confidence threshold, detection-box overlay, auto shoot.
- Added an "Apply recommended aim settings" button: speed 0.1, Lock ON, missed 10, lookahead 0.01, Kalman ON; it leaves always-on aim and auto shoot OFF.
- The existing node graph file stays intact underneath; graph tabs are simply no longer shown.


## v0.18.5 PUBG stability pass (PARTLY WITHDRAWN in v0.18.7)
- Fixed detection-box checkbox: current Vision graphs use OverlayOutput (kind 153), not legacy RenderOverlay. Toggle now sets OverlayOutput.enabled.
- Added Aim part combo: Body only (recommended for stable PUBG aim) / Head only / Head preferred. Body only filters out head class, so flickering head/body detections can no longer make the crosshair bounce vertically.
- Calibrated recommended profile to the settings that worked in the field: aim speed 0.02, locked target ON, max missed frames 10, lookahead 0.01, Kalman smoothing ON, body only. Leaves confidence, recoil, always-on aim and auto shoot untouched.
- Fixed recoil strength cadence: it was added on every ~1ms control loop (1.0 == up to ~1000 counts/s, causing huge down-pull and bounce against aim). Now applied only once per fresh detection and scaled to a 60 Hz frame; also requires an active aim target. Strength 1.0 now means ~1 count per 60 Hz frame.
- Shrunk default UI to 720x680, auto-shrinks old oversized saved widths/heights (>900/>760), compact rows 46px.
- Ammo/weapon recognition is NOT added: the external vision build cannot read magazine contents or weapon state. Releasing either mouse button stops recoil; recoil also requires an active aim target now.


## v0.18.6 trigger bindings
- Added three single-key combos directly on Basic Settings: Aim trigger button, Recoil trigger (zoom/ADS) button, Recoil trigger (fire) button. They edit config.button_targeting / button_zoom / button_shoot immediately and mark config dirty.
- Display labels for mouse keys are Chinese (mouse right, mouse side 1, ...).
- The existing Hotkeys tab remains for multi-key bindings.


## v0.18.7 rollback to the user-verified v0.18.4 behavior (PUBG)
User reported v0.18.4 worked, while v0.18.5 made aim worse and recoil ineffective. Therefore:
- REVERTED the v0.18.5 recoil formula/gating completely to v0.18.4/upstream behavior. Do not additionally require actions.aim or scale by 60/fps.
- WITHDRAWN the v0.18.5 "body only" recommendation. New-install default is the v0.18.4 behavior: head preferred, both classes enabled.
- Fresh-install defaults now equal the user's verified baseline: aim speed 0.02 (min+max), max missed frames 2, lookahead 0.02, confidence 0.90, recoil ON + strength 1.0, Kalman smoothing ON, target lock ON. Always-on aim and auto shoot remain OFF; game overlay boxes ON by default.
- The "Restore working v0.18.4 PUBG baseline" button restores exactly that profile.
- Retained from v0.18.5: OverlayOutput.enabled box toggle, 720x680 default window + auto-shrink old oversized size, 46px rows.
- Retained from v0.18.6: aim / recoil zoom / recoil fire trigger combos in Basic Settings.
- Ammo/weapon detection remains impossible from screen only: not faked.


## v0.18.8 Apply & Save configuration button
- Added `NodeEditor_SaveNow(error)` synchronous validated graph save.
- At the bottom of Basic Settings, "Apply & Save configuration" now writes both node_graphs.ini (via NodeEditor_SaveNow) and config.ini (via OverlayConfig_SaveNow). Shows a 4s "Saved. This configuration will be loaded at next launch." message.
- Slider changes still apply live immediately. On next startup NodeEditor_Load reads node_graphs.ini and Config::loadConfig reads config.ini from the directory beside ai.exe.


## v0.18.9 GUI polish and smoother slider commits
- New midnight-blue/cyan overlay palette, softer rounded panels, hover accent bar and subtle top highlight.
- Setting rows now 46px with a lighter modern surface.
- Sliders hold a draft value while dragging and commit to the node graph only on release (or wheel/click edit completion). This avoids copying/validating/undo-recording the graph every frame and makes dragging smoother.
- Removed the outdated v0.18.5 recoil-explanation labels from Basic Settings after the rollback; baseline restored to the v0.18.4 behavior.


## v0.18.10 audit fixes (still v0.18.4 aim/recoil behavior)
- Fixed Lock current target checkbox: its Lock input is wired to AimHeld/AutoAimEnabled on the starter graph, so writing inputValues alone did nothing. Runtime now treats a local input value of 0 as a veto (old graphs missing the value keep the old wired behavior). Checking writes 1, unchecking writes 0.
- Applying Restore baseline now sets the same lock veto; old graph compatibility preserved.
- Apply & Save now checks config.ini save success, keeps cfgDirty on failure, and shows a red error instead of a false green Saved message.
- Stale slider drafts are dropped when the graph revision changes (F4, undo, etc).
- Trigger button dropdowns show None for empty/unknown bindings instead of misleadingly showing A.
- Aim part state now checks PreferClass.enabled and supports "Both classes (no preference)".
- Quick Start text updated for the 4-tab UI, default recoil/box ON, and current instructions.
- NodeEditor autosave no longer clears unrelated editor messages on success.


## v0.18.11 amber UI redesign (visual only)
- Recolored overlay from cool blue/cyan to warm charcoal + amber, matching the reference control-panel screenshot.
- Added a compact top header (PUBG 参数面板) with green Loaded indicator and accent divider.
- Section headers are amber; sidebar selected marker/hover, focus line, window hover accent all use the amber accent.
- Restore baseline button is amber-brown; Apply & Save is green primary button.
- No change to aim/recoil math or v0.18.10 logic; CTest still added to the Windows workflow.


## v0.18.12 screenshot wrap fix
- Launched the real v0.18.11 exe on a Windows runner with --node-editor-preview and captured the actual UI.
- Screenshot exposed clipped long hint lines in Basic Settings (TextDisabled had no wrapping). Added SimpleHint() with PushTextWrapPos and converted all 14 hint lines plus the error text to wrapped layout.


## v0.18.13 top title bar + horizontal navigation (reference screenshot)
- Replaced the left vertical sidebar with a top control-panel header: amber dot + PUBG-ASSIST 控制面板 + version, green Loaded status, window controls on the right.
- Added horizontal tabs (基本设置 / 输入设备 / 快捷键 / 快速上手) with amber active underline, matching the reference control panel.
- Removed the old sidebar group captions, the repeated in-page title, and all 14 per-control hint paragraphs. Basic Settings is now label + control only.
- Window controls recolored to warm charcoal.
- Logic unchanged; CTest still runs in the Windows workflow.


## v0.18.14 F12 overlay hotkey
- User reported Home did not open the GUI. Default GUI toggle changed from Home to F12 in both new configs and load fallback.
- Migration: if an existing config.ini still has the old default button_open_overlay = Home (single key), it is changed to F12 on load. Custom multi-key binds are untouched.
- Help text/docs updated to F12 = open/close GUI. Other keys remain F2 exit, F3 pause, F4 reload.


## v0.18.15 cloud-stream UI visibility fix
- User reported the GUI looked transparent/invisible and hotkeys seemed ineffective on a cloud PC.
- Cause: upstream defaults overlay_exclude_from_capture=true (WDA_EXCLUDEFROMCAPTURE) and overlay_opacity=225. A cloud PC is viewed via screen capture, so the overlay window is excluded from the streamed image.
- New defaults: overlay_exclude_from_capture=false, overlay_opacity=255.
- Migration: when loading an old config with the old default pair (opacity 225 + exclude true), set opacity 255 and exclude false. Other combinations are preserved.
- Basic Settings -> Display now exposes UI opacity (252-255) and "Show UI in screen capture / cloud desktop" (inverse of overlay_exclude_from_capture), so this is adjustable in the simple UI.


## v0.18.16 target-gated recoil + aim deadzone + empty-mag HUD guard
- Recoil now requires a currently valid aim target (actions.aim). It remains allowed for at most 3 seconds after the last valid target, then stops; a new target immediately re-enables it. Timer resets on pause/menu/input generation/graph changes.
- Aim dead zone: config.aim_deadzone_px, default 2, adjustable 1-50 in Basic Settings. If the prepared aim point is within that many detector pixels of the screen centre, queued aim movement is cleared and no new movement is sent. Recoil math is untouched.
- Empty-mag HUD guard: config.ammo_guard_enabled (default true). Samples a small bottom-centre HUD region (90x48 at 1440 height, top y=1318, scaled by screen height) via GDI roughly 12 times/sec. A red hollow digit-0 glyph with one central hole sets empty=true. It stays blocked until normal white ammo digits are detected again; a failed read or hidden HUD keeps the previous state. While empty, aim movement, auto shoot and recoil are suppressed.
- Basic Settings now exposes Aim deadzone (px) and the ammo guard checkbox. Tests isolate the two new gates via config=off in resetFixture; recoil tests updated to require a target.


## v0.18.17 empirical HUD calibration (real gameplay video)
- Downloaded real PUBG PC no-ammo chapter at 1280x720 and 1920x1080 and inspected frames (see docs/ammo_hud_validation.md).
- Measured red zero: 12x20 px at 720p, 16x30 px at 1080p, centered horizontally; actual top is ~91% screen height. Confirmed it is a bright-red hollow digit 0; normal ammo digits are white. Low/normal digits were not mistaken for red zero.
- Tuned ammo ROI from 90x48 top=1318 to 90x64 top=1296 at 1440 height so v0.18.16's top edge no longer clips the real red-zero glyph. Sampling raised to ~20 Hz (50ms).
- Replayed the detector logic over all 3600 frames of the 60s 720p clip: red-zero triggered only during the real empty windows (3.55-4.05s and 12.10-12.18s), with no false red-zero during normal digits or hidden-HUD reload intervals.
- State machine deliberately waits for white ammo digits after empty; in 1080p reload the red zero disappears at 2.05s, HUD digits are absent until 2.77s, and white digits return at 2.77s, so it keeps aim/recoil blocked during that gap.
- FORK_NOTES/README_CN updated; no change to user's validated v0.18.4 recoil/aim parameters.


## v0.18.18 recovery hotkeys and safety
- Added F10 "Restore console" hotkey (config button_restore_overlay, editable on Hotkeys). It is polled in the overlay thread even while the UI is hidden: turns overlay_exclude_from_capture off, opacity to 255, UI scale to 1.0, re-centers a 720x680 windowed console, brings it to front and selects Basic Settings. Works when the console was hidden from the cloud/recording or moved off-screen.
- F12 open now self-heals: opening a hidden console with F12 forces overlay_exclude_from_capture=false and opacity=255, so the "hide UI in screen capture" switch can no longer leave the console unrecoverable. F12 when visible still hides it.
- Added F9 "Emergency stop" hotkey (config button_emergency_stop, editable on Hotkeys): pauses detection/mouse output immediately and brings the console back. Header shows orange "● Paused" while paused; Safety section explains F3/Resume output. Resume via F3 or the Safety "Resume output" button.
- Added safety checkbox "Only output when PUBG is the foreground game" (config safety_foreground_only, default ON). The mouse loop allows output only when the foreground window class is UnrealWindow or the foreground executable name contains tslgame/pubg. This guard is checked every 100ms; blocked frames clear queued aim and suppress aim, auto-shoot and recoil. Tests disable it in resetFixture; new test verifies blocking.
- Console parameters exposed: UI scale (0.85-1.35, config overlay_ui_scale already existed) and recoil target-loss hold seconds (0-10, default 3.0, config recoil_target_hold_sec) in Basic Settings.
- New tests: foreground safety blocks output; aim deadzone 50px blocks a close target then resumes at 0px. Screenshot workflow now verifies F10 recovery and F9 emergency pause screenshots.


## v0.18.19 weapon recognition and aim controls
- Added HUD weapon-slot recognition (weapon_auto_recognize, default on) using the public weapon HUD exemplar bank converted to models/weapon_hud_bank.bin; active slot from highlight scores; switch accepted only at similarity >= weapon_confidence_threshold (default 0.90) and margin >= 0.08, otherwise the previous profile is kept. Class map: auto rifle/SMG/LMG, DMR, bolt, other.
- Added manual scope profile (1x..8x), per-scope recoil multipliers (2x1.69, 3x2.46, 4x3.27, 6x4.9, 8x6.5, from public data and adjustable), per-class DMR/bolt recoil multipliers, per-class DMR/bolt aim speed multipliers, and separate horizontal/vertical aim speed multipliers. All default to 1.0 except the public scope priors. Scope auto-recognition is intentionally NOT claimed: real HUD has no scope text and reticle templates were not reliable enough. See docs/weapon_scope_recognition.md.
- Added Body/Head aim-point Y offset sliders updating TargetAnchor node params. Aim part selector and deadzone already existed.
- New config defaults and schema fields; sensitivity/scale clamping; UI 'Weapon & scope' section and HUD recognition status text.
- Tests: config defaults isolated in resetFixture; existing 7 suites plus earlier safety/deadzone tests must pass.


## v0.18.22 config profiles and stable baseline
- Removed the experimental 4x ADS scope auto-detection (code, model, UI and runtime path) to avoid any impact on core aim/recoil behavior. Manual scope profile and multipliers remain.
- Added config profile export/import: single .pubgprofile file bundling config.ini + node_graphs.ini (aim, recoil, detection, UI). Import validates, backs up current files, imports graph + config, persists.
- New defaults and "Restore stable base parameters (screenshot baseline)" preset from the stable 2026-12-22 screenshot: aim speed .03, deadzone 8, axis multipliers 1.33/1.20, body/head offset .27, missed 7, lock on, lookahead .01, Kalman on, recoil 1.4, hold .3, confidence .90, boxes off, body-only aim, etc. See docs/stable_base_profile.md.
- Removed docs/model of the aborted scope-recognition line.


## v0.18.23 GUI redesign (Direction A)
- Replaced the horizontal top tabs with a 46px custom titlebar (brand, version, loaded/paused state, minimize/maximize/close) and a 176px left sidebar with the existing four pages, a bottom Configuration profiles card (export/import) and a collapsible icon-only mode.
- Rebuilt Basic Settings as two-column grouped panels: Aim, Tracking & prediction, Recoil, Recognition, Weapon & scope, Magnification & weapon multipliers, Ammo guard, Display, Safety, Auto shoot & trigger buttons. All config and node-graph bindings were preserved.
- Added shared component layer (overlay/ui_theme.h, overlay/ui_sections.h): dark-blue tokens; custom switch toggles; slider rows with direct numeric input, instrument ticks, hover/drag states; dual-column slider rows; unified combo/button/panel/header renderers and vector glyphs. New fonts: Microsoft YaHei UI, bold/title weights, Consolas numbers. ImGui style rebuilt for the cold palette.
- Header actions: Restore stable baseline and Apply & save. Sidebar profile card: Export/Import profile; successful actions show a toast. Quick Start instructions updated to the new layout and stable baseline values.
- Default window is now 960x680; the old untouched 720x680 default migrates automatically. Narrow windows auto-collapse the sidebar and drop to a single settings column. Runtime UI scale still scales layout and fonts.
- Verification: GitHub Windows build + CTest 7/7 passed; screenshot workflow verified F12 toggle, F10 recovery, F9 emergency pause, sidebar page navigation, sidebar collapse, and the primary page at 960x680.
