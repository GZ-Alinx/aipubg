# 倍镜识别：真实网络视频验证与重训（2026-12-22）

本文件记录 v0.18.21 的验证数据来源、训练/测试划分、和老模型的对比。数据全部来自公开 YouTube 实机/教学录像；推断只看画面、不读内存。
验证单位为 1fps 抽帧并人工确认“确实开镜、倍镜类型正确”的帧；不是完整逐帧统计，也不是对所有皮肤/分辨率的保证。

## 数据来源（本次实际下载）

| 视频 | 时长 | 用于 |
|---|---|---|
| [PUBG: 3x suppressed Beryl spray](https://www.youtube.com/watch?v=iskzCilYSUo) | 20s | 真实 3x 实机（早期训练集） |
| [This is why you should use Beryl 3x Spray!](https://www.youtube.com/watch?v=q6zJWQCQn-U) | 16:42 | 真实 Beryl 3x 长录像；新模型 3x 负样本/正样本 |
| [PUBG PC gameplay \| SKS \| Mini 14 \| 3x SCOPE](https://www.youtube.com/watch?v=qX21T0NV42o) | 96s | 真实 3x 混合片段（未用于训练） |
| [M416 + 4x SCOPE SPRAY \| NO RECOIL](https://www.youtube.com/watch?v=zQMzS_SazYI) | 25:31 | 真实 M416 4x 长录像；0–899s选帧训练，900s后留出验证 |
| [M416 4x Scope is TOO GOOD](https://www.youtube.com/watch?v=13em-LNEQJw) | 14:24 | 雪地真实 4x + 红点/腰射混合；人工确认的 4x 帧用于训练和验证 |
| [The SECRET to the 4X Scope (WackyJacky)](https://www.youtube.com/watch?v=C85-N6Ol0Y4) | 3:56 | 4x 教学；带大量图形叠层（困难负例/局限验证） |
| [Learn How to Control AR Recoil Like a Pro! (2025)](https://www.youtube.com/watch?v=boVJIYNZWmQ) | 10:44 | 4x 训练场片段（610–619s附近） |
| [GUIDE: How to RANGE FIND with the NEW 4X SCOPE](https://www.youtube.com/watch?v=E_UnvPeCm78) | 2:50 | 2026 版 4x 教学（早期训练集） |
| [GUIDE: How to AIM with the NEW 6X SCOPE](https://www.youtube.com/watch?v=Au8poih5XY4) | 4:45 | 6x 负样本 |
| [PUBG PC \| Mk12 with 8x Scope](https://www.youtube.com/watch?v=79GsmTvOgKE) | 2:04 | 8x/近战腰射/红点负样本；84s后留出 |
| [Suppressed M416 2x Scope Double Spray](https://www.youtube.com/watch?v=KNuBX4PR0Pk) | 38s | 2x 负样本 |
| [Red Dot VS Holo comparison](https://www.youtube.com/watch?v=KQscqLbF8L0) | 26s | 1x 红点/全息负样本 |
| [How To SWAP RETICLE SHAPE (PUBG PC)](https://www.youtube.com/watch?v=WVDFmU5DGLY) | 21s | 1x 准星负样本 |
| [PUBG PC ERANGEL SOLO SNIPER FPP — NO AMMO CLUTCH](https://www.youtube.com/watch?v=D4JvtvE0_JY) | 60s / 6s(1080p) | 真实混合 HUD、无弹匣等场景（武器 HUD 数据源） |

说明：本地还保留一段 2017 年旧版 4x ACOG 实机 35s 片段用于基础训练；其原始链接未记录，不列入本次外测结论。`C85` 的4x画面有教学图形叠层，使用它作负例/局限说明，不作为“纯实机成功率”的主证据。

## 真值怎么来

- 4x 测试集：来自 `zQMzS_SazYI` 最后 631 秒中，按“中心暗环 + 当前模型候选 + 人工放大检查”筛出的 **28 帧**；全部逐帧目视确认为 4x ACOG 开镜；它们不在训练中使用。
- 13em 验证：人工确认的 14 帧真实 4x（雪地地图，未用于模型8/9以外的旧验证；其中 14 帧参加了 v0.18.21 的最终训练，所以 v0.18.21 上只看“是否高置信”，不当独立泛化结论）。
- 负样本 4x：6x 教学（30帧独立测试）、8x 视频留出后40s、2x 视频38帧、红点/全息45帧。
- “高置信”指 softmax `p(4x) >= 0.90` 且领先其他类 >=0.20；运行时会再要求连续2次（约200ms间隔）。

## 对比：v0.18.20 → v0.18.21

v0.18.21 用上述真实长录像重训了小模型（模型大小和推理开销不变：0.78MB，约2ms/次，仅ADS时5Hz采样）。

| 验证集 | v0.18.20 高置信 4x | v0.18.21 高置信 4x |
|---|---:|---:|
| M416 真实4x留出 28帧 | 1 / 28 | **23 / 28** |
| 13em 人工4x 14帧（v0.18.21训练含） | 0 / 14 | 5 / 14（14/14 判为4x） |
| boV 2025 4x片段 | 4 帧 | **11 帧** |
| 旧版4x留出 148帧 | 148 / 148 | 148 / 148 |
| 2026 4x教学留出 5帧 | 5 / 5 | 5 / 5 |
| 8x 视频高置信4x | 0 | **0** |
| 2x 视频（Hough确认8帧2x开镜，其余多为腰射）高置信4x | 0 | **0** |
| 红点/全息 高置信4x | 0 | **0** |
| 6x 教学高置信4x | 0 | **0** |

同时发现并修复了一个高危混淆：v0.18.20 把 8x 视频中大量帧以 >=90% 置信度判成 **3x**（42/124 帧）。v0.18.21 加入真实8x/2x/红点/全息负样本后，该视频高置信3x为 **0/124**。

## 仍然存在的局限

- `C85` 4x教学（含大量图形叠层）高置信4x仍为 0；`13em` 仅 5/14 高置信（全判4x）。说明重叠加层、雪地/新样式仍会降低召回。
- 3x 自动仍不启用：新模型在 Beryl 3x 上明显改善，但4x混剪/其他画面仍会被误判为3x（13em上高置信3x 27帧）。3x/2x/6x/8x 继续手动。
- 以上是 1fps 采样的经验验证，非完整逐帧精确率/召回率；是否再放宽阈值（如80%）需更多独立样本，本次不擅自放宽。

## 结论

- v0.18.21 保持“只自动切4x、低置信度回退手动、手动值不被覆盖”；3x及其他手动。
- 资源：0.78MB ONNX，OpenCV DNN 0.33ms前向、预处理+前向约2ms/次；只在 ADS 时5Hz，平均 <1% 单核。
- 不把 `C85`/`13em` 的困难样本当作“已验证全部成功”；建议遇到不切时手动选当前倍镜仍照常压枪。
