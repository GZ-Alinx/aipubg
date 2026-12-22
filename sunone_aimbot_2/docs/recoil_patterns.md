# 逐枪压枪弹道（2026-12-22 数据刷新）

## 结论：现在用哪套数据

**主数据：`pubg_derecoil` 的真实游戏内实测曲线**（[Ryanshuai/pubg_derecoil](https://github.com/Ryanshuai/pubg_derecoil)，master 2026-08-16）。
**补缺数据：Kava4 默认无配件弹道，按 `pubg_derecoil` 自己的归一化方法换算**（而不是之前直接把 Kava4 的 `kava * SensSetting` 当 counts 用）。

之前版本的错误：Kava4 的 Lua 数值是 `MoveMouseRelativeFractional(dx * kava * SensSetting, ...)` 的**原始单位**，不是本程序应发送的鼠标 counts；我们直接乘 `kava` 当 counts，导致压枪幅度比实测大约 **2.2–3.2 倍**。这会让压枪拉过头，灵敏度再一变就更不可用。

`pubg_derecoil` 的做法（`tools/import_kava4.py`）：

- 以实测 `m416` 裸枪曲线（1446 计数）对 Kava4 `M4166` 原始总计 3200 单位，得到换算 **`UNIT_COUNTS = 0.4520`**；
- **不再乘 Kava4 的 `kava`**；Kava4 的 `SensSetting` 是玩家灵敏度，也不在数据里乘；
- 默认无配件档位；
- 用 10 个最后非零段的平台中位数补齐到 40 发 / 以该枪实测 RPM 计算的时长（避免弹匣后半段没补偿）。

本次接入：

| 来源 | 武器 | 数量 |
|---|---|---|
| **实测曲线**（`data/curves/*__bare.json`，red_dot / standing / 无配件） | m416, m762 (Beryl), ace32, aug, groza, scar, mg3, mp5k, p90, vector, mk14, vss | 12 |
| **Kava4 归一化 seed**（raw × 0.4520，按 RPM 补到 40 发） | akm, famas, g36c, js9, k2, m249, mp9, qbz, tommy, ump45, uzi | 11 |

未覆盖（仍走固定压枪回退）：M16、Mk47、Mini14、SKS、SLR、Mk12、Dragunov、栓狙、霰弹枪等。

## 实测数据的采集前提（非常重要）

`pubg_derecoil` 的来源注释（`config.py`）写明，实测曲线采集于：

- **General Sensitivity = 30**
- **Aim (ADS) Sensitivity = 50**
- **Scoped Sensitivity = 50**，且每个倍镜滑块保持默认 **50**
- **垂直灵敏度倍率 = 1.0**
- **DPI = 2000**（作者环境）
- 姿势：站立；裸枪无配件；**红点 / 1x** 瞄具；全部为 2026-08-01 之后在训练场用屏幕抓帧 + 真实注入计数量出来的曲线，不是估算或移植。

`pubg_derecoil` 把这些作为“坐标定义”；不按这套设置，数据就不能直接照搬。

### 客户端已加入的自动灵敏度换算

为避免“必须改成作者的灵敏度才能用”，「基本设置 → 压枪」下新增：

- `游戏瞄准灵敏度（50=基准）` → 1x 红点/全息/机瞄使用的 ADS 滑块
- `当前倍镜灵敏度（50=基准）` → 2x 及以上当前倍镜对应的滑块值
- `垂直灵敏度倍率（1.0=基准）`

换算按 PUBG 社区通行的**对数滑块**模型（+50 约等于 10 倍转速）：

```
sliderScale = 10 ^ ((50 - 当前滑块) / 50)
vsmScale    = 1 / 垂直灵敏度倍率
最终强度    = 弹道压枪强度 × 当前枪 profile 计数 × sliderScale × vsmScale
```

- 当 ADS/倍镜 = 50、垂直倍率 = 1.0 时，换算系数 = 1，即直接使用实测 counts。
- 例如：ADS 调到 40 → 系数 ≈ 1.585（压得更深）；60 → ≈ 0.631；垂直倍率 1.2 → 0.833。
- General 灵敏度主要影响腰射；ADS 下主要看 Aim/Scoped 滑块，所以客户端用 Aim / 当前倍镜两个输入。
- 其它设置（瞄准/倍镜 50、垂直 1.0）时，即使不改游戏设置也能靠自动换算获得接近实测的 counts；但最稳的验证方式仍是按上面一组设置先跑。

## 触发逻辑

- 需要：`启用压枪`、开火键、右键（`button_zoom` / 默认 RightMouseButton）、`逐枪压枪弹道` 开启，并且 HUD 识别到该枪 code。
- **不要求画面中出现目标**（宏式下拉）。`压枪跟随自瞄启用` 关闭时 = 常驻；打开时只有自瞄输出激活才压。
- `弹道压枪强度` 默认 1.0；用于微调残余误差（特别是配件、不同倍镜）。
- 子弹打空（ammo guard）、前台限制、暂停 F3、编辑框输入捕获仍会暂停输出。
- HUD 每 **100ms** 采样一次（原来是 200ms），切换枪械时更快换到新 profile；同一把枪重复识别不会重启弹道，切换 code 才会从该枪第 1 步开始。
- 逐枪弹道不乘旧倍镜/枪型倍率；旧的固定强度、倍镜/枪型倍率、目标丢失保持只作为未知武器回退。

## 测试情况（必须如实说明）

已在本机/Windows CI 完成：

- Windows 构建成功；CTest **8/8** 通过（新增 `recoil_profile_regressions`：23 个 profile：12 measured + 11 seed；检查编号唯一、坐标/延时范围、总时长一致、source 正确）。
- 数据对比：对重叠的 10 把 Kava 武器，原 Kava 总 counts 是实测 derecoil 裸枪的 **2.2–3.2 倍**（MG3 6.6 倍）；采用 `UNIT_COUNTS=0.4520` 归一化后，Kava 原始 seed（如 M416 1446）与实测（1489）在约 3% 内，MP5K 约 17% 低（与 derecoil 原文一致，属于保守 seed）。
- 设置界面截图确认新增控件正常（`djj-license/docs/client-recoil-settings.png`）。

**没有任何游戏内实弹测试**（本机是 macOS，不能运行 PUBG/Windows 游戏）。因此：

- 实测曲线是“在作者那套设置/版本”下测的；PUBG 版本更新、后坐力改动、你的实际灵敏度/倍镜/配件/分辨率差异都可能让效果偏离。
- 目前只接入 **裸枪 + 红点/1x** 的实测曲线；2x+ 倍镜与配件自动识别未完成，2x+ 使用同一曲线（只按灵敏度滑块换算），可能偏浅/偏深。
- 建议你按以下顺序实测并把结果发我，我再继续选参数：
  1. 先设垂直 1.0、Aim 50、各倍镜 50，其他随意；
  2. 训练场拿 M416 裸枪 + 红点，打 30 发，看准星上飘还是下坠；
  3. 只调「弹道压枪强度」（0.7–1.3）到稳定；再测 M762、AKM、MP5K、Vector 验证自动切换；
  4. 配件与倍镜分别记录偏差方向和幅度，后续可再接入 `pubg_derecoil` 的配件/倍镜实测曲线（其数据里有 M416/M762/MP5K/Vector 的多组配件曲线）。

## 来源与许可

- [Ryanshuai/pubg_derecoil](https://github.com/Ryanshuai/pubg_derecoil)（实测数据 `data/curves/`、数据换算 `tools/import_kava4.py`、设置说明 `config.py`）。仓库未见明确 LICENSE 文件；本项目仅本地研究/测试使用，公开分发或商用前请与原作者确认。
- [Kava4 / PUBG-LOGITECH-NO-RECOIL](https://github.com/Kava4/PUBG-LOGITECH-NO-RECOIL)（MIT，Copyright (c) 2026 Kava）——仅用于未被 derecoil 实测覆盖的武器 seed；许可文本在 `third_party/Kava4-PUBG-LOGITECH-NO-RECOIL-LICENSE.txt`。
- PUBG 灵敏度对数滑块与倍镜灵敏度的解释参考：[DOR — PUBG Sensitivity Test](https://clip.dor.gg/en/blog/pubg-sensitivity-range)（社区换算，不是 Krafton 官方公式）。
- 使用压枪宏可能违反游戏用户协议，账号风险由使用者承担。

## 2026-12-22 rev2：修复“只有前 30 发压枪”

排查到两个原因，均已修复：

1. **旧 Kava 数据尾部归零**：Kava4 的默认档位只有约 30 发有效段，后面是 `(0,0)` 尾部；之前直接照搬，40 发扩容弹匣后 10 发落在零段里，看起来就是“30 发后不压了”。
   - 新版实测曲线覆盖到 40 发；并且 **全部 23 个 profile 都用持续段（sustain plateau）延长到 12 秒**：
     - 实测曲线：取弹匣中段（30%–75% span）的平均每步 dy 作为持续段；
     - Kava4 seed：用原 import 逻辑的平台中位数；
   - 普通 30 发、扩容 40 发、M249/MG3 长弹链都落在 12 秒覆盖范围内，不再出现“30 发后停止/回零”。
2. **空弹保护的红色数字误判**：之前 `HasRedZeroGlyph` 只要在底部弹药 HUD 找到任意带中孔的红色数字（0/6/9/8）就认为“空弹”。低弹量时整个弹量数字会变红，例如 40 发扩容弹匣打到剩 10 发时红色“10”里的“0”被误判为空弹 → `ammoBlocked` 直接停掉压枪，正好是打完前 30 发。
   - 现在要求：**红色数字轮廓只有 1 个、形状确实是 0、且没有白色数字** 才判定空弹；“10/20/30/40”等多位数字不会被当成空弹。
   - 空弹保护状态切换会在控制台打印 `[AmmoGuard] HUD empty -> aim/recoil paused` / `resumed`，便于确认。
   - 如果仍遇到误停，可在「基本设置 → 空弹保护」临时关闭开关；关闭后请自己注意停火/换弹，避免空枪继续下拉。

验证：重新生成 profile（23 个，全部 12000ms 时长，含 12 measured + 11 seed）；Windows 构建与 CTest 见下一次构建结果。

## 2026-12-23 自动切换可观测性与 UI 简化

- 逐枪切换现在由 HUD 识别的具体 code 驱动；门限改为 `margin >= 0.08` + 最低相似度 0.55，标准坐标失败后在 ±180/±60 参考像素内搜索（防 HUD 缩放偏移）；同枪型换枪也写入 `[WeaponHUD]` 日志。
- 「压枪」区显示当前识别枪与弹道状态（`当前压枪弹道：m416 · 待机/触发中`）；未覆盖的枪显示固定回退。设置页已移除灵敏度/置信度滑块，只保留 `弹道压枪强度` 比例；基准灵敏度（ADS 50 / 倍镜 50 / 垂直 1.0）与逐枪数据内置。
- 「人物识别区域」新增大小滑块（240–1280 px，默认 320），对应 CaptureSource 的 detection_resolution（居中方形采集区域）。

## 2026-12-23 默认压枪只用于无专属弹道的枪

- 新稳定配置（用户 `pubg_assist_stable_v2.pubgprofile`）把图里的 `RecoilStrength` 设为 0；该配置已随包放在 `profiles/`。
- 规则明确为：
  - **有专属弹道（23 把）**：只用逐枪数据 × `弹道压枪强度`；不叠加 `压枪强度`、默认回退、倍镜/枪型倍率（这些“其余地方不生效”）。
  - **没有专属弹道**（M16、Mk47、连狙/栓狙/霰弹枪，或 HUD 未识别 code）：走旧的默认压枪（需要 targetSeenRecently + `recoil_target_hold_sec`），强度使用节点值；当节点值为 0（用户新 profile 的情况）时，自动使用 `easynorecoilstrength`（默认 1.4）作为**默认回退强度**。控制台打印 `[RecoilFallback] ... using default recoil strength=1.4`。
  - 默认回退仍乘旧的枪型/倍镜倍率；逐枪分支不使用这些倍率。
- 新默认/恢复稳定基准参考用户 profile：aim_speed_x=1.34、body_y_offset=0.43731778860092163、lookahead=0.10、max_missed_frames=1、overlay_x=10、overlay_y=147；稳定基准的 RecoilStrength 为 1.4（仅回退；逐枪不用）。`profiles/pubg_assist_stable_v2.pubgprofile` 可直接在配置档案导入，内容保持用户导出的原样。
