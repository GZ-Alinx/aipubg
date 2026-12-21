# SunOner2 PUBG 中文稳定版

基于 [SunOner/sunone_aimbot_2](https://github.com/SunOner/sunone_aimbot_2)（MIT）修改的 PUBG 中文界面简化版。
本仓库只保存源码；带 OpenCV、DirectML/ONNX Runtime、模型的一键构建离线包请到 **[Releases](../../releases/latest)** 下载。

> 仅供学习、研究和测试。使用第三方辅助程序可能违反游戏用户协议并导致账号处罚，风险自负。

## 下载最新版

打开 **[Releases](../../releases/latest)**，下载 `pubg-assist-v0.18.9-ui-polish-offline-full.zip`。

该 zip 已包含：

- SunOner2 源码及本仓库的修改
- OpenCV 4.13.0 DML 预编译文件
- Microsoft.ML.OnnxRuntime.DirectML 1.22.0、Microsoft.AI.DirectML 1.15.4、CppWinRT、nlohmann/json
- `yolo26s_pubg.onnx` PUBG head/body 检测模型（来源 NotAlley233/PUBG-AiAim，许可见 `THIRD_PARTY_NOTICES.md`）
- `BUILD_AND_RUN.bat` 一键构建并启动脚本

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

## 当前版本（v0.18.9）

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

完整修复历史和许可说明见 `FORK_NOTES.md`、`README_CN.txt`、`LICENSE`、`THIRD_PARTY_NOTICES.md`。

## 相关链接

- 上游 SunOner2：<https://github.com/SunOner/sunone_aimbot_2>
- PUBG head/body 模型：<https://github.com/NotAlley233/PUBG-AiAim>
- 之前的 PUBG-AiAim 上游分支：<https://github.com/GZ-Alinx/PUBG-AiAim>
