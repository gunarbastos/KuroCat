# KuroCat 产品更新进度、Bug 追踪与开发铁律文档

> **所有 AI Agent 与开发者在修改代码、回退提交或发版前，必须先完整阅读本文档！**  
> 每次完成功能改动、Bug 修复或版本发布后，必须同步更新本文档对应条目。

最后更新：2026-12-02（当前最新线上版本：`v1.6.3`）

---

## 一、不可违背的产品铁律（修改 / 回退前必查红线）

> 以下条目均为用户明确确认过的核心体验规范。**任何后续重构或 `revert` 操作都绝不允许破坏或顺手回退以下任何一条！**

1. **【红线 · 视觉】被拎起时的前臂必须和坐着时的前臂保持完全一致的外观与配色**
   - 拖拽拎起状态下的前臂（`drawDragLimb` 非背侧前臂）必须严格复刻坐姿（`drawIdleFrontLeg`）的绘制顺序与材质逻辑：
     1. 肩部从透明平滑渐隐（`0.04 → 0.32`）过渡到 `palette.legs`（或胸毛底色规则一致）；
     2. 完整映射叠加皮肤自定义 `leftArm` / `rightArm` 区域与花纹（如三色柯基 `mori-corgi-sanse` 的黑段/白爪袖）；
     3. 再绘制 `palette.paws` 爪套与爪缝线条。
   - **三端（macOS / Windows / Linux）及网页工坊必须保持一致**，绝不允许出现“坐着白转黑转白、拎起来变成黑转棕”之类的割裂。
   - **回退拖拽姿态时，绝不允许把前臂配色统一修复一起回退丢掉！**

2. **【红线 · 交互】拖拽拎起姿态与交互规范**
   - **默认姿态**：保持经典**正面拎起长猫**样式（`v1.5.2` / `v1.5.4` 形态，携带键盘与鼠标/数位板），不要擅自改成 3/4 侧身拱背或出现双下巴、后颈峰遮挡耳朵。
   - **保持原位跟手拖拽**：按下拖拽时必须保留光标与窗口的初始相对位置，窗口只跟随纯鼠标位移，绝不因 `scruffDrag` 动画额外滑向后颈；惯性同样只取纯鼠标位移，轻点/双击不可乱跳。
   - **听歌保留耳机**：听歌触发 2.5D 耳机与飘动音符时，拖拽期间必须继续绘制 `drawMusicHeadphones`（锚定至 `headCenter` 随摆动自然贴合），不可消失。

3. **【红线 · 性能】喷枪（Airbrush）等笔刷渲染性能不可回退**
   - 喷枪笔画会沿路径密集盖章（`stepDist = max(1.4, radius * 0.34)`），严禁每帧逐点实时计算径向渐变或每帧缓存全未命中：
     - macOS：必须使用按颜色缓存的 64×64 预烘焙 `CGImage` 印章；
     - Linux：必须使用按颜色缓存的 64×64 `cairo_surface_t*` 印章；
     - Windows：使用缓存的 64×64 PARGB 印章 + `InterpolationModeBilinear`（禁止软光栅 `HighQualityBilinear`）。

4. **【红线 · 跨端一致性】四端坐标源与发版顺序**
   - `shared/rig.json` 是头部与身体坐标换算参数的唯一来源；改参数必须先改 `shared/rig.json` → 跑 `python3 scripts/gen-rig.py` → 跑 `bash scripts/check-rig.sh`。
   - 任何核心修复与交互改动必须同步覆盖 **macOS (`Sources/`)、Windows (`windows/src/`)、Linux (`linux/src/`)** 三端；修改版本号必须同步更新 6 处：`Resources/Info.plist`、`Sources/AppDelegate.swift`、`windows/resource.rc`、`windows/app.manifest`、`windows/src/main.cpp`、`linux/src/main.cpp`。
   - 若皮肤格式或上限升级（如 `formatVersion 2`、`minAppVersion`），必须**先发布桌宠新版本，再上线皮肤工坊**。

5. **【红线 · 安全】自动更新必须校验后才能安装**
   - 唯一可信来源是 GitHub Release（`chanke17/KuroCat`）：`/repos/chanke17/KuroCat/releases/latest` 为每个资源返回 `"digest": "sha256:<hex>"`。
   - 安装包可从 GitHub 或 WorkBuddy 镜像下载，但**只有 SHA-256 与 GitHub 公布的 digest 一致时才允许安装**；下载地址由常量 + 校验过的版本号拼出，**绝不使用 JSON 里返回的 URL**。
   - GitHub 不可达时，镜像 `version.json` 只能「提示有新版」，点击更新只打开下载页，**绝不安装未校验的文件**。
   - macOS 额外校验解压出的 `KuroCat.app` 代码签名（正式签名版需与当前 App 的 designated requirement 一致）；**禁止再用 `osascript … with administrator privileges` 提权替换**，目录不可写时改为打开下载页。
   - 共享实现：`shared/UpdateVerify.hpp`（Windows / Linux），测试：`tests/update-verify/update_verify_test.cpp`。

6. **【红线 · 提交前校验】**
   - macOS 本地/CI 提交前必须通过：`bash scripts/check-rig.sh`、`bash scripts/check-skins.sh`、`bash scripts/check-eye-closure.sh`、`tests/skin-format/parse_test.cpp`、`tests/update-verify/update_verify_test.cpp`、`tests/purr-audio/synth_test.cpp`、`tests/keyboard-layout/check.sh`、`tests/linux-input/wayland_cursor_test.cpp`、`./build.sh`。
   - 皮肤工坊提交前必须通过：`node scripts/validate-community.mjs`。

---

## 二、明确待修 Bug 与待办进度（Backlog）

| 优先级 | 状态 | 问题描述与明确要求 | 涉及端 | 备注 |
|---|---|---|---|---|
| **P0** | ✅ **已发布（v1.6.0）并在 fork 复核** | **被拎起的手臂与坐下的手臂状态/颜色不一致（回归）**：上游已在 macOS / Windows / Linux 三端 `drawDragLimb` 恢复与坐姿 `drawIdleFrontLeg` 一致的肩部透明渐隐 + `legs` + `leftArm`/`rightArm` 自定义花纹 + `paws` 爪套；fork 迁移至 v1.6.3 时保留该修复，并恢复上游「保持原位跟手拖拽」交互。 | macOS / Windows / Linux | 不再单独重做旧 P0；以 v1.6.3 实现为基线 |
| **P1** | 🟡 跟进中 | **社区旧版头壳（`skull`）皮肤原文件迁移**：社区皮肤 `Dora`、`手绘侏儒兔` 仍使用 `skull` 部位（工坊打开会弹一键迁移提示，原文件暂未改，待与作者沟通）。 | KuroCat-Workshop | 见 `KuroCat-皮肤工坊修复交接.md` |
| **P1** | 🟡 长期规划 | **网页专属造型同步到桌宠端**：社区皮肤「大喵」「奶咪」使用的造型目前仅网页工坊支持，导入桌宠会退化为普通小猫（工坊已加 ⚠ 提示）。 | 三端渲染器 | 后续版本按需补齐 |
| **P0** | ✅ **已纳入 v1.6.2 并在 fork 复核** | **自动更新无完整性校验**：三端此前从 `kurocat-download.app.workbuddy.host` 下载 `version.json` 与安装包，没有任何签名/哈希校验，下载地址也来自 JSON；macOS 还可通过 `osascript … with administrator privileges` 提权。现改为以 GitHub Release 的 SHA-256 为准校验后再安装，见红线第 5 条。 | macOS / Windows / Linux | 上游 #64 与 fork 迁移结果一致 |
| **P1** | 🟢 **已修正并安装，待次日实机体验确认** | **KDE Wayland 头部只在部分窗口上跟踪**：实测确认边界不是显示器，而是窗口后端；X11/XWayland 的 ChatGPT Desktop、TG Repo Manager 上可跟踪，原生 Wayland 的 Brave、Firefox、Kate、Obsidian、Transducer 及空桌面上冻结。根因是用户此前不在 `input` 组，普通鼠标设备不可读，同时旧逻辑把可访问的 Tartarus 误当成 evdev 鼠标。现已加入 `input` 组并重启；v1.6.2 fork 仅在成功打开具备 `REL_X + REL_Y` 的设备时启用 evdev 鼠标源，结合上游 XWayland 重锚定，并保留明确权限提示。 | Linux / KDE Wayland | 次日确认空桌面、原生 Wayland 窗口、XWayland 窗口、三屏边界及摸猫后均连续跟踪 |
| **P1** | 🟢 **fork 已修复并安装，待三模式实机热切换确认** | **Wayland 鼠标仅 2.4 GHz 模式连续跟踪，蓝牙/USB 切换后冻结**：evdev 键鼠线程此前只在 KuroCat 启动时扫描一次 `/dev/input/event*`，因此运行中切换连接模式所创建的新节点不会被打开；仍连接的休眠接收器又会让全局 `isEvdevPointerActive` 持续为真，使新模式只能依赖从未打开的 evdev 节点。现改为每 0.5 秒核对设备节点身份、热添加新节点、移除断开/复用节点并重算指针可用状态。 | Linux / KDE Wayland | 用同一只 Scimitar 依次验证 2.4 GHz → 蓝牙 → 有线 USB → 2.4 GHz，无需重启 KuroCat |
| **P1** | ✅ **已纳入 v1.6.2** | **完整多语言 + 俄语**：英文界面此前仍有大量中文（macOS 全部更新弹窗、`showInfoAlert`「好」、Linux GTK 对话框、换装间、皮肤导入/删除提示等）。现三端所有界面文案改为 简体中文 / English / Русский 三语，设置里可选；皮肤解析错误、Linux 安装脚本、`.desktop`、macOS 权限说明也已本地化。README 默认改为英文（`README.zh-CN.md`、`README.ru.md`），皮肤格式文档新增英文/俄文版。 | macOS / Windows / Linux / 文档 | 已合并至 `main`（[#65](https://github.com/chanke17/KuroCat/pull/65) / [#68](https://github.com/chanke17/KuroCat/pull/68)） |
| **P1** | ✅ **已纳入 v1.6.2** | **混合分辨率双屏切换焦点时桌宠消失**。全屏判断改为按前台窗口实际所在的屏幕比较。 | macOS | [#51](https://github.com/chanke17/KuroCat/issues/51) / [#53](https://github.com/chanke17/KuroCat/pull/53) |
| **P1** | 🟡 签名流程已接入，待凭据 | **Windows 发布物签名与安全产品拦截**。签名版待 SignPath 配置及发版验证，Defender 隔离待 Microsoft 分析。 | Windows | [#41](https://github.com/chanke17/KuroCat/issues/41) / [#25](https://github.com/chanke17/KuroCat/issues/25) |
| **P1** | 🟡 已补恢复逻辑，待原环境复测 | **云桌面按键与自启 UAC**。登录自启使用普通权限，补齐虚拟 Delete 键映射，普通键只走回退通道时重新注册原始输入和键盘钩子。 | Windows | [#57](https://github.com/chanke17/KuroCat/issues/57) / [#67](https://github.com/chanke17/KuroCat/pull/67)，纳入 v1.6.2 |
| **P1** | 🟡 已调整检测，待原环境复测 | **实际全屏后桌宠仍然显示**。检查覆盖所在屏幕的可见窗口，包括高于普通层级的全屏窗口。 | macOS | [#59](https://github.com/chanke17/KuroCat/issues/59)，纳入 v1.6.2 |
| **P2** | ✅ **已纳入 v1.6.2** | **无键鼠输入时听歌动画掉帧**。Windows 和 Linux 播放音乐时至少按约 30 FPS 调度，macOS 已随 v1.6.1 修复。 | Windows / Linux | [#52](https://github.com/chanke17/KuroCat/issues/52) / [#67](https://github.com/chanke17/KuroCat/pull/67) |
| **P2** | ✅ **已纳入 v1.6.2** | **身体倾斜时缓存花纹方向不一致**。Linux 缓存中立姿态下的花纹，绘制时套用身体变换，与 macOS 和 Windows 的动态花纹行为一致。 | Linux | [#56](https://github.com/chanke17/KuroCat/issues/56) / [#67](https://github.com/chanke17/KuroCat/pull/67) |
| **P2** | 🔴 待处理 | **耳机杯位置与猫耳不匹配**。 | 三端渲染器 | [#60](https://github.com/chanke17/KuroCat/issues/60) |
| **P2** | ✅ **已纳入 v1.6.2** | **经典小黑猫手柄模式**：长尾绕三圈悬住面朝小猫的手柄，单键和双键实时抬爪并显示气泡。支持 Xbox、PlayStation、Nintendo Switch 首次选择和设置切换。 | macOS / Windows / Linux | [手柄设计](gamepad-mode-design.md) |
| **P2** | ✅ **已纳入 v1.6.2** | **始终保持狩猎姿态**：设置开启后保持捕猎圆眼和低伏姿势，暂停自动睡眠和摇鼠眩晕。 | macOS / Windows / Linux | [#70](https://github.com/chanke17/KuroCat/pull/70) |
| **P2** | ✅ **已纳入 v1.6.2** | **按键气泡随系统键盘布局**：气泡显示当前布局的基础字符，猫爪和键盘动画仍依据实体键位。 | macOS / Windows / Linux | [#71](https://github.com/chanke17/KuroCat/pull/71) |
| **P2** | 🟢 已建机制 | **官网桌宠与工坊 `renderer.js` / `spec.js` 保持单源同步**：通过 `scripts/sync-web-renderer.sh` 与 `scripts/sync-web-spec.sh` 由 `check-rig.sh` 自动卡点。 | 官网 / 工坊 | CI 已强制校验 |
| **P1** | ✅ **已发布（v1.6.3）** | **渐变手臂/前腿抬手抓鼠标时出现明显水平分割线**：三端 `drawLimb` 此前会在自定义 `partGradients` 或 `paws != legs` 的手臂上直接叠加 `steps * 0.72` 硬边缘爪套（`colorpoint` 下 `drawLimb` 亦未优先使用 `partGradients`，且 Windows 渐变终点落在 `1.0` 而非 `0.78`）。现已在 macOS / Windows / Linux 统一改为平滑过渡爪套（`0.70 → 0.86` 透明渐显，与 `drawDragLimb` 一致），当 `paws == partGradients.to` 时跳过叠加，坐姿与抬手完全一致。 | macOS / Windows / Linux | 已通过 `dongfeng` 与 `curve-regions-demo` 坐姿/抬手渲染对比及全部回归校验 |
| **P1** | ✅ **已发布（v1.6.3）** | **手柄模式扩展到全部普通皮肤**：按渲染风格判定，支持呆猫、狸花猫和导入皮肤。手柄尾巴沿尾根至尾尖复用渐变、色块、尾尖色、花纹和 v2 尾巴贴图。小豆泥和大比格保持各自的键鼠姿态，连接手柄时隐藏键位提示。 | macOS / Windows / Linux | [手柄设计](gamepad-mode-design.md) |
| **P1** | ✅ **已发布（v1.6.3）** | **Windows 手柄布局提示被遮挡、空闲设备抢占输入**：首次布局提示置顶且初次展示不抢焦点。按实际输入在各 XInput 槽位与 Raw Input HID 之间切换，支持旧版 XInput DLL 和带尾部填充的 HID 报告。 | Windows | 待实体手柄复测 |
| **P2** | ✅ **fork 已实现并实机确认** | **多手柄选择、方向舵误选与键鼠组合显示**：共享黑名单加入 VelocityOne Rudder（`10f5:7012`），Linux 额外拒绝无标准手柄按键的轴类设备，并同时监控所有可用手柄；按有死区/迟滞的真实按键、摇杆或扳机活动切换当前控制器，空闲报告不抢占。三端交互设置新增「组合手柄与键盘」：连接允许的手柄后同时保留键鼠和手柄，最近活动的输入面获得两只前爪，两侧按键反馈各自保留；组合期间仅运行时禁用后脚/尾巴打字，断开或关闭后恢复用户原设置。 | macOS / Windows / Linux | Linux 已用 VelocityOne Rudder + Razer Wolverine V3 Pro 双设备确认选择、按键/爪位、组合显示与无线自动休眠；通用 evdev 键鼠监听不再把手柄 `EV_KEY` 当键盘形成第二订阅 |
| **P1** | ✅ **fork 已实现并实机热切换验证** | **KDE 虚拟桌面显示范围不可配置**：KuroCat 的 XWayland utility 窗口原本主动设为 `STICKY`，常规 KWin 规则和 `wmctrl` 无法解除。Linux 设置新增「显示于虚拟桌面」，动态列出 KDE 桌面名称，可选全部或单个桌面；按 KDE UUID 持久化，重命名/排序不串位，删除桌面时回退全部。修改后通过 KWin 窗口 API 立即应用，无需重启。 | Linux / KDE Plasma | 已在 `General` / `Asure` / `Teletex` 三桌面环境验证：运行中 `All → General → Asure → All` 即时生效 |
| **P1** | 🟡 **fork 已修复，待实机拖拽确认** | **KDE 错位多屏从中央屏拖向竖屏时底部受中央屏 Y 边界限制**：三屏布局为中央 `1080,272 3440×1440`、左右 `1080×1920 @ y=0`；GTK/XWayland utility 窗口的连续移动请求会被 KWin 按起始/主屏工作区约束，导致侧屏下方区域无法到达，而上方区域正常。Linux 改为通过 `_NET_MOVERESIZE_WINDOW` 发送精确全局坐标，拖拽、缩放、启动位置及退出 OBS 后恢复位置均按目标显示器解析，不改动原位跟手与拖拽姿态。 | Linux / KDE Plasma / XWayland | 已验证新构建可在右侧竖屏以 `y=1750` 启动并保持精确位置；待用户确认中央屏 → 左/右屏下半段连续拖拽 |
| **P1** | ✅ **已发布（v1.6.3）** | **比格瞳（`beagle`）多姿态对齐源 PSD 修正**：修正皮肤工坊、官网与三端桌宠的左右耳及睡姿耳/眼眶反转问题；常态头放大并拉宽眼距、左爪收于左耳后方消除截断感；睡姿补齐露出的白色后脚；拎起态头部保持不动、补齐双后脚且四肢/尾巴/双耳围绕根部定点摆动，去除误画汗滴；生气态按 PSD 交替显示一点汗与两点汗。 | 皮肤工坊 / 官网 / macOS / Windows / Linux | 已更新图集、预览图与全部回归校验 |
| **P1** | ✅ **已发布（v1.6.3）** | **手柄尾巴外弧被右脸颊和右肩键截断**：尾根仍从臀后伸出，前后层在外弧悬空处共用同一条曲线，跨过脸颊和肩键的部分连同第一圈绘制在前景。 | macOS / Windows / Linux | [手柄设计](gamepad-mode-design.md) |

---

## 三、历史版本更新与 Bug 修复全量记录

### `Unreleased`（fork）
- **迁移到 v1.6.3 基线**：整合全普通皮肤手柄模式、渐变爪套、Windows 手柄识别与比格姿态修复，同时保留 fork 的分体键盘、咕噜音频、原生托盘和 Wayland 输入源修正。
- **恢复原位跟手拖拽红线**：三端移除 fork 旧有的 `scruffPinchCanvasPoint` 与额外窗口位移，拖拽时保持光标和窗口的初始相对位置；保留经典正面拎起姿态、纯鼠标位移惯性、前臂统一、听歌耳机及喷枪缓存修复。
- **KDE Wayland 跟踪诊断与输入源修正**：实测确认所谓“被选中显示器”实际是 XWayland 窗口边界；用户无普通鼠标 evdev 权限时，ChatGPT Desktop / TG Repo Manager 等 X11 应用可见，而 Brave / Firefox / Kate / Obsidian / Transducer 和空桌面不可见。Linux 端不再把可访问的 Tartarus 等非鼠标设备误判为全局鼠标源，仅对带 `REL_X + REL_Y` 的 evdev 设备启用内核相对移动；无权限时保留有限 XWayland 回退并显示明确提示。完整原生 Wayland 跟踪仍需加入 `input` 组并重新登录。
- **Linux 鼠标连接模式热切换**：evdev 键鼠层从启动时一次性枚举改为持续核对 `/dev/input/event*`；蓝牙、USB 与 2.4 GHz 切换时会打开新节点、关闭断开或同名复用的旧节点，并实时重算可用指针源，避免 KuroCat 长期运行后只跟踪启动时连接的模式。
- **多手柄活动仲裁与键鼠组合模式**：共享手柄黑名单明确排除 VelocityOne Rudder（`10f5:7012`）；Linux 从单设备改为多设备监控，过滤无标准手柄按键的轴类外设，按带死区/迟滞的真实活动切换控制器。三端 Interaction 新增「组合手柄与键盘」复选框：开启后键鼠、手柄及双方输入反馈同时保留，最近活动面接管两只前爪，空闲保持；后脚/尾巴打字仅在组合期间临时禁用，不改写原 Multi-Key Typing 设置。
- **Linux 无线手柄休眠修正**：通用 evdev 键鼠层不再把任意 `EV_KEY` 设备都长期保留；只订阅至少含一个实际映射键盘键或 `REL_X + REL_Y` 的设备。由此避免 Wolverine 等手柄被键鼠层与手柄层重复打开，并停止键鼠层每 180ms 对手柄执行全按键状态查询。
- **KDE 虚拟桌面热应用**：Linux 设置的系统页新增「显示于虚拟桌面」，从 KWin 实时读取桌面 UUID 与名称，可选全部或单个桌面；选择立即作用于正在运行的宠物窗口并持久化。普通 X11 桌面提示保留为兼容回退，KDE 下通过一次性窗口脚本处理 XWayland sticky utility 的热切换限制，脚本执行后立即卸载并删除。
- **KDE 错位多屏拖拽边界修正**：中央横屏垂直居中、两侧竖屏从 `y=0` 延伸到更低位置时，Linux 不再让 GTK/XWayland utility 窗口沿用起始/主屏工作区的底边。拖拽、缩放及已保存位置改用 `_NET_MOVERESIZE_WINDOW` 精确全局坐标，侧屏上下扩展区域均可到达，同时保留按下点与窗口的相对位置。
- **Kinesis Advantage 360 分体键盘造型**：三端右键菜单新增「键盘造型」，可在原 65% 紧凑键盘与双键井、中央拇指区的 Advantage 360 风格之间切换；分体造型按真实左右键井重新排列 68 个键（`+12345` / `67890-`、左右字母区、独立底行及双侧 6 键拇指区），选择会持久化，现有 `.kurokb` 配色可直接应用于两种造型。
- **分体键盘交互与回归测试**：补齐 Home / End / Page Up / Page Down 三端原生输入映射，按键发光、键帽字符、跑马灯裁剪及前爪落点均随新几何同步；坐标统一写入 `shared/rig.json`，Linux CI 新增无窗口 Cairo 渲染测试，严格校验 68 键成员、左右归属、行列顺序、边界、互不重叠及双底座输出。
- **三端真实咕噜声**：摸猫强度跨过阈值后播放柔和渐入/渐出的程序化咕噜声；基于私有真实猫咪录音的声学指标调校（仅使用频率、脉冲和动态统计，原录音不进入代码库或发布物）。
- **原生音频后端**：Linux 使用 GStreamer/PipeWire、Windows 使用 `waveOut` PCM 流、macOS 使用 AVFoundation；停止摸猫后三秒释放音频流，隐藏桌宠或系统休眠时立即静音。
- **音频设置与防自触发**：三端新增并持久化「播放咕噜声 / Play Purr Sound」开关；咕噜流播放期间暂停“听歌自动戴耳机”的系统音频探测，避免把自身音频误判成音乐。
- **Linux 路由验证**：PipeWire 流显式标记为 `KuroCat Purr`，可被系统混音器与 Transducer 单独识别和路由。
- **托盘菜单一致性**：Linux 优先通过运行时加载的 AppIndicator 原生导出完整右键菜单，避免 KDE/Wayland 的 `xembedsniproxy` 丢失 `GtkStatusIcon` 右键事件；未安装 AppIndicator 的旧 UOS/Kylin/Deepin 仍使用带诊断日志的 `GtkStatusIcon` 兼容路径。Windows 与 macOS 已确认由托盘和桌宠共用同一菜单构建逻辑。
- **托盘菜单自动回归**：`tests/tray/run-private-display-test.sh` 在隔离的 Xephyr 显示器和 D-Bus 会话中启动私有 StatusNotifier 主机，以 XTest 注入真实右键，校验导出的菜单命令并仅在菜单保持映射时截图通过。
- **原托盘图标保留**：将原 `GtkStatusIcon` 内存绘制的 32×32 黑猫头与荧光绿眼睛等比转为独立 `kurocat-tray.svg`，供 AppIndicator 原生菜单路径使用，避免退回旧 XEmbed 后端。

### `v1.6.3`（2026-11-30）

- **抬手/抓鼠渐变爪套平滑过渡**：修复 macOS / Windows / Linux 三端 `drawLimb` 与 `drawIdleFrontLeg` 在带 `partGradients`（如 `dongfeng`）或 `paws != legs` 皮肤上出现 `0.72` 硬分割线的问题，统一为 `0.70 → 0.86` 平滑渐变过渡并同步修复 Windows 重点色前臂渐变终点（`1.0 → 0.78`）。

- **普通皮肤手柄模式**：三端统一开放标准与呆猫渲染风格，按皮肤尾巴数据绘制缠绕段。三端的键位选择卡优先可见，小豆泥和大比格使用普通姿态，暂缓未确认设备的键位提示。
- **手柄尾巴层级**：三端在悬空外弧交接前后层，尾巴连续越过右脸颊和右肩键，接入前景第一圈。光影从缠绕段开始，统一白描边保留在底层。
- **Windows 手柄提示与识别**：键位选择窗置顶并保持非激活展示。综合每个 XInput 槽位和 HID 设备的实际输入锁定最近使用的手柄，补充 `xinput1_3.dll` 兜底，接受尾端有额外字节的 HID 报告。
- **比格瞳（`beagle`）多姿态还原**：皮肤工坊、官网及三端桌宠同步修正左右耳/睡姿耳/眼眶反转，常态放大头部并拉宽眼距、优化左爪层级，睡姿露出白色后脚，拎起态头部保持不动并补齐双后脚、四肢/尾巴/耳朵围绕根部定点摆动，生气态支持一点汗与两点汗交替显示。

### `v1.6.2`（2026-11-29）

#### 手柄模式
- 经典小黑猫用长尾绕三圈悬住朝向自己的手柄。单键抬同侧爪，双键抬双爪，按键气泡即时跟随输入，摇杆可驱动视线。
- 首次连接时可确认 Xbox、PlayStation 或 Nintendo Switch 布局，之后可在「设置 → 互动 → 手柄模式」里改选、自动询问或关闭。macOS 读取 Game Controller，Windows 读取 XInput 和 Raw Input HID，Linux 读取 evdev 或 joydev。

#### 按键气泡与多语言界面
- 按键气泡根据系统公开的当前键盘布局显示基础字符，实体键位继续驱动猫爪和键盘动画。输入法候选及组合文本沿用按键标签（#69 / #71）。
- macOS 权限提示按文案宽度调整显示和点击区域，三端缩短容易被截断的俄文设置标签（#68）。

#### 桌宠互动与 OBS
- 三端双击打开缩放编辑框后，点击框外自动退出。角点缩放和旋转仍在框内操作。
- 三端「设置 → 互动」新增「始终保持狩猎姿态」。开启时保持捕猎圆眼和低伏姿势，暂停自动睡眠和快速晃鼠触发的眩晕（#70）。
- 三端启用 OBS 绿幕时暂停键盘流光，退出绿幕后恢复原本的流光设置。
- Windows 自动戴耳机需要应用或输出设备测到音量峰值。停播后仍保留原有的短暂静音缓冲。

#### 全屏、输入和音乐动画（含 #67）
- **macOS** 检测实际覆盖窗口所在屏幕的全屏窗口，并在睡眠唤醒后恢复全屏检测（#59）。
- **Windows** 自启注册表命令改为普通权限启动。普通按键只通过回退通道到达时恢复键盘输入，支持云桌面没有扫描码的 Delete 键（#57）。
- **Linux** 在 XWayland 光标坐标停更时用已有 evdev 相对位移保持视线跟随，精确坐标恢复后重新对齐。抚摸和悬停判定仅使用精确坐标（#39）。
- **Windows / Linux** 持续播放音乐时保持约 30 FPS 的动画调度，沿用 #54 提供的修复（#52）。
- **Linux** 复杂皮肤的身体花纹保留缓存，并在显示时随身体倾斜和压缩（#56）。

#### Windows 发布签名
- 版本标签构建可使用 SignPath。配置 `SIGNPATH_API_TOKEN` 仓库 Secret 和 `SIGNPATH_ORGANIZATION_ID`、`SIGNPATH_PROJECT_SLUG`、`SIGNPATH_SIGNING_POLICY_SLUG` 三项仓库变量后，发布流程会验证签名，再用签名文件生成 EXE 和 ZIP（#41）。
- 仓库当前尚未配置 SignPath。Defender 检测结果需由 Microsoft 分析（#25）。

#### 多屏全屏判断（#53）
- macOS 以重叠面积最大的屏幕为准判断前台窗口是否全屏，解决焦点切到外接大屏后桌宠被误隐藏的问题（#51）。

#### 多语言（#65）
- **界面语言**：新增俄语，三端设置里的语言选项改为 简体中文 / English / Русский；默认仍为简体中文。
  - macOS：`AppLanguage` + `L(zh, en, ru)`（`UserDefaults` 键 `KuroCat.Language` 取值 `zh` / `en` / `ru`）；新增 `Resources/*.lproj/InfoPlist.strings`（输入监控权限说明三语）。
  - Windows：`CatSettings::language`（注册表 `Language` = 0/1/2，同时继续写 `LanguageEnglish` 兼容旧版）+ `pickLang()`。
  - Linux：`settings.language`（配置 `language=0/1/2`，继续写 `isEnglish`）+ `T()` / `TS()`；`.desktop` 加 `Name[ru]`/`Comment[ru]`，`install.sh` / `uninstall.sh` 按终端语言输出，新增 `INSTALL.en.txt` / `INSTALL.ru.txt`。
  - 共享：`shared/UiLanguage.hpp`（`kuro_i18n::tr()`），`SkinSpec.hpp` / `KeyboardSkinSpec.hpp` / 两端 `SkinLibrary.hpp` 的错误信息随界面语言切换；`parse_test` 增加英/俄抽查（默认仍断言中文）。
  - 修复英文界面残留中文：macOS 更新弹窗与 `showInfoAlert`、Linux 更新/换装间/删除对话框、Windows 换装间与托盘气泡、内置皮肤名等。
- **文档**：`README.md` 改为英文版，中文移至 `README.zh-CN.md`，新增 `README.ru.md`，三份顶部互相切换；新增 `docs/skin-format.en.md`、`docs/skin-format.ru.md`。

#### 自动更新校验（#64）
- **安全修复 · 自动更新校验**：三端改为先请求 GitHub Release API 获取版本号与资源 SHA-256，再从 GitHub（失败时回退 WorkBuddy 镜像）下载，**哈希一致才安装**；下载地址只由常量 + 校验过的 tag 拼接。GitHub 不可达时镜像只做新版提示，点击更新改为打开下载页。
- **macOS**：使用 CryptoKit 校验 SHA-256，并用 Security 框架校验新 `KuroCat.app` 代码签名（正式签名版需与当前 App 的 designated requirement 一致，本地 ad-hoc 构建仅做哈希校验）；移除 `osascript` 管理员提权路径，目录不可写时提示并打开下载页。
- **Windows**：`fetchWorkBuddyPath` 改为通用 `fetchHttpsPath`（带 GitHub `Accept` 头、256 MB 上限），保留 `MZ`/大小检查并新增 SHA-256 校验。
- **Linux**：`curl --proto '=https'` / `wget --https-only`，校验通过后才 `tar -xzf … --no-same-owner`。
- 默认下载页改为 `https://github.com/chanke17/KuroCat/releases/latest`，镜像页仅在 GitHub 不可达时使用。
- 新增共享实现 `shared/UpdateVerify.hpp` 与测试 `tests/update-verify/update_verify_test.cpp`。

### `v1.6.1`（2026-11-28）
- 修复 macOS v2 皮肤头身裁剪和音乐播放时的渲染帧率，调整拎起下巴、爪尖与暹罗猫坐姿前臂。

### `v1.6.0`（2026-11-28）
- 支持 12 拆件像素图层及头部、四肢、尾巴变形，并在应用内更新提示中展示更新日志。
- 发布三端坐姿与拎起前臂配色一致性修复。

### `v1.5.4`（2026-11-27）
- **交互优化**：拖拽时**点击处即平滑对齐小猫后颈**（三端同步新增 `scruffPinchCanvasPoint`，按住拖拽时窗口平滑将后颈滑到光标处，惯性取纯鼠标位移，轻点/双击不跳动）。
- **性能优化**：修复**带喷枪（Airbrush）皮肤严重卡顿**问题（macOS 预烘焙 64×64 `CGImage` 印章、Linux 预烘焙 64×64 `cairo_surface_t*` 印章、Windows 降级软光栅 `HighQualityBilinear` 为 `Bilinear`）。
- **拖拽回退与保留**：将拖拽动画回退至经典正面拎起样式，完整保留**听歌拖拽保留 2.5D 耳机与飘动音符**以及 `v1.5.3` 全部皮肤工坊/Rig 升级。
- **已知回归（P0 待修）**：本次回退误带回了旧版 `drawDragLimb` 前臂配色逻辑，已在 v1.6.0 恢复前臂与坐姿统一。

### `v1.5.3`（2026-11-27）
- **皮肤格式与四端坐标统一**：
  - 引入唯一坐标源 `shared/rig.json`、`scripts/gen-rig.py`、`shared/Rig.hpp` 与 582 点跨端回归测试 `scripts/check-rig.sh`（C++ / Swift / 官网 JS / 工坊 JS 逐点一致）。
  - 支持 `formatVersion: 2`、`minAppVersion` 版本提示，皮肤花纹数量上限由 `256` 提升至 **`1024`**。
- **皮肤工坊（`workshop.kurocat.cc`）重大修复**：
  - 修复头壳（`skull`）花纹转头时与眼睛滑脱问题：钢笔工具改为「头 / 脸」，打开旧皮肤弹出一键迁移提示条。
  - 新增「转头检查」三视图（向左转 / 正脸 / 向右转）、顶部版本兼容标签（`桌宠 x.y.z+ 可用`）、拆件画板体型与眼睛参考位校准。
- **听歌拖拽修复**：修复听歌时拖拽导致 2.5D 耳机与音符消失的问题（三端同步）。
- **设置界面与历史 P0/P1 整合**：
  - Windows & Linux 设置窗口统一为与 macOS 一致的极简纯白 3 标签页 UI。
  - 修复 Windows 蓝牙/浏览器音频检测回归、主副键交换拖拽、托盘隐藏、更新弹窗崩溃（#49）、高 DPI 重命名皮肤弹窗裁切（#35）、垂尾末端沿曲线绘制（#37）及 macOS 键盘跑马灯多模式（#45）。

### `v1.5.2`（2026-11-27）
- 跨平台性能大修、内存与安装包瘦身、macOS 极简纯白设置 UI。
- 修复 Windows `CatSettings` 字段名与 `WM_HOOK_KEY_EVENT` 消息 ID 冲突。

### `v1.5.1`（2026-11-26）
- 同步 Windows / Linux / macOS / MCP 四端版本号字符串，修复自动更新弹窗死循环问题。

### `v1.5.0`（2026-11-26）
- 新增 Douni 风格（比格犬/特殊造型 `BeagleAtlas`）、`.kurokb` 自定义键盘皮肤系统、2D 拖拽物理、旋转编辑框、原生设置 UI，修复暹罗猫生气表情渲染。

### `v1.4.9`（2026-11-26）
- 新增**听歌自动戴 2.5D 耳机与节拍律动**（三端同步）。
- 修复 Win11 蓝牙音频检测、更新弹窗、macOS 坐姿喷枪渲染、倒三角打哈欠嘴型、银河麒麟 Win+D 显示桌面与 150% DPI 窗口适配。
- 官网 Three.js / GSAP 自托管移除外部 CDN 依赖；MCP 升级至 1.4.9。

### `v1.4.8`（2026-11-26）
- 三端同步支持 `soft` / `airbrush` / `smudge` 柔边笔刷花纹渲染与打哈欠嘴型优化；修复 `tailInFront` 与 Linux X11 `None` 宏编译问题。

### `v1.4.7`（2026-11-26）
- 合并性能/移植/镜像三分支：对齐坐姿前臂根部与打字肩膀、大幅降低 macOS 空闲/跑马灯/睡眠 CPU 占用（#15）、修复水平翻转文字与鼠标映射、支持自定义皮肤目录、PR #34/#28 动画与手写笔握持中点对齐、瞳色覆盖，修复 #9/#11/#30。

### `v1.4.6`（2026-11-25）
- 修复皮肤图层顺序 / `points` / `partGradients`、颈部挂件 `lieS` 钳制与后腿体型参数；上线新版 `kurocat.cc` 官网并合并整点报时 Toast（#31）。

### `v1.4.5`（2026-11-25）
- 修复皮肤眼睛/嘴巴/`headBody`/花纹/`dazed` 渲染 Bug；强化皮肤删除与重命名入口；新增可开关水平键盘、滚轮/双指缩放、跨版本持久化按键/撸猫统计；全平台支持 `hindLeg` 部位与未知未来部位向前兼容跳过。

### `v1.4.4`（2026-11-25）
- 推出正面拎起长猫拖拽动画、拖拽动画开关，修复数位板/生气/OBS 绿幕捕获问题；发布零依赖 KuroCat MCP Server 并绑定 `kurocat.cc` 与 `workshop.kurocat.cc` 域名。

### `v1.4.3`（2026-11-25）
- 优化拎起动画避开耳朵、橘白背毛与浅色毛发睡眠眼皮可见度；修复 macOS 睡眠帧率（#20）与双色猫白前腿/卷尾接缝（#22）。

### `v1.4.2`（2026-11-25）
- Windows 移除 `.bat` 更新脚本改为原生自更新、补齐 `VERSIONINFO`/`asInvoker` manifest，将皮肤工坊提升至一级菜单；补充 SignPath 代码签名与隐私政策文档。

### `v1.4.0` – `v1.4.1`（2026-11-25）
- 正式上线本地 `.kurocat` 自定义皮肤系统、换装间、饰品挂件、2.5D 数位板与压感笔自动识别、团球睡与三段晕倒动画、经典黑猫白描边（三端）、Windows 置顶看门狗与 WPS/UIPI 权限提示。

### `v1.3.0` – `v1.3.7`（2026-11-23 – 2026-11-24）
- 4 款内置毛色、重绘暹罗猫、按键徽章与键帽字符显示、悬停甩尾彩蛋、OBS 透明/绿幕直播捕获模式、应用内自更新与国内镜像检查；修复卡键/卡爪（#11）、Windows Alt 菜单闪烁（#9）。

### `v1.2.0` – `v1.2.1`（2026-11-23）
- 全平台开机自启动、修复 Windows 穿透解锁与 GDI+ 暹罗猫肩膀渐变环绕伪影。
