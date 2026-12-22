# 逐枪压枪弹道（v0.18.23 · 2026-12-22）

## 数据来源与许可

- 来源：[Kava4 / PUBG-LOGITECH-NO-RECOIL](https://github.com/Kava4/PUBG-LOGITECH-NO-RECOIL)（MIT License，Copyright (c) 2026 Kava）。
- 原文件：`PUBG-Logitech-No-Recoil.lua`（约 2.9 MB，包含 23 把全自动武器的逐发/逐时间片压枪轨迹与配件档位）。
- 我们只抽取了每把武器的 **默认无配件档位（无 CapsLock / Ctrl / Shift 修饰的默认分支）** 的 `MoveMouseRelativeFractional(x * kava * SensSetting, y * kava * SensSetting)` 序列、时间间隔及该武器的 `kava` 校准系数；原数据的版权与许可文本保留在 `third_party/Kava4-PUBG-LOGITECH-NO-RECOIL-LICENSE.txt`。
- 原数据说明（README / RECOMMENDED-SETTINGS）：调校参考为 **Vertical Sensitivity Multiplier = 1.0、ADS Sensitivity 50、General Sensitivity 50、Targeting Sensitivity 50、Scoped Sensitivity 50**。不同灵敏度/DPI/配件下需要调整「弹道压枪强度」（默认 1.0）或使用原脚本的 `SensSetting` 等价换算。
- 我们**没有**接入 Kava4 的配件档位自动切换（CapsLock/Ctrl/Shift 修饰键）或每把武器的多套配件曲线；目前每把武器只有默认无配件版。

## 已接入的武器（23 个 profile，HUD 识别库可命中的有 21 把）

HUD 识别码 → profile：

`ace32 / akm / aug / famas / g36c / groza / js9 / k2 / m249 / m416 / m762(Beryl M762) / mg3 / mp5k / mp9 / p90 / qbz / scar(SCAR-L) / tommy / ump45 / uzi / vector`

另外包含 `bizon` 与 `dp28` 两个 profile（当前 HUD 识别库没有对应 code，后续扩展识别库时可直接使用）。

HUD 库中其余武器（`m16`、`mk47`、`dragunov / mini14 / mk12 / mk14 / sks / slr / vss` 等 DMR，以及栓狙/霰弹枪）暂无专属弹道表：它们会回退到原来的固定压枪强度逻辑。

## 触发与回退

- 默认开启：`recoil_pattern_enabled = true`。
- 触发要求：`启用压枪 = true`、开火键按住、右键（`button_zoom`/`button_targeting`）按住，且当前识别的武器有 profile。**不再要求画面中先检测到目标**（宏式压枪，对着墙也能按弹道拉）。
- 逐枪模式不乘原来的「倍镜倍率 / 枪型倍率」；使用独立的「弹道压枪强度」（默认 1.0，范围 0.25–2.5）作为统一系数。原来的固定强度、倍镜/枪型倍率、丢失目标保持时间仅作为未知武器的回退分支保留。
- 识别库按 HUD 图标返回具体武器 code（例如 `m416`）；切换武器后 code 变化会从头开始该枪的弹道。识别失败/被遮挡时保留上一把枪，不会乱切。
- `压枪跟随自瞄启用`（`recoil_follow_aim`）：默认关闭 = 常驻压枪（只要开火 + 右键 + 启用压枪就压）；打开 = 只有自瞄输出实际激活（`actions.aim`，需要检测到可瞄目标/自瞄启用）时才压枪。这是为了支持“常驻使用 / 跟随自瞄启用”二选一。
- 子弹打空（`ammo_guard_enabled`）、前台限制、暂停（F3）、输入被编辑框捕获时仍会停止/不输出。
- 回退逻辑仍受 `targetSeenRecently` 约束；逐枪弹道分支不受它约束。

## 实测范围与限制

- 自动识别与逐枪 profile 代码已通过编译与单元一致性测试（`tests/recoil_profiles_tests.cpp`：全部 profile 非空、延时/步数/总时长一致、未知 code 返回空）。
- **实际弹道效果尚未在游戏内实测**：压枪手感与镜头、灵敏度、DPI、FOV、配件、帧率有关，需要你在训练场打 2–3 个弹匣后调「弹道压枪强度」；若使用补偿器/握把/枪托，当前没有配件感知，通常会把强度调低一些。
- 原项目是 Logitech G HUB Lua 脚本；本实现把相同 counts 序列接入本程序鼠标驱动。不同驱动（WIN32/GHUB/MAK CU 等）的实际 counts 缩放可能不同，需要分别校一次「弹道压枪强度」。
- 使用压枪宏/脚本可能违反游戏用户协议，账号风险由使用者承担。
