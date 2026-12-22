# Third-party notices

## SunOner/sunone_aimbot_2

- Source: <https://github.com/SunOner/sunone_aimbot_2>
- Base commit used for this fork: `03059d5ed2bc2b30f0140b48c01b8992b3e46ffd`
- License: MIT (see `LICENSE`).
- This repository includes local modifications (Chinese UI, simplified settings page, build fixes, default changes).

## PUBG head/body detector

- Repository: <https://github.com/NotAlley233/PUBG-AiAim>
- Commit: `b70f30b480fd362ea8f07e388035e34176ddb513`
- File: `models/yolo26s.onnx` (shipped as `models/yolo26s_pubg.onnx` in this repository and in the offline release zip)
- Model metadata declares **AGPL-3.0**; its source repository is **GPL-3.0**.
- Model details: Ultralytics YOLO26s, 320x320 input, classes `{0: head, 1: body}`, end2end `[1,300,6]` output, FP16 internals + float32 IO.
- License texts/notices must be kept. Do not redistribute as a closed-source bundle.

## NuGet packages used by the offline release zip

- Microsoft.ML.OnnxRuntime.DirectML 1.22.0
- Microsoft.AI.DirectML 1.15.4
- Microsoft.Windows.CppWinRT 2.0.240405.15
- nlohmann.json 3.11.3
- OpenCV 4.13.0 prebuilt Windows files

See the respective package license files inside the release zip (`packages/*/LICENSE*` etc.) and OpenCV's bundled license directory.


## Weapon HUD recognition exemplar bank

- Source: <https://github.com/Ryanshuai/pubg_derecoil> (`data/templates/weapon_hud_bank.npz`, `detector/weapon_hud_detector.py`, `detector/highlight_detector.py`, `calibration/build_weapon_hud_bank.py`)
- The repository does not declare a license; the converted `models/weapon_hud_bank.bin` is included for personal, non-commercial research/testing, with attribution.
- Class grouping (automatic rifle / DMR / bolt / other) is local to this fork.
