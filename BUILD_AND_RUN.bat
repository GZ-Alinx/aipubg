@echo off
setlocal EnableExtensions
cd /d "%~dp0"

echo [1/2] Building DirectML backend. First build can take several minutes...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build_dml.ps1" -NonInteractive -DownloadOrUpdateNeeded $false
if errorlevel 1 (
    echo.
    echo BUILD FAILED. Copy the error lines above to the developer.
    pause
    exit /b 1
)

if not exist "%~dp0build\dml\Release\models" mkdir "%~dp0build\dml\Release\models" >nul 2>nul
if exist "%~dp0models\yolo26s_pubg.onnx" copy /Y "%~dp0models\yolo26s_pubg.onnx" "%~dp0build\dml\Release\models\yolo26s_pubg.onnx" >nul

echo.
echo [2/2] Build OK. Starting ai.exe...
start "" /D "%~dp0build\dml\Release" "%~dp0build\dml\Release\ai.exe"
echo Press HOME inside the app to open the Chinese menu.
pause
