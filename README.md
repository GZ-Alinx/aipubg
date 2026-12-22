# aipubg · PUBG 训练辅助

> **项目已于 2026-12-23 由 `sunone2-pubg-cn` 更名为 `aipubg`。** 原 GitHub 地址会自动重定向到本仓库。
> aipubg 是基于 [SunOner/sunone_aimbot_2](https://github.com/SunOner/sunone_aimbot_2)（MIT）深度改造的 Windows PUBG 训练/研究辅助：
> 人物检测、追踪、自瞄、**逐枪压枪弹道自动切换**、HUD 武器识别、DJJ 登录/激活授权门禁。
>
> 仅供学习、研究和测试。使用第三方辅助程序可能违反游戏用户协议并导致账号处罚，风险自负。

- 最新版本：**v0.18.23**（2026-12-23 更新）
- 下载：[Releases](https://github.com/GZ-Alinx/aipubg/releases/latest)
- 管理后台：<https://djj.lingwsec.com/admin>（仅管理员）
- 配置档案：[profiles/pubg_assist_stable_v2.pubgprofile](profiles/pubg_assist_stable_v2.pubgprofile)

---

## 下载最新版（推荐，不需要 Visual Studio）

打开 **[Releases](https://github.com/GZ-Alinx/aipubg/releases/latest)**，下载：

**`pubg-assist-v0.18.23-prebuilt-win64.zip`**

- 大小：`68,691,561` 字节
- SHA-256：`3e6c566de11a8e98475a62eeaf849479624eb012830d4b872e5940c9fad3d198`

1. 先完全退出旧 `ai.exe`（`F2` 或任务管理器结束 `ai.exe`）。
2. 解压到原目录覆盖（或新目录）；不要直接在压缩包预览里运行。
3. 双击 `Start_AI.bat`（或 `ai.exe`）。
4. 首次启动会显示 **DJJ 登录 / 激活门禁**：账号由管理员发放；登录后输入激活码（或续期）进入主界面。
5. 按 `Home` 打开菜单；`F12` 隐藏/显示窗口，`F3` 暂停，`F2` 退出。

升级说明：

- 预编译包**不含 `config.ini` / `node_graphs.ini` / `djj_session.dat`**，覆盖解压不会清掉旧配置/节点图/登录会话。
- 包内带 `profiles/pubg_assist_stable_v2.pubgprofile`。可在「基本设置 → 配置档案 → 导入」加载，或点「恢复稳定基准」。
- 首次运行会自动创建 `config.ini`；看到 `[Config] Config file does not exist, creating default config` 是正常的首次初始化日志。
- 校验下载：
  ```powershell
  Get-FileHash .\pubg-assist-v0.18.23-prebuilt-win64.zip -Algorithm SHA256
  ```
- 已带 `ai.exe`、模型、OpenCV、DirectML/ONNX Runtime 和 VC 运行库，不需要 Visual Studio / CMake / Ninja，也不用联网下载依赖。
- 如果提示缺 DLL，可安装 VC 运行库：
  ```powershell
  Invoke-WebRequest 'https://aka.ms/vs/17/release/vc_redist.x64.exe' -OutFile "$env:TEMP\vc_redist.x64.exe"
  Start-Process "$env:TEMP\vc_redist.x64.exe" -ArgumentList '/install','/passive','/norestart' -Wait
  ```

源码完整离线包：`pubg-assist-v0.18.23-redesign-offline-full.zip`（`94,909,984` 字节，SHA-256 `aee848fe9761dcde18ef9adda6289d326cbc81bea467a66cc033da3ebb0d8eba`）。

---

## 当前版本能力（v0.18.23）

### 逐枪压枪弹道自动切换

- HUD 每 **100ms** 读取右下角两个武器槽，取较亮槽（当前手持武器）做 37 类图标匹配；换枪后自动切换到该枪弹道。
- 识别按余弦 **margin >= 0.08** + 相似度 >= 0.55 判定（旧 0.90 阈值已废弃）；默认坐标失败时在 ±180/±60 参考像素内偏移搜索，兼容部分 HUD 缩放/分辨率差异。
- 23 把内置逐枪弹道：
  - **12 把实测曲线**（`Ryanshuai/pubg_derecoil`）：M416、Beryl M762、ACE32、AUG、Groza、SCAR-L、MG3、MP5K、P90、Vector、Mk14、VSS
  - **11 把归一化 Kava4 seed**：AKM、FAMAS、G36C、JS9、K2、M249、MP9、QBZ、Tommy、UMP45、Uzi
  - 全部 profile 延长到 **12 秒**持续段，覆盖 30/40 发弹匣及 M249/MG3 长弹链。
- **无专属弹道的枪**（M16、Mk47、Mini14、Mk12、SKS、SLR、Dragunov、栓狙、霰弹等）：走旧默认压枪回退；有专属弹道的枪**完全不叠加**默认强度、枪型/倍镜倍率。
- 触发：`启用压枪` + 右键瞄准 + 左键开火 + `逐枪压枪弹道` 开启；逐枪模式**不要求画面检测到目标**，对墙也能压。
- `压枪跟随自瞄启用（关闭 = 常驻压枪）`：默认关闭（常驻）。
- 逐枪模式只调 `弹道压枪强度` 比例（默认 1.0，范围 0.25–2.50）；灵敏度基准（ADS/倍镜 50、垂直 1.0）内置，UI 不再显示灵敏度/置信度滑块。
- 5 个诊断入口：设置页「目标识别」显示 HUD code / 相似度 / margin；「压枪」显示当前弹道与触发状态；控制台换枪打印 `[WeaponHUD] ...`；未达门限每 2 秒 `no confident read`；无数据枪回退打印 `[RecoilFallback] ... using default recoil strength=1.4`。

### 弹匣完整覆盖与空弹保护

- 修复“只有前 30 发压枪”：旧数据尾部为 0；现在全部 profile 有 12 秒持续段。
- 修复空弹保护把低弹量红色“10”里的 0 误判为空弹：现在只认**单个红色 0 字形且没有白色数字**才判空。
- 空弹保护切换打印 `[AmmoGuard] HUD empty -> aim/recoil paused` / `resumed`；误停可在「基本设置 → 空弹保护」关闭。

### 人物识别区域

- 基本设置左侧下方新增「人物识别区域 → 人物识别区域大小（像素）」：`240–1280`，默认 `320`。
- 对应 CaptureSource 的 `detection_resolution`（居中方形采集区域）；越大视野越大，但目标更小、推理更慢。

### 稳定配置基准（2026-12-23 用户调整版）

`profiles/pubg_assist_stable_v2.pubgprofile` 可直接导入；默认/「恢复稳定基准」也同步为：

| 项 | 值 |
|---|---:|
| 左右瞄准速度倍率 | 1.34 |
| 身体瞄准点 Y 偏移 | 0.4373（UI 显示 0.44） |
| 预测提前量 | 0.10 s |
| 允许丢失帧数 | 1 |
| 窗口位置 | x=10, y=147 |
| 常驻自瞄 | 关 |
| 逐枪弹道 / 强度 / 跟随自瞄 | 开 / 1.0 / 关（常驻） |
| 默认压枪回退强度 | 1.4（仅无专属弹道枪） |

> 客户端登录/激活界面由 DJJ / 大将军授权系统提供（品牌暂保留）；项目/仓库/文档现已统一使用 **aipubg** 名称。

---

## 实机状态与已知限制（务必先看）

- **尚无真实 PUBG 实机验证记录**：本仓库最新版本的 HUD 自动切枪、默认回退、空弹保护低弹量修复只在构建、单元测试、视频抽帧与 UI 截图层验证过。请先在训练场按下面顺序测试，并把 `[WeaponHUD]` / `[RecoilFallback]` / `[AmmoGuard]` 日志反馈。
- 逐枪数据条件是 **红点/1x、站立、无配件**；2x+ 倍镜与配件未接入（derecoil 有部分配件/倍镜数据，尚未整合）。装了补偿器/握把后通常需要把弹道压枪强度调低。
- M16、Mk47、连狙/栓狙/霰弹等无专属 profile，走默认压枪回退（要求目标可见 + 目标丢失保持 0.3s）。
- 自动切枪依赖 HUD 图标识别；如果枪图标被菜单/背包遮挡或 HUD 缩放异常，会保留上一把枪的 code 或走回退；以 UI「目标识别」和 `[WeaponHUD]` 日志为准。
- 灵敏度自动换算基准为 ADS/倍镜 50、垂直 1.0；如你的游戏灵敏度不同，可用 `弹道压枪强度` 补偿，或改 `config.ini` 的 `recoil_game_*`（高级，UI 已隐藏）。
- KMBox + HDMI 采集的独立硬件方案目前仍是设计调研，**未实现/未包含在本版本**。
- 建议测试顺序：
  1. 先按默认灵敏度（垂直 1.0、Aim 50、倍镜 50），M416 裸枪 + 红点打一梭子，调 `弹道压枪强度`；
  2. 换 Beryl M762 / AKM / MP5K，看设置页「当前压枪弹道」和 `[WeaponHUD]` 是否切到新枪；
  3. 换 M16 等无数据枪，确认 `[RecoilFallback]` 出现且默认压枪生效；
  4. 用 40 发扩容弹匣测试 30 发之后仍压、且 `[AmmoGuard]` 只在真正空弹时停。

详细说明：

- [逐枪弹道数据来源、实测/seed 对比、灵敏度公式、限制](sunone_aimbot_2/docs/recoil_patterns.md)
- [HUD 武器识别门限、偏移搜索、自动切枪修复](docs/weapon_scope_recognition.md)
- [稳定基础参数与配置导入导出](docs/stable_base_profile.md)
- [DJJ 登录与授权](docs/DJJ.md) · [空弹 HUD 验证](docs/ammo_hud_validation.md) · [安全恢复](docs/safety_recovery.md)

---

## 从源码自己构建

### 方式一：GitHub Actions（推荐，不需要本机 Windows 工具链）

1. 更新完整离线源码包 `pubg-assist-v0.18.23-redesign-offline-full.zip` 并上传到 Release `v0.18.23`；
2. 触发：
   ```bash
   gh workflow run windows-prebuild.yml --repo GZ-Alinx/aipubg --ref master
   ```
3. 等构建完成并检查 CTest **8/8**（含 `recoil_profile_regressions`）：
   ```bash
   gh run list --repo GZ-Alinx/aipubg --workflow windows-prebuild.yml --limit 1
   gh run view <run_id> --repo GZ-Alinx/aipubg --log | grep -E 'Test #[0-9]+:|tests passed'
   ```
4. 提升为 Release 资产：
   ```bash
   gh workflow run promote-prebuilt.yml --repo GZ-Alinx/aipubg --ref master -f run_id=<run_id>
   ```

工作流：`.github/workflows/windows-prebuild.yml`（从离线源码包构建 DML `ai.exe` → CTest → 打包；自动带 `models/` 与 `profiles/`，**不打包 config.ini**）；`promote-prebuilt.yml`；`ui-screenshot.yml`。

### 方式二：本机 Windows 构建（可选）

下载 `pubg-assist-v0.18.23-redesign-offline-full.zip`（含源码、OpenCV 4.13.0 DML、ONNX Runtime/DirectML NuGet 包、模型、`BUILD_AND_RUN.bat`）。

1. 安装 Visual Studio Build Tools 的 C++ 工作负载和 CMake/Ninja：
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\tools\setup_toolchain.ps1
   powershell -ExecutionPolicy Bypass -File .\tools\setup_dml_env.ps1
   ```
2. 构建并运行：
   ```powershell
   .\BUILD_AND_RUN.bat
   ```
   或直接 `cd sunone_aimbot_2 && tools\build_dml.ps1`。

---

## 目录说明

| 路径 | 内容 |
|---|---|
| `sunone_aimbot_2/` | Windows 客户端源码（CMake / ONNX DirectML / ImGui）；历史目录名保持兼容 |
| `sunone_aimbot_2/runtime/recoil_profiles.{h,cpp}` | 23 个逐枪弹道 profile（自动生成的数据表） |
| `sunone_aimbot_2/runtime/mouse_thread_loop.cpp` | HUD 识别、逐枪调度、空弹保护、回退、人物区域 |
| `sunone_aimbot_2/overlay/draw_simple.cpp` | 基本设置界面与中文文案 |
| `config.ini` | 默认配置（预编译包不包含，首次运行自动生成） |
| `profiles/` | 用户稳定配置 `.pubgprofile` |
| `docs/` | 项目与验证文档 |
| `models/` | YOLO 人物模型、HUD 武器模板库（`weapon_hud_bank.bin`） |
| `tests/` | 回归测试（含 recoil profile 校验） |

客户端工程目录 `sunone_aimbot_2` 沿用上游名字以兼容构建脚本；项目对外名称统一为 **aipubg**。

---

## 授权与安全

- 客户端登录/激活由 Cloudflare Worker + D1 授权服务提供：<https://djj.lingwsec.com>（备用 `https://djj-license.itadminlx.workers.dev`）；管理后台 <https://djj.lingwsec.com/admin>。
- 账号由管理员发放；卡密/续期/设备绑定在后台管理。默认按套餐限制设备数；当前测试阶段管理员已暂时关闭多设备限制。
- 本项目不读取游戏内存，只做屏幕采集/推理与鼠标输入；但硬件外设/软件宏仍可能被反作弊行为检测，**不保证账号安全**。使用前请自行评估风险并遵守游戏协议。

## 致谢与许可

- 上游：[SunOner/sunone_aimbot_2](https://github.com/SunOner/sunone_aimbot_2)（MIT）
- 人物模型来源：[NotAlley233/PUBG-AiAim](https://github.com/NotAlley233/PUBG-AiAim)
- HUD 武器识别/实测弹道数据：[Ryanshuai/pubg_derecoil](https://github.com/Ryanshuai/pubg_derecoil)
- 补缺弹道 seed：[Kava4/PUBG-LOGITECH-NO-RECOIL](https://github.com/Kava4/PUBG-LOGITECH-NO-RECOIL)（MIT；许可见 `sunone_aimbot_2/third_party/`）
- 灵敏度对数模型参考：[DOR — PUBG Sensitivity Test](https://clip.dor.gg/en/blog/pubg-sensitivity-range)
- 另见 `LICENSE`、`THIRD_PARTY_NOTICES.md`、`FORK_NOTES.md`、`README_CN.txt`。
- 旧版 Python 原型：<https://github.com/GZ-Alinx/aipubg-legacy>（已更名让出 `aipubg` 名称）。
