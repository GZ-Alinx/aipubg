# Tomorrow after VM reset

0. Keep THIS ZIP (and/or extracted repo) in storage that survives the VM reset.

1. Extract to U:\sunone_aimbot_2 and open PowerShell:
   cd U:\sunone_aimbot_2

2. If the VM was reset, restore build tools (VS C++ Build Tools, CMake, Ninja, Git, CUDA/TensorRT):
   powershell -ExecutionPolicy Bypass -File .\tools\setup_toolchain.ps1
   It will self-elevate. CUDA/TensorRT extras are not needed by the DML fork, but this is the already-verified installer.

3. Build SunOner2 DML fork (downloads OpenCV DML / onnxruntime DML dependencies):
   powershell -ExecutionPolicy Bypass -File .\build_dml.ps1

4. Ensure the PUBG head/body model is beside ai.exe:
   New-Item -ItemType Directory -Force .\build\dml\Release\models
   Copy-Item .\models\yolo26s_pubg.onnx .\build\dml\Release\models\ -Force

5. Run:
   cd .\build\dml\Release
   .\ai.exe
   Press HOME for overlay settings; F2 exits; default aim key is RMB.

Test account only. If build fails send the last output lines. This fork is not verified/production-grade yet.

## If setup_toolchain.ps1 stops at `winget.exe`
If it installed MSVC (`vs_BuildTools exit code: 0`, toolchain_report absent) then failed at "2/5 CMake and Ninja" because winget is missing, do NOT rerun the whole installer. In a NEW PowerShell at repo root run:
  powershell -ExecutionPolicy Bypass -File .\tools\setup_dml_env.ps1
It locates CMake/Ninja bundled with Visual Studio or downloads portable official CMake 4.5.2 / Ninja 1.13.2, adds them to PATH, then rerun build_dml.ps1.


## v0.18.0 Chinese overlay update (do not re-extract to a new folder)
Extract the overlay patch zip on top of the ALREADY BUILT v0.17.5 source root
(`...\sunone_aimbot_2`) or overwrite from the full v0.18.0 zip in the same place.
Do not delete `build`, `packages`, `modules/opencv`.
Then run from that root:

  powershell -ExecutionPolicy Bypass -File .\tools\build_dml.ps1

It only recompiles the changed overlay files, then restart `build\dml\Release\ai.exe`.


## v0.18.1 Help tab
After launching the new exe, press Home. The last sidebar group `帮助` -> `使用提示（必读）` shows current status and troubleshooting. It is the easiest place to verify: Model file found/missing, Input method, Always-on aim switch, Recoil switch, Latest detections.
