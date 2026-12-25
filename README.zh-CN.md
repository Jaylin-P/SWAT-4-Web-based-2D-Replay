# SWAT 4 网页端 2D 战术战局回放系统

[English](README.md) | [简体中文](README.zh-CN.md)

一套完全独立、零第三方运行库依赖的 **SWAT 4（霹雳小组 4）2D 战术回放与地图蓝图系统**，全面支持原版 1.1、资料片 TSS、SEF、FR / FR-BFHLR、FRTE / FRTE2 与 SAS Mod，覆盖 **单机生涯、多人 CO-OP（PVE）与多人 PVP** 模式。

- **在线公测体验**：[https://swat4.cn/replay](https://swat4.cn/replay)（英文版：[https://swat4.cn/en/replay](https://swat4.cn/en/replay)）
- **更新日志**：[CHANGELOG.zh-CN.md](CHANGELOG.zh-CN.md)（[English](CHANGELOG.md)）
- **开源协议**：[MIT](LICENSE)

---

## 模块组成

| 目录 | 说明 |
|---|---|
| `recorder-dll/` | C++17 32 位 `msimg32.dll` 服务端与单机 32Hz 战术录制插件（实时服务器名、红蓝队/队长、换队/进出服/观察者、证物物理追踪、投降反水、豆袋穿透判定、VEH 熔断保护与 `health.json` 监控） |
| `scanner-dll/` | C++17 32 位 `winmm.dll` 地图 3D 几何扫描插件（支持至 1000 万格、防假死进度、ESC 中止、`F7/F8` 批量扫图，与 `msimg32.dll` / `ddraw.dll` / `dinput8.dll` 完全共存） |
| `blueprint-tools/` | Python 蓝图 SVG 生成工具（`build_blueprint.py`，智能混合分层 v2.2，支持全局 Z 切片与山地相对分层，最高 8192 px 矢量输出） |
| `replay-hub/` | 独立零依赖 Python 回放后端（`replay_hub.py`，SQLite WAL + Gzip + HMAC + 30 天自动清理）、上传守护进程（`replay_uploader.py`）与健康检查工具（`replay_health.py`） |
| `web-player/` | 零框架 HTML5 Canvas 2D 回放器（`index.html`，严格 CSP `script-src 'self'`、中英双语、67 项矢量图例、移动端适配）与离线蓝图质检工具（`blueprint-tester.html`） |

---

## 快速上手

1. **本地离线观看与蓝图质检**：
   - 打开 `web-player/index.html`（或访问 [https://swat4.cn/replay](https://swat4.cn/replay)），将 `msimg32.dll` 录制的 `.replay.json` / `.replay.json.gz` 拖入窗口即可观看（纯浏览器本地解析，不上传服务器）。
   - 打开 `web-player/blueprint-tester.html`，拖入 `.scan.json(.gz)` 或点击「导入文件夹」可批量检验扫描底板。
2. **服务器 / 单机录制**：将 `msimg32.dll` 与 `Swat4ReplayRec.ini` 放入游戏主程序目录（原版 `Content\System\`、资料片及所有 TSS Mod 统一放 `ContentExpansion\System\`）并设 `Enabled=1`。多服宿主机建议将 `OutputDir` 设为统一绝对路径（如 `C:\SWAT4-Replays`）。
3. **自建战局回放站**：在网站服运行 `python replay_hub.py --config config.hub.json`（可用 `python replay_health.py` 查看在线状态与熔断监控），在游戏宿主机运行 `python replay_uploader.py --config config.uploader.json`，按 `replay-hub/nginx.replay.example.conf` 配置 Nginx 反代即可。
4. **运行后端自动化测试**：`python replay-hub/test_replay_hub.py`。

## 开源协议

本项目基于 [MIT License](LICENSE) 开源。
