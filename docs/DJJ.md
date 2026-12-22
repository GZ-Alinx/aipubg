# DJJ / 大将军 · 登录与授权

产品品牌：**DJJ / 大将军**（训练平台）。目录与工程文件名继续沿用 `sunone_aimbot_2` / `pubg-assist` 以保持源码与构建兼容，不重命名工程结构。

## 启动门禁

首次启动 `ai.exe` 不再直接进入主界面：

1. `overlay/djj_auth.cpp` 读取/生成设备标识（MachineGuid + 卷序列号 + 计算机名 + 用户名 → SHA-256），并尝试恢复 DPAPI 加密的 `djj_session.dat`（仅勾选“在此设备保持登录”时写入）。
2. 先显示 **DJJ 登录页**（邮箱 + 密码 + 在此设备保持登录 + 显示密码）。账号由管理员在后台发放，不提供自助注册。
3. 登录成功仅代表账号有效。只有服务端返回 `licensed=true` 且 `reason=none` 才会进入原主界面；否则进入 **激活/续期页**：
   - 输入激活码 → 检查激活码（`/api/card/preview`，显示套餐/时长/预计到期）→ 确认激活/续期（`/api/card/redeem`）。
   - 成功显示回执编号、卡密尾号、新的到期时间；时间统一按北京时间显示。
   - 到期、暂停、撤销、设备上限、账号受限都有明确提示与下一步指引。
4. 只有通过门禁后，主程序才启动采集/推理/鼠标/键盘工作线程。运行中每 5 分钟向 `/api/auth/session` 复核；失权后鼠标与游戏内悬浮输出立即停止，界面回到门禁。
5. 基础反调试（`IsDebuggerPresent` / `CheckRemoteDebuggerPresent`）会让调试环境下的授权检查返回未授权。该层不是绝对防护。

授权服务端：`https://djj.lingwsec.com`（Cloudflare Workers + D1；管理后台 `/admin`）。客户端网络层在该域名无法解析/未连通时会自动回退到备用 `https://djj-license.itadminlx.workers.dev`（同一 Worker）。
客户端常量：`overlay/djj_auth.cpp` 的 `DJJ_API_BASE_URL`。绑定自定义域名后改这一处重新构建即可。

## 截图/UI 预览参数

- `ai.exe --node-editor-preview`：跳过登录门禁，直接看主界面预览（不启动采集/输入）。
- `ai.exe --djj-login-preview`：直接看 DJJ 登录门禁（不联网，不需要账号）。

## 安全边界

- 服务端裁决授权（到期/暂停/撤销/设备绑定/卡密一次性），客户端只显示服务端结果。
- 登录会话为短期随机 token，服务端仅保存哈希；设备头 `X-Device-Id` 与登录会话绑定。
- 记住登录的 token 用当前 Windows 用户的 DPAPI 加密，复制 `djj_session.dat` 到其他用户/机器不能解密；不勾选则只在内存。
- 客户端本地运行功能无法保证“绝对不可破解”。当前已加门禁、设备绑定、周期复核、多点输出守卫与基础反调试；需要更强保护时应接入代码签名 + VMProtect/Themida 等商业加壳和更彻底的服务端化。
