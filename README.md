# SunOner2 PUBG 中文稳定版

基于 [SunOner/sunone_aimbot_2](https://github.com/SunOner/sunone_aimbot_2)（MIT）修改的 PUBG 中文界面简化版。
源码和预编译运行包都在本仓库。**不想安装编译工具的直接下载预编译包。**

> 仅供学习、研究和测试。使用第三方辅助程序可能违反游戏用户协议并导致账号处罚，风险自负。

## 下载最新版（推荐，不需要 Visual Studio）

打开 **[Releases](https://github.com/GZ-Alinx/sunone2-pubg-cn/releases/latest)**，下载：

**`pubg-assist-v0.18.21-prebuilt-win64.zip`（约 59MB）**

1. 解压到任意路径，例如 `M:\pubg-v0.18.21-prebuilt`。
2. 双击 `Start_AI.bat`（或 `ai.exe`）。
3. 按 `Home` 打开菜单。

已带 `ai.exe`、模型、OpenCV、DirectML/ONNX Runtime 和 VC 运行库。**不需要 Visual Studio / CMake / Ninja，也不用联网下载依赖。**
SHA-256：`7f482e751297dc615e973a7e545be51aab401cfa30f209416f9c4610643550cb`

如果预编译包提示缺 DLL：

```powershell
Invoke-WebRequest 'https://aka.ms/vs/17/release/vc_redist.x64.exe' -OutFile "$env:TEMP\vc_redist.x64.exe"
Start-Process "$env:TEMP\vc_redist.x64.exe" -ArgumentList '/install','/passive','/norestart' -Wait
```

## 从源码自己构建（可选）

下载 `pubg-assist-v0.18.21-validation-offline-full.zip`。这个 zip 包含源码、OpenCV 4.13.0 DML 预编译文件、OnnxRuntime/DirectML NuGet 包、模型和 `BUILD_AND_RUN.bat`。

1. 安装 Visual Studio Build Tools 的 C++ 工作负载和 CMake/Ninja：
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\tools\setup_toolchain.ps1
   powershell -ExecutionPolicy Bypass -File .\tools\setup_dml_env.ps1
   ```
2. 构建并运行：
   ```powershell
   .\BUILD_AND_RUN.bat
   ```

预编译包由仓库里的 [Windows prebuild workflow](.github/workflows/windows-prebuild.yml) 自动构建。

## 全新 Windows 环境

1. 下载并解压 zip 到没有空格/中文的路径，例如 `U:\pa019`。
2. 在 PowerShell 进入目录 `U:\pa019\sunone_aimbot_2`。
3. 安装 Visual Studio Build Tools 的 C++ 工作负载：

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\tools\setup_toolchain.ps1
   ```

   看到 `[OK] MSVC installed at ...` 即可。若它继续安装 CUDA/TensorRT，可以直接 Ctrl+C 停掉（DirectML 版本不需要）。
4. 重新打开 PowerShell，补齐 CMake/Ninja：

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\tools\setup_dml_env.ps1
   ```

5. 构建并运行：

   ```powershell
   .\BUILD_AND_RUN.bat
   ```

第一次编译需要几分钟。成功后脚本会把模型复制到 `build\dml\Release\models` 并启动 `ai.exe`。按 `Home` 打开中文菜单。

## 当前版本（v0.18.21）

- 左侧只保留 4 个页面：基本设置、输入设备、快捷键、使用提示（必读）
- 基本设置直接修改自瞄、压枪、识别、自动开火参数，不再显示节点流程图
- 深蓝黑 + 青色 UI、58px→46px 紧凑参数行、720×680 默认窗口
- 参数滑条拖动时只改草稿值，松手才提交运行参数，避免每帧复制并验证节点图
- 新装默认值：自瞄速度 0.02、丢失 2 帧、提前量 0.02、置信度 0.90、压枪开+强度 1.0、卡尔曼开、锁定开、头优先
- 「恢复 v0.18.4 有效基准参数」「应用并保存配置」按钮
- 触发按键可在基本设置里改：自瞄键、压枪开镜键、压枪开火键
- 检测框显示开关
- 检测框：`OverlayOutput.enabled`；当前 `game_overlay_enabled` 新装默认开启（可在基本设置关闭）
- 压枪与自瞄按 v0.18.4 的行为配合（v0.18.5 的错误缩放已回滚）
- v0.18.10 审查修复：锁定复选框（经由局部否决值真正生效）、保存失败不再假报成功、F4/撤销后旧滑条草稿同步、空触发键显示「无」、使用提示与当前 UI 一致
- v0.18.11 视觉改版：暖黑炭灰 + 琥珀橙强调、顶部 PUBG 参数面板状态、绿色主按钮；逻辑同 v0.18.10
- v0.18.12 真实截图检查后修复提示文字裁切（全部自动换行）
- v0.18.13 按参考图重做顶部标题栏和横向标签导航，去掉左侧栏和基本设置冗余说明文字
- v0.18.14 默认打开/关闭 GUI 的按键从 Home 改为 F12；旧配置的 Home 自动迁移为 F12；已用 Windows 自动测试验证 F12 隐藏并恢复窗口
- v0.18.15 修复云电脑里界面透明/看不见：旧默认 overlay_exclude_from_capture=true 会把窗口从云桌面捕获中排除；新默认不排除、不透明度255，并在「基本设置 → 界面显示」提供开关
- v0.18.16 压枪需要识别到有效目标才生效，丢失最多保留3秒后取消；基本设置新增「瞄准死区（像素）」1~50可调（默认2）；新增「空弹保护」：读取屏幕下方中央弹药 HUD 的红色0，空弹时暂停自瞄、自动开火和压枪，正常白色弹药数字出现后立即恢复
- v0.18.17 用真实 PUBG PC 720p/1080p 空弹视频逐帧校准空弹 HUD（数据见 docs/ammo_hud_validation.md）：扩大弹药检测区、真实红 0 不再被顶部裁切、采样约20Hz；换弹中红 0 暂时消失时保持暂停，直到白色弹药数字重新出现再恢复
- v0.18.18 优化与安全配置：F10 强制恢复控制台（录屏/云桌面可见、不透明度255、界面缩放1.0、窗口居中置前），F12 重新打开时也会自动恢复录屏可见；F9 紧急暂停输出并调出控制台，顶部显示「已暂停」，F3/恢复输出按钮继续；默认开启「仅 PUBG 在前台时输出」；基本设置新增界面缩放、目标丢失后压枪保持秒数；F9/F10 可在快捷键页改键。说明见 docs/safety_recovery.md
- v0.18.19 武器与倍镜：新增武器 HUD 图标自动识别（自动步枪/连狙/栓狙，置信度默认90%才切换，否则保留上一档）；新增连狙/栓狙瞄准速度与压枪倍率、左右/上下瞄准速度分别调、身体/头部瞄准点 Y 偏移；新增手动倍镜档位及每档压枪倍率（2x1.69、3x2.46、4x3.27、6x4.9、8x6.5，公开数据先验可调）。倍镜自动识别未做（HUD无倍镜文字/准星模板不足，避免误切）；详见 docs/weapon_scope_recognition.md
- v0.18.20 4x 倍镜开镜自动识别：仅在 ADS 时跑 0.78MB 灰度小模型识别 4x，置信度默认≥90%且连续2次命中才采用；松开开镜/低置信度回退手动「当前倍镜」。3x 及其他倍镜继续手动（3x 自动跨视频验证不稳定）；背包图标/罗盘方案评估后未采用。详见 docs/scope_auto_4x.md
- v0.18.21 倍镜识别真实视频验证+重训：下载多个公开YouTube实机/教学录像，人工确认开镜倍镜后重训；M416真实4x留出高置信召回 1/28→23/28；8x视频高置信误判3x 42/124→0/124；8x/2x/红点/全息/6x高置信4x误判0。3x自动仍未启用，重叠加层/部分雪地仍会漏。来源和验证对比见 docs/scope_validation_real_sources.md
- Windows CI 的 CTest 7/7 通过

完整修复历史和许可说明见 `FORK_NOTES.md`、`README_CN.txt`、`LICENSE`、`THIRD_PARTY_NOTICES.md`。

## 相关链接

- 上游 SunOner2：<https://github.com/SunOner/sunone_aimbot_2>
- PUBG head/body 模型：<https://github.com/NotAlley233/PUBG-AiAim>
- 之前的 PUBG-AiAim 上游分支：<https://github.com/GZ-Alinx/PUBG-AiAim>
