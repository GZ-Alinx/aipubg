# DJJ / 大将军 · 训练平台（Windows）

> **产品品牌：DJJ / 大将军**。目录、工程名（`sunone_aimbot_2`）与部分历史文件仍沿用旧名以保持兼容。
> 首次启动会显示 **DJJ 登录 / 激活门禁**：账号由管理员发放；登录后还需有效授权（卡密激活/续期）才能进入主界面。授权由 Cloudflare 服务端校验，设备默认 1 台。
> 详见 [DJJ 登录与授权](docs/DJJ.md)。管理后台：`https://djj-license.itadminlx.workers.dev/admin`（仅管理员）。
>
> 下面保留原有 PUBG 中文版说明；项目定位已改为 DJJ 训练平台。

---

# SunOner2 PUBG 中文稳定版

基于 [SunOner/sunone_aimbot_2](https://github.com/SunOner/sunone_aimbot_2)（MIT）修改的 PUBG 中文界面简化版。
源码和预编译运行包都在本仓库。**不想安装编译工具的直接下载预编译包。**

> 仅供学习、研究和测试。使用第三方辅助程序可能违反游戏用户协议并导致账号处罚，风险自负。

## 下载最新版（推荐，不需要 Visual Studio）

打开 **[Releases](https://github.com/GZ-Alinx/sunone2-pubg-cn/releases/latest)**，下载：

**`pubg-assist-v0.18.23-prebuilt-win64.zip`（约 62MB）**

1. 解压到任意路径，例如 `M:\pubg-v0.18.23-prebuilt`。
2. 双击 `Start_AI.bat`（或 `ai.exe`）。
3. 按 `Home` 打开菜单。

已带 `ai.exe`、模型、OpenCV、DirectML/ONNX Runtime 和 VC 运行库。**不需要 Visual Studio / CMake / Ninja，也不用联网下载依赖。**
SHA-256：`2e5d95c28704eb7bff9fa00a71355585e3d1a5b945722143048f309148560025`

如果预编译包提示缺 DLL：

```powershell
Invoke-WebRequest 'https://aka.ms/vs/17/release/vc_redist.x64.exe' -OutFile "$env:TEMP\vc_redist.x64.exe"
Start-Process "$env:TEMP\vc_redist.x64.exe" -ArgumentList '/install','/passive','/norestart' -Wait
```

## 从源码自己构建（可选）

下载 `pubg-assist-v0.18.23-redesign-offline-full.zip`。这个 zip 包含源码、OpenCV 4.13.0 DML 预编译文件、OnnxRuntime/DirectML NuGet 包、模型和 `BUILD_AND_RUN.bat`。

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

第一次编译需要几分钟。成功后脚本会把模型复制到 `build\dml\Release\models` 并启动 `ai.exe`。按 `F12` 打开中文菜单。

## 当前版本（v0.18.23）

**全新深空灰 + 极光蓝界面（Direction A，融合 B 的刻度/等宽数字细节）**

- 46px 标题栏 + 176px 左侧导航（设置 / 输入设备 / 快捷键 / 快速上手），替代旧顶部标签栏；标题栏含品牌、版本、`● 已加载/已暂停` 状态与最小化/最大化/关闭。
- 基本设置改为双列分组面板：瞄准、追踪与预测、压枪、目标识别、武器与倍镜；下方继续：倍镜与枪型倍率、空弹保护、界面显示、安全、自动开火与触发键。
- 所有设置项保留原参数与数据绑定：统一开关、4px 轨道滑块 + 可直接输入的数值框、下拉、按钮；支持鼠标悬停与 150ms 过渡反馈。
- 「恢复稳定基准」「应用并保存」固定在页头；配置导入/导出在左侧「配置档案」；`已自动保存`、武器 HUD 识别结果、`已加载/已暂停` 各有固定状态位。
- 默认窗口 **960×680**；旧 720×680 默认尺寸自动迁移一次；窗口变窄时自动折叠为图标侧栏，且可手动折叠；窄窗口自动回落为单列布局。
- 保留 v0.18.22 的全部能力：倍镜自动识别已移除（倍镜仅手动选择与倍率）；`.pubgprofile` 配置导出/导入同时保存 `config.ini` 与 `node_graphs.ini`，导入前自动备份；稳定基础参数一键恢复（自瞄速度0.03、死区8、左右1.33/上下1.20、体/头偏移0.27、丢失帧7、提前量0.01、压枪1.4、丢失保持0.3、置信度0.90、只瞄身体、检测框关等，详见 `docs/stable_base_profile.md`）。
- 验证：Windows CI CTest 7/7 通过；F12 开关、F10 恢复控制台、F9 紧急暂停、侧栏切换、侧栏折叠均有真实截图验证。

完整修复历史和许可说明见 `FORK_NOTES.md`、`README_CN.txt`、`LICENSE`、`THIRD_PARTY_NOTICES.md`。

## 相关链接

- 上游 SunOner2：<https://github.com/SunOner/sunone_aimbot_2>
- PUBG head/body 模型：<https://github.com/NotAlley233/PUBG-AiAim>
- 之前的 PUBG-AiAim 上游分支：<https://github.com/GZ-Alinx/PUBG-AiAim>
