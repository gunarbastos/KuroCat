# KuroCat Agent 开发规范（必读）

## Fork scope — Nobara Linux only

Nobara Linux is this fork’s only supported target until the owner explicitly changes that decision. This takes precedence over conflicting platform requirements in `docs/PRODUCT_PROGRESS.md` and other upstream guidance.

- Implement and verify changes for Nobara using `linux/` and shared code as needed. Skip ports, compatibility work, builds, packaging and tests for Windows, macOS and other Linux distributions.
- Base QA and release readiness on Nobara. Checks for other targets do not block handoff or require a waiver. Keep the visual, interaction, performance and security requirements that apply to Nobara.

任何 AI Agent 或开发者在修改本仓库代码、回退提交或发布新版本之前，**必须先完整阅读**：

- [docs/PRODUCT_PROGRESS.md](docs/PRODUCT_PROGRESS.md)

## 强制执行清单

1. **改前必读**：开始任何任务前，先阅读 `docs/PRODUCT_PROGRESS.md` 第一节「不可违背的产品铁律」与第二节「明确待修 Bug 与待办进度」，确认本次改动不会破坏已确认的视觉/交互/性能红线。
2. **严禁误回退**：执行 `git checkout` / `git revert` 或重构渲染器（尤其是 `drawNativeScruffDragCat`、`drawDragLimb`、`drawMark`）时，必须逐条核对红线清单（例如：**拎起前臂必须与坐姿前臂完全一致**、**保持原位跟手拖拽不强制滑向后颈**、**听歌拖拽保留耳机**、**喷枪印章缓存不可退化**）。
3. **共享坐标**：涉及坐标参数必须修改 `shared/rig.json` 并运行 `python3 scripts/gen-rig.py`。保留生成器同步更新的文件，无需手动移植其他平台的实现。
4. **代码改动后在 Nobara 上验证**：
   - `bash linux/build.sh`
   - `bash scripts/check-rig.sh`
   - `c++ -std=c++17 -O2 -I shared tests/skin-format/parse_test.cpp -o /tmp/parse_test && /tmp/parse_test`
   - `c++ -std=c++17 -O2 -I shared tests/update-verify/update_verify_test.cpp -o /tmp/update_verify_test && /tmp/update_verify_test`（改动自动更新逻辑时）
   - `python3 scripts/gen-music-players.py --check && c++ -std=c++17 -O2 -I shared tests/music-players/music_players_test.cpp -o /tmp/music_players_test && /tmp/music_players_test`（改动 `shared/music-players.json` 或耳机/音乐检测时）
5. **改后必更新文档**：每次完成 Bug 修复、功能变更或发版后，必须同步更新 `docs/PRODUCT_PROGRESS.md` 中的待办状态与版本履历。
