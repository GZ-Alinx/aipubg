param([switch]$NoPause)

# One-click native toolchain setup for the RTX 4060 Windows machine.
# Installs: MSVC Build Tools (C++ workload), CMake, Ninja, CUDA Toolkit 13.4,
#           TensorRT 11.4 GA (Windows amd64, CUDA 13.4).
# Uses only the "winget" source (avoids the broken msstore certificate issue)
# and direct official NVIDIA / Microsoft download URLs where more reliable.
# Re-runnable: already installed components are skipped.
#
# Usage (normal PowerShell is fine, script self-elevates):
#   powershell -ExecutionPolicy Bypass -File .\setup_toolchain.ps1

$ErrorActionPreference = "Stop"
$Root = "C:\PA_DEV"
$Downloads = Join-Path $Root "downloads"
New-Item -ItemType Directory -Force -Path $Root, $Downloads | Out-Null
$Log = Join-Path $Root "setup_toolchain.log"

# ---- self elevate -----------------------------------------------------------
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host "Requesting administrator permission (UAC)..." -ForegroundColor Yellow
    Start-Process powershell.exe -Verb RunAs -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"")
    exit
}

Start-Transcript -Path $Log -Append | Out-Null
$script:Failed = $false

function Refresh-Path {
    $m = [Environment]::GetEnvironmentVariable("Path", "Machine")
    $u = [Environment]::GetEnvironmentVariable("Path", "User")
    $env:Path = "$m;$u"
}
function Step($msg) { Write-Host "`n==================== $msg ====================" -ForegroundColor Cyan }
function Ok($msg) { Write-Host "[OK] $msg" -ForegroundColor Green }
function Warn($msg) { Write-Host "[WARN] $msg" -ForegroundColor Yellow }
function Run-Process($file, [string[]]$arguments) {
    Write-Host "> $file $($arguments -join ' ')"
    & $file @arguments
    return $LASTEXITCODE
}
function Install-WingetPackage($id, $version = "") {
    $a = @("install", "-e", "--id", $id, "--source", "winget", "--accept-package-agreements", "--accept-source-agreements", "--disable-interactivity")
    if ($version -ne "") { $a += @("--version", $version) }
    & winget @a
    $code = $LASTEXITCODE
    if ($code -ne 0) { Warn "winget $id returned exit code $code (may already be installed or need a new shell)" }
    Refresh-Path
}

try {
    Step "0. Environment"
    Write-Host "User: $env:USERNAME   Computer: $env:COMPUTERNAME"
    $freeC = [math]::Round((Get-PSDrive C).Free / 1GB, 1)
    Write-Host "C: free $freeC GB"
    if ($freeC -lt 20) { throw "Need at least 20 GB free on C:, found $freeC GB" }
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) { throw "winget not found" }

    # ---- 1. Visual Studio 2022 Build Tools: C++ workload --------------------
    Step "1/5 Visual Studio 2022 Build Tools (MSVC + Windows SDK)"
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $hasMsvc = $false
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($vsPath) { $hasMsvc = $true; Ok "MSVC already installed at $vsPath" }
    }
    if (-not $hasMsvc) {
        $boot = Join-Path $Downloads "vs_BuildTools.exe"
        if (-not (Test-Path $boot)) {
            Write-Host "Downloading Visual Studio Build Tools bootstrapper..."
            & curl.exe -L --fail --retry 3 -o $boot "https://aka.ms/vs/17/release/vs_BuildTools.exe"
            if ($LASTEXITCODE -ne 0) { throw "Downloading vs_BuildTools.exe failed" }
        }
        $vsArgs = @("--quiet", "--wait", "--norestart", "--nocache", "--add", "Microsoft.VisualStudio.Workload.VCTools", "--includeRecommended")
        Write-Host "Installing C++ workload (several GB, this can take 10-40 minutes; no user interaction needed)..."
        $p = Start-Process -FilePath $boot -ArgumentList $vsArgs -Wait -PassThru
        Write-Host "vs_BuildTools exit code: $($p.ExitCode)"
        if (-not (Test-Path $vswhere)) { throw "Visual Studio Installer/vswhere not found after install" }
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if (-not $vsPath) { throw "MSVC C++ tools not detected after Build Tools install (exit $($p.ExitCode))" }
        Ok "MSVC installed at $vsPath"
    }

    # ---- 2. CMake / Ninja via winget (winget source only) -------------------
    Step "2/5 CMake and Ninja"
    Refresh-Path
    if (Get-Command cmake -ErrorAction SilentlyContinue) { Ok "CMake already installed: $((Get-Command cmake).Source)" }
    else { Install-WingetPackage "Kitware.CMake"; Refresh-Path; if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { $script:Failed = $true; Warn "CMake not in PATH after winget (will re-check in final report)" } }
    if (Get-Command ninja -ErrorAction SilentlyContinue) { Ok "Ninja already installed: $((Get-Command ninja).Source)" }
    else { Install-WingetPackage "Ninja-build.Ninja"; Refresh-Path; if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) { $script:Failed = $true; Warn "Ninja not in PATH after winget (will re-check in final report)" } }
    if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Install-WingetPackage "Git.Git" }

    # ---- 3. CUDA Toolkit 13.4 (driver UMD is 13.4) --------------------------
    Step "3/5 CUDA Toolkit 13.4"
    $cudaBase = "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA"
    $cudaDir = Get-ChildItem $cudaBase -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like "v13.4*" } | Select-Object -First 1
    if ($cudaDir) { Ok "CUDA 13.4 already installed at $($cudaDir.FullName)" }
    else {
        Write-Host "Installing Nvidia.CUDA version 13.4 via winget (large download, several minutes)..."
        Install-WingetPackage "Nvidia.CUDA" "13.4"
        $cudaDir = Get-ChildItem $cudaBase -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like "v13.4*" } | Select-Object -First 1
        if (-not $cudaDir) { $script:Failed = $true; Warn "CUDA v13.4 directory not found after winget install" }
        else { Ok "CUDA installed at $($cudaDir.FullName)" }
    }
    if ($cudaDir) {
        [Environment]::SetEnvironmentVariable("CUDA_PATH", $cudaDir.FullName, "Machine")
        if ($env:Path -notlike "*$($cudaDir.FullName)\bin*") { $env:Path = "$($cudaDir.FullName)\bin;" + $env:Path }
    }

    # ---- 4. TensorRT 11.4 GA (Windows amd64, CUDA 13.4) ---------------------
    Step "4/5 TensorRT 11.4 GA for Windows (CUDA 13.4)"
    $trtUrl = "https://developer.download.nvidia.com/compute/machine-learning/tensorrt/11.4.0/zip/TensorRT-Enterprise-11.4.0.106-Windows-amd64-cuda-13.4-Release-external.zip"
    $trtExisting = $env:TENSORRT_ROOT
    if (-not $trtExisting) { $trtExisting = [Environment]::GetEnvironmentVariable("TENSORRT_ROOT", "Machine") }
    $trtRoot = $null
    if ($trtExisting -and (Test-Path (Join-Path $trtExisting "include\NvInfer.h"))) { $trtRoot = $trtExisting; Ok "TensorRT already present at $trtRoot" }
    if (-not $trtRoot) {
        $zip = Join-Path $Downloads "TensorRT-11.4.0.106-Windows-amd64-cuda-13.4.zip"
        if (-not (Test-Path $zip) -or ((Get-Item $zip).Length -lt 1000000000)) {
            Write-Host "Downloading TensorRT zip (~1.98 GB) directly from NVIDIA CDN..."
            & curl.exe -L --fail --retry 5 --retry-delay 3 -C - -o $zip $trtUrl
            if ($LASTEXITCODE -ne 0) { throw "TensorRT download failed (curl exit $LASTEXITCODE)" }
        } else { Ok "Using existing downloaded TensorRT zip" }
        Write-Host "Extracting TensorRT zip (may take a few minutes)..."
        $extract = Join-Path $Downloads "TensorRT-11.4-extract"
        if (Test-Path $extract) { Remove-Item -Recurse -Force $extract }
        New-Item -ItemType Directory -Force -Path $extract | Out-Null
        & tar.exe -xf $zip -C $extract
        if ($LASTEXITCODE -ne 0) { throw "TensorRT extraction failed (tar exit $LASTEXITCODE)" }
        $nv = Get-ChildItem $extract -Recurse -Filter "NvInfer.h" -ErrorAction SilentlyContinue | Where-Object { $_.Directory.Name -eq "include" } | Select-Object -First 1
        if (-not $nv) { throw "NvInfer.h not found after extracting TensorRT zip" }
        $trtRoot = $nv.Directory.Parent.FullName
        Ok "TensorRT root: $trtRoot"
    }
    [Environment]::SetEnvironmentVariable("TENSORRT_ROOT", $trtRoot, "Machine")
    $env:TENSORRT_ROOT = $trtRoot
    if ($env:Path -notlike "*$trtRoot\bin*") { $env:Path = "$trtRoot\bin;$trtRoot\lib;" + $env:Path }
    $machinePath = [Environment]::GetEnvironmentVariable("Path", "Machine")
    if ($machinePath -notlike "*$trtRoot\bin*") { [Environment]::SetEnvironmentVariable("Path", "$machinePath;$trtRoot\bin;$trtRoot\lib", "Machine") }

    # ---- 5. Verify -----------------------------------------------------------
    Step "5/5 Verification"
    Refresh-Path
    $report = Join-Path $Root "toolchain_report.txt"
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("Toolchain report $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')")
    if (Test-Path $vswhere) {
        $p = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        $lines.Add("MSVC installation: $p")
    } else { $lines.Add("MSVC installation: NOT FOUND") }
    $cm = Get-Command cmake -ErrorAction SilentlyContinue
    $lines.Add("cmake: " + $(if ($cm) { "$($cm.Source)  $(& cmake --version | Select-Object -First 1)" } else { "NOT FOUND in PATH" }))
    $ni = Get-Command ninja -ErrorAction SilentlyContinue
    $lines.Add("ninja: " + $(if ($ni) { "$($ni.Source)  $(& ninja --version)" } else { "NOT FOUND in PATH" }))
    $lines.Add("CUDA_PATH: $env:CUDA_PATH")
    $nvcc = Get-Command nvcc -ErrorAction SilentlyContinue
    if ($nvcc) { $lines.Add("nvcc: $($nvcc.Source)  $(& nvcc --version | Select-String 'release')") } else { $lines.Add("nvcc: NOT FOUND in PATH") }
    $lines.Add("TENSORRT_ROOT: $env:TENSORRT_ROOT")
    foreach ($f in @("include\NvInfer.h", "lib\nvinfer_11.lib", "lib\nvinfer_10.lib", "bin\trtexec.exe")) {
        $full = Join-Path $env:TENSORRT_ROOT $f
        if (Test-Path $full) { $lines.Add("TensorRT file OK: $f") }
    }
    $lines.Add("--- TensorRT root listing ---")
    Get-ChildItem $env:TENSORRT_ROOT -ErrorAction SilentlyContinue | ForEach-Object { $lines.Add($_.Name) }
    $lines.Add("--- TensorRT lib first files ---")
    Get-ChildItem (Join-Path $env:TENSORRT_ROOT "lib") -ErrorAction SilentlyContinue | Select-Object -First 25 | ForEach-Object { $lines.Add($_.Name) }
    $lines.Add("--- nvidia-smi ---")
    (& nvidia-smi 2>&1 | Out-String).Split("`n") | ForEach-Object { $lines.Add($_.TrimEnd()) }
    $lines | Set-Content -Encoding UTF8 $report
    $lines | ForEach-Object { Write-Host $_ }
    if ($script:Failed) { Warn "Some steps need attention; send toolchain_report.txt and this window's log." }
    else { Ok "Toolchain setup finished." }
    Write-Host "`nReport: $report" -ForegroundColor Green
    Write-Host "Log:    $Log" -ForegroundColor Green
    Write-Host "Please send the contents of toolchain_report.txt back." -ForegroundColor Green
}
catch {
    Write-Host "`n[ERROR] $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "Send the log file: $Log" -ForegroundColor Red
    $script:Failed = $true
}
finally {
    try { Stop-Transcript | Out-Null } catch {}
    Write-Host ""
    if (-not $NoPause) { Read-Host "Press Enter to close this window" }
}
