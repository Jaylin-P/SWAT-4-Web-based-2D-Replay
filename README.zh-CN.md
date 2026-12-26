# SWAT 4 网页端 2D 战术战局回放系统

[English](README.md) | [简体中文](README.zh-CN.md)

一套完全独立、零第三方运行库依赖的 **SWAT 4（霹雳小组 4）2D 战术回放与地图蓝图系统**，全面支持原版 1.1、资料片 TSS、SEF 及其衍生模组、SSF、SAS 等模组，覆盖 **单机生涯、多人 CO-OP（PVE）与多人 PVP** 模式。

- **在线公测体验**：[https://swat4.cn/replay](https://swat4.cn/replay)（英文版：[https://swat4.cn/en/replay](https://swat4.cn/en/replay)）
- **更新日志**：[CHANGELOG.zh-CN.md](CHANGELOG.zh-CN.md)（[English](CHANGELOG.md)）
- **开源协议**：[MIT](LICENSE)

---

## 核心特性

- **纯内存 32 Hz 战局录制插件（[recorder-dll](recorder-dll/README.md) / `msimg32.dll`）**
  - 开箱即用 32 位 x86 `msimg32.dll` 代理插件（与 `ddraw.dll`、`dinput8.dll`、`d3d9.dll`、`winmm.dll` 完全同目录共存）。
  - 支持专用服务器、自建房主与单机生涯模式（`NM_Standalone`）；作为客户端加入远程服务器（`NM_Client`）时自动休眠零开销。
  - 完整采集实时服务器名称、动态进出服与观察者模式、CO-OP 红蓝分队与小队队长（`★`）及中途换队、PVP 中途换阵、单位运动学状态（站/蹲、走/跑、侧身/侧头探出、自由转头、狙击手高点监视）、实时弹药与战术装备余量、门楔回收与队友装备交接、动态门体状态（全开/半开角度、上锁、门楔、C2 炸药、破损卡死与门板脱落）、3D 遮挡爆炸影响范围（闪光弹、九连闪、催泪瓦斯、烟雾弹、震撼弹、破片手雷、C2、RPG、自爆背心、门/场景陷阱、易爆物品）、枪械弹道/穿射/跳弹、非致命直击与穿透受控分类（豆袋、三联橡胶弹、胡椒球、胡椒喷雾、电击枪、近战）、嫌犯跪地投降与起立反抗（自动区分假投降与捡回掉落武器）、证物落地物理追踪、TOC 汇报、警员喊话、违反 ROE 与 EMT 转运。
  - 内置 VEH/SEH 硬件异常熔断保护与 `health.json` 健康监控看门狗，确保零炸服；支持多服宿主机通过绝对路径 `OutputDir` 自动统一汇总。
- **3D 地图几何扫描插件与混合矢量蓝图生成器（[scanner-dll](scanner-dll/README.md) / `winmm.dll` + `blueprint-tools`）**
  - 游戏内真实引擎射线扫描可行走区域（支持最高 10,000,000 格，带防假死消息泵与 `ESC` 随时中止）、实墙、低矮/透视掩体、楼梯/斜坡、可交互门与战术 POI。
  - **智能混合分层 v2.2**：自动区分单层地图、全局 Z 切片与山地地形相对堆叠分层，导出最高 8192 px 的高精度矢量楼层底板（`meta.json` + `floor_*.svg`），也支持浏览器端直接实时编译原始 `.scan.json(.gz)`。
- **零框架 HTML5 Canvas 2D 回放器与离线蓝图质检工具（`web-player`）**
  - 严格符合 CSP 规范（`script-src 'self'; img-src 'self' data:`），零第三方 JS 依赖，完整适配桌面端与手机端触摸交互。
  - 完整 **中文 / 英文（`EN / 中文`）** 界面、地图动态气泡、**69 项矢量战术图例**、45+ 战术事件类型、桌面端可拖拽双分栏与移动端分段标签抽屉、事件流智能自动跟踪与 10 秒手动浏览恢复、可关闭单位信息卡片与追踪锁定防误拖提示，以及中英文装备/AI 名称自动归一化。
  - **100% 纯本地离线播放（`web-player/index.html`）**：任意位置直接拖入 `.replay.json`、`.replay.json.gz`、`.scan.json(.gz)` 或 `meta.json + floor_*.svg` 即可播放（全程在本地浏览器解析，绝不上传文件）。
  - **离线蓝图批量质检工具（`web-player/blueprint-tester.html`）**：支持单图或批量拖入/文件夹导入扫描结果（原生支持 `file://`），与回放器 1:1 共用动态门与楼层渲染引擎，内置聚类 POI 预览、测距尺、自动体检报告与 `batch_maps.txt` 需重扫清单导出。
  - 支持在线服务器战局归档检索、带时间戳深链分享（`?id=<round>&t=<ms>&lang=zh`）、单位视角锁定追踪与全屏剧场模式（`F`）。
- **独立零依赖回放归档后端与宿主机上传守护进程（`replay-hub`）**
  - 纯 Python 3 标准库实现（`sqlite3` WAL + Gzip + HMAC-SHA256 签名校验 + 30 天与磁盘配额自动清理 + 终端健康检查工具 `replay_health.py`）。

---

## 仓库目录结构

```text
SWAT-4-Web-based-2D-Replay/
├── recorder-dll/       # C++17 32 位 msimg32.dll 服务端/单机录播插件与 Swat4ReplayRec.ini
├── scanner-dll/        # C++17 32 位 winmm.dll 地图 3D 几何扫描插件与 Swat4MapScan.ini
├── blueprint-tools/    # Python 矢量蓝图生成工具（build_blueprint.py）与模拟测试数据生成器
├── replay-hub/         # 独立 Python 回放 API 后端、宿主机上传守护、健康检查工具与 Nginx 配置模板
└── web-player/         # 零框架 HTML5/CSS/JS 2D 回放器（index.html）与蓝图质检工具（blueprint-tester.html）
```

---

## 快速上手

### 1. 本地离线观看回放或检验地图底板（无需搭建服务器）
1. 直接双击打开 `web-player/index.html`（或访问在线公测页 [https://swat4.cn/replay](https://swat4.cn/replay)）。
2. 将 `msimg32.dll` 录制的任意 `.replay.json` / `.replay.json.gz` 拖入窗口任意位置即可播放（也可一并拖入对应地图的 `.scan.json(.gz)` 或 `meta.json` + `floor_*.svg` 叠加真实墙体蓝图）。
3. 如需批量检查扫描出的地图底板，打开 `web-player/blueprint-tester.html`，直接拖入多个 `.scan.json(.gz)` 文件或点击「导入文件夹」选择整个 `MapScans` 目录。
4. 所有本地文件均 **100% 在你的浏览器本地解析**，不会上传至任何服务器。

### 2. 在 SWAT 4 服务器或单机中开启录制
1. 前往 [GitHub Releases](https://github.com/Jaylin-P/SWAT-4-Web-based-2D-Replay/releases) 下载预编译的 `msimg32.dll`（或参考下文自行从源码编译）。
2. 将 `msimg32.dll` 放在游戏主程序目录（原版放 `Content\System\`，资料片 TSS 及所有基于 TSS 的 Mod 统一放 `ContentExpansion\System\`，与 `.exe` 同级）。
3. 将 `recorder-dll/Swat4ReplayRec.ini` 放在 `msimg32.dll` 同目录并确认 `Enabled=1`（多服宿主机建议将 `OutputDir` 设为统一绝对路径如 `C:\SWAT4-Replays`）。单 Mod 灰度覆盖配置请参见 [recorder-dll/README.md](recorder-dll/README.md)。
4. 每回合结束结算后，战局录像将自动保存至 `<OutputDir>\<InstanceKey>\*.replay.json`。

### 3. 自建独立战局回放归档站（`replay-hub`）
```bash
# 在网站服务器上运行（默认监听本机 127.0.0.1:8895，配合 Nginx/Caddy 反代）
cd replay-hub
cp config.hub.example.json config.hub.json
# 编辑 ingest_secret、admin_token、allowed_origins 与 retention_days（默认 30 天）
python3 replay_hub.py --config config.hub.json

# 一键检查回放后端状态与各游戏服录播插件健康/熔断情况
python3 replay_health.py --config config.hub.json

# 在每台游戏宿主机上运行上传守护进程
cp config.uploader.example.json config.uploader.json
# 编辑 hub_url、ingest_secret 与 watch_dirs
python3 replay_uploader.py --config config.uploader.json
```
运行后端自动化端到端测试套件：
```bash
python3 replay-hub/test_replay_hub.py
```

---

## 从源码编译 DLL

两个插件均使用 [Zig](https://ziglang.org/download/)（`0.13+`）或 Python `ziglang`（`pip install ziglang`）交叉编译为 **32 位 x86 Windows**（`x86-windows.win7-gnu`）：

```powershell
# 编译服务端/单机录播插件 (msimg32.dll)
powershell -ExecutionPolicy Bypass -File recorder-dll/src/build.ps1

# 编译离线地图几何扫描插件 (winmm.dll)
powershell -ExecutionPolicy Bypass -File scanner-dll/src/build.ps1
```

---

## 问题反馈

如在使用过程中遇到任何问题，请发送邮件反馈至 [support@swat4.cn](mailto:support@swat4.cn)（如有辅佐说明的附件，例如截图、`.replay.json(.gz)` / `.scan.json` 文件或日志等，请一并带上）。

---

## 开源协议

本项目基于 [MIT License](LICENSE) 开源。
