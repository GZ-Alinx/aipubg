param([switch]$NoPause)

# After setup_toolchain.ps1 has installed Visual Studio Build Tools (it may stop
# later at winget if winget is unavailable), this script supplies only what the
# SunOner2 DirectML build still needs: CMake and Ninja. It does NOT need winget,
# CUDA or TensorRT.

$ErrorActionPreference = "Stop"
$root = "C:\PA_DEV"
$downloads = Join-Path $root "downloads"
New-Item -ItemType Directory -Force -Path $root, $downloads | Out-Null

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Start-Process powershell.exe -Verb RunAs -ArgumentList @("-NoProfile","-ExecutionPolicy","Bypass","-File","`"$PSCommandPath`"")
    exit
}

function Refresh-Path {
    $m = [Environment]::GetEnvironmentVariable("Path", "Machine")
    $u = [Environment]::GetEnvironmentVariable("Path", "User")
    $env:Path = "$m;$u"
}

try {
    Refresh-Path
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "vswhere not found. Run tools\setup_toolchain.ps1 first." }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw "MSVC C++ workload not installed. Run tools\setup_toolchain.ps1 first." }
    Write-Host "MSVC: $vs"

    $cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if (-not $cmake) {
        $found = Get-ChildItem (Join-Path $vs "Common7") -Recurse -Filter cmake.exe -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { $cmake = $found }
    }
    if (-not $cmake) {
        Write-Host "CMake not found; downloading portable CMake 4.5.2..."
        $zip = Join-Path $downloads "cmake-portable.zip"
        $dir = Join-Path $downloads "cmake-portable"
        if (-not (Test-Path $zip)) { & curl.exe -L --fail --retry 3 -o $zip "https://github.com/Kitware/CMake/releases/download/v4.5.2/cmake-4.5.2-windows-x86_64.zip" }
        if (-not (Test-Path $dir)) { Expand-Archive $zip -DestinationPath $dir -Force }
        $found = Get-ChildItem $dir -Recurse -Filter cmake.exe | Select-Object -First 1
        if (-not $found) { throw "portable cmake.exe not found after extraction" }
        $cmake = $found
    }
    Write-Host "CMake: $($cmake.FullName)"

    $ninja = Get-Command ninja.exe -ErrorAction SilentlyContinue
    if (-not $ninja) {
        $found = Get-ChildItem (Join-Path $vs "Common7") -Recurse -Filter ninja.exe -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { $ninja = $found }
    }
    if (-not $ninja) {
        Write-Host "Ninja not found; downloading Ninja 1.13.2..."
        $zip = Join-Path $downloads "ninja.zip"
        $dir = Join-Path $downloads "ninja"
        if (-not (Test-Path $zip)) { & curl.exe -L --fail --retry 3 -o $zip "https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip" }
        if (-not (Test-Path $dir)) { Expand-Archive $zip -DestinationPath $dir -Force }
        $found = Join-Path $dir "ninja.exe"
        if (-not (Test-Path $found)) { throw "ninja.exe not found after extraction" }
        $ninja = Get-Item $found
    }
    Write-Host "Ninja: $($ninja.FullName)"

    $dirs = @($cmake.DirectoryName, $ninja.DirectoryName) | Select-Object -Unique
    $machine = [Environment]::GetEnvironmentVariable("Path", "Machine")
    $parts = $machine -split ';' | Where-Object { $_ }
    foreach ($d in $dirs) { if ($parts -notcontains $d) { $parts = @($d) + $parts } }
    [Environment]::SetEnvironmentVariable("Path", ($parts -join ';'), "Machine")
    $env:Path = (($dirs -join ';') + ';' + $env:Path)
    Write-Host "`nSUCCESS: cmake and ninja are now in PATH. Open a NEW PowerShell and run build_dml.ps1 from the repo root." -ForegroundColor Green
} catch {
    Write-Host "`n[ERROR] $($_.Exception.Message)" -ForegroundColor Red
} finally {
    if (-not $NoPause) { Read-Host "Press Enter to close" }
}
