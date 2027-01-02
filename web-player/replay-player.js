/* ============================================================================
 * SWAT4 2D Tactical Replay — Modular Canvas 2D Player Engine
 * Zero external dependencies · Strict CSP (script-src 'self'; img-src 'self' data:)
 * Repository: https://github.com/Jaylin-P/SWAT-4-Web-based-2D-Replay (MIT License)
 * ============================================================================ */
(function (global) {
  "use strict";

  const PLAYER_MARKUP = "<div class=\"s4r-topbar\">\n    <div class=\"s4r-brand\">\n      <span id=\"s4rTitleText\">SWAT4 2D Tactical Replay</span><span class=\"s4r-beta-pill\" id=\"s4rBetaBadge\">PUBLIC BETA</span>\n      <span class=\"badge\" id=\"mapBadge\">加载中...</span>\n    </div>\n    <div class=\"toolbar\">\n      <button class=\"btn active\" id=\"btnTrails\" title=\"显示玩家移动轨迹尾迹\">轨迹尾迹</button>\n      <button class=\"btn active\" id=\"btnFov\" title=\"显示玩家视线扇形光锥\">视线扇形</button>\n      <button class=\"btn active\" id=\"btnLabels\" title=\"显示玩家名字与装备\">单位标签</button>\n      <button class=\"btn\" id=\"btnSplit\" title=\"并排展示全部楼层\">全层并排</button>\n      <div class=\"sep\"></div>\n      <button class=\"btn\" id=\"btnResetView\">Reset View</button>\n      <button class=\"btn\" id=\"btnMatches\" style=\"display:none\">Matches</button>\n      <button class=\"btn\" id=\"btnShare\" style=\"display:none\">Share</button>\n      <button class=\"btn accent\" id=\"btnLoadFiles\">Import Local</button>\n      <button class=\"btn\" id=\"btnFullscreen\">Fullscreen</button>\n      <div class=\"s4r-lang-switch\" id=\"s4rLangSwitch\" role=\"group\" aria-label=\"Language\">\n        <button class=\"s4r-lang-btn\" type=\"button\" data-lang=\"en\">EN</button>\n        <button class=\"s4r-lang-btn\" type=\"button\" data-lang=\"zh\">中文</button>\n      </div>\n      <input type=\"file\" id=\"fileInput\" multiple accept=\".json,.svg,.gz,.s4rep\" />\n    </div>\n  </div>\n\n  <div class=\"workspace\">\n        <aside class=\"s4r-hub-drawer\" id=\"s4rHubDrawer\" aria-label=\"Server Match Archive\">\n      <div class=\"s4r-hub-hdr\">\n        <div class=\"s4r-hub-title\"><span id=\"s4rHubTitle\">Server Match Archive</span></div>\n        <div style=\"display:flex;gap:5px;align-items:center\">\n          <button class=\"btn\" id=\"s4rHubRefresh\" type=\"button\" style=\"padding:3px 7px;font-size:11px\">Refresh</button>\n          <button class=\"btn\" id=\"s4rHubClose\" type=\"button\" style=\"padding:3px 7px;font-size:11px\">×</button>\n        </div>\n      </div>\n      <div class=\"s4r-hub-filters\">\n        <div class=\"s4r-hub-filter-row\">\n          <select class=\"s4r-hub-select\" id=\"s4rHubServer\"><option value=\"\">All Servers</option></select>\n          <select class=\"s4r-hub-select\" id=\"s4rHubMode\"><option value=\"\">All Modes</option></select>\n        </div>\n        <input class=\"s4r-hub-input\" id=\"s4rHubSearch\" type=\"search\" placeholder=\"Search map or player...\" />\n      </div>\n      <div class=\"s4r-hub-meta\">\n        <span id=\"s4rHubCount\">0 matches</span>\n        <span id=\"s4rHubRetain\">30-day archive</span>\n      </div>\n      <div class=\"s4r-hub-list\" id=\"s4rHubList\"></div>\n      <div class=\"s4r-hub-foot\">\n        <span id=\"s4rHubDropCta\">Local Playback: Drag &amp; drop .replay.json(.gz) anywhere</span>\n      </div>\n    </aside>\n    <div class=\"stage-wrap\" id=\"stageWrap\">\n      <canvas id=\"radarCanvas\"></canvas>\n      <div class=\"hud-float-tl\">\n        <div class=\"floor-bar\" id=\"floorBar\"></div>\n        <div class=\"info-chip\" id=\"coordChip\">World: X=0, Y=0 | 点击单位选中 · 拖拽平移 · 滚轮缩放 · 可直接拖入 .replay.json(.gz) 或 .scan.json</div>\n      </div>\n      <div class=\"track-lock-banner\" id=\"trackLockBanner\">\n        <span id=\"trackLockLabel\">🔒 已锁定追踪</span>\n        <button class=\"track-lock-btn\" id=\"trackLockCancelBtn\" type=\"button\">取消追踪</button>\n      </div>\n      <div class=\"import-banner\" id=\"importBanner\">\n        <span id=\"importBannerText\"></span>\n        <button class=\"import-banner-close\" id=\"importBannerClose\" type=\"button\" title=\"关闭提示\">×</button>\n      </div>\n      <div class=\"hud-float-tr-stack\">\n        <div class=\"hud-float-tr\" id=\"objHud\">\n          <div class=\"obj-hdr\" id=\"objHeader\" role=\"button\" tabindex=\"0\" aria-expanded=\"true\" title=\"点击折叠或展开任务目标清单\"><span class=\"obj-hdr-left\"><span id=\"objHdrTitle\">Mission Objectives</span><span class=\"obj-prog\" id=\"objProgress\">0/0</span><span class=\"obj-hdr-timer\" id=\"objHdrTimer\"></span></span><span class=\"obj-toggle\" id=\"objToggle\">▾ 收起</span></div>\n          <div class=\"obj-list\" id=\"objList\"></div>\n        </div>\n        <div class=\"unit-inspector\" id=\"unitInspector\"></div>\n      </div>\n      <div class=\"hud-float-bl\" id=\"legendBox\">\n        <div class=\"legend-hdr\" id=\"legendHeader\" title=\"点击折叠或展开图例\">\n          <span id=\"legendHdrTitle\">Legend</span>\n          <span class=\"legend-toggle\" id=\"legendToggle\">▾ 收起</span>\n        </div>\n        <div class=\"legend-body\">\n          <div class=\"legend-row\">\n            <span class=\"legend-cat\">单位与状态</span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#3b9eff\" stroke=\"#0b1119\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">SWAT(蓝队)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#ff6b3d\" stroke=\"#f0f7ff\" stroke-width=\"1.5\"/></svg><span class=\"legend-lbl\">SWAT(红队)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.4\" fill=\"rgba(16,185,129,0.22)\" stroke=\"#34d399\" stroke-width=\"1.4\"/><line x1=\"9\" y1=\"1.2\" x2=\"9\" y2=\"4.2\" stroke=\"#6ee7b7\" stroke-width=\"1.2\"/><line x1=\"9\" y1=\"9.8\" x2=\"9\" y2=\"12.8\" stroke=\"#6ee7b7\" stroke-width=\"1.2\"/><line x1=\"3.2\" y1=\"7\" x2=\"6.2\" y2=\"7\" stroke=\"#6ee7b7\" stroke-width=\"1.2\"/><line x1=\"11.8\" y1=\"7\" x2=\"14.8\" y2=\"7\" stroke=\"#6ee7b7\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">狙击手(Sierra)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#0ea5e9\" stroke=\"#e0f2fe\" stroke-width=\"1.4\"/></svg><span class=\"legend-lbl\">友方NPC</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"8.2\" r=\"3.6\" fill=\"#3b9eff\" stroke=\"#0b1119\" stroke-width=\"1\"/><text x=\"9\" y=\"5.5\" text-anchor=\"middle\" font-size=\"6.8\" font-weight=\"bold\" fill=\"#ffd43b\">★</text></svg><span class=\"legend-lbl\">小队队长</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.6\" fill=\"#3b9eff\" stroke=\"#ffd43b\" stroke-width=\"1.8\"/></svg><span class=\"legend-lbl\">VIP</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#e63946\" stroke=\"#0b1119\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">嫌犯</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#e63946\" stroke=\"#ff1744\" stroke-width=\"1.6\"/><circle cx=\"9\" cy=\"7\" r=\"6.3\" fill=\"none\" stroke=\"#ff5722\" stroke-width=\"1\" stroke-dasharray=\"2,1.5\"/></svg><span class=\"legend-lbl\">高危嫌犯(自爆/RPG/榴弹)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#2dd4bf\" stroke=\"#0b1119\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">人质</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"8\" cy=\"7.5\" r=\"3.6\" fill=\"#e63946\" stroke=\"#0b1119\" stroke-width=\"1\"/><circle cx=\"8\" cy=\"7.5\" r=\"5.3\" fill=\"none\" stroke=\"#facc15\" stroke-width=\"1.2\" stroke-dasharray=\"2.1,1.3\"/><circle cx=\"13.2\" cy=\"3.6\" r=\"3.1\" fill=\"#ca8a04\" stroke=\"#fef08a\" stroke-width=\"0.9\"/><text id=\"legIcoSurrender\" x=\"13.2\" y=\"5.1\" text-anchor=\"middle\" font-size=\"4.6\" font-weight=\"bold\" fill=\"#ffffff\">S</text></svg><span class=\"legend-lbl\">嫌犯投降</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"3.6\" fill=\"#2dd4bf\" stroke=\"#0b1119\" stroke-width=\"1\"/><circle cx=\"9\" cy=\"7\" r=\"5.4\" fill=\"none\" stroke=\"#6ee7b7\" stroke-width=\"1.25\" stroke-dasharray=\"2.1,1.3\"/></svg><span class=\"legend-lbl\">人质顺从</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"#b5852a\" stroke=\"#ffe29a\" stroke-width=\"1.3\"/></svg><span class=\"legend-lbl\">被捕/解救</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"#101824\" stroke=\"#3b9eff\" stroke-width=\"1.4\"/><circle cx=\"9\" cy=\"6.1\" r=\"2.5\" fill=\"#e2ecf8\"/><rect x=\"7.5\" y=\"7.9\" width=\"3\" height=\"1.8\" rx=\"0.4\" fill=\"#e2ecf8\"/><circle cx=\"8.1\" cy=\"6.0\" r=\"0.65\" fill=\"#101824\"/><circle cx=\"9.9\" cy=\"6.0\" r=\"0.65\" fill=\"#101824\"/></svg><span class=\"legend-lbl\">阵亡</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"rgba(245,158,11,0.3)\" stroke=\"#fbbf24\" stroke-width=\"1.4\"/><line x1=\"9\" y1=\"4\" x2=\"9\" y2=\"10\" stroke=\"#fef08a\" stroke-width=\"1.9\"/><line x1=\"6\" y1=\"7\" x2=\"12\" y2=\"7\" stroke=\"#fef08a\" stroke-width=\"1.9\"/></svg><span class=\"legend-lbl\">重伤倒地</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"#f59e0b\" stroke=\"#0b1119\" stroke-width=\"1.2\"/><text x=\"9\" y=\"10\" text-anchor=\"middle\" font-size=\"8.5\" font-weight=\"bold\" fill=\"#0b1119\">!</text></svg><span class=\"legend-lbl\">未汇报(含倒地队友)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"#22c55e\" stroke=\"#0b1119\" stroke-width=\"1.2\"/><text x=\"9\" y=\"9.8\" text-anchor=\"middle\" font-size=\"8\" font-weight=\"bold\" fill=\"#ffffff\">✓</text></svg><span class=\"legend-lbl\">已汇报</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"rgba(2,132,199,0.28)\" stroke=\"#38bdf8\" stroke-width=\"1.2\" stroke-dasharray=\"2.2,1.4\"/><text x=\"9\" y=\"9.1\" text-anchor=\"middle\" font-size=\"5.2\" font-weight=\"bold\" fill=\"#e0f2fe\">EMT</text></svg><span class=\"legend-lbl\">EMT转运</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"4.5\" cy=\"9\" r=\"2.6\" fill=\"none\" stroke=\"#38bdf8\" stroke-width=\"1.1\" stroke-dasharray=\"1.8,1.2\"/><line x1=\"6.5\" y1=\"8.2\" x2=\"10.5\" y2=\"6.2\" stroke=\"#c084fc\" stroke-width=\"1.3\"/><circle cx=\"12.5\" cy=\"5.5\" r=\"3.4\" fill=\"#3b9eff\" stroke=\"#7dd3fc\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">侧身(蓝)/侧头(紫)探出</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"8\" cy=\"7.5\" r=\"3.5\" fill=\"#3b9eff\" stroke=\"#0b1119\" stroke-width=\"1\"/><path d=\"M11,5.2 A5.2,5.2 0 0,1 13.5,9.5\" fill=\"none\" stroke=\"#2dd4bf\" stroke-width=\"1.4\" stroke-dasharray=\"2,1.2\"/><circle cx=\"13.5\" cy=\"9.5\" r=\"1.4\" fill=\"#5eead4\"/></svg><span class=\"legend-lbl\">自由转头</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"5.2\" cy=\"7\" r=\"3.2\" fill=\"#3b9eff\" stroke=\"#0b1119\" stroke-width=\"1\"/><path d=\"M9.6,4.4 A4.6,4.6 0 0,1 9.6,9.6\" fill=\"none\" stroke=\"#38bdf8\" stroke-width=\"1.4\" stroke-linecap=\"round\"/><path d=\"M12.2,2.8 A7.2,7.2 0 0,1 12.2,11.2\" fill=\"none\" stroke=\"#7dd3fc\" stroke-width=\"1.2\" stroke-linecap=\"round\"/></svg><span class=\"legend-lbl\">警员喊话</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><polygon points=\"9,1.5 16,12.5 2,12.5\" fill=\"rgba(255,28,72,0.36)\" stroke=\"#fbbf24\" stroke-width=\"1.4\"/><text x=\"9\" y=\"11\" text-anchor=\"middle\" font-size=\"7.8\" font-weight=\"bold\" fill=\"#fff5d6\">!</text></svg><span class=\"legend-lbl\">违反ROE</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"1.5\" y=\"2.2\" width=\"15\" height=\"9.6\" rx=\"2\" fill=\"rgba(12,74,110,0.88)\" stroke=\"#38bdf8\" stroke-width=\"1.2\"/><path d=\"M4.6,5.6 L12.8,5.6 M10.6,3.8 L12.8,5.6 L10.6,7.4\" fill=\"none\" stroke=\"#34d399\" stroke-width=\"1.25\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><path d=\"M13.4,9.2 L5.2,9.2 M7.4,7.4 L5.2,9.2 L7.4,11.0\" fill=\"none\" stroke=\"#fbbf24\" stroke-width=\"1.25\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg><span class=\"legend-lbl\">回收/给予/收到装备</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"1.5\" y=\"2.2\" width=\"15\" height=\"9.6\" rx=\"2\" fill=\"rgba(76,29,149,0.9)\" stroke=\"#c084fc\" stroke-width=\"1.2\"/><path d=\"M4.4,5.4 L13.2,5.4 M11.0,3.7 L13.2,5.4 L11.0,7.1\" fill=\"none\" stroke=\"#60a5fa\" stroke-width=\"1.25\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><path d=\"M13.6,8.8 L4.8,8.8 M7.0,7.1 L4.8,8.8 L7.0,10.5\" fill=\"none\" stroke=\"#fb7185\" stroke-width=\"1.25\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg><span class=\"legend-lbl\">切换阵营</span></span>\n            <span class=\"legend-item\"><svg class=\"lg-svg\" width=\"18\" height=\"14\" viewBox=\"0 0 18 14\"><rect x=\"2.4\" y=\"1.8\" width=\"13.2\" height=\"10.4\" rx=\"2.4\" fill=\"rgba(15, 23, 42, 0.9)\" stroke=\"#94a3b8\" stroke-width=\"1.1\"/><path d=\"M4.4,5.4 L10.2,5.4 M8.2,3.8 L10.2,5.4 L8.2,7.0\" fill=\"none\" stroke=\"#2dd4bf\" stroke-width=\"1.25\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><path d=\"M7.8,8.8 L13.6,8.8 M11.6,7.2 L13.6,8.8 L11.6,10.4\" fill=\"none\" stroke=\"#94a3b8\" stroke-width=\"1.25\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg><span class=\"legend-lbl\">加入/离场</span></span>\n            <span class=\"legend-item\"><svg class=\"lg-svg\" width=\"18\" height=\"14\" viewBox=\"0 0 18 14\"><path d=\"M2.4,7 Q9,1.8 15.6,7 Q9,12.2 2.4,7 Z\" fill=\"rgba(139, 92, 246, 0.24)\" stroke=\"#a78bfa\" stroke-width=\"1.25\"/><circle cx=\"9\" cy=\"7\" r=\"2.1\" fill=\"#e2e8f0\"/></svg><span class=\"legend-lbl\">观察者</span></span>\n          </div>\n          <div class=\"legend-row\">\n            <span class=\"legend-cat\">建筑与门</span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"2\" y1=\"7\" x2=\"16\" y2=\"7\" stroke=\"#dce9f8\" stroke-width=\"2.6\" stroke-linecap=\"round\"/></svg><span class=\"legend-lbl\">实墙</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"2\" y1=\"7\" x2=\"16\" y2=\"7\" stroke=\"#6e92b5\" stroke-width=\"1.8\" stroke-dasharray=\"3.5,2.2\"/></svg><span class=\"legend-lbl\">低矮/透视掩体</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"2\" y=\"2\" width=\"14\" height=\"10\" rx=\"1.5\" fill=\"#23364d\" stroke=\"#487099\" stroke-width=\"1\"/><line x1=\"4\" y1=\"12\" x2=\"10\" y2=\"2\" stroke=\"#3b5e82\" stroke-width=\"1.6\"/><line x1=\"9\" y1=\"12\" x2=\"15\" y2=\"2\" stroke=\"#3b5e82\" stroke-width=\"1.6\"/></svg><span class=\"legend-lbl\">楼梯/台阶</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"3\" y1=\"7\" x2=\"15\" y2=\"7\" stroke=\"#f5b041\" stroke-width=\"2.8\" stroke-linecap=\"round\"/><circle cx=\"3\" cy=\"7\" r=\"2\" fill=\"#ffe4ad\"/></svg><span class=\"legend-lbl\">关闭门</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"3\" y1=\"7\" x2=\"15\" y2=\"7\" stroke=\"#f5b041\" stroke-width=\"2.8\" stroke-linecap=\"round\"/><line x1=\"7\" y1=\"7\" x2=\"11\" y2=\"7\" stroke=\"#ff5a5f\" stroke-width=\"3.2\" stroke-linecap=\"round\"/><circle cx=\"3\" cy=\"7\" r=\"1.9\" fill=\"#ffe4ad\"/></svg><span class=\"legend-lbl\">上锁门</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><path d=\"M14,11 A10,10 0 0,0 4,2\" fill=\"none\" stroke=\"#f5b041\" stroke-width=\"1.1\" stroke-dasharray=\"2.5,2\" opacity=\"0.7\"/><line x1=\"4\" y1=\"11\" x2=\"4\" y2=\"2\" stroke=\"#f5b041\" stroke-width=\"2.4\" stroke-linecap=\"round\"/><circle cx=\"4\" cy=\"11\" r=\"1.9\" fill=\"#ffe4ad\"/></svg><span class=\"legend-lbl\">打开/半开门(含开向与角度)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><path d=\"M14,11 A10,10 0 0,0 4,2\" fill=\"none\" stroke=\"#ff7b54\" stroke-width=\"1.1\" stroke-dasharray=\"2.5,2\" opacity=\"0.75\"/><line x1=\"4\" y1=\"11\" x2=\"4\" y2=\"2\" stroke=\"#ff7b54\" stroke-width=\"2.5\" stroke-linecap=\"round\"/><circle cx=\"4\" cy=\"11\" r=\"1.9\" fill=\"#ffb899\"/></svg><span class=\"legend-lbl\">破损门(可开关)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"4.5\" y1=\"11\" x2=\"4.5\" y2=\"2\" stroke=\"#e05a47\" stroke-width=\"2.6\" stroke-linecap=\"round\"/><circle cx=\"4.5\" cy=\"11\" r=\"2.2\" fill=\"#e05a47\" stroke=\"#0b1119\" stroke-width=\"0.6\"/><line x1=\"3.0\" y1=\"9.5\" x2=\"6.0\" y2=\"12.5\" stroke=\"#fde2e2\" stroke-width=\"1.2\" stroke-linecap=\"round\"/><line x1=\"6.0\" y1=\"9.5\" x2=\"3.0\" y2=\"12.5\" stroke=\"#fde2e2\" stroke-width=\"1.2\" stroke-linecap=\"round\"/></svg><span class=\"legend-lbl\">破损门(不可互动)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"3\" cy=\"7\" r=\"1.7\" fill=\"#ff7b54\"/><circle cx=\"15\" cy=\"7\" r=\"1.7\" fill=\"#ff7b54\"/><line x1=\"5\" y1=\"9.5\" x2=\"8.2\" y2=\"4.2\" stroke=\"#ff5a5f\" stroke-width=\"2\" stroke-linecap=\"round\"/><line x1=\"10.2\" y1=\"9.8\" x2=\"13.2\" y2=\"4.5\" stroke=\"#ff5a5f\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-dasharray=\"2.4,1.6\"/></svg><span class=\"legend-lbl\">门板损毁</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"2.4\" y=\"4.8\" width=\"13.2\" height=\"4.4\" rx=\"1\" fill=\"#1e3a5f\" stroke=\"#38bdf8\" stroke-width=\"1.4\"/><line x1=\"9\" y1=\"4.8\" x2=\"9\" y2=\"9.2\" stroke=\"#bae6fd\" stroke-width=\"1\"/><path d=\"M5.8,7 L4.0,7 M12.2,7 L14.0,7\" stroke=\"#7dd3fc\" stroke-width=\"1.2\" stroke-linecap=\"round\"/></svg><span class=\"legend-lbl\">电动门/卷闸门</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"2.5\" y=\"2.5\" width=\"13\" height=\"9\" rx=\"1.2\" fill=\"rgba(56,189,248,0.22)\" stroke=\"#38bdf8\" stroke-width=\"1.3\"/><line x1=\"4\" y1=\"11.2\" x2=\"10\" y2=\"2.8\" stroke=\"rgba(125,211,252,0.55)\" stroke-width=\"1.1\"/><line x1=\"8.5\" y1=\"11.2\" x2=\"14.5\" y2=\"2.8\" stroke=\"rgba(125,211,252,0.55)\" stroke-width=\"1.1\"/></svg><span class=\"legend-lbl\">移动桥/升降台</span></span>\n          </div>\n          <div class=\"legend-row\">\n            <span class=\"legend-cat\">装置与目标</span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><polygon points=\"9,2 15,12 3,12\" fill=\"#ffd43b\" stroke=\"#0b1119\" stroke-width=\"1\"/></svg><span class=\"legend-lbl\">门楔</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"4.5\" y=\"2.5\" width=\"9\" height=\"9\" fill=\"#ff4d4f\" stroke=\"#ffe2e2\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">C2炸药</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><polygon points=\"9,1.5 15.5,7 9,12.5 2.5,7\" fill=\"rgba(255,58,68,0.38)\" stroke=\"#ff5a5f\" stroke-width=\"1.4\"/><text x=\"9\" y=\"9.5\" text-anchor=\"middle\" font-size=\"7\" font-weight=\"bold\" fill=\"#ffffff\">!</text></svg><span class=\"legend-lbl\">门板/场景陷阱(!爆/A警/F闪/C阔/N核)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"2.2\" y=\"1.2\" width=\"13.6\" height=\"11.6\" fill=\"none\" stroke=\"rgba(226,238,255,0.72)\" stroke-width=\"1\" stroke-dasharray=\"2.4,1.6\"/><polygon points=\"9,2.2 14.2,7 9,11.8 3.8,7\" fill=\"rgba(255,58,68,0.36)\" stroke=\"#ff5a5f\" stroke-width=\"1.3\"/></svg><span class=\"legend-lbl\">门框固定陷阱</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"rgba(61,220,132,0.18)\" stroke=\"rgba(61,220,132,0.8)\" stroke-width=\"1.3\"/><text x=\"9\" y=\"9.8\" text-anchor=\"middle\" font-size=\"8\" font-weight=\"bold\" fill=\"#7ff0b0\">✓</text></svg><span class=\"legend-lbl\">已拆陷阱/拆弹/已收证物</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"4.5\" y1=\"2.5\" x2=\"13.5\" y2=\"11.5\" stroke=\"#ff5a5f\" stroke-width=\"1.9\" stroke-linecap=\"round\"/><line x1=\"13.5\" y1=\"2.5\" x2=\"4.5\" y2=\"11.5\" stroke=\"#ff7b3b\" stroke-width=\"1.9\" stroke-linecap=\"round\"/></svg><span class=\"legend-lbl\">已引爆/损毁(陷阱/易爆/证物)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"5\" y=\"3\" width=\"8\" height=\"9\" rx=\"2\" fill=\"rgba(255,112,48,0.35)\" stroke=\"#ff7b3b\" stroke-width=\"1.3\"/><line x1=\"7\" y1=\"2\" x2=\"11\" y2=\"2\" stroke=\"#ffd43b\" stroke-width=\"1.5\"/></svg><span class=\"legend-lbl\">易爆物品</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"3.5\" y=\"2.2\" width=\"11\" height=\"10\" rx=\"2\" fill=\"rgba(192,132,252,0.3)\" stroke=\"#d8b4fe\" stroke-width=\"1.3\"/><text id=\"legIcoEv\" x=\"9\" y=\"9.6\" text-anchor=\"middle\" font-size=\"6.2\" font-weight=\"bold\" fill=\"#f5e6ff\">EV</text></svg><span class=\"legend-lbl\">未收证物</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"3\" y=\"3.5\" width=\"12\" height=\"8.5\" rx=\"1.5\" fill=\"rgba(251,191,36,0.35)\" stroke=\"#fbbf24\" stroke-width=\"1.3\"/><path d=\"M6.5,3.5 L6.5,1.8 L11.5,1.8 L11.5,3.5\" fill=\"none\" stroke=\"#fde68a\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">公文包</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><path d=\"M9,1.5 A5.5,5.5 0 0,0 9,12.5\" fill=\"rgba(52,211,153,0.22)\" stroke=\"#34d399\" stroke-width=\"1.3\" stroke-dasharray=\"2.4,1.3\"/><path d=\"M9,1.5 A5.5,5.5 0 0,1 9,12.5\" fill=\"rgba(251,191,36,0.22)\" stroke=\"#fbbf24\" stroke-width=\"1.3\" stroke-dasharray=\"2.4,1.3\"/><text id=\"legIcoExtract\" x=\"9\" y=\"9.8\" text-anchor=\"middle\" font-size=\"6.4\" font-weight=\"bold\" fill=\"#e6fff2\">EX</text></svg><span class=\"legend-lbl\">撤离点(VIP绿/抢劫金)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5\" fill=\"rgba(255,59,48,0.28)\" stroke=\"#ff5a5f\" stroke-width=\"1.4\"/><text x=\"9\" y=\"10\" text-anchor=\"middle\" font-size=\"7.5\" font-weight=\"bold\" fill=\"#ffe0e0\">B</text></svg><span class=\"legend-lbl\">炸弹目标</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"6.2\" cy=\"7\" r=\"4.6\" fill=\"none\" stroke=\"#ff2a55\" stroke-width=\"1.3\" stroke-dasharray=\"2.2,1.4\"/><circle cx=\"6.2\" cy=\"7\" r=\"2.3\" fill=\"rgba(255,42,85,0.4)\" stroke=\"#ff6b81\" stroke-width=\"0.9\"/><line x1=\"10.8\" y1=\"7\" x2=\"12.6\" y2=\"7\" stroke=\"#ff4d6d\" stroke-width=\"1\" stroke-dasharray=\"1.5,1\"/><rect x=\"12.6\" y=\"4.2\" width=\"4.4\" height=\"5.6\" rx=\"1\" fill=\"rgba(61,220,132,0.25)\" stroke=\"#3ddc84\" stroke-width=\"1.1\"/></svg><span class=\"legend-lbl\">激光安保(红未解/绿已解)与开关</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><rect x=\"2.5\" y=\"2.2\" width=\"13\" height=\"9.6\" fill=\"rgba(255,112,48,0.22)\" stroke=\"#ff8038\" stroke-width=\"1.3\" stroke-dasharray=\"2.6,1.4\"/><line x1=\"2.5\" y1=\"2.2\" x2=\"15.5\" y2=\"11.8\" stroke=\"#ff944d\" stroke-width=\"1\"/><line x1=\"15.5\" y1=\"2.2\" x2=\"2.5\" y2=\"11.8\" stroke=\"#ff944d\" stroke-width=\"1\"/></svg><span class=\"legend-lbl\">阔剑触发区</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.8\" fill=\"none\" stroke=\"rgba(255,255,255,0.2)\" stroke-width=\"2\"/><path d=\"M9,2.2 A4.8,4.8 0 1,1 4.4,8.6\" fill=\"none\" stroke=\"#38bdf8\" stroke-width=\"2\"/></svg><span class=\"legend-lbl\">交互进度环(撬锁/C2/门楔/逮捕)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.8\" fill=\"none\" stroke=\"rgba(255,255,255,0.2)\" stroke-width=\"2\"/><path d=\"M9,2.2 A4.8,4.8 0 1,1 4.4,8.6\" fill=\"none\" stroke=\"#3ddc84\" stroke-width=\"2\"/></svg><span class=\"legend-lbl\">治疗/拆陷阱/拆弹进度环</span></span>\n          </div>\n          <div class=\"legend-row\">\n            <span class=\"legend-cat\">道具与爆炸</span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"rgba(166,240,255,0.28)\" stroke=\"#a6f0ff\" stroke-width=\"1.4\"/></svg><span class=\"legend-lbl\">闪光/九连闪</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"rgba(82,227,154,0.26)\" stroke=\"#52e39a\" stroke-width=\"1.4\"/></svg><span class=\"legend-lbl\">催泪瓦斯</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"rgba(180,196,214,0.32)\" stroke=\"#cbd5e1\" stroke-width=\"1.4\"/></svg><span class=\"legend-lbl\">烟雾弹</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"rgba(255,112,67,0.26)\" stroke=\"#ff7043\" stroke-width=\"1.4\" stroke-dasharray=\"2.5,1.5\"/></svg><span class=\"legend-lbl\">震撼弹</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><path d=\"M3,7 L15,1.8 A13,13 0 0,1 15,12.2 Z\" fill=\"rgba(255,165,50,0.24)\" stroke=\"#ffb946\" stroke-width=\"1.1\" stroke-dasharray=\"2.4,1.4\"/><path d=\"M3,7 L10,4.2 A7,7 0 0,1 10,9.8 Z\" fill=\"rgba(255,65,55,0.45)\" stroke=\"#ff5f55\" stroke-width=\"1.1\"/></svg><span class=\"legend-lbl\">C2破门范围(致伤/震晕)</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5.4\" fill=\"rgba(255,20,60,0.34)\" stroke=\"#ff1744\" stroke-width=\"1.6\"/><circle cx=\"9\" cy=\"7\" r=\"2.3\" fill=\"#ffd6df\" stroke=\"#ff1744\" stroke-width=\"0.9\"/></svg><span class=\"legend-lbl\">自爆背心引爆</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.8\" fill=\"rgba(255,78,38,0.34)\" stroke=\"#ff5722\" stroke-width=\"1.5\"/></svg><span class=\"legend-lbl\">RPG/破片/陷阱/易爆</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><path d=\"M1.8,7 L10.2,3.2 L10.2,10.8 Z\" fill=\"rgba(255,167,38,0.35)\" stroke=\"#ffa726\" stroke-width=\"1.1\"/><circle cx=\"14\" cy=\"7\" r=\"3.2\" fill=\"rgba(255,145,0,0.34)\" stroke=\"#ffb74d\" stroke-width=\"1.15\" stroke-dasharray=\"2.2,1.3\"/><circle cx=\"14\" cy=\"7\" r=\"1.1\" fill=\"#ffe096\"/></svg><span class=\"legend-lbl\">胡椒喷雾(扇)/胡椒球持续气雾</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5.5\" fill=\"none\" stroke=\"#ffd43b\" stroke-width=\"1.2\" opacity=\"0.6\"/><circle cx=\"9\" cy=\"7\" r=\"3.0\" fill=\"none\" stroke=\"#ffd43b\" stroke-width=\"1.4\"/></svg><span class=\"legend-lbl\">警报触发波</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5.4\" fill=\"rgba(250,204,21,0.34)\" stroke=\"#facc15\" stroke-width=\"1.4\"/><circle cx=\"9\" cy=\"7\" r=\"2.7\" fill=\"none\" stroke=\"#d8b4fe\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">豆袋/橡胶弹受控</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"5.4\" fill=\"rgba(255,145,0,0.34)\" stroke=\"#ff9100\" stroke-width=\"1.4\" stroke-dasharray=\"2.4,1.3\"/><circle cx=\"9\" cy=\"7\" r=\"2.6\" fill=\"#ffa726\"/></svg><span class=\"legend-lbl\">胡椒喷雾/胡椒弹受控</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><circle cx=\"9\" cy=\"7\" r=\"4.5\" fill=\"rgba(163,230,53,0.28)\"/><rect x=\"5.5\" y=\"5.8\" width=\"7\" height=\"2.4\" fill=\"#bef264\"/></svg><span class=\"legend-lbl\">荧光棒</span></span>\n          </div>\n          <div class=\"legend-row\">\n            <span class=\"legend-cat\">武器与近战</span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"2\" y1=\"7\" x2=\"15\" y2=\"7\" stroke=\"#ffe066\" stroke-width=\"1.8\"/><circle cx=\"15\" cy=\"7\" r=\"1.6\" fill=\"#ffeb8c\"/></svg><span class=\"legend-lbl\">枪械弹道</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"2\" y1=\"7\" x2=\"16\" y2=\"7\" stroke=\"#ffa848\" stroke-width=\"1.7\"/><polygon points=\"9,4 12,7 9,10 6,7\" fill=\"#ffa038\"/></svg><span class=\"legend-lbl\">穿射弹道</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><polyline points=\"2,10 9,4 16,9\" fill=\"none\" stroke=\"#6eeeff\" stroke-width=\"1.6\" stroke-dasharray=\"3,1.5\"/><circle cx=\"9\" cy=\"4\" r=\"1.8\" fill=\"#e0fcff\"/></svg><span class=\"legend-lbl\">跳弹反弹</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"2\" y1=\"7\" x2=\"13\" y2=\"7\" stroke=\"#34d399\" stroke-width=\"2.2\"/><line x1=\"2\" y1=\"7\" x2=\"13\" y2=\"7\" stroke=\"#ecfdf5\" stroke-width=\"0.9\"/><circle cx=\"13.5\" cy=\"7\" r=\"2.6\" fill=\"none\" stroke=\"#6ee7b7\" stroke-width=\"1.2\"/></svg><span class=\"legend-lbl\">狙击弹道</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><path d=\"M2,10 Q8,2 15,6\" fill=\"none\" stroke=\"#6ee7ff\" stroke-width=\"1.6\" stroke-dasharray=\"2.8,1.5\"/><path d=\"M2,11 Q9,5 15,9\" fill=\"none\" stroke=\"#d8b4fe\" stroke-width=\"1.4\" stroke-dasharray=\"2.4,1.4\"/><line x1=\"2\" y1=\"12\" x2=\"15\" y2=\"12\" stroke=\"#ff5722\" stroke-width=\"2.0\"/></svg><span class=\"legend-lbl\">榴弹/三联弹/RPG弹道</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><polyline points=\"1.8,8.2 5.8,4.6 9.6,9.8 14.5,5.5\" fill=\"none\" stroke=\"#4df0ff\" stroke-width=\"1.5\"/><circle cx=\"14.5\" cy=\"5.5\" r=\"2.3\" fill=\"none\" stroke=\"#4df0ff\" stroke-width=\"0.9\" opacity=\"0.85\"/><circle cx=\"14.5\" cy=\"5.5\" r=\"1.15\" fill=\"#d7fdff\"/></svg><span class=\"legend-lbl\">电击枪</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><polyline points=\"2,8 6.5,4.5 10.5,9.5 14,6\" fill=\"none\" stroke=\"#38f9ff\" stroke-width=\"1.6\"/><circle cx=\"13.5\" cy=\"7\" r=\"3.4\" fill=\"none\" stroke=\"#a78bfa\" stroke-width=\"1.3\"/></svg><span class=\"legend-lbl\">近战电击</span></span>\n            <span class=\"legend-item\"><svg class=\"legend-ico\" viewBox=\"0 0 18 14\"><line x1=\"2\" y1=\"7\" x2=\"11\" y2=\"7\" stroke=\"#fb7185\" stroke-width=\"1.7\" stroke-dasharray=\"3,1.5\"/><circle cx=\"13\" cy=\"7\" r=\"3.4\" fill=\"rgba(251,113,133,0.22)\" stroke=\"#fb7185\" stroke-width=\"1.3\"/></svg><span class=\"legend-lbl\">近战攻击</span></span>\n          </div>\n        </div>\n      </div>\n      <div class=\"drop-overlay\" id=\"dropOverlay\">\n        <div id=\"dropTitleText\">Drop replay or blueprint files to import</div>\n        <div id=\"dropSubText\" style=\"font-size:13px;color:#8bb0d6;font-weight:400\">Supports *.replay.json / *.replay.json.gz / *.s4rep (100% client-side, never uploaded)</div>\n      </div>\n    </div>\n\n    <aside class=\"sidebar\" id=\"sidebar\" data-mob-tab=\"units\">\n      <div class=\"side-mob-bar\" id=\"sideMobBar\" role=\"tablist\" aria-label=\"Sidebar Tabs\">\n        <button class=\"side-mob-tab active\" id=\"mobTabUnits\" type=\"button\" role=\"tab\" aria-selected=\"true\" data-tab=\"units\"><span id=\"mobTabUnitsLabel\">单位状态</span><span class=\"side-mob-badge\" id=\"mobUnitsBadge\">—</span></button>\n        <button class=\"side-mob-tab\" id=\"mobTabFeed\" type=\"button\" role=\"tab\" aria-selected=\"false\" data-tab=\"feed\"><span id=\"mobTabFeedLabel\">战术事件流</span><span class=\"side-mob-badge\" id=\"mobFeedBadge\">0</span></button>\n        <button class=\"side-mob-toggle\" id=\"mobSideToggle\" type=\"button\" title=\"收起底栏\">▾</button>\n      </div>\n      <div class=\"side-section\" id=\"rosterSection\">\n        <div class=\"side-title\" id=\"rosterHeader\" title=\"点击折叠或展开玩家列表\">\n          <span class=\"side-title-left\"><span class=\"collapse-arrow\" id=\"rosterArrow\">▾</span><span id=\"rosterTitleText\">Units &amp; Status</span></span>\n          <span id=\"aliveSummary\" style=\"font-family:Consolas,monospace;color:#b9d4f2\">4v4</span>\n        </div>\n        <div class=\"coop-status-bar\" id=\"coopStatusBar\"></div>\n        <div class=\"roster\" id=\"roster\"></div>\n      </div>\n      <div class=\"side-splitter\" id=\"sideSplitter\" role=\"separator\" aria-orientation=\"horizontal\" title=\"Drag to resize\"></div>\n      <div class=\"feed-wrap\" id=\"feedSection\">\n        <div class=\"side-title\" id=\"feedHeader\" title=\"点击折叠或展开战术事件流\">\n          <span class=\"side-title-left\"><span class=\"collapse-arrow\" id=\"feedArrow\">▾</span><span id=\"feedTitleText\">Tactical Event Feed</span></span>\n          <span class=\"feed-hdr-right\"><button class=\"feed-auto-pill\" id=\"feedAutoBadge\" type=\"button\" style=\"display:none\"></button><span id=\"evCount\" style=\"font-family:Consolas,monospace\">0</span></span>\n        </div>\n        <div class=\"feed-mob-status\" id=\"feedMobStatus\"><button class=\"feed-auto-pill\" id=\"feedMobAutoBadge\" type=\"button\"></button></div>\n        <div class=\"feed-list\" id=\"feedList\"></div>\n      </div>\n    </aside>\n  </div>\n\n  <div class=\"controls\">\n    <div class=\"timeline-row\">\n      <div class=\"timeline-track\" id=\"timelineTrack\">\n        <div class=\"timeline-progress\" id=\"timelineProgress\" style=\"width:0%\"></div>\n        <div class=\"timeline-markers\" id=\"timelineMarkers\"></div>\n      </div>\n    </div>\n    <div class=\"ctrl-row\">\n      <div class=\"ctrl-left\">\n        <button class=\"btn active\" id=\"btnPlay\" style=\"min-width:74px;justify-content:center\">暂停</button>\n        <button class=\"btn step-btn\" id=\"btnStepBack5\" title=\"后退 5 秒\">-5s</button>\n        <button class=\"btn step-btn\" id=\"btnStepBack\" title=\"后退 1 秒\">-1s</button>\n        <button class=\"btn step-btn\" id=\"btnStepFwd\" title=\"前进 1 秒\">+1s</button>\n        <button class=\"btn step-btn\" id=\"btnStepFwd5\" title=\"前进 5 秒\">+5s</button>\n        <span class=\"time-readout\" id=\"timeReadout\">00:00.0 / 00:45.0</span>\n      </div>\n      <div class=\"ctrl-right\">\n        <div class=\"speed-group\" id=\"speedGroup\">\n          <button class=\"speed-btn\" data-speed=\"0.25\">0.25x</button>\n          <button class=\"speed-btn\" data-speed=\"0.5\">0.5x</button>\n          <button class=\"speed-btn active\" data-speed=\"1\">1x</button>\n          <button class=\"speed-btn\" data-speed=\"2\">2x</button>\n          <button class=\"speed-btn\" data-speed=\"4\">4x</button>\n        </div>\n      </div>\n    </div>\n  </div>";

  // ---- Pure client-side *.scan.json instant preview compiler (zero backend needed!) ----
  function compileRawScanToBlueprint(scan) {
    const step = Number(scan.grid_step || 12);
    const layerBin = Number(scan.floor_layer_bin || 72);
    const cells = scan.cells || [];
    const wallHits = scan.wall_hits || [];
    const doors = scan.doors || [];
    const movers = Array.isArray(scan.movers) ? scan.movers : [];
    const pois = scan.pois || [];
    if (!cells.length) throw new Error((global.SWAT4ReplayI18N ? global.SWAT4ReplayI18N.t("errNoCells") : "No walkable cells in scan"));

    let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
    let zMinAll = Infinity, zMaxAll = -Infinity;
    let minGxAll = 2147483647, maxGxAll = -2147483648, minGyAll = 2147483647, maxGyAll = -2147483648;
    const z32Hist = new Map();
    for (let i = 0; i < cells.length; i++) {
      const c = cells[i];
      const gx = c[0], gy = c[1], z = c[2];
      const x0 = gx * step, y0 = gy * step;
      if (x0 < minX) minX = x0;
      if (x0 + step > maxX) maxX = x0 + step;
      if (y0 < minY) minY = y0;
      if (y0 + step > maxY) maxY = y0 + step;
      if (gx < minGxAll) minGxAll = gx;
      if (gx > maxGxAll) maxGxAll = gx;
      if (gy < minGyAll) minGyAll = gy;
      if (gy > maxGyAll) maxGyAll = gy;
      if (z < zMinAll) zMinAll = z;
      if (z > zMaxAll) zMaxAll = z;
      const b32 = Math.floor(z / 32);
      z32Hist.set(b32, (z32Hist.get(b32) || 0) + 1);
    }
    const z32Vals = [...z32Hist.values()].sort((a, b) => b - a);
    let top4Z32 = 0;
    for (let i = 0; i < 4 && i < z32Vals.length; i++) top4Z32 += z32Vals[i];
    const top4Share32 = top4Z32 / Math.max(1, cells.length);

    // Zero-GC linked-list column stacking over all (gx, gy) columns (handles 1M..10M cells smoothly!)
    const gwAll = maxGxAll - minGxAll + 1;
    const ghAll = maxGyAll - minGyAll + 1;
    const gnAll = gwAll * ghAll;
    const mergeDz = Math.max(layerBin * 0.72, 52.0);
    const cellFloor = new Uint8Array(cells.length);
    const nextIdx = new Int32Array(cells.length);
    const stackLevelCounts = [];
    const sHist = new Map(), sZsum = new Map();
    const gHist = new Map(), gZsum = new Map();
    const stackedCols = []; // [gx, gy, [z0, z1, ...]]
    let stackedCols100 = 0;
    let uniqueXy = 0;
    let totalStackedCells = 0;

    const colIdxBuf = [];
    const colZBuf = [];
    const processColumnHead = (gx, gy, hIdx) => {
      uniqueXy++;
      if (nextIdx[hIdx] === -1) {
        const z = cells[hIdx][2];
        stackLevelCounts[0] = (stackLevelCounts[0] || 0) + 1;
        const b = Math.floor(z / 16);
        gHist.set(b, (gHist.get(b) || 0) + 1);
        gZsum.set(b, (gZsum.get(b) || 0) + z);
        cellFloor[hIdx] = 0;
        return;
      }
      colIdxBuf.length = 0;
      for (let p = hIdx; p !== -1; p = nextIdx[p]) colIdxBuf.push(p);
      colIdxBuf.sort((a, b) => cells[a][2] - cells[b][2]);
      colZBuf.length = 0;
      let grpSum = cells[colIdxBuf[0]][2];
      let grpCnt = 1;
      let lvl = 0;
      cellFloor[colIdxBuf[0]] = 0;
      for (let k = 1; k < colIdxBuf.length; k++) {
        const ci = colIdxBuf[k];
        const z = cells[ci][2];
        if (z - (grpSum / grpCnt) < mergeDz) {
          grpSum += z;
          grpCnt++;
          cellFloor[ci] = lvl < 250 ? lvl : 250;
        } else {
          colZBuf.push(grpSum / grpCnt);
          lvl++;
          grpSum = z;
          grpCnt = 1;
          cellFloor[ci] = lvl < 250 ? lvl : 250;
        }
      }
      colZBuf.push(grpSum / grpCnt);
      for (let l = 0; l < colZBuf.length; l++) {
        const z = colZBuf[l];
        stackLevelCounts[l] = (stackLevelCounts[l] || 0) + 1;
        const b = Math.floor(z / 16);
        gHist.set(b, (gHist.get(b) || 0) + 1);
        gZsum.set(b, (gZsum.get(b) || 0) + z);
      }
      if (colZBuf.length >= 2) {
        stackedCols.push([gx, gy, colZBuf.slice()]);
        totalStackedCells += colZBuf.length;
        for (let l = 0; l < colZBuf.length; l++) {
          const z = colZBuf[l];
          const b = Math.floor(z / 16);
          sHist.set(b, (sHist.get(b) || 0) + 1);
          sZsum.set(b, (sZsum.get(b) || 0) + z);
        }
        if (colZBuf[colZBuf.length - 1] - colZBuf[0] >= 100.0) stackedCols100++;
      }
    };

    if (gwAll > 0 && ghAll > 0 && gnAll <= 36000000) {
      const headArr = new Int32Array(gnAll);
      headArr.fill(-1);
      for (let i = 0; i < cells.length; i++) {
        const c = cells[i];
        const slot = (c[1] - minGyAll) * gwAll + (c[0] - minGxAll);
        nextIdx[i] = headArr[slot];
        headArr[slot] = i;
      }
      for (let ly = 0; ly < ghAll; ly++) {
        const rowOff = ly * gwAll;
        const gy = minGyAll + ly;
        for (let lx = 0; lx < gwAll; lx++) {
          const h = headArr[rowOff + lx];
          if (h !== -1) processColumnHead(minGxAll + lx, gy, h);
        }
      }
    } else {
      const packAll = (gx, gy) => (gx + 524288) * 1048576 + (gy + 524288);
      const headMap = new Map();
      for (let i = 0; i < cells.length; i++) {
        const c = cells[i];
        const k = packAll(c[0], c[1]);
        const prev = headMap.get(k);
        nextIdx[i] = (prev === undefined) ? -1 : prev;
        headMap.set(k, i);
      }
      for (const [k, h] of headMap.entries()) {
        const gy = (k % 1048576) - 524288;
        const gx = Math.floor(k / 1048576) - 524288;
        processColumnHead(gx, gy, h);
      }
    }

    let effMaxStack = 1;
    for (let l = 1; l < stackLevelCounts.length; l++) {
      if ((stackLevelCounts[l] || 0) >= 150) effMaxStack = l + 1;
    }

    // Hybrid Smart Floor Layering v2.2 (exact parity with build_blueprint.py)
    const minSep = Math.max(layerBin * 1.85, 135);
    const stackedRatio = stackedCols.length / Math.max(1, uniqueXy);
    const zSpan = zMaxAll - zMinAll;

    const buildBounds = (peaks) => {
      const b = [];
      for (let i = 0; i < peaks.length - 1; i++) b.push((peaks[i] + peaks[i + 1]) * 0.5);
      return b;
    };
    const findFl = (z, bounds) => {
      for (let i = 0; i < bounds.length; i++) {
        if (z < bounds[i]) return i;
      }
      return bounds.length;
    };

    let m1Peaks = [];
    let useRelative = false;

    // Pass 0: Zero/Tiny Vertical Stacking -> Single Continuous Floor (prevents contour-slicing sloped outdoor maps)
    if (stackedCols100 < 80) {
      let gZTot = 0, gCntTot = 0;
      for (const [b, cnt] of gHist.entries()) { gCntTot += cnt; gZTot += (gZsum.get(b) || 0); }
      m1Peaks = [gCntTot > 0 ? (gZTot / gCntTot) : ((zMinAll + zMaxAll) * 0.5)];
      useRelative = false;
    } else {
      // Pass 1: Stacked-Aware Global Z-Slicing
      if (totalStackedCells > 0) {
        const minSShare = Math.max(180, Math.floor(totalStackedCells * 0.015));
        const sBins = [...sHist.keys()].sort((a, b) => ((sHist.get(b) || 0) - (sHist.get(a) || 0)) || (a - b));
        for (const b of sBins) {
          let near = 0;
          for (let k = b - 2; k <= b + 2; k++) near += (sHist.get(k) || 0);
          if (near < minSShare) continue;
          const pz = sZsum.get(b) / sHist.get(b);
          if (m1Peaks.every(p => Math.abs(p - pz) >= minSep)) m1Peaks.push(pz);
        }
      }
      const minGShare = Math.max(300, Math.floor(cells.length * 0.06));
      const gBins = [...gHist.keys()].sort((a, b) => ((gHist.get(b) || 0) - (gHist.get(a) || 0)) || (a - b));
      for (const b of gBins) {
        let near = 0;
        for (let k = b - 2; k <= b + 2; k++) near += (gHist.get(k) || 0);
        if (near < minGShare) continue;
        const pz = gZsum.get(b) / gHist.get(b);
        if (m1Peaks.every(p => Math.abs(p - pz) >= minSep)) m1Peaks.push(pz);
      }
      if (!m1Peaks.length) m1Peaks.push((zMinAll + zMaxAll) * 0.5);
      m1Peaks.sort((a, b) => a - b);

      const rawBounds = buildBounds(m1Peaks);
      let m1Collide = 0;
      for (let i = 0; i < stackedCols.length; i++) {
        const zs = stackedCols[i][2];
        for (let j = 0; j < zs.length - 1; j++) {
          if (findFl(zs[j], rawBounds) === findFl(zs[j + 1], rawBounds)) { m1Collide++; break; }
        }
      }
      const collideRatio = stackedCols.length > 0 ? (m1Collide / stackedCols.length) : 0;

      // Mode 2 (Terrain-Relative): strictly require genuinely hilly terrain (top4Share32 < 0.72)
      useRelative = (
        stackedCols.length >= 150 &&
        stackedRatio < 0.08 &&
        zSpan >= 600 &&
        top4Share32 < 0.72 &&
        (m1Peaks.length > effMaxStack || collideRatio > 0.10)
      );

      // Pass 2: Flat-Floor-Verified Collision-Driven Story Rescue (global_z only)
      if (!useRelative) {
        for (let iter = 0; iter < 5; iter++) {
          const bounds = buildBounds(m1Peaks);
          const flColPairs = new Map();
          for (let i = 0; i < stackedCols.length; i++) {
            const zs = stackedCols[i][2];
            for (let j = 0; j < zs.length - 1; j++) {
              if (zs[j + 1] - zs[j] >= minSep) {
                const f1 = findFl(zs[j], bounds);
                const f2 = findFl(zs[j + 1], bounds);
                if (f1 === f2) {
                  let arr = flColPairs.get(f1);
                  if (!arr) { arr = []; flColPairs.set(f1, arr); }
                  arr.push([zs[j], zs[j + 1]]);
                  break;
                }
              }
            }
          }
          if (!flColPairs.size) break;
          let worstFi = -1, worstPairs = null, curTotalColl = 0;
          for (const [fi, arr] of flColPairs.entries()) {
            curTotalColl += arr.length;
            if (!worstPairs || arr.length > worstPairs.length || (arr.length === worstPairs.length && fi < worstFi)) {
              worstFi = fi; worstPairs = arr;
            }
          }
          if (!worstPairs || worstPairs.length < 250) break;

          const loHist = new Map(), loZsum = new Map();
          const hiHist = new Map(), hiZsum = new Map();
          for (let i = 0; i < worstPairs.length; i++) {
            const zl = worstPairs[i][0], zh = worstPairs[i][1];
            const bl = Math.floor(zl / 16), bh = Math.floor(zh / 16);
            loHist.set(bl, (loHist.get(bl) || 0) + 1);
            loZsum.set(bl, (loZsum.get(bl) || 0) + zl);
            hiHist.set(bh, (hiHist.get(bh) || 0) + 1);
            hiZsum.set(bh, (hiZsum.get(bh) || 0) + zh);
          }
          const pickBestBin = (h) => {
            let bestB = 0, bestScore = -1;
            for (const b of h.keys()) {
              const sc = (h.get(b - 1) || 0) + (h.get(b) || 0) + (h.get(b + 1) || 0);
              if (sc > bestScore || (sc === bestScore && b < bestB)) { bestScore = sc; bestB = b; }
            }
            return bestB;
          };
          const bestBl = pickBestBin(loHist);
          const bestBh = pickBestBin(hiHist);
          const candLo = loZsum.get(bestBl) / loHist.get(bestBl);
          const candHi = hiZsum.get(bestBh) / hiHist.get(bestBh);

          let bestCand = null, bestGain = 0;
          for (const cand of [candLo, candHi]) {
            let minD = Infinity;
            for (let k = 0; k < m1Peaks.length; k++) {
              const d = Math.abs(cand - m1Peaks[k]);
              if (d < minD) minD = d;
            }
            if (minD < 105.0) continue;
            const trialPeaks = m1Peaks.concat([cand]).sort((a, b) => a - b);
            const trialBounds = buildBounds(trialPeaks);
            const newFi = trialPeaks.indexOf(cand);
            let newColl = 0;
            for (let i = 0; i < stackedCols.length; i++) {
              const zs = stackedCols[i][2];
              for (let j = 0; j < zs.length - 1; j++) {
                if (zs[j + 1] - zs[j] >= minSep) {
                  if (findFl(zs[j], trialBounds) === findFl(zs[j + 1], trialBounds)) { newColl++; break; }
                }
              }
            }
            const gain = curTotalColl - newColl;
            if (gain < 200) continue;

            const loB = newFi === 0 ? -1e18 : trialBounds[newFi - 1];
            const hiB = newFi === trialPeaks.length - 1 ? 1e18 : trialBounds[newFi];
            let newCnt = 0;
            const newZ8 = new Map();
            for (let i = 0; i < cells.length; i++) {
              const z = cells[i][2];
              if (z >= loB && z < hiB) {
                newCnt++;
                const b8 = Math.floor(z / 8);
                newZ8.set(b8, (newZ8.get(b8) || 0) + 1);
              }
            }
            let newDoors = 0;
            for (let i = 0; i < doors.length; i++) {
              const ez = Number(doors[i].z || 0) - 88.0;
              if (ez >= loB && ez < hiB) newDoors++;
            }
            const z8Vals = [...newZ8.values()].sort((a, b) => b - a);
            const newFlat = newCnt > 0 ? (((z8Vals[0] || 0) + (z8Vals[1] || 0)) / newCnt) : 0;
            const isInterior = (newFi > 0 && newFi < trialPeaks.length - 1);
            if (isInterior && newDoors === 0 && newCnt < 2000 && (newCnt / cells.length) < 0.025 && newFlat <= 0.80) continue;
            if (newDoors === 0 && newCnt < 600 && newFlat < 0.78) continue;
            if (gain > bestGain) { bestGain = gain; bestCand = cand; }
          }
          if (bestCand !== null) {
            m1Peaks = m1Peaks.concat([bestCand]).sort((a, b) => a - b);
          } else {
            break;
          }
        }

        // Pass 3: Simultaneous 1-Pass Interior Stairwell-Landing Collapse (global_z only)
        if (m1Peaks.length >= 3) {
          const bounds = buildBounds(m1Peaks);
          const nFl = m1Peaks.length;
          const flCnt = new Array(nFl).fill(0);
          const flZ8 = Array.from({ length: nFl }, () => new Map());
          for (let i = 0; i < cells.length; i++) {
            const z = cells[i][2];
            const fi = findFl(z, bounds);
            flCnt[fi]++;
            const b8 = Math.floor(z / 8);
            const m = flZ8[fi];
            m.set(b8, (m.get(b8) || 0) + 1);
          }
          const flDoors = new Array(nFl).fill(0);
          for (let i = 0; i < doors.length; i++) {
            const ez = Number(doors[i].z || 0) - 88.0;
            flDoors[findFl(ez, bounds)]++;
          }
          const keepPeaks = [];
          for (let fi = 0; fi < nFl; fi++) {
            if (fi === 0 || fi === nFl - 1) { keepPeaks.push(m1Peaks[fi]); continue; }
            const cnt = flCnt[fi];
            if (cnt === 0) continue;
            const share = cnt / cells.length;
            const z8Vals = [...flZ8[fi].values()].sort((a, b) => b - a);
            const top2Flat = ((z8Vals[0] || 0) + (z8Vals[1] || 0)) / cnt;
            if (flDoors[fi] === 0 && cnt < 2000 && share < 0.025 && top2Flat <= 0.80) continue;
            keepPeaks.push(m1Peaks[fi]);
          }
          if (keepPeaks.length) m1Peaks = keepPeaks;
        }
      }
    }

    // Pass 4: Stairwell Mid-Landing Plateau-Avoiding Split Refinement (global_z only)
    // Switchback staircases in UE2 commonly place their mid-landing right at the 50% arithmetic midpoint
    // (e.g. SP-Carlyle -2069 vs mid -2068.9, SP-Hotel -368 vs mid -367.5), slicing a flat landing or its 3-UU step lip
    // across adjacent floors. Nudge splitZ into the nearest low-density stair gap outside the plateau, strictly
    // minimizing stacked-column collisions (guaranteed never to increase collisions on any map).
    const m1Splits = [];
    for (let i = 0; i < m1Peaks.length - 1; i++) {
      m1Splits.push(Math.round(((m1Peaks[i] + m1Peaks[i + 1]) * 0.5) * 10) / 10);
    }
    if (!useRelative && m1Splits.length > 0) {
      const zHist1 = new Map();
      for (let i = 0; i < cells.length; i++) {
        const rz = Math.round(cells[i][2]);
        zHist1.set(rz, (zHist1.get(rz) || 0) + 1);
      }
      const countStackedColl = (bnds) => {
        let cc = 0;
        for (let i = 0; i < stackedCols.length; i++) {
          const zs = stackedCols[i][2];
          for (let j = 0; j < zs.length - 1; j++) {
            if (findFl(zs[j], bnds) === findFl(zs[j + 1], bnds)) { cc++; break; }
          }
        }
        return cc;
      };
      const pickValley = (loZ, hiZ, defZ) => {
        let bestZ = defZ, bestSc = Infinity;
        for (let z = loZ; z <= hiZ; z++) {
          const sc = (zHist1.get(z) || 0) + 0.25 * ((zHist1.get(z - 1) || 0) + (zHist1.get(z + 1) || 0));
          if (sc < bestSc || (sc === bestSc && Math.abs(z - defZ) < Math.abs(bestZ - defZ))) {
            bestSc = sc;
            bestZ = z;
          }
        }
        return Math.round((bestZ + 0.5) * 10) / 10;
      };
      for (let i = 0; i < m1Splits.length; i++) {
        const pLo = m1Peaks[i], pHi = m1Peaks[i + 1];
        const mid = m1Splits[i];
        const span = pHi - pLo;
        if (span < 160) continue;
        const maxShift = Math.min(38.0, span * 0.20);
        const zSearchLo = Math.floor(mid - 14), zSearchHi = Math.floor(mid + 14);
        let bestZ0 = null, bestW = 0;
        for (let zc = zSearchLo; zc <= zSearchHi; zc++) {
          let w = 0;
          for (let dz = -4; dz <= 4; dz++) w += (zHist1.get(zc + dz) || 0);
          if (w > bestW) { bestW = w; bestZ0 = zc; }
        }
        if (bestZ0 === null || bestW < 100) continue;
        const winVals = [];
        for (let dz = -4; dz <= 4; dz++) winVals.push(zHist1.get(bestZ0 + dz) || 0);
        winVals.sort((a, b) => b - a);
        const top3 = (winVals[0] || 0) + (winVals[1] || 0) + (winVals[2] || 0);
        if (top3 < bestW * 0.60) continue;
        let pMin = bestZ0, pMax = bestZ0;
        while (true) {
          let extMin = null;
          for (let z = pMin - 4; z < pMin; z++) {
            if ((zHist1.get(z) || 0) >= 12) { extMin = z; break; }
          }
          if (extMin !== null && (pMax - extMin) <= 18) pMin = extMin;
          else break;
        }
        while (true) {
          let extMax = null;
          for (let z = pMax + 4; z > pMax; z--) {
            if ((zHist1.get(z) || 0) >= 12) { extMax = z; break; }
          }
          if (extMax !== null && (extMax - pMin) <= 18) pMax = extMax;
          else break;
        }
        if (!(pMin - 4.0 <= mid && mid <= pMax + 4.0)) continue;
        const candAbove = pickValley(pMax + 2, pMax + 10, pMax + 6);
        const candBelow = pickValley(pMin - 10, pMin - 2, pMin - 6);
        const okAbove = (Math.abs(candAbove - mid) <= maxShift) && ((pHi - candAbove) >= 48);
        const okBelow = (Math.abs(candBelow - mid) <= maxShift) && ((candBelow - pLo) >= 48);
        const curColl = countStackedColl(m1Splits);
        const cands = [];
        if (okAbove) {
          const trial = m1Splits.slice(); trial[i] = candAbove;
          const nc = countStackedColl(trial);
          if (nc <= curColl) cands.push({ coll: nc, z: candAbove, side: 0 });
        }
        if (okBelow) {
          const trial = m1Splits.slice(); trial[i] = candBelow;
          const nc = countStackedColl(trial);
          if (nc <= curColl) cands.push({ coll: nc, z: candBelow, side: 1 });
        }
        if (!cands.length) continue;
        let loSideCnt = 0, hiSideCnt = 0;
        for (let z = pMin; z <= pMax; z++) {
          const cnt = zHist1.get(z) || 0;
          if (z < mid) loSideCnt += cnt; else hiSideCnt += cnt;
        }
        const prefSide = (loSideCnt >= hiSideCnt) ? 0 : 1;
        cands.sort((a, b) => (a.coll - b.coll) || ((a.side === prefSide ? 0 : 1) - (b.side === prefSide ? 0 : 1)) || (Math.abs(a.z - mid) - Math.abs(b.z - mid)));
        if (Math.abs(cands[0].z - mid) >= 1.5) {
          m1Splits[i] = cands[0].z;
        }
      }
    }

    const m1Floors = m1Peaks.map((pz, i) => ({
      id: `L${i + 1}`,
      label: `#${i + 1}`,
      z_peak: Math.round(pz * 10) / 10,
      z_min: i === 0 ? Math.round((zMinAll - 200) * 10) / 10 : m1Splits[i - 1],
      z_max: i === m1Peaks.length - 1 ? Math.round((zMaxAll + 200) * 10) / 10 : m1Splits[i],
      svg_file: `floor_${i + 1}.svg`,
    }));
    const findM1Floor = (z) => {
      for (let i = 0; i < m1Floors.length - 1; i++) {
        if (z < m1Floors[i].z_max) return i;
      }
      return m1Floors.length - 1;
    };

    const floorMode = useRelative ? "relative" : "global_z";
    let floors;
    let stackSplits = null;
    let relTileMap = null;
    const REL_TILE_STEP = 48.0;
    const packTile = (tx, ty) => (tx + 524288) * 1048576 + (ty + 524288);

    if (useRelative) {
      const flCnt = new Array(effMaxStack).fill(0);
      const flZSum = new Array(effMaxStack).fill(0);
      const flZMin = new Array(effMaxStack).fill(Infinity);
      const flZMax = new Array(effMaxStack).fill(-Infinity);
      for (let i = 0; i < cells.length; i++) {
        let f = cellFloor[i];
        if (f >= effMaxStack) { f = effMaxStack - 1; cellFloor[i] = f; }
        const z = cells[i][2];
        flCnt[f]++;
        flZSum[f] += z;
        if (z < flZMin[f]) flZMin[f] = z;
        if (z > flZMax[f]) flZMax[f] = z;
      }
      floors = [];
      for (let k = 0; k < effMaxStack; k++) {
        const zp = flCnt[k] > 0 ? (flZSum[k] / flCnt[k]) : ((zMinAll + zMaxAll) * 0.5);
        floors.push({
          id: `L${k + 1}`,
          label: `#${k + 1}`,
          is_relative: true,
          z_peak: Math.round(zp * 10) / 10,
          z_min: Math.round((k === 0 ? zMinAll - 200 : (flZMin[k] < Infinity ? flZMin[k] - 120 : zMinAll - 200)) * 10) / 10,
          z_max: Math.round((k === effMaxStack - 1 ? zMaxAll + 200 : (flZMax[k] > -Infinity ? flZMax[k] + 120 : zMaxAll + 200)) * 10) / 10,
          svg_file: `floor_${k + 1}.svg`,
          stats: { cells: flCnt[k] },
        });
      }
      // Build 48 UU macro-tile splitZ table + 1-ring perimeter halo for runtime unit/door/wall attribution
      const tileAcc = new Map(); // packedTile -> [sum0, cnt0, sum1, cnt1, ...]
      const maxSplitK = effMaxStack - 1;
      for (let i = 0; i < stackedCols.length; i++) {
        const gx = stackedCols[i][0], gy = stackedCols[i][1], zs = stackedCols[i][2];
        const ttx = Math.floor(((gx + 0.5) * step) / REL_TILE_STEP);
        const tty = Math.floor(((gy + 0.5) * step) / REL_TILE_STEP);
        const tk = packTile(ttx, tty);
        let acc = tileAcc.get(tk);
        if (!acc) { acc = new Array(maxSplitK * 2).fill(0); tileAcc.set(tk, acc); }
        const lim = Math.min(zs.length - 1, maxSplitK);
        for (let k = 0; k < lim; k++) {
          acc[k * 2] += (zs[k] + zs[k + 1]) * 0.5;
          acc[k * 2 + 1] += 1;
        }
      }
      const coreMap = new Map();
      for (const [tk, acc] of tileAcc.entries()) {
        const sp = [];
        for (let k = 0; k < maxSplitK; k++) {
          if (acc[k * 2 + 1] > 0) sp.push(Math.round((acc[k * 2] / acc[k * 2 + 1]) * 10) / 10);
          else break;
        }
        if (sp.length) coreMap.set(tk, sp);
      }
      relTileMap = new Map(coreMap);
      const haloAcc = new Map();
      for (const [tk, sp] of coreMap.entries()) {
        const tty = (tk % 1048576) - 524288;
        const ttx = Math.floor(tk / 1048576) - 524288;
        for (let dx = -1; dx <= 1; dx++) {
          for (let dy = -1; dy <= 1; dy++) {
            if (dx === 0 && dy === 0) continue;
            const nk = packTile(ttx + dx, tty + dy);
            if (coreMap.has(nk)) continue;
            let ha = haloAcc.get(nk);
            if (!ha) { ha = new Array(maxSplitK * 2).fill(0); haloAcc.set(nk, ha); }
            for (let k = 0; k < sp.length; k++) {
              ha[k * 2] += sp[k];
              ha[k * 2 + 1] += 1;
            }
          }
        }
      }
      for (const [nk, ha] of haloAcc.entries()) {
        const sp = [];
        for (let k = 0; k < maxSplitK; k++) {
          if (ha[k * 2 + 1] > 0) sp.push(Math.round((ha[k * 2] / ha[k * 2 + 1]) * 10) / 10);
          else break;
        }
        if (sp.length) relTileMap.set(nk, sp);
      }
      const serializedTiles = [];
      for (const [tk, sp] of relTileMap.entries()) {
        const tty = (tk % 1048576) - 524288;
        const ttx = Math.floor(tk / 1048576) - 524288;
        serializedTiles.push([ttx, tty, ...sp]);
      }
      stackSplits = { step: REL_TILE_STEP, tiles: serializedTiles };
    } else {
      floors = m1Floors;
      const flCnt = new Array(floors.length).fill(0);
      for (let i = 0; i < cells.length; i++) {
        const f = findM1Floor(cells[i][2]);
        cellFloor[i] = f;
        flCnt[f]++;
      }
      for (let k = 0; k < floors.length; k++) {
        floors[k].stats = { cells: flCnt[k] };
      }
    }

    const getRelFloor = (wx, wy, wz, zOff) => {
      if (!relTileMap) return 0;
      const ttx = Math.floor(wx / REL_TILE_STEP);
      const tty = Math.floor(wy / REL_TILE_STEP);
      const sp = relTileMap.get(packTile(ttx, tty));
      if (!sp || !sp.length) return 0;
      const ez = wz - zOff;
      let flIdx = 0;
      for (let i = 0; i < sp.length; i++) {
        if (ez >= sp[i]) flIdx++;
        else break;
      }
      return flIdx < floors.length ? flIdx : floors.length - 1;
    };

    const playableMovers = movers.filter(m => {
      const zm = (typeof m.z_min === "number") ? m.z_min : (typeof m.z === "number" ? m.z : null);
      const zx = (typeof m.z_max === "number") ? m.z_max : zm;
      if (zm === null) return true;
      return zx >= (zMinAll - 280) && zm <= (zMaxAll + 320);
    });
    for (let i = 0; i < playableMovers.length; i++) {
      const m = playableMovers[i];
      const ks = (Array.isArray(m.keys) && m.keys.length) ? m.keys : [[Number(m.x || 0), Number(m.y || 0), Number(m.z_min ?? m.z ?? 0), Number(m.z_max ?? m.z ?? 0), Number(m.yaw || 0), Number(m.w || 64), Number(m.d || 16)]];
      for (let k = 0; k < ks.length; k++) {
        const ko = ks[k];
        if (!Array.isArray(ko) || ko.length < 2) continue;
        const cx = Number(ko[0]), cy = Number(ko[1]);
        const r = Math.max(Number(ko[5] || m.w || 64), Number(ko[6] || m.d || 16)) * 0.5;
        if (!Number.isFinite(cx) || !Number.isFinite(cy)) continue;
        if (cx - r < minX) minX = cx - r;
        if (cx + r > maxX) maxX = cx + r;
        if (cy - r < minY) minY = cy - r;
        if (cy + r > maxY) maxY = cy + r;
      }
    }

    const padding = 48;
    const spanX = Math.max(maxX - minX, 64);
    const spanY = Math.max(maxY - minY, 64);
    const TARGET_PX_PER_UU = 0.35;
    const MAX_CANVAS_PX = 8192;
    const scale = Math.min(TARGET_PX_PER_UU, (MAX_CANVAS_PX - padding * 2) / Math.max(spanX, spanY));
    const uScale = scale / TARGET_PX_PER_UU;
    const cw = spanX * scale + padding * 2;
    const ch = spanY * scale + padding * 2;
    const tx = (wx) => padding + (wx - minX) * scale;
    const ty = (wy) => padding + (wy - minY) * scale;

    const svgs = {};
    for (let fi = 0; fi < floors.length; fi++) {
      const fl = floors[fi];
      const hitBelongsToFloor = useRelative
        ? ((h) => getRelFloor(h[0], h[1], h[2], 0) === fi)
        : ((h) => h[2] >= fl.z_min && h[2] < fl.z_max);
      // 1) Compact flat TypedArray floor grid (handles up to 10M-cell mega-maps without V8 string-Map OOM!)
      let minGx = 2147483647, maxGx = -2147483648, minGy = 2147483647, maxGy = -2147483648;
      let flCellCount = 0;
      for (let i = 0; i < cells.length; i++) {
        if (cellFloor[i] !== fi) continue;
        const c = cells[i];
        if (c[0] < minGx) minGx = c[0];
        if (c[0] > maxGx) maxGx = c[0];
        if (c[1] < minGy) minGy = c[1];
        if (c[1] > maxGy) maxGy = c[1];
        flCellCount++;
      }
      const gridW = flCellCount > 0 ? (maxGx - minGx + 1) : 0;
      const gridH = flCellCount > 0 ? (maxGy - minGy + 1) : 0;
      const gridN = gridW * gridH;
      const useDense = (flCellCount > 0 && gridW > 0 && gridH > 0 && gridN <= 36000000);

      const flatParts = [];
      const highParts = [];
      const lowParts = [];
      const stairParts = [];
      let hasWalk = () => false;

      if (useDense) {
        const zAvg = new Float32Array(gridN);
        const zCnt = new Uint16Array(gridN);
        // flags bits: 1=walkable, 2=mono, 4=visStair, 8=stair
        const flags = new Uint8Array(gridN);
        for (let i = 0; i < cells.length; i++) {
          if (cellFloor[i] !== fi) continue;
          const c = cells[i];
          const idx = (c[1] - minGy) * gridW + (c[0] - minGx);
          zAvg[idx] += c[2];
          if (zCnt[idx] < 65535) zCnt[idx]++;
          flags[idx] = 1;
        }
        for (let idx = 0; idx < gridN; idx++) {
          if (zCnt[idx] > 1) zAvg[idx] /= zCnt[idx];
        }
        const monoAxes = [[1, 0], [0, 1], [1, 1], [1, -1]];
        const monoList = [];
        const isRelGround = (useRelative && fi === 0);
        const minStepD = isRelGround ? 3.2 : 0.8;
        const minTwoD = isRelGround ? 7.0 : 2.2;
        const maxStairComp = isRelGround ? 1200 : 1000000;
        for (let ly = 0; ly < gridH; ly++) {
          const rowOff = ly * gridW;
          for (let lx = 0; lx < gridW; lx++) {
            const idx = rowOff + lx;
            if ((flags[idx] & 1) === 0) continue;
            const z = zAvg[idx];
            let isMono = false;
            for (let ai = 0; ai < 4; ai++) {
              const dx = monoAxes[ai][0], dy = monoAxes[ai][1];
              const px = lx + dx, py = ly + dy;
              const nx = lx - dx, ny = ly - dy;
              if (px < 0 || px >= gridW || py < 0 || py >= gridH || nx < 0 || nx >= gridW || ny < 0 || ny >= gridH) continue;
              const idxP = py * gridW + px, idxN = ny * gridW + nx;
              if ((flags[idxP] & 1) === 0 || (flags[idxN] & 1) === 0) continue;
              const d1 = z - zAvg[idxN];
              const d2 = zAvg[idxP] - z;
              if (Math.abs(d1) > 28.0 || Math.abs(d2) > 28.0) continue;
              if ((d1 * d2 > 0.0) && Math.abs(d1) >= minStepD && Math.abs(d2) >= minStepD && Math.abs(d1 + d2) >= minTwoD) {
                isMono = true; break;
              }
              if (Math.abs(d1) >= 5.0 && Math.abs(d2) < 0.8) {
                const px2 = lx + dx * 2, py2 = ly + dy * 2;
                if (px2 >= 0 && px2 < gridW && py2 >= 0 && py2 < gridH) {
                  const iP2 = py2 * gridW + px2;
                  if ((flags[iP2] & 1) && ((zAvg[iP2] - z) * d1 > 0.0) && Math.abs(zAvg[iP2] - z) >= 4.0 && Math.abs(zAvg[iP2] - z) <= 28.0) {
                    isMono = true; break;
                  }
                }
              }
              if (Math.abs(d2) >= 5.0 && Math.abs(d1) < 0.8) {
                const nx2 = lx - dx * 2, ny2 = ly - dy * 2;
                if (nx2 >= 0 && nx2 < gridW && ny2 >= 0 && ny2 < gridH) {
                  const iN2 = ny2 * gridW + nx2;
                  if ((flags[iN2] & 1) && ((z - zAvg[iN2]) * d2 > 0.0) && Math.abs(z - zAvg[iN2]) >= 4.0 && Math.abs(z - zAvg[iN2]) <= 28.0) {
                    isMono = true; break;
                  }
                }
              }
            }
            if (isMono) {
              flags[idx] |= 2;
              monoList.push(idx);
            }
          }
        }
        const qBuf = [];
        const compBuf = [];
        for (let mi = 0; mi < monoList.length; mi++) {
          const sIdx = monoList[mi];
          if (flags[sIdx] & 4) continue;
          compBuf.length = 0;
          qBuf.length = 0;
          qBuf.push(sIdx);
          flags[sIdx] |= 4;
          let mnZ = zAvg[sIdx], mxZ = mnZ;
          while (qBuf.length) {
            const cIdx = qBuf.pop();
            const cz = zAvg[cIdx];
            const cy = Math.floor(cIdx / gridW);
            const cx = cIdx - cy * gridW;
            compBuf.push(cIdx);
            if (cz < mnZ) mnZ = cz;
            if (cz > mxZ) mxZ = cz;
            for (let dx = -1; dx <= 1; dx++) {
              const nx = cx + dx;
              if (nx < 0 || nx >= gridW) continue;
              for (let dy = -1; dy <= 1; dy++) {
                if (dx === 0 && dy === 0) continue;
                const ny = cy + dy;
                if (ny < 0 || ny >= gridH) continue;
                const nIdx = ny * gridW + nx;
                if ((flags[nIdx] & 2) && !(flags[nIdx] & 4) && Math.abs(zAvg[nIdx] - cz) <= 28.0) {
                  flags[nIdx] |= 4;
                  qBuf.push(nIdx);
                }
              }
            }
          }
          let extMin = mnZ, extMax = mxZ;
          for (let ci = 0; ci < compBuf.length; ci++) {
            const cIdx = compBuf[ci];
            const cz = zAvg[cIdx];
            const cy = Math.floor(cIdx / gridW);
            const cx = cIdx - cy * gridW;
            const nbs = [[1, 0], [-1, 0], [0, 1], [0, -1]];
            for (let ni = 0; ni < 4; ni++) {
              const nx = cx + nbs[ni][0], ny = cy + nbs[ni][1];
              if (nx < 0 || nx >= gridW || ny < 0 || ny >= gridH) continue;
              const nIdx = ny * gridW + nx;
              if (flags[nIdx] & 1) {
                const nz = zAvg[nIdx];
                const dz = Math.abs(nz - cz);
                if (dz >= 1.2 && dz <= 28.0) {
                  if (nz < extMin) extMin = nz;
                  if (nz > extMax) extMax = nz;
                }
              }
            }
          }
          if ((extMax - extMin) >= 20.0 && compBuf.length >= 3 && compBuf.length <= maxStairComp) {
            for (let ci = 0; ci < compBuf.length; ci++) flags[compBuf[ci]] |= 8;
          }
        }
        // Row-run compression directly over dense TypedArray as compact SVG path segments (~3x smaller than <rect>!)
        const hPxNum = step * scale + 0.5;
        const hPx = hPxNum.toFixed(1);
        for (let ly = 0; ly < gridH; ly++) {
          const gy = minGy + ly;
          const yTop = ty(gy * step);
          const yMid = (yTop + step * scale * 0.5).toFixed(1);
          const yTopStr = yTop.toFixed(1);
          const rowOff = ly * gridW;
          let runCat = 0;
          let runStart = 0;
          const flushRun = (endLx) => {
            if (runCat === 0) return;
            const x0 = tx((minGx + runStart) * step);
            const wPx = (endLx - runStart) * step * scale + 0.5;
            if (runCat === 4) {
              stairParts.push(`M${x0.toFixed(1)},${yTopStr}h${wPx.toFixed(1)}v${hPx}h-${wPx.toFixed(1)}z`);
            } else {
              const seg = `M${x0.toFixed(1)},${yMid}H${(x0 + wPx).toFixed(1)}`;
              if (runCat === 1) flatParts.push(seg);
              else if (runCat === 2) highParts.push(seg);
              else lowParts.push(seg);
            }
          };
          for (let lx = 0; lx < gridW; lx++) {
            const idx = rowOff + lx;
            const flg = flags[idx];
            let cat = 0;
            if (flg & 1) {
              if (flg & 8) cat = 4;
              else if (useRelative) cat = 1;
              else {
                const z = zAvg[idx];
                if ((z - fl.z_peak) > 22.0) cat = 2;
                else if ((fl.z_peak - z) > 22.0) cat = 3;
                else cat = 1;
              }
            }
            if (cat !== runCat) {
              flushRun(lx);
              runCat = cat;
              runStart = lx;
            }
          }
          flushRun(gridW);
        }
        hasWalk = (gx, gy) => {
          const lx = gx - minGx, ly = gy - minGy;
          return lx >= 0 && lx < gridW && ly >= 0 && ly < gridH && (flags[ly * gridW + lx] & 1) !== 0;
        };
      } else if (flCellCount > 0) {
        // Sparse coordinate fallback using numeric 53-bit keys (zero string allocations!)
        const packN = (gx, gy) => (gx + 524288) * 1048576 + (gy + 524288);
        const zSumM = new Map();
        const zCntM = new Map();
        const rowsFlat = new Map(), rowsHigh = new Map(), rowsLow = new Map();
        for (let i = 0; i < cells.length; i++) {
          if (cellFloor[i] !== fi) continue;
          const c = cells[i];
          const k = packN(c[0], c[1]);
          zSumM.set(k, (zSumM.get(k) || 0) + c[2]);
          zCntM.set(k, (zCntM.get(k) || 0) + 1);
        }
        for (const [k, sVal] of zSumM.entries()) {
          const z = sVal / (zCntM.get(k) || 1);
          const gy = (k % 1048576) - 524288;
          const gx = Math.floor(k / 1048576) - 524288;
          const target = useRelative ? rowsFlat : (((z - fl.z_peak) > 22.0) ? rowsHigh : (((fl.z_peak - z) > 22.0) ? rowsLow : rowsFlat));
          if (!target.has(gy)) target.set(gy, []);
          target.get(gy).push(gx);
        }
        const compressSparse = (rowMap, out) => {
          for (const [gy, xs] of rowMap.entries()) {
            xs.sort((a, b) => a - b);
            const yMid = (ty(gy * step) + step * scale * 0.5).toFixed(1);
            let s = xs[0], p = xs[0];
            for (let i = 1; i <= xs.length; i++) {
              if (i < xs.length && xs[i] === p + 1) { p = xs[i]; continue; }
              const x0 = tx(s * step);
              const wPx = (p - s + 1) * step * scale + 0.5;
              out.push(`M${x0.toFixed(1)},${yMid}H${(x0 + wPx).toFixed(1)}`);
              if (i < xs.length) s = p = xs[i];
            }
          }
        };
        compressSparse(rowsFlat, flatParts);
        compressSparse(rowsHigh, highParts);
        compressSparse(rowsLow, lowParts);
        hasWalk = (gx, gy) => zSumM.has(packN(gx, gy));
      }
      const flDoorsAll = useRelative ? doors.filter(d => getRelFloor(d.x, d.y, d.z, 88) === fi) : doors.filter(d => (d.z - 88) >= fl.z_min && (d.z - 88) < fl.z_max);

      const vectorizeHits = (pts, isSolid) => {
        if (!pts.length) return [];
        const angStep = 6.0;
        const nAngBins = Math.round(180.0 / angStep);
        const distBin = Math.max(step * 0.55, 6.0);
        const directGap = step * (isSolid ? 2.5 : 2.2);
        const stitchMaxGap = isSolid ? (step * 12.5) : directGap;
        const halfSingle = step * 0.45;
        const invStep = 1.0 / step;

        const maxProx = Math.max(108.0, step * 9.0);
        const maxProxR = Math.ceil(maxProx / step);
        const proxCache = new Map();
        const nearWalkableDist = (wx, wy) => {
          const gx = Math.floor(wx * invStep), gy = Math.floor(wy * invStep);
          const k = (gx + 524288) * 1048576 + (gy + 524288);
          if (proxCache.has(k)) return proxCache.get(k);
          for (let r = 0; r <= maxProxR; r++) {
            let best = 1e9;
            for (let dx = -r; dx <= r; dx++) {
              if (Math.abs(dx) < r) {
                for (const dy of [-r, r]) {
                  if (hasWalk(gx + dx, gy + dy)) {
                    const dd = Math.hypot((gx + dx + 0.5) * step - wx, (gy + dy + 0.5) * step - wy);
                    if (dd < best) best = dd;
                  }
                }
              } else {
                for (let dy = -r; dy <= r; dy++) {
                  if (hasWalk(gx + dx, gy + dy)) {
                    const dd = Math.hypot((gx + dx + 0.5) * step - wx, (gy + dy + 0.5) * step - wy);
                    if (dd < best) best = dd;
                  }
                }
              }
            }
            if (best < 1e8) { proxCache.set(k, best); return best; }
          }
          proxCache.set(k, 9999.0);
          return 9999.0;
        };

        if (isSolid) {
          pts = pts.filter(h => nearWalkableDist(h[0], h[1]) <= maxProx);
          if (!pts.length) return [];
        }

        const canBridge = (dVal, tA, tB, anx, any, tdx, tdy) => {
          const gap = tB - tA;
          if (gap <= directGap) return true;
          if (gap > stitchMaxGap) return false;
          const nSamp = Math.max(2, Math.ceil(gap / (step * 0.5)));
          for (let k = 1; k < nSamp; k++) {
            const tk = tA + gap * (k / nSamp);
            const wx = dVal * anx + tk * tdx;
            const wy = dVal * any + tk * tdy;
            for (const dr of flDoorsAll) {
              let dw = Number(dr.w || 72);
              if (!(dw >= 40 && dw <= 160)) dw = dr.dbl ? 120 : 76;
              if (Math.hypot(wx - dr.x, wy - dr.y) <= dw * 0.68) return false;
            }
            const gx = Math.floor(wx * invStep);
            const gy = Math.floor(wy * invStep);
            if (hasWalk(gx, gy)) return false;
            const gxp = Math.floor((wx + anx * step * 0.45) * invStep);
            const gyp = Math.floor((wy + any * step * 0.45) * invStep);
            const gxn = Math.floor((wx - anx * step * 0.45) * invStep);
            const gyn = Math.floor((wy - any * step * 0.45) * invStep);
            if (hasWalk(gxp, gyp) && hasWalk(gxn, gyn)) return false;
          }
          return true;
        };

        const buckets = new Map();
        for (const h of pts) {
          let nx = h[3], ny = h[4];
          const nl = Math.hypot(nx, ny);
          if (nl < 0.2) continue;
          nx /= nl; ny /= nl;
          let ang = Math.atan2(ny, nx);
          if (ang < 0) { ang += Math.PI; nx = -nx; ny = -ny; }
          if (ang >= Math.PI - 1e-4) { ang = 0; nx = 1; ny = 0; }
          const aBin = Math.round((ang * 180 / Math.PI) / angStep) % nAngBins;
          const qa = aBin * angStep * Math.PI / 180;
          const dBin = Math.round((h[0] * Math.cos(qa) + h[1] * Math.sin(qa)) / distBin);
          const key = `${aBin}:${dBin}`;
          if (!buckets.has(key)) buckets.set(key, []);
          buckets.get(key).push([h[0], h[1], nx, ny, aBin]);
        }
        const rawSegs = [];
        const soloPts = [];
        for (const group of buckets.values()) {
          let anx = 0, any = 0;
          for (const g of group) { anx += g[2]; any += g[3]; }
          anx /= group.length; any /= group.length;
          const nl = Math.hypot(anx, any);
          if (nl < 0.2) {
            const qa = group[0][4] * angStep * Math.PI / 180;
            anx = Math.cos(qa); any = Math.sin(qa);
          } else {
            anx /= nl; any /= nl;
          }
          const tdx = -any, tdy = anx;
          const proj = group.map(g => [g[0] * tdx + g[1] * tdy, g[0] * anx + g[1] * any, g[0], g[1]]).sort((a, b) => a[0] - b[0]);
          const emit = (run) => {
            let t0 = run[0][0], t1 = run[run.length - 1][0];
            let dMean = 0;
            for (const p of run) dMean += p[1];
            dMean /= run.length;
            if (run.length === 1) {
              if (isSolid) {
                soloPts.push([run[0][2], run[0][3], anx, any]);
                return;
              }
              const tm = (t0 + t1) * 0.5;
              t0 = tm - halfSingle; t1 = tm + halfSingle;
            } else if ((t1 - t0) < halfSingle) {
              const tm = (t0 + t1) * 0.5;
              t0 = tm - halfSingle; t1 = tm + halfSingle;
            } else {
              t0 -= step * 0.35; t1 += step * 0.35;
            }
            rawSegs.push([
              dMean * anx + t0 * tdx, dMean * any + t0 * tdy,
              dMean * anx + t1 * tdx, dMean * any + t1 * tdy
            ]);
          };
          let run = [proj[0]];
          for (let i = 1; i < proj.length; i++) {
            const prev = run[run.length - 1];
            const dMid = (prev[1] + proj[i][1]) * 0.5;
            if (canBridge(dMid, prev[0], proj[i][0], anx, any, tdx, tdy)) {
              run.push(proj[i]);
            } else {
              emit(run);
              run = [proj[i]];
            }
          }
          emit(run);
        }

        // Repair UE2 grazing-normal comb artifacts (>= 3 collinear singleton hits perpendicular to their bogus normal)
        if (isSolid && soloPts.length) {
          const rotBuckets = new Map();
          for (let idx = 0; idx < soloPts.length; idx++) {
            const [x, y, nx, ny] = soloPts[idx];
            let rnx = -ny, rny = nx;
            let ang = Math.atan2(rny, rnx);
            if (ang < 0) { ang += Math.PI; rnx = -rnx; rny = -rny; }
            if (ang >= Math.PI - 1e-4) { ang = 0; rnx = 1; rny = 0; }
            const aBin = Math.round((ang * 180 / Math.PI) / angStep) % nAngBins;
            const qa = aBin * angStep * Math.PI / 180;
            const dBin = Math.round((x * Math.cos(qa) + y * Math.sin(qa)) / distBin);
            const key = `${aBin}:${dBin}`;
            if (!rotBuckets.has(key)) rotBuckets.set(key, []);
            rotBuckets.get(key).push([idx, x, y, rnx, rny, aBin]);
          }
          const consumed = new Set();
          for (const rpts of rotBuckets.values()) {
            if (rpts.length < 3) continue;
            let rnx = 0, rny = 0;
            for (const p of rpts) { rnx += p[3]; rny += p[4]; }
            rnx /= rpts.length; rny /= rpts.length;
            const rl = Math.hypot(rnx, rny);
            if (rl < 0.2) {
              const qa = rpts[0][5] * angStep * Math.PI / 180;
              rnx = Math.cos(qa); rny = Math.sin(qa);
            } else {
              rnx /= rl; rny /= rl;
            }
            const rtx = -rny, rty = rnx;
            const rproj = rpts.map(p => [p[1] * rtx + p[2] * rty, p[1] * rnx + p[2] * rny, p[0]]).sort((a, b) => a[0] - b[0]);
            const flushComb = (crun) => {
              if (crun.length >= 3 && (crun[crun.length - 1][0] - crun[0][0]) >= step * 1.8) {
                let dM = 0;
                for (const p of crun) dM += p[1];
                dM /= crun.length;
                const t0 = crun[0][0] - step * 0.35;
                const t1 = crun[crun.length - 1][0] + step * 0.35;
                rawSegs.push([dM * rnx + t0 * rtx, dM * rny + t0 * rty, dM * rnx + t1 * rtx, dM * rny + t1 * rty]);
                for (const p of crun) consumed.add(p[2]);
              }
            };
            let crun = [rproj[0]];
            for (let i = 1; i < rproj.length; i++) {
              if ((rproj[i][0] - crun[crun.length - 1][0]) <= directGap) crun.push(rproj[i]);
              else { flushComb(crun); crun = [rproj[i]]; }
            }
            flushComb(crun);
          }
          for (let idx = 0; idx < soloPts.length; idx++) {
            if (consumed.has(idx)) continue;
            const [x, y, nx, ny] = soloPts[idx];
            if (nearWalkableDist(x, y) > step * 3.5) continue;
            const tdx = -ny, tdy = nx;
            rawSegs.push([x - halfSingle * tdx, y - halfSingle * tdy, x + halfSingle * tdx, y + halfSingle * tdy]);
          }
        }

        // Topology-safe L-corner & T-junction closure for solid walls
        if (isSolid && rawSegs.length >= 2) {
          const maxExt = step * 7.5;
          const pathSafe = (ax, ay, bx, by) => {
            const dist = Math.hypot(bx - ax, by - ay);
            if (dist < 1.0) return true;
            if (dist > maxExt) return false;
            const dx = (bx - ax) / dist, dy = (by - ay) / dist;
            const nx = -dy, ny = dx;
            const nSamp = Math.max(2, Math.ceil(dist / (step * 0.5)));
            for (let k = 1; k <= nSamp; k++) {
              const frac = k / nSamp;
              const wx = ax + (bx - ax) * frac, wy = ay + (by - ay) * frac;
              for (const dr of flDoorsAll) {
                let dw = Number(dr.w || 72);
                if (!(dw >= 40 && dw <= 160)) dw = dr.dbl ? 120 : 76;
                if (Math.hypot(wx - dr.x, wy - dr.y) <= dw * 0.68) return false;
              }
              const gx = Math.floor(wx * invStep), gy = Math.floor(wy * invStep);
              if (hasWalk(gx, gy)) return false;
              const gxp = Math.floor((wx + nx * step * 0.45) * invStep);
              const gyp = Math.floor((wy + ny * step * 0.45) * invStep);
              const gxn = Math.floor((wx - nx * step * 0.45) * invStep);
              const gyn = Math.floor((wy - ny * step * 0.45) * invStep);
              if (hasWalk(gxp, gyp) && hasWalk(gxn, gyn)) return false;
            }
            return true;
          };

          for (let i = 0; i < rawSegs.length; i++) {
            let [x0, y0, x1, y1] = rawSegs[i];
            const li = Math.hypot(x1 - x0, y1 - y0);
            if (li < step * 1.5) continue;
            const ux = (x1 - x0) / li, uy = (y1 - y0) / li;
            for (const endIdx of [0, 1]) {
              const ex = endIdx === 0 ? x0 : x1, ey = endIdx === 0 ? y0 : y1;
              const dx = endIdx === 0 ? -ux : ux, dy = endIdx === 0 ? -uy : uy;
              let best = null;
              for (let j = 0; j < rawSegs.length; j++) {
                if (j === i) continue;
                const [ax, ay, bx, by] = rawSegs[j];
                const lj = Math.hypot(bx - ax, by - ay);
                if (lj < step * 1.5) continue;
                const vx = (bx - ax) / lj, vy = (by - ay) / lj;
                const denom = dx * vy - dy * vx;
                if (Math.abs(denom) < 0.42) continue;
                const qpx = ax - ex, qpy = ay - ey;
                const t = (qpx * vy - qpy * vx) / denom;
                const u = (qpx * dy - qpy * dx) / denom;
                if (!(t >= 2.0 && t <= maxExt)) continue;
                let jSnap = -1;
                if (u >= -2.0 && u <= lj + 2.0) jSnap = -1;
                else if (u >= -maxExt && u < -2.0) jSnap = 0;
                else if (u > lj + 2.0 && u <= lj + maxExt) jSnap = 1;
                else continue;
                const ix = ex + dx * t, iy = ey + dy * t;
                if (best && t >= best.t) continue;
                if (!pathSafe(ex, ey, ix, iy)) continue;
                if (jSnap === 0 && !pathSafe(ax, ay, ix, iy)) continue;
                if (jSnap === 1 && !pathSafe(bx, by, ix, iy)) continue;
                best = { t, ix, iy, j, jSnap };
              }
              if (best) {
                if (endIdx === 0) { rawSegs[i][0] = best.ix; rawSegs[i][1] = best.iy; x0 = best.ix; y0 = best.iy; }
                else { rawSegs[i][2] = best.ix; rawSegs[i][3] = best.iy; x1 = best.ix; y1 = best.iy; }
                if (best.jSnap === 0) { rawSegs[best.j][0] = best.ix; rawSegs[best.j][1] = best.iy; }
                else if (best.jSnap === 1) { rawSegs[best.j][2] = best.ix; rawSegs[best.j][3] = best.iy; }
              }
            }
          }
        }

        return rawSegs.map(s => `M${tx(s[0]).toFixed(1)},${ty(s[1]).toFixed(1)}L${tx(s[2]).toFixed(1)},${ty(s[3]).toFixed(1)}`);
      };
      const isInteractiveDoor = (d) => {
        if (String(d.cls || "").toLowerCase().includes("withoutdoor")) return false;
        if (typeof d.interactive !== "undefined") return Boolean(d.interactive);
        if (d.empty || d.broken || d.no_door) return false;
        if (typeof d.has_model !== "undefined" && !d.has_model) return false;
        return true;
      };
      const flInteractiveDoors = flDoorsAll.filter(isInteractiveDoor).map(d => {
        const rad = (d.yaw / 65536) * Math.PI * 2;
        const models = Array.isArray(d.models) ? d.models : [];
        const isDbl = Boolean(d.dbl) || models.length >= 2;
        const rawW = Number(d.w || 0);
        const drawW = (rawW >= 40 && rawW <= 165) ? rawW : (isDbl ? 120 : 78);
        const leafLen = isDbl ? drawW * 0.5 : drawW;
        const isOpenDoor = Boolean(d.open);
        // Build rotated DoorModel leaf segments ONLY for open doors (closed doors are already carved
        // strictly within [-hw, +hw] by rule #1; carving closed center-origin SingleDoor.DoorModel leaves
        // from m.x -> m.x + leafLen would otherwise erase ~45 UU of solid flanking wall!).
        const modelLeaves = [];
        if (isOpenDoor) {
          const uxD = Math.cos(rad), uyD = Math.sin(rad);
          for (const m of models) {
            if (typeof m.x !== "number" || typeof m.y !== "number" || typeof m.yaw !== "number") continue;
            const mrad = (m.yaw / 65536) * Math.PI * 2;
            // Guard against center-origin SingleDoor.DoorModel (m.x,m.y at doorway center, not hinge):
            // snap pivot to true hinge endpoint only when meaningfully rotated open; skip if near-closed.
            if (!isDbl && Math.hypot(m.x - d.x, m.y - d.y) < drawW * 0.25) {
              let dyaw = mrad - rad;
              while (dyaw > Math.PI) dyaw -= Math.PI * 2;
              while (dyaw < -Math.PI) dyaw += Math.PI * 2;
              if (Math.abs(dyaw) < 0.2 || Math.abs(Math.abs(dyaw) - Math.PI) < 0.2) continue;
              const hx = d.x - uxD * (drawW * 0.5);
              const hy = d.y - uyD * (drawW * 0.5);
              modelLeaves.push({ x: hx, y: hy, ux: Math.cos(mrad), uy: Math.sin(mrad), len: leafLen });
            } else {
              modelLeaves.push({ x: m.x, y: m.y, ux: Math.cos(mrad), uy: Math.sin(mrad), len: leafLen });
            }
          }
        }
        return {
          x: d.x, y: d.y,
          ux: Math.cos(rad), uy: Math.sin(rad),
          w: drawW, hw: drawW * 0.5,
          dbl: isDbl, leafLen,
          open: isOpenDoor,
          openDir: Number(d.open_dir || 0),
          hasBeyondWallNeg: false,
          hasBeyondWallPos: false,
          modelLeaves,
        };
      });
      // Pre-check whether a real perpendicular room wall continues beyond an open door's leaf tip
      // so we can safely strip BOTH front & back faces of isolated open door blades without ever touching a real wall!
      const openDoorsOnFloor = flInteractiveDoors.filter(dr => dr.open && (dr.openDir === 1 || dr.openDir === 2));
      if (openDoorsOnFloor.length) {
        for (const h of wallHits) {
          if (!hitBelongsToFloor(h)) continue;
          for (const dr of openDoorsOnFloor) {
            const dx = h[0] - dr.x, dy = h[1] - dr.y;
            const perpSigned = -dx * dr.uy + dy * dr.ux;
            const beyond = (dr.openDir === 1)
              ? (perpSigned < -(dr.leafLen + 14.0) && perpSigned >= -(dr.leafLen + 72.0))
              : (perpSigned > (dr.leafLen + 14.0) && perpSigned <= (dr.leafLen + 72.0));
            if (!beyond) continue;
            const alongSigned = dx * dr.ux + dy * dr.uy;
            if (alongSigned >= (-dr.hw - 11.0) && alongSigned <= (-dr.hw + 6.0)) dr.hasBeyondWallNeg = true;
            if (dr.dbl && alongSigned <= (dr.hw + 11.0) && alongSigned >= (dr.hw - 6.0)) dr.hasBeyondWallPos = true;
          }
        }
      }
      const isInsideInteractiveDoor = (h) => {
        const wx = h[0], wy = h[1];
        const nl = Math.hypot(h[3], h[4]) || 1.0;
        const hnx = h[3] / nl, hny = h[4] / nl;
        for (const dr of flInteractiveDoors) {
          const dx = wx - dr.x, dy = wy - dr.y;
          const alongSigned = dx * dr.ux + dy * dr.uy;
          const perpSigned = -dx * dr.uy + dy * dr.ux;
          const along = Math.abs(alongSigned);
          const perp = Math.abs(perpSigned);

          // 1) Strip hits on the closed doorway panel while keeping perpendicular doorframe jamb ends intact
          if (along <= dr.hw + 1.0 && perp <= 18.0) {
            const dotU = Math.abs(hnx * dr.ux + hny * dr.uy);
            if (along <= dr.hw - 2.5 || dotU < 0.65) return true;
          }

          // 2) Strip hits on a door leaf that stood OPEN (~90-105 deg) during LiDAR map scanning!
          // Front face sits inside doorway [-hw+0.5 .. -hw+16.5]; back face sits at [-hw-11 .. -hw+0.5]
          // strictly outside the wall thickness (|perpSigned| >= 11.5) when no real room wall continues past the leaf.
          if (dr.open && (dr.openDir === 1 || dr.openDir === 2)) {
            const inOpenPerpInner = (dr.openDir === 1)
              ? (perpSigned <= 2.0 && perpSigned >= -(dr.leafLen + 11.0))
              : (perpSigned >= -2.0 && perpSigned <= (dr.leafLen + 11.0));
            if (inOpenPerpInner) {
              if (alongSigned >= (-dr.hw + 0.5) && alongSigned <= (-dr.hw + 16.5)) return true;
              if (dr.dbl && alongSigned <= (dr.hw - 0.5) && alongSigned >= (dr.hw - 16.5)) return true;
            }
            const inOpenPerpOuter = (dr.openDir === 1)
              ? (perpSigned <= -11.5 && perpSigned >= -(dr.leafLen + 11.0))
              : (perpSigned >= 11.5 && perpSigned <= (dr.leafLen + 11.0));
            if (inOpenPerpOuter) {
              if (!dr.hasBeyondWallNeg && alongSigned >= (-dr.hw - 11.0) && alongSigned <= (-dr.hw + 16.5)) return true;
              if (dr.dbl && !dr.hasBeyondWallPos && alongSigned <= (dr.hw + 11.0) && alongSigned >= (dr.hw - 16.5)) return true;
            }
          }

          // 3) Strip hits along explicitly recorded rotated DoorModel leaves (any partial opening angle)
          for (const ml of dr.modelLeaves) {
            const mdx = wx - ml.x, mdy = wy - ml.y;
            const ma = mdx * ml.ux + mdy * ml.uy;
            const mp = Math.abs(-mdx * ml.uy + mdy * ml.ux);
            if (mp <= 10.0 && ma >= -6.0 && ma <= ml.len + 6.0) return true;
          }
        }
        return false;
      };
      const flWallsRaw = [];
      const flCoverRaw = [];
      for (const h of wallHits) {
        if (!hitBelongsToFloor(h)) continue;
        if (isInsideInteractiveDoor(h)) continue;
        if (h[5] === 0) flWallsRaw.push(h); else flCoverRaw.push(h);
      }
      const wallDots = vectorizeHits(flWallsRaw, true);
      const coverDots = vectorizeHits(flCoverRaw, false);
      svgs[fl.svg_file] =
        `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${cw.toFixed(1)} ${ch.toFixed(1)}" width="${Math.round(cw)}" height="${Math.round(ch)}">` +
        `<defs><pattern id="stairHatch" width="${(8 * uScale).toFixed(2)}" height="${(8 * uScale).toFixed(2)}" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width="${(8 * uScale).toFixed(2)}" height="${(8 * uScale).toFixed(2)}" fill="#23364d"/><line x1="0" y1="0" x2="0" y2="${(8 * uScale).toFixed(2)}" stroke="#3b5e82" stroke-width="${(2.2 * uScale).toFixed(2)}"/></pattern></defs>` +
        `<rect width="${cw.toFixed(1)}" height="${ch.toFixed(1)}" fill="#0b1119"/>` +
        (flatParts.length ? `<path d="${flatParts.join("")}" fill="none" stroke="#1a2636" stroke-width="${(step * scale + 0.6).toFixed(1)}" stroke-linecap="butt"/>` : "") +
        (lowParts.length ? `<path d="${lowParts.join("")}" fill="none" stroke="#141f2d" stroke-width="${(step * scale + 0.6).toFixed(1)}" stroke-linecap="butt"/>` : "") +
        (highParts.length ? `<path d="${highParts.join("")}" fill="none" stroke="#213146" stroke-width="${(step * scale + 0.6).toFixed(1)}" stroke-linecap="butt"/>` : "") +
        (stairParts.length ? `<path d="${stairParts.join("")}" fill="url(#stairHatch)" stroke="#487099" stroke-width="${(0.6 * uScale).toFixed(2)}"/>` : "") +
        (coverDots.length ? `<path d="${coverDots.join(" ")}" fill="none" stroke="#6e92b5" stroke-width="${(1.7 * uScale).toFixed(2)}" stroke-linecap="round" stroke-dasharray="${(4.0 * uScale).toFixed(2)},${(2.5 * uScale).toFixed(2)}" opacity="0.88"/>` : "") +
        (wallDots.length ? `<path d="${wallDots.join(" ")}" fill="none" stroke="#05080d" stroke-width="${(4.6 * uScale).toFixed(2)}" stroke-linecap="round"/><path d="${wallDots.join(" ")}" fill="none" stroke="#dce9f8" stroke-width="${(2.6 * uScale).toFixed(2)}" stroke-linecap="round"/>` : "") +
        `</svg>`;
    }

    // Build compact spatial drawn-floor lookup grid so getFloorIndexForZ never strands units/doors in empty void
    // near staircase cuts, landings, or split-level props (covers both global_z and relative modes!).
    const floorCellTileSize = (cells.length > 500000) ? 48 : 24;
    let floorCellGrid = null;
    if (floors.length > 1) {
      floorCellGrid = new Map();
      for (let i = 0; i < cells.length; i++) {
        const c = cells[i];
        const wx = (c[0] + 0.5) * step;
        const wy = (c[1] + 0.5) * step;
        const cz = c[2];
        const fi = cellFloor[i];
        const tk = (Math.floor(wx / floorCellTileSize) + 524288) * 1048576 + (Math.floor(wy / floorCellTileSize) + 524288);
        let arr = floorCellGrid.get(tk);
        if (!arr) {
          floorCellGrid.set(tk, [fi, cz, cz]);
        } else {
          let found = false;
          for (let k = 0; k < arr.length; k += 3) {
            if (arr[k] === fi) {
              if (cz < arr[k + 1]) arr[k + 1] = cz;
              if (cz > arr[k + 2]) arr[k + 2] = cz;
              found = true;
              break;
            }
          }
          if (!found) arr.push(fi, cz, cz);
        }
      }
    }

    const playableDoors = doors.filter(d => typeof d.z !== "number" || (d.z >= zMinAll - 280 && d.z <= zMaxAll + 320));
    const playablePois = pois.filter(p => typeof p.z !== "number" || (p.z >= zMinAll - 280 && p.z <= zMaxAll + 320));
    const meta = {
      format: "swat4-blueprint-v1",
      map: scan.map || "ScannedMap",
      title: scan.title || scan.map || "ScannedMap",
      grid_step: step,
      canvas: { width: cw, height: ch, padding, scale },
      bounds: { min_x: minX, max_x: maxX, min_y: minY, max_y: maxY },
      floor_mode: floorMode,
      ...(stackSplits ? { stack_splits: stackSplits } : {}),
      floors,
      doors: playableDoors,
      movers: playableMovers,
      pois: playablePois,
      dynamicDoorsOnly: true,
      _floorCellGrid: floorCellGrid,
      _floorCellTileSize: floorCellTileSize,
    };
    return { meta, svgs };
  }

  function mount(containerEl, options) {
    if (!containerEl) throw new Error("SWAT4ReplayPlayer.mount: missing container element");
    const opts = options || {};
    if (global.SWAT4ReplayI18N) {
      const initial = global.SWAT4ReplayI18N.detectInitialLang(opts.defaultLang);
      global.SWAT4ReplayI18N.setLang(initial, false);
    }
    const rootEl = document.createElement("div");
    rootEl.className = "s4r-app" + (opts.embedded ? " s4r-embedded" : "");
    rootEl.innerHTML = PLAYER_MARKUP;
    containerEl.replaceChildren(rootEl);


  const I18N = global.SWAT4ReplayI18N;
  const $id = (id) => rootEl.querySelector("#" + id);
  const winListeners = [];
  function onWin(type, fn, opts) {
    window.addEventListener(type, fn, opts);
    winListeners.push([type, fn, opts]);
  }
  let destroyed = false;
  let rafId = 0;
  let stageRO = null;
  let currentMatchId = null;

  const canvas = $id("radarCanvas");
  const ctx = canvas.getContext("2d");
  const stageWrap = $id("stageWrap");

  const state = {
    meta: null,
    stackSplitMap: null,
    stackSplitStep: 48,
    floorCellGrid: null,
    floorCellTileSize: 24,
    floorImages: {},   // floorId -> HTMLImageElement
    replay: null,
    activeFloorIdx: 0,
    splitMode: false,
    showTrails: true,
    showFov: true,
    showLabels: true,
    selectedPlayerId: null,
    trackingPlayerId: null,
    playing: false,
    playTimeMs: 0,
    speed: 1.0,
    lastRafTs: 0,
    // View transform (screen = worldCanvas * zoom + pan)
    zoom: 1.0,
    panX: 0,
    panY: 0,
    dragging: false,
    mouseDownOnCanvas: false,
    dragMoved: false,
    dragStartX: 0,
    dragStartY: 0,
    panStartX: 0,
    panStartY: 0,
    hoverWorld: null,
    camAnim: null,
    lastRenderedPlayers: [],
    mapCache: new Map(), // normalizedMapKey -> { meta, svgs }
  };

  let importBannerTimer = 0;
  function showImportBanner(text, level = "info", autoHideMs = 0) {
    const el = $id("importBanner");
    const tx = $id("importBannerText");
    if (!el || !tx) return;
    if (importBannerTimer) { clearTimeout(importBannerTimer); importBannerTimer = 0; }
    tx.textContent = text;
    el.className = "import-banner show" + (level === "warn" ? " warn" : (level === "ok" ? " ok" : (level === "err" ? " err" : "")));
    if (autoHideMs > 0) {
      importBannerTimer = setTimeout(() => { el.classList.remove("show"); importBannerTimer = 0; }, autoHideMs);
    }
  }
  function hideImportBanner() {
    const el = $id("importBanner");
    if (el) el.classList.remove("show");
    if (importBannerTimer) { clearTimeout(importBannerTimer); importBannerTimer = 0; }
  }
  const importBannerCloseBtn = $id("importBannerClose");
  if (importBannerCloseBtn) importBannerCloseBtn.onclick = hideImportBanner;

  let lastCanvasDpr = 0;
  function ensureCanvasSize() {
    const dpr = window.devicePixelRatio || 1;
    const rect = stageWrap.getBoundingClientRect();
    const cw = Math.max(1, Math.round(rect.width));
    const ch = Math.max(1, Math.round(rect.height));
    const needW = Math.max(1, Math.round(cw * dpr));
    const needH = Math.max(1, Math.round(ch * dpr));
    if (canvas.width !== needW || canvas.height !== needH || lastCanvasDpr !== dpr) {
      canvas.width = needW;
      canvas.height = needH;
      lastCanvasDpr = dpr;
    }
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { width: cw, height: ch, dpr };
  }
  function resizeCanvas() { ensureCanvasSize(); }
  onWin("resize", () => {
    ensureCanvasSize();
    if (state.trackingPlayerId == null) fitView();
  });
  if (typeof ResizeObserver !== "undefined") {
    stageRO = new ResizeObserver(() => { ensureCanvasSize(); });
    stageRO.observe(stageWrap);
  }
  ensureCanvasSize();

  function svgTextToImage(svgText) {
    return new Promise((resolve, reject) => {
      const loadBlob = () => {
        const blob = new Blob([svgText], { type: "image/svg+xml;charset=utf-8" });
        const url = URL.createObjectURL(blob);
        const img = new Image();
        img.onload = () => { URL.revokeObjectURL(url); resolve(img); };
        img.onerror = (e) => { URL.revokeObjectURL(url); reject(e); };
        img.src = url;
      };
      // Chromium hard-caps data: URLs at 2MB; use compact base64 data: URI under 1.35MB (strict CSP safe),
      // and automatically fall back to Blob URL for multi-megabyte 10M-cell mega-SVGs!
      if (svgText.length < 1350000) {
        try {
          const bytes = new TextEncoder().encode(svgText);
          let bin = "";
          const chunk = 0x8000;
          for (let i = 0; i < bytes.length; i += chunk) {
            bin += String.fromCharCode.apply(null, bytes.subarray(i, i + chunk));
          }
          const img = new Image();
          img.onload = () => resolve(img);
          img.onerror = () => loadBlob();
          img.src = "data:image/svg+xml;base64," + btoa(bin);
          return;
        } catch (_) {}
      }
      loadBlob();
    });
  }

  function worldToMapPx(wx, wy) {
    const m = state.meta;
    if (!m) return { x: 0, y: 0 };
    return {
      x: m.canvas.padding + (wx - m.bounds.min_x) * m.canvas.scale,
      y: m.canvas.padding + (wy - m.bounds.min_y) * m.canvas.scale,
    };
  }

  function mapPxToWorld(mx, my) {
    const m = state.meta;
    if (!m) return { x: 0, y: 0 };
    return {
      x: m.bounds.min_x + (mx - m.canvas.padding) / m.canvas.scale,
      y: m.bounds.min_y + (my - m.canvas.padding) / m.canvas.scale,
    };
  }

  function getFloorIndexForZ(z, x, y, zOff) {
    if (!state.meta || !state.meta.floors.length) return 0;
    const floors = state.meta.floors;
    if (floors.length === 1) return 0;
    // Calibrated UE2 SWAT4 actor-origin heights above scanned floor surface:
    // Standing Pawn = +72 UU, Crouching Pawn = +56 UU, SwatDoor/POI = +80 UU, Ground/Grenade/Evidence = +12..16 UU
    const off = (typeof zOff === "number") ? zOff : 64;
    const ez = Number(z || 0) - off;
    const hasXY = (typeof x === "number" && typeof y === "number" && Number.isFinite(x) && Number.isFinite(y));

    let baseFl = floors.length - 1;
    if (state.meta.floor_mode === "relative" && state.stackSplitMap && hasXY) {
      const st = state.stackSplitStep || 48;
      const ttx = Math.floor(x / st);
      const tty = Math.floor(y / st);
      const sp = state.stackSplitMap.get((ttx + 524288) * 1048576 + (tty + 524288));
      if (!sp || !sp.length) {
        baseFl = 0;
      } else {
        let flIdx = 0;
        for (let i = 0; i < sp.length; i++) {
          if (ez >= sp[i]) flIdx++;
          else break;
        }
        baseFl = flIdx < floors.length ? flIdx : floors.length - 1;
      }
    } else {
      for (let i = 0; i < floors.length - 1; i++) {
        const splitZ = (typeof floors[i].z_max === "number")
          ? floors[i].z_max
          : ((floors[i].z_peak + floors[i + 1].z_peak) * 0.5);
        if (ez < splitZ) { baseFl = i; break; }
      }
    }

    // Drawn-floor anti-void snap: if baseFl has NO rendered floor near (x, y) within 36 UU of foot Z
    // (e.g. stair landings, raised props, split-level edges), snap to the actually-drawn floor within 60 UU.
    if (state.floorCellGrid && hasXY) {
      const ts = state.floorCellTileSize || 24;
      const ttx = Math.floor(x / ts);
      const tty = Math.floor(y / ts);
      let baseHasFloor = false;
      let bestFl = -1;
      let bestDist = Infinity;
      for (let dx = -1; dx <= 1; dx++) {
        for (let dy = -1; dy <= 1; dy++) {
          const arr = state.floorCellGrid.get((ttx + dx + 524288) * 1048576 + (tty + dy + 524288));
          if (!arr) continue;
          for (let k = 0; k < arr.length; k += 3) {
            const fi = arr[k], zlo = arr[k + 1], zhi = arr[k + 2];
            const dist = ez < zlo ? (zlo - ez) : (ez > zhi ? (ez - zhi) : 0);
            if (fi === baseFl && dist <= 36) {
              baseHasFloor = true;
              break;
            }
            const pen = dist + ((dx !== 0 || dy !== 0) ? 2 : 0);
            if (pen < bestDist) {
              bestDist = pen;
              bestFl = fi;
            }
          }
          if (baseHasFloor) break;
        }
        if (baseHasFloor) break;
      }
      if (!baseHasFloor && bestFl >= 0 && bestDist <= 60) {
        return bestFl;
      }
    }
    return baseFl;
  }

  function getUnitFloorIdx(u) {
    if (!u) return 0;
    return getFloorIndexForZ(u.z, u.x, u.y, u.crouch ? 56 : 72);
  }

  function getEventZOff(ev) {
    if (!ev) return 64;
    const t = ev.type;
    if (t === "mover_open" || t === "mover_close" || t === "mover_move") return 0;
    if (t === "door_open" || t === "door_close" || t === "door_breach" || t === "door_wedge" ||
        t === "door_unwedge" || t === "door_unlock" || t === "door_lock" ||
        t === "door_c2_plant" || t === "door_c2_remove" || t === "door_detach" ||
        t === "briefcase_goal") return 80;
    if (t === "grenade_detonate" || t === "prop_explode" || t === "trap_trigger" || t === "trap_disarm" ||
        t === "bomb_defused" || t === "toolkit_start" || t === "toolkit_stop" || t === "laser_disable" ||
        t === "zone_disable" || t === "script_blast" || t === "pepper_cloud" ||
        t === "briefcase_drop" || t === "briefcase_move" ||
        t === "evidence_secure" || t === "evidence_destroy" || t === "evidence_reclaim" ||
        t === "evidence_secured" || t === "evidence_destroyed" || t === "evidence_reclaimed") return 16;
    return 64;
  }

  function isZOnPlayableMap(z) {
    if (typeof z !== "number" || !Number.isFinite(z)) return true;
    if (!state.meta || !state.meta.floors || !state.meta.floors.length) return true;
    const floors = state.meta.floors;
    const first = floors[0];
    const last = floors[floors.length - 1];
    const minZ = (typeof first.z_min === "number")
      ? Math.min(first.z_min, (typeof first.z_peak === "number" ? first.z_peak - 240 : first.z_min))
      : ((typeof first.z_peak === "number") ? first.z_peak - 260 : -Infinity);
    const maxZ = (typeof last.z_max === "number")
      ? Math.max(last.z_max, (typeof last.z_peak === "number" ? last.z_peak + 260 : last.z_max))
      : ((typeof last.z_peak === "number") ? last.z_peak + 320 : Infinity);
    return z >= (minZ - 120) && z <= (maxZ + 120);
  }

  function isTaserWeaponName(wep) {
    return /taser|stingray|\bx12\b|x12sg|\bx26\b|xrep|stun\s*(shotgun|gun)|电击/i.test(String(wep || ""));
  }

  function isSniperWeaponName(wep) {
    return /sniper|remington\s*700|sierra\s*team|狙击/i.test(String(wep || ""));
  }

  function isHealEquipName(wep) {
    return /止血带|绷带|医疗|急救|field\s*dress|bandage|tourniquet|medkit|med\s*pack|medic|first\s*aid|heal/i.test(String(wep || ""));
  }

  function fitView() {
    if (!state.meta) return;
    state.camAnim = null;
    const rect = stageWrap.getBoundingClientRect();
    const mw = state.meta.canvas.width * (state.splitMode ? state.meta.floors.length : 1) +
               (state.splitMode ? (state.meta.floors.length - 1) * 32 : 0);
    const mh = state.meta.canvas.height;
    const scale = Math.min((rect.width - 36) / mw, (rect.height - 36) / mh);
    state.zoom = Math.max(0.02, Math.min(4.0, scale));
    state.panX = (rect.width - mw * state.zoom) * 0.5;
    state.panY = (rect.height - mh * state.zoom) * 0.5;
  }



  // ---- Map key normalization, alias matching, session cache, website map library & grid fallback ----
  function normalizeMapKey(name) {
    return String(name || "")
      .trim()
      .replace(/\.(s4m|scan\.json|replay\.json|json|gz)$/i, "")
      .replace(/[\s_]+/g, "-")
      .toLowerCase();
  }

  function mapKeyCandidates(name) {
    const raw = String(name || "").trim();
    const norm = normalizeMapKey(raw);
    const out = [];
    const add = (k) => { if (k && !out.includes(k)) out.push(k); };
    add(raw);
    add(norm);
    if (/^(mp|sp)-/i.test(norm)) {
      const bare = norm.slice(3);
      add((norm.startsWith("mp-") ? "sp-" : "mp-") + bare);
      add(bare);
    } else if (norm) {
      add("mp-" + norm);
      add("sp-" + norm);
    }
    return out;
  }

  function mapsMatch(mapA, mapB) {
    const a = normalizeMapKey(mapA);
    const b = normalizeMapKey(mapB);
    if (!a || !b) return false;
    if (a === b) return true;
    const strip = (s) => s.replace(/^(mp|sp)-/i, "");
    return strip(a) === strip(b);
  }

  function cacheBlueprintEntry(meta, svgs) {
    if (!meta || meta.isGridFallback || !meta.map) return;
    const entry = { meta, svgs };
    for (const k of mapKeyCandidates(meta.map)) {
      state.mapCache.set(k.toLowerCase(), entry);
    }
  }

  function lookupCachedBlueprint(mapName) {
    for (const k of mapKeyCandidates(mapName)) {
      const hit = state.mapCache.get(k.toLowerCase());
      if (hit) return hit;
    }
    return null;
  }

  // Transparent Gzip / plain UTF-8 decoding for both dropped Files and fetched ArrayBuffers
  async function decodeBytesAuto(arrayBuf, label = "file") {
    const u8 = new Uint8Array(arrayBuf);
    const isGzip = (u8.length >= 2 && u8[0] === 0x1f && u8[1] === 0x8b);
    if (isGzip) {
      if (typeof DecompressionStream === "undefined") {
        throw new Error(I18N.t("errNoGzip", label));
      }
      const stream = new Blob([u8]).stream().pipeThrough(new DecompressionStream("gzip"));
      return await new Response(stream).text();
    }
    return new TextDecoder("utf-8").decode(u8);
  }

  async function fetchTextAuto(url) {
    const resp = await fetch(url, { cache: "no-cache" });
    if (!resp.ok) return null;
    const buf = await resp.arrayBuffer();
    return await decodeBytesAuto(buf, url);
  }

  // Optional static website map library auto-loader (active on http/https or when window.SWAT4_MAP_LIBRARY is defined)
  let mapManifestCache = undefined; // undefined=unloaded, null=unavailable, object=loaded
  function getMapsBaseUrl() {
    if (opts.mapsBaseUrl && typeof opts.mapsBaseUrl === "string") {
      return opts.mapsBaseUrl.replace(/\/+$/, "");
    }
    if (typeof window.SWAT4_MAPS_BASE_URL === "string" && window.SWAT4_MAPS_BASE_URL.trim()) {
      return window.SWAT4_MAPS_BASE_URL.replace(/\/+$/, "");
    }
    return "./maps";
  }

  async function loadMapManifestOnce() {
    if (mapManifestCache !== undefined) return mapManifestCache;
    if (window.SWAT4_MAP_LIBRARY && typeof window.SWAT4_MAP_LIBRARY === "object") {
      mapManifestCache = window.SWAT4_MAP_LIBRARY;
      return mapManifestCache;
    }
    if (location.protocol !== "http:" && location.protocol !== "https:") {
      mapManifestCache = null;
      return null;
    }
    try {
      const txt = await fetchTextAuto(`${getMapsBaseUrl()}/index.json`);
      if (txt) {
        const parsed = JSON.parse(txt);
        mapManifestCache = (parsed && typeof parsed === "object") ? parsed : null;
        return mapManifestCache;
      }
    } catch (_) { /* manifest optional */ }
    mapManifestCache = null;
    return null;
  }

  async function fetchBlueprintFromEntry(entry, baseDir) {
    if (!entry) return null;
    if (typeof entry === "string") {
      const url = /^https?:\/\/|^\//i.test(entry) ? entry : `${baseDir}/${entry}`;
      const txt = await fetchTextAuto(url);
      if (!txt) return null;
      const obj = JSON.parse(txt);
      if (obj.format === "swat4-lidar-scan-v1") return compileRawScanToBlueprint(obj);
      if (obj.format === "swat4-blueprint-v1") {
        const dir = url.slice(0, url.lastIndexOf("/"));
        const svgs = {};
        for (const fl of (obj.floors || [])) {
          if (!fl.svg_file) continue;
          const st = await fetchTextAuto(`${dir}/${fl.svg_file}`);
          if (st) svgs[fl.svg_file] = st;
        }
        return { meta: obj, svgs };
      }
      return null;
    }
    if (entry.meta && entry.svgs) return entry;
    if (entry.scan) return await fetchBlueprintFromEntry(entry.scan, baseDir);
    if (entry.url) return await fetchBlueprintFromEntry(entry.url, baseDir);
    if (entry.meta) {
      const metaUrl = /^https?:\/\/|^\//i.test(entry.meta) ? entry.meta : `${baseDir}/${entry.meta}`;
      const txt = await fetchTextAuto(metaUrl);
      if (!txt) return null;
      const metaObj = JSON.parse(txt);
      const dir = entry.dir
        ? (/^https?:\/\/|^\//i.test(entry.dir) ? entry.dir.replace(/\/+$/, "") : `${baseDir}/${entry.dir.replace(/\/+$/, "")}`)
        : metaUrl.slice(0, metaUrl.lastIndexOf("/"));
      const svgs = {};
      for (const fl of (metaObj.floors || [])) {
        if (!fl.svg_file) continue;
        const st = await fetchTextAuto(`${dir}/${fl.svg_file}`);
        if (st) svgs[fl.svg_file] = st;
      }
      return { meta: metaObj, svgs };
    }
    return null;
  }

  async function tryAutoResolveBlueprint(mapName) {
    if (!mapName) return null;
    const cached = lookupCachedBlueprint(mapName);
    if (cached) return { ...cached, source: "cache" };

    const cands = mapKeyCandidates(mapName);
    const baseDir = getMapsBaseUrl();
    const manifest = await loadMapManifestOnce();

    if (manifest) {
      const mapTbl = manifest.maps || manifest;
      const lowerIndex = new Map();
      for (const [k, v] of Object.entries(mapTbl)) {
        lowerIndex.set(normalizeMapKey(k), v);
        lowerIndex.set(k.toLowerCase(), v);
      }
      for (const c of cands) {
        const hit = lowerIndex.get(c.toLowerCase()) || lowerIndex.get(normalizeMapKey(c));
        if (hit) {
          try {
            const loaded = await fetchBlueprintFromEntry(hit, baseDir);
            if (loaded && loaded.meta) {
              cacheBlueprintEntry(loaded.meta, loaded.svgs);
              return { ...loaded, source: "library" };
            }
          } catch (_) { /* continue trying */ }
        }
      }
    }

    // Convention auto-probe on HTTP/HTTPS servers: ./maps/<key>/meta.json or ./maps/<key>.scan.json(.gz)
    if (location.protocol === "http:" || location.protocol === "https:") {
      const tried = new Set();
      for (const c of cands) {
        const key = c.replace(/[^a-zA-Z0-9._-]/g, "");
        if (!key || tried.has(key.toLowerCase())) continue;
        tried.add(key.toLowerCase());
        const probeUrls = [
          `${baseDir}/${encodeURIComponent(key)}/meta.json`,
          `${baseDir}/${encodeURIComponent(key)}.scan.json.gz`,
          `${baseDir}/${encodeURIComponent(key)}.scan.json`,
        ];
        for (const u of probeUrls) {
          try {
            const loaded = await fetchBlueprintFromEntry(u, baseDir);
            if (loaded && loaded.meta) {
              cacheBlueprintEntry(loaded.meta, loaded.svgs);
              return { ...loaded, source: "library" };
            }
          } catch (_) { /* ignore 404/network miss */ }
        }
      }
    }
    return null;
  }

  // Pure coordinate tactical grid blueprint generator when no map scan/SVG exists yet
  function buildGridFallbackBlueprint(rawReplay) {
    const pts = [];
    const pushPt = (x, y, z) => {
      if (Number.isFinite(x) && Number.isFinite(y) && Number.isFinite(z)) {
        pts.push([x, y, z]);
      }
    };
    const isV2 = (rawReplay && rawReplay.format === "swat4-replay-v2");
    for (const fr of (rawReplay && Array.isArray(rawReplay.frames) ? rawReplay.frames : [])) {
      const rows = isV2 ? (fr.u || []) : (fr[1] || []);
      for (const row of rows) pushPt(Number(row[1]), Number(row[2]), Number(row[3]));
    }
    for (const d of (rawReplay && Array.isArray(rawReplay.doors) ? rawReplay.doors : [])) {
      pushPt(Number(d.x), Number(d.y), Number(d.z));
    }
    for (const mv of (rawReplay && Array.isArray(rawReplay.movers) ? rawReplay.movers : [])) {
      pushPt(Number(mv.x), Number(mv.y), Number(typeof mv.z_min === "number" ? mv.z_min : (mv.z || 0)));
    }
    for (const ev of (rawReplay && Array.isArray(rawReplay.events) ? rawReplay.events : [])) {
      if (isV2 && typeof ev.x === "number" && typeof ev.y === "number" && (Math.abs(ev.x) > 0.1 || Math.abs(ev.y) > 0.1)) {
        pushPt(Number(ev.x), Number(ev.y), Number(ev.z || 0));
      }
    }
    for (const arr of [rawReplay && rawReplay.traps, rawReplay && rawReplay.props, rawReplay && rawReplay.zones, rawReplay && rawReplay.pois, rawReplay && rawReplay.evidence]) {
      if (!Array.isArray(arr)) continue;
      for (const it of arr) pushPt(Number(it.x), Number(it.y), Number(it.z || 0));
    }
    if (!pts.length) pts.push([-500, -500, 0], [500, 500, 0]);

    let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity, minZ = Infinity, maxZ = -Infinity;
    for (const p of pts) {
      if (p[0] < minX) minX = p[0];
      if (p[0] > maxX) maxX = p[0];
      if (p[1] < minY) minY = p[1];
      if (p[1] > maxY) maxY = p[1];
      if (p[2] < minZ) minZ = p[2];
      if (p[2] > maxZ) maxZ = p[2];
    }
    const margin = Math.max(260, Math.min(520, Math.max(maxX - minX, maxY - minY) * 0.12));
    minX = Math.floor((minX - margin) / 100) * 100;
    maxX = Math.ceil((maxX + margin) / 100) * 100;
    minY = Math.floor((minY - margin) / 100) * 100;
    maxY = Math.ceil((maxY + margin) / 100) * 100;

    // Cluster Z into tactical floors (same 170 UU floor separation rule as scanner)
    const zHist = new Map();
    for (const p of pts) {
      const b = Math.round(p[2] / 24) * 24;
      zHist.set(b, (zHist.get(b) || 0) + 1);
    }
    const sortedBins = [...zHist.entries()].sort((a, b) => b[1] - a[1]);
    const peaks = [];
    for (const [zb, cnt] of sortedBins) {
      if (peaks.every(pk => Math.abs(pk.z - zb) >= 170)) {
        peaks.push({ z: zb, cnt });
      }
      if (peaks.length >= 6) break;
    }
    if (!peaks.length) peaks.push({ z: 0, cnt: 1 });
    peaks.sort((a, b) => a.z - b.z);
    const floors = peaks.map((pk, i) => {
      const ord = i + 1;
      const fid = `L${ord}`;
      return {
        id: fid,
        label: `#${ord}`,
        z_peak: pk.z,
        z_min: i === 0 ? minZ - 240 : (peaks[i - 1].z + pk.z) * 0.5,
        z_max: i === peaks.length - 1 ? maxZ + 240 : (pk.z + peaks[i + 1].z) * 0.5,
        svg_file: `grid_${ord}.svg`,
      };
    });

    const padding = 48;
    const spanX = Math.max(maxX - minX, 400);
    const spanY = Math.max(maxY - minY, 400);
    const scale = Math.min(0.35, (8192 - padding * 2) / Math.max(spanX, spanY));
    const cw = spanX * scale + padding * 2;
    const ch = spanY * scale + padding * 2;
    const tx = (wx) => padding + (wx - minX) * scale;
    const ty = (wy) => padding + (wy - minY) * scale;

    const minorStep = Math.max(spanX, spanY) > 5000 ? 250 : 100;
    const majorStep = minorStep * 5;
    const minorPaths = [];
    const majorPaths = [];
    const labels = [];

    for (let x = Math.ceil(minX / minorStep) * minorStep; x <= maxX; x += minorStep) {
      const px = tx(x).toFixed(1);
      if (Math.abs(x % majorStep) < 1e-3) {
        majorPaths.push(`M${px},${padding}L${px},${(ch - padding).toFixed(1)}`);
        labels.push(`<text x="${(Number(px) + 3).toFixed(1)}" y="${(padding + 11).toFixed(1)}" fill="#527092" font-size="9.5" font-family="Consolas,monospace">X:${x}</text>`);
      } else {
        minorPaths.push(`M${px},${padding}L${px},${(ch - padding).toFixed(1)}`);
      }
    }
    for (let y = Math.ceil(minY / minorStep) * minorStep; y <= maxY; y += minorStep) {
      const py = ty(y).toFixed(1);
      if (Math.abs(y % majorStep) < 1e-3) {
        majorPaths.push(`M${padding},${py}L${(cw - padding).toFixed(1)},${py}`);
        labels.push(`<text x="${(padding + 4).toFixed(1)}" y="${(Number(py) - 3).toFixed(1)}" fill="#527092" font-size="9.5" font-family="Consolas,monospace">Y:${y}</text>`);
      } else {
        minorPaths.push(`M${padding},${py}L${(cw - padding).toFixed(1)},${py}`);
      }
    }

    const svgs = {};
    const mapTitle = escAttr((rawReplay && rawReplay.map) ? rawReplay.map : "CustomMap");
    for (const fl of floors) {
      svgs[fl.svg_file] =
        `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${cw.toFixed(1)} ${ch.toFixed(1)}" width="${Math.round(cw)}" height="${Math.round(ch)}">` +
        `<rect width="${cw.toFixed(1)}" height="${ch.toFixed(1)}" fill="#0b1119"/>` +
        `<rect x="${padding}" y="${padding}" width="${(cw - padding * 2).toFixed(1)}" height="${(ch - padding * 2).toFixed(1)}" fill="#0f1824" stroke="#243850" stroke-width="1.2"/>` +
        (minorPaths.length ? `<path d="${minorPaths.join(" ")}" fill="none" stroke="#182738" stroke-width="0.8"/>` : "") +
        (majorPaths.length ? `<path d="${majorPaths.join(" ")}" fill="none" stroke="#28405c" stroke-width="1.2"/>` : "") +
        labels.join("") +
        `<text x="${(cw * 0.5).toFixed(1)}" y="${(ch - 18).toFixed(1)}" text-anchor="middle" fill="#6382a6" font-size="11" font-family="Segoe UI,Microsoft YaHei,sans-serif">${escAttr(I18N.t("gridSvgHint", mapTitle + " · " + fl.label))}</text>` +
        `</svg>`;
    }

    const meta = {
      format: "swat4-blueprint-v1",
      map: (rawReplay && rawReplay.map) ? rawReplay.map : "ReplayMap",
      title: (rawReplay && (rawReplay.title || rawReplay.map)) ? (rawReplay.title || rawReplay.map) : "ReplayMap",
      grid_step: 24,
      canvas: { width: cw, height: ch, padding, scale },
      bounds: { min_x: minX, max_x: maxX, min_y: minY, max_y: maxY },
      floors,
      doors: [],
      movers: Array.isArray(rawReplay && rawReplay.movers) ? rawReplay.movers : [],
      pois: [],
      dynamicDoorsOnly: true,
      isGridFallback: true,
    };
    return { meta, svgs };
  }

  function normalizeReplay(raw) {
    if (!raw) return null;
    if (raw._normalized) return raw;

    const isV2 = (raw.format === "swat4-replay-v2");
    const players = (raw.players || []).map((p, idx) => {
      let team = "swat";
      if (p.team === "sus" || p.team === 1) team = "sus";
      else if (p.team === "hostage" || p.team === 2 || p.role === "hostage") team = "hostage";
      const role = p.role || (team === "hostage" ? "hostage" : "player");
      const squad = (team === "swat" && (p.squad === "red" || p.squad === "blue" || p.squad === "sniper" || p.squad === "ally"))
        ? p.squad
        : (role === "sniper" ? "sniper" : (role === "ai_ally" ? "ally" : ""));
      let callsign = p.callsign;
      if (!callsign) {
        if (typeof p.id === "string" && p.id.length <= 4) callsign = p.id;
        else callsign = (role === "ai_ally" ? "F" : (team === "swat" ? "S" : (team === "hostage" ? "H" : "E"))) + (idx + 1);
      }
      return {
        id: p.id,
        name: p.name || String(p.id),
        callsign,
        role,
        team,
        squad,
        vip: Boolean(p.vip),
        leader: Boolean(p.leader),
        noReport: Boolean(p.no_report),
        maxHp: Math.max(1, Number(p.max_hp || 100)),
        threat: p.threat || "",
        loadout: p.loadout || null,
      };
    });
    const playerMap = new Map(players.map(p => [p.id, p]));
    let hasFrameRedFlag = false;
    let hasFrameLeaderFlag = false;
    let hasFrameMotionFlags = false;

    // Build per-unit sorted timeline tracks (seamlessly handles v2 delta compression + v1 full frames!)
    const unitTracks = new Map();
    for (const p of players) unitTracks.set(p.id, []);

    const movers = Array.isArray(raw.movers) ? raw.movers.map(mv => ({
      id: String(mv.id || ""),
      name: String(mv.name || mv.id || ""),
      tag: String(mv.tag || ""),
      cls: String(mv.cls || ""),
      kind: String(mv.kind || "slide_door"),
      pair: typeof mv.pair === "number" ? mv.pair : -1,
      x: Number(mv.x || 0),
      y: Number(mv.y || 0),
      z: Number(mv.z || 0),
      z_min: typeof mv.z_min === "number" ? Number(mv.z_min) : Number(mv.z || 0),
      z_max: typeof mv.z_max === "number" ? Number(mv.z_max) : (Number(mv.z || 0) + Number(mv.h || 96)),
      yaw: Number(mv.yaw || 0),
      w: Math.max(4, Number(mv.w || 64)),
      d: Math.max(2, Number(mv.d || 16)),
      h: Math.max(2, Number(mv.h || 96)),
      key: Number(mv.key || 0),
      num_keys: Number(mv.num_keys || 2),
      move_time: Number(mv.move_time || 1),
      stay_open: Number(mv.stay_open || 0),
      once: Boolean(mv.once),
      keys: Array.isArray(mv.keys) ? mv.keys.map(ko => Array.isArray(ko) ? ko.map(Number) : null).filter(Boolean) : [],
    })) : null;
    const moverMap = new Map((movers || []).map(mv => [mv.id, mv]));
    const moverTracks = new Map();
    if (movers) {
      for (const mv of movers) moverTracks.set(mv.id, []);
    }

    const invParseCache = new Map();
    const parseInv = (str) => {
      if (!str || typeof str !== "string") return null;
      if (invParseCache.has(str)) return invParseCache.get(str);
      const obj = {};
      for (const part of str.split("|")) {
        const eq = part.indexOf("=");
        if (eq > 0) obj[part.slice(0, eq)] = part.slice(eq + 1);
      }
      invParseCache.set(str, obj);
      return obj;
    };

    if (isV2) {
      const lastInvByUnit = new Map();
      for (const fr of (raw.frames || [])) {
        const t = Number(fr.t || 0);
        for (const row of (fr.u || [])) {
          const id = row[0];
          if (!unitTracks.has(id)) {
            unitTracks.set(id, []);
            if (!playerMap.has(id)) {
              const fallback = { id, name: String(id), callsign: String(id), role: "player", team: "swat", squad: "", vip: false, leader: false, maxHp: 100, threat: "", loadout: null };
              players.push(fallback);
              playerMap.set(id, fallback);
            }
          }
          const fl = Number(row[6] || 0);
          if ((fl & 128) !== 0) hasFrameRedFlag = true;
          if ((fl & 256) !== 0) hasFrameLeaderFlag = true;
          if ((fl & (1024 | 2048 | 8192)) !== 0) hasFrameMotionFlags = true;
          const ammo = (typeof row[9] === "string") ? row[9] : "";
          let inv = lastInvByUnit.get(id) || null;
          if (typeof row[10] === "string" && row[10].length > 0) {
            inv = parseInv(row[10]);
            lastInvByUnit.set(id, inv);
          }
          const leanVal = (fl & 16384) ? -1 : ((fl & 32768) ? 1 : 0);
          const slVal = (fl & 262144) !== 0;
          const rawHeadEnc = (fl >>> 19) & 0x1FF;
          const headDeltaVal = slVal
            ? (rawHeadEnc - 180)
            : ((leanVal !== 0 && rawHeadEnc > 0) ? (rawHeadEnc - 180) : 0);
          unitTracks.get(id).push({
            t,
            x: Number(row[1]), y: Number(row[2]), z: Number(row[3]),
            yaw: Number(row[4]),
            hp: Number(row[5]),
            alive: (fl & 1) !== 0,
            crouch: (fl & 2) !== 0,
            arrested: (fl & 4) !== 0,
            incap: (fl & 8) !== 0,
            beingArr: (fl & 16) !== 0,
            compliant: (fl & 32) !== 0,
            vip: (fl & 64) !== 0,
            redSquad: (fl & 128) !== 0,
            leader: (fl & 256) !== 0,
            reported: (fl & 512) !== 0,
            moving: (fl & 1024) !== 0,
            running: (fl & 2048) !== 0,
            hasItem: (fl & 4096) !== 0,
            limping: (fl & 8192) !== 0,
            lean: leanVal,
            tilt: (fl & 65536) ? -1 : ((fl & 131072) ? 1 : 0),
            shoulderLook: slVal,
            headDelta: headDeltaVal,
            evacuated: (fl & 268435456) !== 0,
            stunMask: Number(row[7] || 0),
            weapon: row[8] || "",
            ammo,
            inv,
          });
        }
        if (Array.isArray(fr.m)) {
          for (const mrow of fr.m) {
            if (!Array.isArray(mrow) || mrow.length < 8) continue;
            const mid = String(mrow[0]);
            if (!moverTracks.has(mid)) moverTracks.set(mid, []);
            const metaM = moverMap.get(mid);
            const mf = Number(mrow[7] || 0);
            const mw = (mrow.length >= 10 && Number.isFinite(Number(mrow[8]))) ? Math.max(4, Number(mrow[8])) : (metaM ? metaM.w : 64);
            const md = (mrow.length >= 10 && Number.isFinite(Number(mrow[9]))) ? Math.max(2, Number(mrow[9])) : (metaM ? metaM.d : 16);
            moverTracks.get(mid).push({
              t,
              cx: Number(mrow[1]),
              cy: Number(mrow[2]),
              zMin: Number(mrow[3]),
              zMax: Number(mrow[4]),
              yaw: Number(mrow[5]),
              key: Number(mrow[6] || 0),
              interp: (mf & 1) !== 0,
              open: (mf & 2) !== 0,
              hidden: (mf & 4) !== 0,
              w: mw,
              d: md,
            });
          }
        }
      }
    } else {
      for (const fr of (raw.frames || [])) {
        const t = Number(fr[0] || 0);
        for (const row of (fr[1] || [])) {
          const id = row[0];
          if (!unitTracks.has(id)) unitTracks.set(id, []);
          const fl = Number(row[6] || 0);
          unitTracks.get(id).push({
            t,
            x: Number(row[1]), y: Number(row[2]), z: Number(row[3]),
            yaw: Number(row[4]),
            hp: Number(row[5]),
            alive: (fl & 2) === 0,
            crouch: (fl & 1) !== 0,
            arrested: (fl & 8) !== 0,
            incap: (fl & 4) !== 0,
            beingArr: false,
            compliant: false,
            vip: false,
            redSquad: false,
            leader: false,
            reported: false,
            evacuated: false,
            moving: false,
            running: false,
            hasItem: false,
            limping: false,
            lean: 0,
            tilt: 0,
            shoulderLook: false,
            headDelta: 0,
            stunMask: (fl & 16) !== 0 ? 1 : 0,
            weapon: row[7] || "",
            ammo: "",
            inv: null,
          });
        }
      }
    }

    // Sanitize maxHp for legacy replays where SWAT4's negative-damage pipebomb bug overhealed Pawn.Health
    // above initial spawn HP (e.g. 228/315), causing full-HP units to display half-empty HP bars from t=0.
    // Also precompute per-sample lean-fall state (fallLean/fallTilt/fallYaw) so units killed or incapacitated
    // while leaning remain at their leaned-out fall position until respawn/revive instead of snapping back behind cover.
    for (const p of players) {
      const tr = unitTracks.get(p.id);
      if (!tr || !tr.length) continue;
      const firstAlive = tr.find(s => s.alive && s.hp > 0);
      if (firstAlive && firstAlive.hp > 0 && p.maxHp > firstAlive.hp) {
        p.maxHp = firstAlive.hp;
      }
      let curFall = null;
      for (let i = 0; i < tr.length; i++) {
        const s = tr[i];
        const isLive = Boolean(s.alive && !s.incap && !s.arrested);
        if (isLive || s.arrested) {
          curFall = null;
        } else if (i > 0) {
          const prev = tr[i - 1];
          const prevLive = Boolean(prev.alive && !prev.incap && !prev.arrested);
          if (prevLive) {
            const fLean = prev.lean || s.lean || 0;
            const fTilt = prev.tilt || s.tilt || 0;
            if ((fLean !== 0 || fTilt !== 0) &&
                Math.hypot(s.x - prev.x, s.y - prev.y) <= 18 &&
                Math.abs(s.z - prev.z) <= 45) {
              // Big lean uses prev.yaw (locked LeanLockedYaw + matches holdExitLeanBody);
              // small-lean-only uses death-frame s.yaw for 0-degree continuity.
              const fYaw = (fLean !== 0 && prev.lean !== 0) ? prev.yaw : s.yaw;
              curFall = { lean: fLean, tilt: fTilt, yaw: fYaw, footX: s.x, footY: s.y, footZ: s.z };
            } else {
              curFall = null;
            }
          } else if (curFall) {
            if (Math.hypot(s.x - curFall.footX, s.y - curFall.footY) > 18 ||
                Math.abs(s.z - curFall.footZ) > 45) {
              curFall = null;
            }
          }
        }
        s.fallLean = curFall ? curFall.lean : 0;
        s.fallTilt = curFall ? curFall.tilt : 0;
        s.fallYaw = curFall ? curFall.yaw : s.yaw;
      }
    }

    // Helper to look up interpolated thrower position for legacy replays whose path[0] missed throw origin
    const sampleUnitPosAt = (uid, tMs) => {
      const tr = unitTracks.get(uid);
      if (!tr || !tr.length) return null;
      let lo = 0, hi = tr.length - 1;
      while (lo < hi) {
        const mid = (lo + hi) >> 1;
        if (tr[mid].t < tMs) lo = mid + 1; else hi = mid;
      }
      const i1 = lo, i0 = Math.max(0, i1 - 1);
      const s0 = tr[i0], s1 = tr[i1];
      const span = Math.max(1, s1.t - s0.t);
      const a = (i0 === i1 || span > 3000) ? (tMs >= s1.t ? 1 : 0) : Math.max(0, Math.min(1, (tMs - s0.t) / span));
      return { x: s0.x + (s1.x - s0.x) * a, y: s0.y + (s1.y - s0.y) * a, z: s0.z + (s1.z - s0.z) * a };
    };

    // Normalize projectiles & anchor legacy tracks to thrower position when path[0] started mid-flight
    const projectiles = (Array.isArray(raw.projectiles) ? raw.projectiles : []).map(pr => {
      const path = Array.isArray(pr.path) ? pr.path.map(pt => [Number(pt[0]), Number(pt[1]), Number(pt[2]), Number(pt[3])]) : [];
      let startMs = Number(pr.start_ms || 0);
      if (pr.thrower && path.length >= 1) {
        const up = sampleUnitPosAt(pr.thrower, startMs);
        if (up) {
          const gap = Math.hypot(path[0][1] - up.x, path[0][2] - up.y);
          if (gap > 16 && gap < 380) {
            let estDt = 65;
            if (path.length >= 2) {
              const dt01 = Math.max(1, path[1][0] - path[0][0]);
              const spd = Math.hypot(path[1][1] - path[0][1], path[1][2] - path[0][2]) / (dt01 / 1000);
              if (spd > 80) estDt = Math.max(25, Math.min(125, Math.round((gap / spd) * 1000)));
            }
            const launchMs = Math.max(0, startMs - estDt);
            path.unshift([launchMs, up.x, up.y, up.z]);
            startMs = launchMs;
          }
        }
      }
      return { ...pr, start_ms: startMs, path };
    });

    // Normalize events into unified objects
    const events = [];
    if (isV2) {
      for (const e of (raw.events || [])) {
        events.push({
          t: Number(e.t || 0),
          type: e.type || "",
          actor: e.actor || "",
          target: e.target || "",
          door: e.door || "",
          gadget: e.gadget || "",
          weapon: e.weapon || "",
          text: e.text || "",
          x: Number(e.x || 0), y: Number(e.y || 0), z: Number(e.z || 0),
          eff_z: typeof e.eff_z === "number" ? e.eff_z : null,
          tx: typeof e.tx === "number" ? e.tx : null,
          ty: typeof e.ty === "number" ? e.ty : null,
          tz: typeof e.tz === "number" ? e.tz : Number(e.z || 0),
          yaw: Number(e.yaw || 0),
          radius: Number(e.radius || 0),
          min_radius: Number(e.min_radius || 0),
          angle: Number(e.angle || 0),
          dmg_angle: Number(e.dmg_angle || 0),
          expand: Number(e.expand || 0),
          duration: Number(e.duration || 0),
          open_dir: Number(e.open_dir || 0),
          keep_wedge: Boolean(e.keep_wedge),
          obj_idx: typeof e.obj_idx === "number" ? e.obj_idx : -1,
          obj_state: typeof e.obj_state === "number" ? e.obj_state : -1,
          poly: Array.isArray(e.poly) ? e.poly.map(Number) : null,
          bpath: Array.isArray(e.bpath) ? e.bpath.map(pt => [Number(pt[0]), Number(pt[1]), Number(pt[2]), Number(pt[3] || 0)]) : null,
        });
      }
    } else {
      for (const ev of (raw.events || [])) {
        const t = Number(ev[0] || 0);
        const k = ev[1];
        if (k === "fire") {
          events.push({ t, type: "fire", actor: ev[2], x: ev[3], y: ev[4], z: ev[5], tx: ev[6], ty: ev[7], weapon: ev[8] || "" });
        } else if (k === "kill" || k === "incap") {
          events.push({ t, type: k === "kill" ? "death" : "incap", actor: ev[2], target: ev[3], x: ev[4], y: ev[5], z: ev[6], weapon: ev[7] || "" });
        } else if (k === "arrest") {
          events.push({ t, type: "arrest", actor: ev[2], target: ev[3], x: ev[4], y: ev[5], z: ev[6] });
        } else if (k === "door") {
          const st = ev[3];
          const dt = st === "breached" ? "door_breach" : (st === "wedged" ? "door_wedge" : (st === "closed" ? "door_close" : "door_open"));
          const odir = st === "open_left" ? 1 : (st === "open_right" ? 2 : 1);
          events.push({ t, type: dt, door: ev[2], actor: ev[4], open_dir: odir, z: ev[ev.length - 1] });
        } else if (k === "nade_throw") {
          events.push({ t, type: "gadget_throw", gadget: ev[2], actor: ev[3], x: ev[4], y: ev[5], z: ev[9] || ev[6], tx: ev[7], ty: ev[8] });
        } else if (k === "nade_boom") {
          events.push({ t, type: "grenade_detonate", gadget: ev[2], actor: ev[3], x: ev[4], y: ev[5], z: ev[6], radius: ev[7] || 180, duration: ev[2] === "gas" ? 14 : 1.8 });
        } else if (k === "bomb_defused") {
          events.push({ t, type: "bomb_defused", actor: ev[2], x: ev[3], y: ev[4], z: ev[5] });
        }
      }
    }
    events.sort((a, b) => a.t - b.t);

    // Self-heal legacy recorder bpath anomalies in older replays:
    // 1. Truncate bogus terminal (0,0,0) ExitLocation hops (from HandleDoorImpact uninitialized ExitLocation).
    // 2. Reclassify legacy multiPellet / shallow-bounce mis-tagged penetration nodes (tag=1 with >= 14.5 deg 3D bend,
    //    or clear downward-to-upward floor bounce >= 10 deg) back to true ricochet (tag=2).
    for (let i = 0; i < events.length; i++) {
      const ev = events[i];
      if (ev.type !== "fire" || !Array.isArray(ev.bpath) || ev.bpath.length < 3) continue;
      const bp = ev.bpath;
      const last = bp[bp.length - 1];
      if (Math.abs(last[0]) < 0.1 && Math.abs(last[1]) < 0.1 && Math.abs(last[2]) < 0.1) {
        const prev = bp[bp.length - 2];
        const d0 = Math.hypot(prev[0], prev[1], prev[2]);
        if (d0 > 200) {
          bp.pop();
          bp[bp.length - 1][3] = 3;
          ev.tx = prev[0]; ev.ty = prev[1]; ev.tz = prev[2];
          if (bp.length < 3) { ev.bpath = null; continue; }
        }
      }
      for (let k = 1; k < bp.length - 1; k++) {
        if (bp[k][3] !== 1) continue;
        const p0 = bp[k - 1], p1 = bp[k], p2 = bp[k + 1];
        const v0x = p1[0] - p0[0], v0y = p1[1] - p0[1], v0z = p1[2] - p0[2];
        const v1x = p2[0] - p1[0], v1y = p2[1] - p1[1], v1z = p2[2] - p1[2];
        const l0 = Math.hypot(v0x, v0y, v0z);
        const l1 = Math.hypot(v1x, v1y, v1z);
        if (l0 < 8 || l1 < 25) continue;
        const cosA = (v0x * v1x + v0y * v1y + v0z * v1z) / (l0 * l1);
        const bendDeg = Math.acos(Math.max(-1, Math.min(1, cosA))) * (180 / Math.PI);
        const floorBounce = (v0z < -12 && v1z > 8 && bendDeg >= 10.0);
        if (bendDeg >= 14.5 || floorBounce) {
          bp[k][3] = 2;
        }
      }
    }

    // Filter out legacy false shared-reaction prop_explode duplicates (where multiple distant props >90 UU away
    // were simultaneously marked exploded at the exact same timestamp & coordinates of one exploding sibling prop).
    if (Array.isArray(raw.props) && raw.props.length && events.length) {
      const propInitMap = new Map(raw.props.map(pr => [pr.id, pr]));
      const propBlastGroups = new Map();
      for (const ev of events) {
        if (ev.type !== "prop_explode" || !ev.target) continue;
        const gk = `${ev.t}|${Math.round(ev.x)}|${Math.round(ev.y)}|${Math.round(ev.z)}`;
        if (!propBlastGroups.has(gk)) propBlastGroups.set(gk, []);
        propBlastGroups.get(gk).push(ev);
      }
      const badEvs = new Set();
      for (const grp of propBlastGroups.values()) {
        if (grp.length < 2) continue;
        for (const ev of grp) {
          const pr = propInitMap.get(ev.target);
          if (!pr) continue;
          const dxy = Math.hypot(ev.x - Number(pr.x || 0), ev.y - Number(pr.y || 0));
          const dz = Math.abs(ev.z - Number(pr.z || 0));
          if (dxy > 90 || dz > 90) badEvs.add(ev);
        }
      }
      if (badEvs.size > 0) {
        for (let i = events.length - 1; i >= 0; i--) {
          if (badEvs.has(events[i])) events.splice(i, 1);
        }
      }
    }

    // Legacy replay compatibility & semantic cleanup:
    // 1. In older SEF-FRTE recordings, SuicideVest/ExplosiveArmor spawned RPGGrenadeProjectile which was mislabeled as
    //    kind="rpg" + gadget_throw(rpg) + grenade_detonate(rpg). Reclassify those to "suicide_vest" when linked to a
    //    suicide_trigger event by the same actor.
    // 2. Real RPG / Grenade Launcher rounds are LAUNCHED (rpg_fire / gl_fire), never hand-thrown (gadget_throw).
    if (events.length) {
      const suicideTrigs = events.filter(e => e.type === "suicide_trigger" && e.actor);
      const launcherFires = events.filter(e => (e.type === "rpg_fire" || e.type === "gl_fire") && e.actor);

      for (const st of suicideTrigs) {
        for (const pr of projectiles) {
          if (pr.thrower === st.actor && pr.kind === "rpg" &&
              (Math.abs(pr.start_ms - st.t) <= 600 || (pr.det_ms >= st.t - 200 && pr.det_ms <= st.t + 1600))) {
            pr.kind = "suicide_vest";
          }
        }
        for (const ev of events) {
          if (ev.type === "grenade_detonate" && ev.actor === st.actor && ev.gadget === "rpg" &&
              ev.t >= st.t - 200 && ev.t <= st.t + 1600) {
            ev.gadget = "suicide_vest";
          }
        }
      }

      // 3. Legacy SEF-FRTE EnemySmokeGrenade / EnemyFragGrenade / EnemyStingGrenade / EnemyGasGrenade / EnemyFlashGrenade
      //    were RoundBasedWeapons whose fired projectile had bWasFired=true -> previously recorded as gl_fire + fire("Smoke Grenade").
      //    Convert those legacy pairs cleanly back into hand-thrown gadget_throw!
      const inferHandGrenadeFromWeapon = (w) => {
        const s = String(w || "").toLowerCase();
        if (s.includes("smoke grenade")) return "smoke";
        if (s.includes("frag grenade")) return "frag";
        if (s.includes("stinger grenade") || s.includes("sting grenade")) return "sting";
        if (s.includes("gas grenade") || s.includes("cs gas")) return "gas";
        if (s === "flashbang" || s.includes("flashbang grenade")) return "flash";
        return "";
      };
      const legacyEnemyGrenadeFires = [];
      for (let i = 0; i < events.length; i++) {
        const ev = events[i];
        if (ev.type !== "fire" || !ev.actor) continue;
        const gk = inferHandGrenadeFromWeapon(ev.weapon);
        if (gk) legacyEnemyGrenadeFires.push({ idx: i, ev, gk });
      }
      const dropLegacyFireIdx = new Set();
      for (const item of legacyEnemyGrenadeFires) {
        dropLegacyFireIdx.add(item.idx);
        let convertedGl = false;
        for (const ev of events) {
          if (ev.type === "gl_fire" && ev.actor === item.ev.actor &&
              Math.abs(ev.t - item.ev.t) <= 450 &&
              (!ev.weapon || ev.weapon === "Grenade Launcher")) {
            ev.type = "gadget_throw";
            ev.gadget = item.gk;
            ev.weapon = item.ev.weapon;
            delete ev.tx; delete ev.ty; delete ev.tz;
            convertedGl = true;
            break;
          }
        }
        if (!convertedGl) {
          // Promote directly if no paired gl_fire existed
          dropLegacyFireIdx.delete(item.idx);
          item.ev.type = "gadget_throw";
          item.ev.gadget = item.gk;
          delete item.ev.tx; delete item.ev.ty; delete item.ev.tz;
        }
      }
      if (dropLegacyFireIdx.size > 0) {
        const sortedDrop = Array.from(dropLegacyFireIdx).sort((a, b) => b - a);
        for (const idx of sortedDrop) events.splice(idx, 1);
      }

      const dropIdx = [];
      for (let i = 0; i < events.length; i++) {
        const ev = events[i];
        if (ev.type !== "gadget_throw") continue;
        const nearSuicide = suicideTrigs.some(st => st.actor === ev.actor && Math.abs(ev.t - st.t) <= 600);
        if (ev.gadget === "suicide_vest" || (ev.gadget === "rpg" && nearSuicide)) {
          dropIdx.push(i);
          continue;
        }
        const nearRpgFire = launcherFires.some(lf => lf.type === "rpg_fire" && lf.actor === ev.actor && Math.abs(ev.t - lf.t) <= 450);
        const nearGlFire = launcherFires.some(lf => lf.type === "gl_fire" && lf.actor === ev.actor && Math.abs(ev.t - lf.t) <= 350);
        if (ev.gadget === "rpg") {
          if (nearRpgFire) {
            dropIdx.push(i);
          } else {
            // Legacy RPG launch recorded only as gadget_throw -> promote to rpg_fire ("发射RPG")
            ev.type = "rpg_fire";
            ev.weapon = ev.weapon || "RPG Launcher";
          }
          continue;
        }
        if (ev.gadget === "gl" || ev.gadget === "baton" || nearGlFire || nearRpgFire) {
          dropIdx.push(i);
        }
      }
      for (let k = dropIdx.length - 1; k >= 0; k--) {
        events.splice(dropIdx[k], 1);
      }

      // 4. Legacy 40mm Grenade Launcher HE detonation cleanup:
      //    Older recordings tagged GL-launched FragGrenadeProjectile detonations as gadget="frag" ("破片手雷引爆").
      //    Upgrade them cleanly to gadget="gl_frag" ("40mm榴弹引爆") when preceded by gl_fire from the same actor!
      const glFires = events.filter(e => e.type === "gl_fire" && e.actor);
      if (glFires.length) {
        const fragThrows = events.filter(e => e.type === "gadget_throw" && e.gadget === "frag" && e.actor);
        for (const ev of events) {
          if (ev.type !== "grenade_detonate" || ev.gadget !== "frag" || !ev.actor) continue;
          let latestGl = -1;
          for (const gf of glFires) {
            if (gf.actor === ev.actor && gf.t <= ev.t + 120 && ev.t - gf.t <= 5500 && gf.t > latestGl) {
              latestGl = gf.t;
            }
          }
          if (latestGl < 0) continue;
          const hadCloserHandFrag = fragThrows.some(ft => ft.actor === ev.actor && ft.t > latestGl && ft.t <= ev.t + 120);
          if (!hadCloserHandFrag) {
            ev.gadget = "gl_frag";
            for (const pr of projectiles) {
              if (pr.thrower === ev.actor && pr.kind === "frag" &&
                  (Math.abs(pr.start_ms - latestGl) <= 600 || (pr.det_ms >= 0 && Math.abs(pr.det_ms - ev.t) <= 350))) {
                pr.kind = "gl_frag";
              }
            }
          }
        }
      }
    }

    const isCoop = Boolean(raw.is_coop) ||
      /coop|patrolofficer|standalone/i.test(String(raw.mode || "")) ||
      players.some(p => p.squad === "blue" || p.squad === "red" || p.role === "ai_officer");
    const hasRedSquad = hasFrameRedFlag || players.some(p => p.team === "swat" && p.squad === "red");
    const durationMs = Number(raw.duration_ms || 0);

    // Precompute per-human-player team_switch chains, first appearance times, and legacy alive-vanish fallbacks
    // so the right sidebar dynamically mirrors a live server player panel (show on join, remove on leave, sync on scrub!)
    const playerChainMap = new Map();
    const linkUnits = (u1, u2) => {
      if (!u1 || !u2 || u1 === u2) return;
      const s1 = playerChainMap.get(u1) || new Set([u1]);
      const s2 = playerChainMap.get(u2) || new Set([u2]);
      const merged = new Set([...s1, ...s2]);
      for (const id of merged) playerChainMap.set(id, merged);
    };
    const explicitJoinMs = new Map();
    const explicitLeaveSet = new Set();
    const switchedOutAtMs = new Map();
    for (const ev of events) {
      if (ev.type === "team_switch" && ev.actor && ev.target && ev.actor !== ev.target) {
        linkUnits(ev.actor, ev.target);
        switchedOutAtMs.set(ev.actor, ev.t);
      } else if (ev.type === "player_join" && ev.actor) {
        if (!explicitJoinMs.has(ev.actor) || ev.t < explicitJoinMs.get(ev.actor)) {
          explicitJoinMs.set(ev.actor, ev.t);
        }
      } else if (ev.type === "player_leave" && ev.actor) {
        explicitLeaveSet.add(ev.actor);
      } else if (ev.type === "spectator_enter" && ev.actor) {
        explicitLeaveSet.add(ev.actor);
      }
    }
    for (const id of [...explicitLeaveSet]) {
      const ch = playerChainMap.get(id);
      if (ch) for (const peer of ch) explicitLeaveSet.add(peer);
    }

    const unitFirstAppearMs = new Map();
    const legacyLeaveMsMap = new Map();
    for (const p of players) {
      const tr = unitTracks.get(p.id);
      const trFirst = (tr && tr.length) ? tr[0].t : Infinity;
      const evJoin = explicitJoinMs.has(p.id) ? explicitJoinMs.get(p.id) : Infinity;
      let firstT = Math.min(trFirst, evJoin);
      if (!Number.isFinite(firstT)) firstT = 0;
      // Round-start kickoff wave (<= 1000ms with no explicit mid-round player_join) appears right at 00:00.0
      if (firstT <= 1000 && !explicitJoinMs.has(p.id)) firstT = 0;
      unitFirstAppearMs.set(p.id, firstT);

      // Legacy replay fallback (replays recorded before explicit player_leave events):
      // Recorder emits alive heartbeats every 2.0s; if an alive human player's track terminates >= 5.5s before
      // round end without switching teams, infer disconnect so their card & map dot don't stay frozen as ghosts.
      if (p.role === "player" && !explicitLeaveSet.has(p.id) && tr && tr.length > 0 && durationMs > 0) {
        const lastS = tr[tr.length - 1];
        const swAt = switchedOutAtMs.has(p.id) ? switchedOutAtMs.get(p.id) : -1;
        const wasSwitched = (swAt >= 0 && swAt >= lastS.t - 2500);
        if (!wasSwitched && lastS.alive && !lastS.incap && !lastS.arrested && (durationMs - lastS.t) >= 5500) {
          legacyLeaveMsMap.set(p.id, {
            leaveMs: Math.min(durationMs, lastS.t + 3000),
            x: lastS.x, y: lastS.y, z: lastS.z,
          });
        }
      }
    }

    const moverEvents = [];
    for (let i = 0; i < events.length; i++) {
      const ev = events[i];
      if ((ev.type === "mover_open" || ev.type === "mover_close") && ev.target) {
        moverEvents.push(ev);
      }
      if (Array.isArray(ev.poly) && ev.poly.length >= 8) {
        let allZero = true;
        for (let k = 0; k < ev.poly.length; k++) {
          if (ev.poly[k] > 0.5) { allZero = false; break; }
        }
        ev._zeroPoly = allZero;
      }
    }

    return {
      _normalized: true,
      format: raw.format || "swat4-replay-v2",
      map: raw.map || "",
      title: raw.title || raw.map || "",
      mode: raw.mode || I18N.t("replayModeDefault"),
      is_coop: isCoop,
      hasRedSquad,
      hasFrameRedFlag,
      hasFrameLeaderFlag,
      hasFrameMotionFlags,
      server: raw.server || "",
      duration_ms: durationMs,
      sample_hz: Number(raw.sample_hz || 5),
      doors: Array.isArray(raw.doors) ? raw.doors : null,
      movers,
      moverMap,
      moverTracks,
      moverEvents,
      traps: Array.isArray(raw.traps) ? raw.traps : [],
      props: Array.isArray(raw.props) ? raw.props : [],
      zones: Array.isArray(raw.zones) ? raw.zones : [],
      objectives: Array.isArray(raw.objectives) ? raw.objectives : [],
      pois: Array.isArray(raw.pois) ? raw.pois : null,
      evidence: Array.isArray(raw.evidence) ? raw.evidence.map(e => ({
        id: e.id || "",
        kind: e.kind || "world",
        spawn_ms: Number(e.spawn_ms || 0),
        secure_ms: (typeof e.secure_ms === "number") ? e.secure_ms : -1,
        destroy_ms: (typeof e.destroy_ms === "number") ? e.destroy_ms : -1,
        reclaim_ms: (typeof e.reclaim_ms === "number") ? e.reclaim_ms : -1,
        securer: e.securer || "",
        reclaimer: e.reclaimer || "",
        x: Number(e.x || 0),
        y: Number(e.y || 0),
        z: Number(e.z || 0),
        path: Array.isArray(e.path) && e.path.length >= 2
          ? e.path.map(pt => [Number(pt[0] || 0), Number(pt[1] || 0), Number(pt[2] || 0), Number(pt[3] || 0)])
          : null,
      })) : [],
      players,
      playerMap,
      unitTracks,
      playerChainMap,
      unitFirstAppearMs,
      legacyLeaveMsMap,
      projectiles,
      events,
    };
  }

  function normalizeFloorLabelsAscending(meta) {
    if (!meta || !Array.isArray(meta.floors)) return;
    if (meta.floor_mode !== "relative") {
      meta.floors.sort((a, b) => (Number(a.z_peak || 0) - Number(b.z_peak || 0)));
    }
    meta.floors.forEach((fl, idx) => {
      fl.label = `#${idx + 1}`;
    });
  }

  async function loadScene(meta, svgsMap, replay, opts = {}) {
    normalizeFloorLabelsAscending(meta);
    state.meta = meta;
    state.stackSplitMap = null;
    state.stackSplitStep = 48;
    state.floorCellGrid = (meta && meta._floorCellGrid instanceof Map) ? meta._floorCellGrid : null;
    state.floorCellTileSize = (meta && Number(meta._floorCellTileSize) > 0) ? Number(meta._floorCellTileSize) : 24;
    if (meta && meta.floor_mode === "relative" && meta.stack_splits && Array.isArray(meta.stack_splits.tiles)) {
      const stVal = Number(meta.stack_splits.step || 48);
      state.stackSplitStep = stVal > 0 ? stVal : 48;
      const mp = new Map();
      for (let i = 0; i < meta.stack_splits.tiles.length; i++) {
        const row = meta.stack_splits.tiles[i];
        if (!Array.isArray(row) || row.length < 3) continue;
        const k = (Number(row[0]) + 524288) * 1048576 + (Number(row[1]) + 524288);
        mp.set(k, row.slice(2).map(Number));
      }
      state.stackSplitMap = mp;
    }
    state.floorImages = {};
    for (let idx = 0; idx < meta.floors.length; idx++) {
      const fl = meta.floors[idx];
      let svgText = svgsMap[fl.svg_file];
      if (svgText) {
        // Normalize legacy pre-rendered SVG watermarks (e.g. "· B1 (Z≈...)" / "· 1F (Z≈...)") to "#N"
        svgText = svgText.replace(/·\s*(?:B\d+|\d+F)\s*(\(Z≈|·)/g, `· #${idx + 1} $1`);
        state.floorImages[fl.id] = await svgTextToImage(svgText);
      }
    }
    cacheBlueprintEntry(meta, svgsMap);
    state.replay = normalizeReplay(replay);
    // Precompute cross-floor impacted layers for blast events (supports both new eff_z telemetry
    // and legacy mid-air detonations where victims on lower/adjacent floors were stunned/damaged!)
    if (state.replay && meta.floors.length > 1) {
      const unitTracks = state.replay.unitTracks;
      const sampleAt = (tr, t) => {
        let lo = 0, hi = tr.length - 1;
        while (lo < hi) {
          const mid = (lo + hi) >> 1;
          if (tr[mid].t < t) lo = mid + 1; else hi = mid;
        }
        return tr[lo];
      };
      for (const ev of state.replay.events || []) {
        const isBlast =
          (ev.type === "grenade_detonate" && ev.gadget !== "lightstick") ||
          ev.type === "prop_explode" ||
          (ev.type === "trap_trigger" && ev.gadget !== "zone") ||
          ev.type === "script_blast" ||
          ((ev.type === "door_breach" || ev.type === "door_detach") && ev.gadget === "c2" && ev.radius > 0 && ev.angle > 0);
        if (!isBlast) continue;
        const startFl = getFloorIndexForZ(ev.z, ev.x, ev.y, getEventZOff(ev));
        const aff = new Set();
        if (typeof ev.eff_z === "number") {
          const ef = getFloorIndexForZ(ev.eff_z, ev.x, ev.y, 16);
          if (ef !== startFl) aff.add(ef);
        }
        const rawRad = ev.radius || (ev.gadget === "gas" ? 400 : 600);
        if (rawRad > 0 && unitTracks) {
          for (const [, tr] of unitTracks.entries()) {
            if (!tr || !tr.length) continue;
            if (tr[0].t > ev.t + 450 || tr[tr.length - 1].t < ev.t - 500) continue;
            const sAfter = sampleAt(tr, ev.t + 180);
            if (!sAfter || Math.abs(sAfter.t - ev.t) > 1200) continue;
            const uFl = getUnitFloorIdx(sAfter);
            if (uFl === startFl || aff.has(uFl)) continue;
            const dxy = Math.hypot(sAfter.x - ev.x, sAfter.y - ev.y);
            if (dxy > rawRad + 48) continue;
            const sBefore = sampleAt(tr, Math.max(0, ev.t - 180));
            const gainedStun = Boolean(sAfter.stunMask && (!sBefore || ((sAfter.stunMask & ~sBefore.stunMask) !== 0)));
            const tookDmg = Boolean(sBefore && (sAfter.hp < sBefore.hp || (!sAfter.alive && sBefore.alive) || (sAfter.incap && !sBefore.incap)));
            if (gainedStun || tookDmg) {
              aff.add(uFl);
            }
          }
        }
        if (aff.size > 0) ev._affectedFloors = aff;
      }
    }
    state.activeFloorIdx = 0;
    if (state.replay && meta.floors.length > 1) {
      const counts = new Array(meta.floors.length).fill(0);
      for (const p of state.replay.players) {
        const tr = state.replay.unitTracks.get(p.id);
        if (!tr || !tr.length) continue;
        const fi = getUnitFloorIdx(tr[0]);
        counts[fi] += (p.team === "swat" ? 3 : 1);
      }
      let bestIdx = 0;
      for (let i = 1; i < counts.length; i++) {
        if (counts[i] > counts[bestIdx]) bestIdx = i;
      }
      state.activeFloorIdx = bestIdx;
    }
    state.selectedPlayerId = null;
    state.trackingPlayerId = null;
    state.camAnim = null;
    syncTrackingLockUi();
    hideUnitInspector();
    if (typeof opts.preserveTimeMs === "number" && state.replay) {
      state.playTimeMs = Math.max(0, Math.min(state.replay.duration_ms || 0, opts.preserveTimeMs));
      state.playing = typeof opts.preservePlaying === "boolean" ? opts.preservePlaying : true;
    } else {
      state.playTimeMs = 0;
      state.playing = Boolean(state.replay);
    }

    $id("mapBadge").textContent =
      `${meta.map} · ${I18N.t("floorsCount", meta.floors.length, Boolean(meta.isGridFallback))}${state.replay ? " · " + (state.replay.mode || I18N.t("replayModeDefault")) : " · " + I18N.t("blueprintViewerMode")}`;

    rebuildFloorBar();
    rebuildTimelineMarkers();
    rebuildFeed();
    rebuildRoster();
    if (state.replay) {
      const srs0 = getShoutAndRoeStatesAt(state.playTimeMs);
      updateSidebar(interpolatePlayers(state.playTimeMs, srs0), srs0);
    }
    lastObjHudKey = "__reset__";
    updateObjectivesHud(0);
    fitView();
    updatePlayButton();
    syncPlaybackAutoFollow(true);
  }

  function rebuildFloorBar() {
    const bar = $id("floorBar");
    bar.innerHTML = "";
    if (!state.meta) return;
    state.meta.floors.forEach((fl, idx) => {
      const btn = document.createElement("button");
      btn.className = "floor-btn" + (!state.splitMode && idx === state.activeFloorIdx ? " active" : "");
      const isRelFl = (state.meta.floor_mode === "relative" || fl.is_relative);
      btn.textContent = isRelFl ? I18N.t("floorRelLabel", idx) : `${fl.label} (Z≈${Math.round(fl.z_peak)})`;
      btn.title = isRelFl ? I18N.t("floorRelBtnTitle", fl.label, idx) : I18N.t("floorBtnTitle", fl.label, Math.round(fl.z_peak));
      btn.onclick = () => {
        state.splitMode = false;
        state.activeFloorIdx = idx;
        setTrackingPlayer(null);
        $id("btnSplit").classList.remove("active");
        rebuildFloorBar();
        fitView();
      };
      bar.appendChild(btn);
    });
  }

  function fmtTime(ms) {
    const s = Math.max(0, ms) / 1000;
    const mm = Math.floor(s / 60);
    const ss = (s % 60).toFixed(1).padStart(4, "0");
    return `${String(mm).padStart(2, "0")}:${ss}`;
  }

  function getPlayerName(id) {
    if (!id) return "";
    if (!state.replay) return `#${id}`;
    const p = state.replay.playerMap.get(id);
    return p ? p.name : `#${id}`;
  }

  function gadgetLabelCn(g) { return I18N.gadgetLabel(g); }
  function transferItemLabelCn(weapon, gadget) { return I18N.transferItemLabel(weapon, gadget); }
  function roeReasonCn(code) { return I18N.roeReason(code); }
  function roeShortTagCn(code) { return I18N.roeShortTag(code); }
  function describeEvent(ev) {
    return I18N.describeEvent(ev, {
      getPlayerName,
      getPlayerMeta: (id) => (state.replay && state.replay.playerMap && id) ? state.replay.playerMap.get(id) : null,
      isTaserWeaponName,
      isSniperWeaponName,
    });
  }

  function rebuildTimelineMarkers() {
    const box = $id("timelineMarkers");
    box.innerHTML = "";
    if (!state.replay || !state.replay.duration_ms) return;
    const dur = state.replay.duration_ms;
    for (const ev of state.replay.events || []) {
      const info = describeEvent(ev);
      if (!info || info.noTimelineMark) continue;
      const el = document.createElement("div");
      el.className = "t-mark";
      el.style.left = `${Math.max(0, Math.min(100, (ev.t / dur) * 100))}%`;
      el.style.background = info.color;
      box.appendChild(el);
    }
  }

  function rebuildFeed() {
    const list = $id("feedList");
    list.innerHTML = "";
    feedLastLatestIdx = -1;
    feedLastScrolledIdx = -1;
    feedLastScrollTop = 0;
    const mobBadge = $id("mobFeedBadge");
    if (!state.replay) {
      $id("evCount").textContent = "0";
      if (mobBadge) mobBadge.textContent = "0";
      return;
    }
    const items = [];
    for (const ev of state.replay.events || []) {
      const info = describeEvent(ev);
      if (!info) continue;
      items.push({ t: ev.t, info, x: ev.x, y: ev.y, z: ev.z, zOff: getEventZOff(ev) });
    }
    $id("evCount").textContent = String(items.length);
    if (mobBadge) mobBadge.textContent = String(items.length);
    for (const it of items) {
      const row = document.createElement("div");
      row.className = "ev-item";
      row.dataset.time = String(it.t);
      row.innerHTML = `<span class="ev-time">${fmtTime(it.t)}</span><span class="ev-tag ${it.info.cls}">${it.info.tag}</span><span>${it.info.text}</span>`;
      row.onclick = () => {
        state.playTimeMs = Math.max(0, it.t - 400);
        if (typeof it.z === "number") {
          const flIdx = getFloorIndexForZ(it.z, it.x, it.y, it.zOff);
          if (!state.splitMode && flIdx !== state.activeFloorIdx) {
            state.activeFloorIdx = flIdx;
            rebuildFloorBar();
          }
        }
        if (state.playing) {
          resumeFeedAutoFollowNow();
        }
      };
      list.appendChild(row);
    }
  }

  function escAttr(s) {
    return String(s || "").replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/</g, "&lt;");
  }

  function formatAmmoBadge(raw) {
    if (!raw) return null;
    // "28/30 +120(4)" -> text: "28/30 · 4匣(120)"
    let m = /^(\d+)\/(\d+)\s*\+(\d+)\((\d+)\)$/.exec(raw);
    if (m) {
      const inMag = Number(m[1]), mag = Number(m[2]), res = Number(m[3]), mags = Number(m[4]);
      const cls = (inMag === 0 && res === 0) ? "empty" : ((inMag === 0 || (mag > 0 && inMag <= mag * 0.25)) ? "low" : "");
      return { text: I18N.t("magFormat", inMag, mag, mags, res), short: I18N.t("magShort", inMag, mag, mags), cls };
    }
    m = /^(\d+)\/(\d+)$/.exec(raw);
    if (m) {
      const inMag = Number(m[1]), mag = Number(m[2]);
      const cls = inMag === 0 ? "empty" : ((mag > 0 && inMag <= mag * 0.25) ? "low" : "");
      return { text: `${inMag}/${mag}`, short: `${inMag}/${mag}`, cls };
    }
    m = /^(\d+)\+(\d+)$/.exec(raw);
    if (m) {
      const cur = Number(m[1]), res = Number(m[2]);
      const cls = (cur === 0 && res === 0) ? "empty" : (cur === 0 ? "low" : "");
      return { text: `${cur}+${res}`, short: `${cur}+${res}`, cls };
    }
    m = /^(\d+)$/.exec(raw);
    if (m) {
      const cur = Number(m[1]);
      return { text: I18N.t("remFormat", cur), short: `${cur}`, cls: cur === 0 ? "empty" : "" };
    }
    return { text: raw, short: raw, cls: "" };
  }

  function isEmptyTacticalPlaceholder(name) {
    const s = String(name || "").trim().toLowerCase();
    return !s || s === "none" || s === "no equipment" || s === "noequipment" || s === "nothing" || s === "empty" || s === "无";
  }

  function renderLoadoutHtml(lo, idAttr) {
    if (!lo) return "";
    const rows = [];
    if (lo.primary) {
      const ammo = lo.primary_ammo ? ` (${lo.primary_ammo})` : "";
      rows.push(
        `<div class="lo-row"><span class="lo-cat pri">${I18N.t("catPrimary")}</span><div class="lo-items">` +
        `<span class="lo-chip" data-slot="@P">${escAttr(I18N.localizeGameText(lo.primary))}${escAttr(I18N.localizeGameText(ammo))}<span class="lo-ammo"></span></span>` +
        `</div></div>`
      );
    }
    if (lo.secondary) {
      const ammo = lo.secondary_ammo ? ` (${lo.secondary_ammo})` : "";
      rows.push(
        `<div class="lo-row"><span class="lo-cat sec">${I18N.t("catSecondary")}</span><div class="lo-items">` +
        `<span class="lo-chip" data-slot="@S">${escAttr(I18N.localizeGameText(lo.secondary))}${escAttr(I18N.localizeGameText(ammo))}<span class="lo-ammo"></span></span>` +
        `</div></div>`
      );
    }
    if (lo.armor || lo.helmet) {
      const prot = [lo.armor, lo.helmet].filter(Boolean).join(" + ");
      rows.push(
        `<div class="lo-row"><span class="lo-cat arm">${I18N.t("catArmor")}</span><div class="lo-items">` +
        `<span class="lo-chip armor">${escAttr(I18N.localizeGameText(prot))}</span>` +
        `</div></div>`
      );
    }
    const tacList = [];
    if (lo.breaching && !isEmptyTacticalPlaceholder(lo.breaching)) tacList.push(lo.breaching);
    if (Array.isArray(lo.tactical) && lo.tactical.length) {
      for (const item of lo.tactical) {
        if (!isEmptyTacticalPlaceholder(item)) tacList.push(item);
      }
    }
    if (tacList.length) {
      const cnt = new Map();
      for (const item of tacList) cnt.set(item, (cnt.get(item) || 0) + 1);
      const tacChips = [];
      for (const [nm, n] of cnt.entries()) {
        tacChips.push(`<span class="lo-chip gear" data-item="${escAttr(nm)}" data-init="${n}">${escAttr(I18N.localizeGameText(nm))}<span class="lo-cnt">${n > 1 ? `×${n}` : ""}</span></span>`);
      }
      rows.push(`<div class="lo-row"><span class="lo-cat tac">${I18N.t("catTactical")}</span><div class="lo-items">${tacChips.join("")}</div></div>`);
    }
    const idStr = idAttr ? ` id="${escAttr(idAttr)}"` : "";
    return rows.length ? `<div class="p-loadout"${idStr}>${rows.join("")}</div>` : "";
  }

  function updateLoadoutDom(loBox, pl, getLegacyThrown) {
    if (!loBox) return;
    const inv = pl.inv;
    const chips = loBox.querySelectorAll(".lo-chip");
    const knownStaticItems = new Set();
    const existingGiven = new Map();
    for (let i = 0; i < chips.length; i++) {
      const ch = chips[i];
      const slot = ch.dataset.slot;
      if (slot) {
        const ammoSpan = ch.querySelector(".lo-ammo");
        if (ammoSpan) {
          const rawA = inv ? inv[slot] : "";
          const ab = formatAmmoBadge(rawA);
          ammoSpan.textContent = ab ? `[${ab.short}]` : "";
          ch.classList.toggle("depleted", Boolean(ab && ab.cls === "empty"));
        }
        continue;
      }
      const itemNm = ch.dataset.item;
      if (!itemNm) continue;
      if (ch.classList.contains("lo-given")) {
        existingGiven.set(itemNm, ch);
        continue;
      }
      knownStaticItems.add(itemNm);
      const cntSpan = ch.querySelector(".lo-cnt");
      const initN = Number(ch.dataset.init || 1);
      if (inv && Object.prototype.hasOwnProperty.call(inv, itemNm)) {
        const rem = Number(inv[itemNm]);
        if (Number.isFinite(rem)) {
          if (cntSpan) cntSpan.textContent = `×${rem}`;
          ch.classList.toggle("depleted", rem <= 0);
        }
      } else if (!inv && getLegacyThrown) {
        const pk = matchItemToProjKind(itemNm);
        if (pk) {
          const rem = Math.max(0, initN - getLegacyThrown(pl.id, pk));
          if (cntSpan) cntSpan.textContent = `×${rem}`;
          ch.classList.toggle("depleted", rem <= 0);
        }
      }
    }
    // FRTE2 EliteLoadout.GivenEquipment: dynamically display reclaimed door wedges / passed tactical items not in initial spawn loadout
    const activeGiven = new Set();
    if (inv) {
      let tacItemsBox = null;
      const findOrCreateTacBox = () => {
        if (tacItemsBox) return tacItemsBox;
        const tacCat = loBox.querySelector(".lo-cat.tac");
        if (tacCat && tacCat.parentElement) {
          tacItemsBox = tacCat.parentElement.querySelector(".lo-items");
          if (tacItemsBox) return tacItemsBox;
        }
        const row = document.createElement("div");
        row.className = "lo-row lo-given-row";
        row.innerHTML = `<span class="lo-cat tac">${I18N.t("catTactical")}</span><div class="lo-items"></div>`;
        loBox.appendChild(row);
        tacItemsBox = row.querySelector(".lo-items");
        return tacItemsBox;
      };
      for (const k of Object.keys(inv)) {
        if (k === "@P" || k === "@S" || knownStaticItems.has(k) || isEmptyTacticalPlaceholder(k)) continue;
        const rem = Number(inv[k]);
        if (!Number.isFinite(rem) || rem <= 0) continue;
        activeGiven.add(k);
        let ch = existingGiven.get(k);
        if (!ch) {
          ch = document.createElement("span");
          ch.className = "lo-chip gear lo-given";
          ch.dataset.item = k;
          ch.title = I18N.t("givenChipTitle");
          ch.innerHTML = `${escAttr(I18N.localizeGameText(k))}<span class="lo-cnt">×${rem}</span>`;
          const box = findOrCreateTacBox();
          if (box) box.appendChild(ch);
        } else {
          const cs = ch.querySelector(".lo-cnt");
          if (cs) cs.textContent = `×${rem}`;
        }
      }
    }
    for (const [k, ch] of existingGiven.entries()) {
      if (!activeGiven.has(k)) ch.remove();
    }
    const dynRow = loBox.querySelector(".lo-given-row");
    if (dynRow && !dynRow.querySelector(".lo-chip")) dynRow.remove();
  }

  function unitPalette(team, squad) {
    if (team === "swat" && squad === "sniper") {
      return {
        fill: "#10b981",
        stroke: "#d1fae5",
        strokeW: 2.0,
        fov: "rgba(16,185,129,0.26)",
        trailFollow: "rgba(16,185,129,0.75)",
        trail: "rgba(16,185,129,0.22)",
      };
    }
    if (team === "swat" && squad === "ally") {
      return {
        fill: "#0ea5e9",
        stroke: "#e0f2fe",
        strokeW: 2.0,
        fov: "rgba(14,165,233,0.28)",
        trailFollow: "rgba(14,165,233,0.78)",
        trail: "rgba(14,165,233,0.22)",
      };
    }
    if (team === "swat" && squad === "red") {
      return {
        fill: "#ff6b3d",
        stroke: "#f0f7ff",
        strokeW: 2.2,
        fov: "rgba(255,107,61,0.32)",
        trailFollow: "rgba(255,107,61,0.82)",
        trail: "rgba(255,107,61,0.28)",
      };
    }
    if (team === "swat") {
      return {
        fill: "#3b9eff",
        stroke: "#0b1119",
        strokeW: 2.0,
        fov: "rgba(59,158,255,0.34)",
        trailFollow: "rgba(59,158,255,0.78)",
        trail: "rgba(59,158,255,0.24)",
      };
    }
    if (team === "hostage") {
      return {
        fill: "#2dd4bf",
        stroke: "#0b1119",
        strokeW: 2.0,
        fov: "rgba(45,212,191,0.24)",
        trailFollow: "rgba(45,212,191,0.78)",
        trail: "rgba(45,212,191,0.22)",
      };
    }
    return {
      fill: "#e63946",
      stroke: "#0b1119",
      strokeW: 2.0,
      fov: "rgba(230,57,70,0.30)",
      trailFollow: "rgba(230,57,70,0.78)",
      trail: "rgba(230,57,70,0.24)",
    };
  }

  function unitRoleBadgeHtml(p) {
    const out = [];
    if (p.role === "sniper") {
      out.push(`<span class="p-badge sniper">${I18N.t("badgeSniper")}</span>`);
    } else if (p.role === "ai_ally") {
      out.push(`<span class="p-badge ally">${I18N.t("badgeAlly")}</span>`);
    } else if (p.team === "swat" && (p.role === "player" || p.role === "ai_officer")) {
      if (p.squad === "red") out.push(`<span class="p-badge sq-red">${I18N.t("badgeRed")}</span>`);
      else if (p.squad === "blue" && state.replay && (state.replay.hasRedSquad || state.replay.is_coop)) {
        out.push(`<span class="p-badge sq-blue">${I18N.t("badgeBlue")}</span>`);
      }
      if (p.role === "ai_officer") out.push(`<span class="p-badge ai-swat">AI</span>`);
      if (p.leader) out.push(`<span class="p-badge leader">${I18N.t("badgeLeader")}</span>`);
    }
    if (p.vip) out.push(`<span class="p-badge vip">VIP</span>`);
    if (p.hasItem) out.push(`<span class="p-badge case">${I18N.t("badgeCase")}</span>`);
    const roeCnt = (state.lastRoeCounts && p.id) ? (state.lastRoeCounts.get(p.id) || 0) : 0;
    if (roeCnt > 0) out.push(`<span class="p-badge roe" title="${escAttr(I18N.t("badgeRoeTitle"))}">⚠ ROE×${roeCnt}</span>`);
    const swOut = (state.lastSwitchedOut && p.id) ? state.lastSwitchedOut.get(p.id) : null;
    if (swOut) out.push(`<span class="p-badge switched-out" title="${escAttr(I18N.t("badgeSwitchedOutTitle"))}">⇄ ${I18N.t("badgeSwitchedOut")}</span>`);
    if (p.threat === "bomber") out.push(`<span class="p-badge bomber">${I18N.t("badgeBomber")}</span>`);
    else if (p.threat === "rpg") out.push(`<span class="p-badge rpg">🚀RPG</span>`);
    else if (p.threat === "gl") out.push(`<span class="p-badge gl">${I18N.t("badgeGl")}</span>`);
    else if (p.role === "ai_suspect") out.push(`<span class="p-badge ai">${I18N.t("badgeAiSus")}</span>`);
    else if (p.role === "hostage") out.push(`<span class="p-badge hostage">${I18N.t("badgeHostage")}</span>`);
    else if (p.team === "sus") out.push(`<span class="p-badge ai">${I18N.t("badgeSus")}</span>`);
    return out.join("");
  }

  // ---- Smart Tactical Event Feed Auto-Scroll State Machine ----
  // Playing: auto-scrolls to latest active event; manual scroll suspends tracking & resumes 10s after scrolling stops.
  // Paused: tracking stops & timer cancels; user scrolls freely forever until playback resumes (then snaps back to live).
  const FEED_MANUAL_RESUME_MS = 10000;
  let feedAutoPausedByUser = false;
  let feedResumeTimer = 0;
  let feedResumeAtMs = 0;
  let feedLastLatestIdx = -1;
  let feedLastScrolledIdx = -1;
  let feedProgScrollUntil = 0;
  let feedProgTargetTop = -1;
  let feedLastScrollTop = 0;
  let feedUserInteracting = false;
  let prevPlayingState = false;
  let lastFeedBadgeKey = "";

  function cancelFeedResumeTimer() {
    if (feedResumeTimer) { clearTimeout(feedResumeTimer); feedResumeTimer = 0; }
    feedResumeAtMs = 0;
  }

  function updateFeedAutoBadge() {
    const show = Boolean(state.replay && state.playing && feedAutoPausedByUser && feedResumeAtMs > 0);
    const remSec = show ? Math.max(1, Math.ceil((feedResumeAtMs - performance.now()) / 1000)) : 0;
    const key = show ? `${I18N.getLang()}:${remSec}` : "off";
    if (key === lastFeedBadgeKey) return;
    lastFeedBadgeKey = key;
    const deskBtn = $id("feedAutoBadge");
    const mobWrap = $id("feedMobStatus");
    const mobBtn = $id("feedMobAutoBadge");
    if (show) {
      const txt = I18N.t("feedAutoManual", remSec);
      const tip = I18N.t("feedAutoManualTitle");
      if (deskBtn) { deskBtn.textContent = txt; deskBtn.title = tip; deskBtn.style.display = "inline-flex"; }
      if (mobBtn) { mobBtn.textContent = txt; mobBtn.title = tip; }
      if (mobWrap) mobWrap.classList.add("show");
    } else {
      if (deskBtn) deskBtn.style.display = "none";
      if (mobWrap) mobWrap.classList.remove("show");
    }
  }

  function scrollFeedToLatest(force) {
    const list = $id("feedList");
    if (!list || !state.replay || !state.playing || feedAutoPausedByUser) return;
    if (list.clientHeight <= 0) return;
    const idx = feedLastLatestIdx;
    if (!force && idx === feedLastScrolledIdx) return;
    let targetTop = 0;
    if (idx >= 0 && idx < list.children.length) {
      const el = list.children[idx];
      const maxTop = Math.max(0, list.scrollHeight - list.clientHeight);
      targetTop = Math.max(0, Math.min(maxTop, el.offsetTop + el.offsetHeight - list.clientHeight * 0.68));
    }
    feedProgScrollUntil = performance.now() + 160;
    list.scrollTop = targetTop;
    feedProgTargetTop = list.scrollTop;
    feedLastScrollTop = list.scrollTop;
    feedLastScrolledIdx = idx;
  }

  function resumeFeedAutoFollowNow() {
    feedAutoPausedByUser = false;
    cancelFeedResumeTimer();
    feedLastScrolledIdx = -1;
    updateFeedAutoBadge();
    scrollFeedToLatest(true);
  }

  function scheduleFeedAutoResume() {
    cancelFeedResumeTimer();
    if (!state.replay || !state.playing) return;
    feedResumeAtMs = performance.now() + FEED_MANUAL_RESUME_MS;
    feedResumeTimer = setTimeout(() => {
      feedResumeTimer = 0;
      if (!state.replay || !state.playing) {
        feedAutoPausedByUser = false;
        feedResumeAtMs = 0;
        updateFeedAutoBadge();
        return;
      }
      if (feedUserInteracting) {
        // Still actively dragging scrollbar or touching list -> hold until release
        feedResumeAtMs = performance.now() + 1000;
        updateFeedAutoBadge();
        return;
      }
      resumeFeedAutoFollowNow();
    }, FEED_MANUAL_RESUME_MS);
    updateFeedAutoBadge();
  }

  function onFeedUserScrollAction() {
    if (!state.replay) return;
    if (!state.playing) {
      feedAutoPausedByUser = false;
      cancelFeedResumeTimer();
      updateFeedAutoBadge();
      return;
    }
    feedAutoPausedByUser = true;
    scheduleFeedAutoResume();
  }

  function syncPlaybackAutoFollow(forceSnap) {
    const nowPlaying = Boolean(state.replay && state.playing);
    if (nowPlaying && (!prevPlayingState || forceSnap)) {
      resumeFeedAutoFollowNow();
    } else if (!nowPlaying && prevPlayingState) {
      feedAutoPausedByUser = false;
      cancelFeedResumeTimer();
      updateFeedAutoBadge();
    }
    prevPlayingState = nowPlaying;
  }

  let trackLockBannerTimer = 0;
  let trackLockBannerHovered = false;

  function hideTrackLockBanner() {
    if (trackLockBannerTimer) { clearTimeout(trackLockBannerTimer); trackLockBannerTimer = 0; }
    const banner = $id("trackLockBanner");
    if (banner) banner.classList.remove("show");
  }

  function showTrackLockBanner(durMs = 3600) {
    if (state.trackingPlayerId == null || !state.replay) return;
    const banner = $id("trackLockBanner");
    const lbl = $id("trackLockLabel");
    const btn = $id("trackLockCancelBtn");
    if (!banner) return;
    if (lbl) {
      const pm = state.replay.playerMap.get(state.trackingPlayerId);
      const nm = pm ? `${pm.callsign} ${pm.name}` : String(state.trackingPlayerId);
      lbl.textContent = I18N.t("trackLockedDetail", I18N.localizeGameText(nm));
    }
    if (btn) btn.textContent = I18N.t("unlockTrack");
    banner.classList.remove("show");
    void banner.offsetWidth;
    banner.classList.add("show");
    if (trackLockBannerTimer) { clearTimeout(trackLockBannerTimer); trackLockBannerTimer = 0; }
    if (!trackLockBannerHovered) {
      trackLockBannerTimer = setTimeout(() => {
        trackLockBannerTimer = 0;
        if (!trackLockBannerHovered) banner.classList.remove("show");
      }, durMs);
    }
  }

  function syncTrackingLockUi() {
    const banner = $id("trackLockBanner");
    const lbl = $id("trackLockLabel");
    const btn = $id("trackLockCancelBtn");
    const locked = state.trackingPlayerId != null && Boolean(state.replay);
    canvas.classList.toggle("tracking-locked", locked);
    if (banner) {
      if (!locked) {
        hideTrackLockBanner();
      } else {
        // Do NOT keep the banner permanently lit while locked — only pop it up on pan attempt;
        // refresh its label text if it happens to be currently visible (e.g. language toggle).
        if (lbl) {
          const pm = state.replay.playerMap.get(state.trackingPlayerId);
          const nm = pm ? `${pm.callsign} ${pm.name}` : String(state.trackingPlayerId);
          lbl.textContent = I18N.t("trackLockedDetail", I18N.localizeGameText(nm));
        }
        if (btn) btn.textContent = I18N.t("unlockTrack");
      }
    }
    updateRosterHighlights();
  }

  function setTrackingPlayer(playerId) {
    if (playerId == null) {
      state.trackingPlayerId = null;
      syncTrackingLockUi();
      return;
    }
    state.selectedPlayerId = playerId;
    state.trackingPlayerId = playerId;
    state.camAnim = null;
    const viewRect = stageWrap.getBoundingClientRect();
    const players = state.lastRenderedPlayers.length ? state.lastRenderedPlayers : interpolatePlayers(state.playTimeMs, getShoutAndRoeStatesAt(state.playTimeMs));
    applyTrackingCenter(players, viewRect);
    syncTrackingLockUi();
  }

  function selectPlayer(playerId, opts = {}) {
    if (playerId == null) {
      hideUnitInspector();
      return;
    }
    state.selectedPlayerId = playerId;
    if (state.trackingPlayerId != null && state.trackingPlayerId !== playerId) {
      state.trackingPlayerId = null;
    }
    if (opts.centerOnce) centerOnPlayer(playerId);
    syncTrackingLockUi();
  }

  function applyTrackingCenter(players, viewRect) {
    if (state.trackingPlayerId == null || !state.meta) return;
    const target = players.find(p => p.id === state.trackingPlayerId);
    if (!target) return;
    const flIdx = getUnitFloorIdx(target);
    if (!state.splitMode && flIdx !== state.activeFloorIdx) {
      state.activeFloorIdx = flIdx;
      rebuildFloorBar();
    }
    const mp = worldToMapPx(target.x, target.y);
    const stride = state.meta.canvas.width + 32;
    const mapX = mp.x + (state.splitMode ? flIdx * stride : 0);
    const mapY = mp.y;
    state.panX = viewRect.width * 0.5 - mapX * state.zoom;
    state.panY = viewRect.height * 0.5 - mapY * state.zoom;
  }

  function centerOnPlayer(playerId) {
    if (!state.meta || !state.replay) return;
    const players = state.lastRenderedPlayers.length ? state.lastRenderedPlayers : interpolatePlayers(state.playTimeMs, getShoutAndRoeStatesAt(state.playTimeMs));
    const target = players.find(pl => pl.id === playerId);
    if (!target) return;
    const flIdx = getUnitFloorIdx(target);
    if (!state.splitMode && flIdx !== state.activeFloorIdx) {
      state.activeFloorIdx = flIdx;
      rebuildFloorBar();
    }
    const mp = worldToMapPx(target.x, target.y);
    const stride = state.meta.canvas.width + 32;
    const mapX = mp.x + (state.splitMode ? flIdx * stride : 0);
    const mapY = mp.y;
    const rect = stageWrap.getBoundingClientRect();
    const targetZoom = Math.max(state.zoom, 1.35);
    const targetPanX = rect.width * 0.5 - mapX * targetZoom;
    const targetPanY = rect.height * 0.5 - mapY * targetZoom;
    state.camAnim = {
      startTs: performance.now(),
      durMs: 240,
      fromZoom: state.zoom,
      toZoom: targetZoom,
      fromPanX: state.panX,
      toPanX: targetPanX,
      fromPanY: state.panY,
      toPanY: targetPanY,
    };
  }

  function hideUnitInspector(unlockTrack = false) {
    const el = $id("unitInspector");
    if (el) {
      el.classList.remove("show");
      el.dataset.uid = "";
    }
    state.selectedPlayerId = null;
    if (unlockTrack) {
      state.trackingPlayerId = null;
    }
    syncTrackingLockUi();
  }

  function isUnitCoopReportable(pl, dead, incap, arrested) {
    if (!state.replay || !state.replay.is_coop || !pl || pl.noReport) return false;
    if (pl.role === "ai_suspect" || pl.role === "hostage" || pl.role === "ai_ally") return Boolean(dead || incap || arrested);
    if (pl.role === "ai_officer") return Boolean(dead || incap);
    if (pl.role === "player" && pl.team === "swat") {
      // Single-player Career lead death immediately ends the mission and cannot be reported to TOC
      const isSpLead = /standalone/i.test(String(state.replay.mode || "")) &&
        state.replay.players.filter(u => u.role === "player" && u.team === "swat").length <= 1;
      return !isSpLead && Boolean(dead || incap);
    }
    return false;
  }

  function formatUnitHpMeta(pl) {
    if (!pl) return { text: "-", cls: "" };
    if (!pl.alive) return { text: I18N.t("stDead"), cls: "low" };
    if (pl.incap) return { text: I18N.t("stIncap"), cls: "mid" };
    const safeHp = Math.max(0, Math.round(pl.hp));
    const maxHp = Math.max(1, pl.maxHp || 100);
    const frac = safeHp / maxHp;
    return { text: `${safeHp} HP`, cls: frac <= 0.30 ? "low" : (frac <= 0.65 ? "mid" : "") };
  }

  function formatUnitStatusHtml(pl) {
    const dead = !pl.alive, incap = pl.incap, arrested = pl.arrested;
    const stunTxt = (!dead && !incap) ? stunLabelCn(pl.stunMask) : "";
    const compTxt = (!dead && !incap && !arrested && pl.compliant)
      ? (pl.team === "hostage" ? I18N.t("stCompliant") : I18N.t("stSurrendered"))
      : "";
    const arrTxt = arrested ? (pl.team === "hostage" ? I18N.t("stRescued") : I18N.t("stArrested")) : "";
    const pills = [];
    if (pl.role === "sniper") {
      pills.push(`<span class="p-badge sniper">${I18N.t("stOverwatch")}</span>`);
    } else if (dead) {
      pills.push(`<span class="p-badge state-dead">${I18N.t("stDead")}</span>`);
    } else if (incap) {
      pills.push(`<span class="p-badge state-incap">${I18N.t("stIncap")}</span>`);
    } else if (arrested) {
      pills.push(`<span class="p-badge state-arr">${escAttr(arrTxt)}</span>`);
    } else if (pl.team !== "hostage") {
      pills.push(pl.crouch
        ? `<span class="p-badge posture crouch">${I18N.t("stCrouch")}</span>`
        : `<span class="p-badge posture">${I18N.t("stStand")}</span>`);
      // 当角色受到非致命战术道具影响（闪光/瓦斯/胡椒/震撼/电击/C2震晕）时隐藏行走/跑步状态，直接突出受控状态
      if (!pl.stunMask) {
        pills.push(pl.running
          ? `<span class="p-badge move-run">${I18N.t("stRun")}</span>`
          : (pl.moving
            ? `<span class="p-badge move-walk">${I18N.t("stWalk")}</span>`
            : `<span class="p-badge move-idle">${I18N.t("stIdle")}</span>`));
      }
      if (pl.lean === -1) pills.push(`<span class="p-badge lean-big">${I18N.t("stLeanL")}</span>`);
      else if (pl.lean === 1) pills.push(`<span class="p-badge lean-big">${I18N.t("stLeanR")}</span>`);
      if (pl.tilt === -1) pills.push(`<span class="p-badge lean-small">${I18N.t("stTiltL")}</span>`);
      else if (pl.tilt === 1) pills.push(`<span class="p-badge lean-small">${I18N.t("stTiltR")}</span>`);
      if (pl.shoulderLook) {
        const hd = Math.round(pl.headDelta || 0);
        const flTxt = Math.abs(hd) >= 8
          ? (hd < 0 ? I18N.t("stLookL", Math.abs(hd)) : I18N.t("stLookR", hd))
          : I18N.t("stFreelook");
        pills.push(`<span class="p-badge freelook">${flTxt}</span>`);
      }
    } else if (!compTxt && !stunTxt) {
      pills.push(`<span class="p-badge posture">${I18N.t("civilian")}</span>`);
    }
    if (compTxt) pills.push(`<span class="p-badge state-comp">${escAttr(compTxt)}</span>`);
    if (stunTxt) pills.push(`<span class="p-badge stun-pill" title="${escAttr(stunTxt)}">${escAttr(stunTxt)}</span>`);
    const needRep = isUnitCoopReportable(pl, dead, incap, arrested);
    if (pl.evacuated) {
      pills.push(`<span class="p-badge emt-evac">${I18N.t("stEmtEvac")}</span>`);
    } else if (needRep) {
      pills.push(pl.reported
        ? `<span class="p-badge rep-ok">${I18N.t("stReported")}</span>`
        : `<span class="p-badge rep-no">${I18N.t("stUnreported")}</span>`);
    }
    return pills.join("");
  }

  function updateWeaponRowDom(eqEl, ammoEl, pl) {
    if (!eqEl) return;
    if (pl && pl.weapon) {
      const wepTxt = `${I18N.t("holding")}: ${I18N.localizeGameText(pl.weapon)}`;
      if (eqEl.textContent !== wepTxt) {
        eqEl.textContent = wepTxt;
        eqEl.title = wepTxt;
      }
      if (ammoEl) {
        const ab = formatAmmoBadge(pl.ammo);
        const aKey = ab ? `${ab.cls}|${ab.text}` : "";
        if (ammoEl.dataset.akey !== aKey) {
          ammoEl.dataset.akey = aKey;
          ammoEl.innerHTML = ab ? `<span class="p-ammo${ab.cls ? " " + ab.cls : ""}">${escAttr(ab.text)}</span>` : "";
        }
      }
    } else {
      const fallbackTxt = (pl && pl.team === "hostage") ? I18N.t("civilian") : "-";
      if (eqEl.textContent !== fallbackTxt) {
        eqEl.textContent = fallbackTxt;
        eqEl.title = "";
      }
      if (ammoEl && ammoEl.dataset.akey !== "") {
        ammoEl.dataset.akey = "";
        ammoEl.innerHTML = "";
      }
    }
  }

  function updateUnitInspector(players, getLegacyThrown) {
    const el = $id("unitInspector");
    if (!el || !state.selectedPlayerId || !state.replay) {
      if (el && el.classList.contains("show")) el.classList.remove("show");
      return;
    }
    const pMeta = state.replay.playerMap.get(state.selectedPlayerId);
    if (!pMeta) { hideUnitInspector(); return; }
    const pl = players.find(u => u.id === state.selectedPlayerId);

    // Rebuild static skeleton only when selected player ID changes
    if (el.dataset.uid !== pMeta.id || !el.classList.contains("show")) {
      el.dataset.uid = pMeta.id;
      const curSq = pl ? pl.squad : pMeta.squad;
      el.className = "unit-inspector show" +
        (pMeta.team === "sus" ? " sus" : (pMeta.team === "hostage" ? " hostage" : (curSq === "sniper" ? " swat-sniper" : (curSq === "ally" ? " swat-ally" : (curSq === "red" ? " swat-red" : "")))));
      el.innerHTML = `
        <div class="ui-hdr">
          <span class="p-name"><span>${escAttr(pMeta.callsign)}</span><span class="p-name-txt" title="${escAttr(I18N.localizeGameText(pMeta.name))}">${escAttr(I18N.localizeGameText(pMeta.name))}</span><span id="uiBadges">${unitRoleBadgeHtml(pl || pMeta)}</span></span>
          <div class="ui-actions">
            <span class="p-floor" id="uiFloor">#1</span>
            <span class="p-hp-val" id="uiHpVal">${pMeta.maxHp || 100} HP</span>
            <button class="ui-btn" id="uiFollowBtn" type="button" title="${escAttr(I18N.t("trackTitle"))}">${I18N.t("track")}</button>
            <button class="ui-btn" id="uiCloseBtn" type="button" title="${escAttr(I18N.t("closeTitle"))}">×</button>
          </div>
        </div>
        <div class="p-wep-row">
          <span class="p-wep-name" id="uiEq">-</span>
          <span class="p-wep-ammo" id="uiAmmo"></span>
        </div>
        <div class="p-status-row" id="uiSt"></div>
        ${renderLoadoutHtml(pMeta.loadout, "uiLoadout")}
        <div class="hp-bar"><div class="hp-fill" id="uiHp" style="width:100%"></div></div>
      `;
      $id("uiCloseBtn").onclick = (e) => { e.stopPropagation(); hideUnitInspector(); };
      $id("uiFollowBtn").onclick = (e) => {
        e.stopPropagation();
        if (state.trackingPlayerId === pMeta.id) {
          setTrackingPlayer(null);
        } else {
          setTrackingPlayer(pMeta.id);
        }
      };
    }

    if (pl) {
      if (pMeta.team === "swat") el.classList.toggle("swat-red", pl.squad === "red");
      const uiBadges = $id("uiBadges");
      const rc = (state.lastRoeCounts && pl.id) ? (state.lastRoeCounts.get(pl.id) || 0) : 0;
      const swOut = (state.lastSwitchedOut && pl.id && state.lastSwitchedOut.has(pl.id)) ? 1 : 0;
      const bKey = `${pl.squad}|${pl.leader ? 1 : 0}|${pl.vip ? 1 : 0}|${pl.hasItem ? 1 : 0}|${rc}|${swOut}`;
      if (uiBadges && uiBadges.dataset.bkey !== bKey) {
        uiBadges.dataset.bkey = bKey;
        uiBadges.innerHTML = unitRoleBadgeHtml(pl);
      }
    }

    const followBtn = $id("uiFollowBtn");
    if (followBtn) {
      const isT = (state.trackingPlayerId === pMeta.id);
      followBtn.classList.toggle("active", isT);
      followBtn.textContent = isT ? I18N.t("untrack") : I18N.t("track");
    }
    const flEl = $id("uiFloor");
    const hpValEl = $id("uiHpVal");
    const eqEl = $id("uiEq");
    const ammoEl = $id("uiAmmo");
    const stEl = $id("uiSt");
    const hpEl = $id("uiHp");
    const loBox = $id("uiLoadout");
    if (!pl) {
      updateWeaponRowDom(eqEl, ammoEl, null);
      if (hpValEl) { hpValEl.textContent = "-"; hpValEl.className = "p-hp-val"; }
      if (stEl) stEl.innerHTML = `<span class="p-badge posture">${escAttr(I18N.t("notSpawned"))}</span>`;
      if (hpEl) { hpEl.style.width = "100%"; hpEl.className = "hp-fill"; }
      return;
    }
    const flIdx = getUnitFloorIdx(pl);
    if (flEl) {
      const multiFloor = Boolean(state.meta && state.meta.floors && state.meta.floors.length > 1);
      flEl.style.display = multiFloor ? "" : "none";
      flEl.textContent = state.meta && state.meta.floors[flIdx] ? state.meta.floors[flIdx].label : `#${flIdx + 1}`;
    }
    if (hpValEl) {
      const hm = formatUnitHpMeta(pl);
      if (hpValEl.textContent !== hm.text) hpValEl.textContent = hm.text;
      hpValEl.className = "p-hp-val" + (hm.cls ? " " + hm.cls : "");
    }
    updateWeaponRowDom(eqEl, ammoEl, pl);
    if (stEl) {
      const stHtml = formatUnitStatusHtml(pl);
      if (stEl.dataset.skey !== stHtml) {
        stEl.dataset.skey = stHtml;
        stEl.innerHTML = stHtml;
      }
    }
    if (hpEl) {
      const maxHp = Math.max(1, pl.maxHp || 100);
      const hpFrac = (!pl.alive || pl.hp <= 0) ? 0 : Math.max(0, Math.min(1, pl.hp / maxHp));
      hpEl.style.width = `${(hpFrac * 100).toFixed(1)}%`;
      hpEl.className = "hp-fill" + (hpFrac <= 0.30 ? " low" : (hpFrac <= 0.65 ? " mid" : ""));
    }
    updateLoadoutDom(loBox, pl, getLegacyThrown);
  }

  function rebuildRoster() {
    const box = $id("roster");
    box.innerHTML = "";
    const cb = $id("coopStatusBar");
    if (cb) { cb.classList.remove("show"); cb.dataset.ckey = ""; cb.innerHTML = ""; }
    if (!state.replay) return;
    const playersHaveSniper = state.replay.players.some(p => p.role === "sniper");
    const playersHaveAlly = state.replay.players.some(p => p.role === "ai_ally");
    const playersHavePvpSus = state.replay.players.some(p => p.team === "sus" && p.role === "player");
    const playersHaveSwat = state.replay.players.some(p => p.team === "swat" && (p.role === "player" || p.role === "ai_officer"));
    // Sort: SWAT Blue (leader first) -> SWAT Red -> Sniper Support (Sierra) -> Friendly Allies -> PVP Suspects -> AI Suspects -> Hostages
    const groupOf = (p) => {
      if (p.role === "sniper") return 2;
      if (p.role === "ai_ally") return 3;
      if (p.team === "swat" && (p.role === "player" || p.role === "ai_officer")) return p.squad === "red" ? 1 : 0;
      if (p.team === "sus" && p.role === "player") return 4;
      if (p.role === "ai_suspect") return 5;
      if (p.role === "hostage") return 6;
      return 7;
    };
    const sorted = [...state.replay.players].sort((a, b) => {
      const ga = groupOf(a), gb = groupOf(b);
      if (ga !== gb) return ga - gb;
      const la = (a.leader ? 2 : 0) + (a.role === "player" ? 1 : 0);
      const lb = (b.leader ? 2 : 0) + (b.role === "player" ? 1 : 0);
      return lb - la;
    });
    const showSquadHeaders = Boolean(
      state.replay.hasRedSquad || state.replay.is_coop || playersHaveSniper || playersHaveAlly ||
      (playersHaveSwat && playersHavePvpSus) || playersHavePvpSus
    );
    const groupMeta = {
      0: { cls: "blue", title: I18N.t("groupBlue", state.replay.hasRedSquad) },
      1: { cls: "red", title: I18N.t("groupRed") },
      2: { cls: "sniper", title: I18N.t("groupSniper") },
      3: { cls: "ally", title: I18N.t("groupAlly") },
      4: { cls: "sus", title: I18N.t("groupSus") },
      5: { cls: "sus", title: I18N.t("groupAiSus") },
      6: { cls: "hostage", title: I18N.t("groupHostage") },
    };
    const neededGroups = new Set(sorted.map(groupOf));
    // In CO-OP, always pre-create BOTH Blue (0) and Red (1) containers so mid-round Blue<->Red squad switches
    // seamlessly move cards & update headers/counts even if a player switched back before round end!
    if (state.replay.is_coop) {
      neededGroups.add(0);
      neededGroups.add(1);
    }
    if (playersHavePvpSus) {
      neededGroups.add(0);
      neededGroups.add(4);
    }
    const groupOrder = [0, 1, 2, 3, 4, 5, 6, 7];
    const groupBodies = new Map();
    for (const g of groupOrder) {
      if (!neededGroups.has(g)) continue;
      if (showSquadHeaders && groupMeta[g]) {
        const hdr = document.createElement("div");
        hdr.className = `roster-group-hdr ${groupMeta[g].cls}`;
        hdr.id = `rg-hdr-${g}`;
        hdr.dataset.group = String(g);
        hdr.style.display = "none";
        hdr.innerHTML = `<span id="rg-title-${g}">${groupMeta[g].title}</span><span id="rg-cnt-${g}">${I18N.t("unitCount", 0)}</span>`;
        box.appendChild(hdr);
      }
      const body = document.createElement("div");
      body.className = "roster-group-body";
      body.id = `rg-body-${g}`;
      body.dataset.group = String(g);
      box.appendChild(body);
      groupBodies.set(g, body);
    }

    for (let idx = 0; idx < sorted.length; idx++) {
      const p = sorted[idx];
      const g = groupOf(p);
      const card = document.createElement("div");
      card.className = "p-card" +
        (p.team === "sus" ? " sus" : (p.team === "hostage" ? " hostage" : (p.role === "sniper" ? " swat-sniper" : (p.role === "ai_ally" ? " swat-ally" : (p.squad === "red" ? " swat-red" : "")))));
      card.id = `pcard-${p.id}`;
      card.dataset.group = String(g);
      card.dataset.roleRank = p.role === "player" ? "1" : "0";
      card.dataset.baseIdx = String(idx);
      card.innerHTML = `
        <div class="p-row">
          <span class="p-name"><span>${escAttr(p.callsign)}</span><span class="p-name-txt" title="${escAttr(I18N.localizeGameText(p.name))}">${escAttr(I18N.localizeGameText(p.name))}</span><span id="pbadges-${p.id}">${unitRoleBadgeHtml(p)}</span></span>
          <span class="p-row-right">
            <button class="p-track-btn" id="ptrack-${p.id}" type="button" title="${escAttr(I18N.t("trackTitle"))}">${I18N.t("track")}</button>
            <span class="p-floor" id="pfloor-${p.id}">#1</span>
            <span class="p-hp-val" id="phpval-${p.id}">${p.maxHp || 100} HP</span>
          </span>
        </div>
        <div class="p-wep-row">
          <span class="p-wep-name" id="peq-${p.id}">-</span>
          <span class="p-wep-ammo" id="pammo-${p.id}"></span>
        </div>
        <div class="p-status-row" id="pst-${p.id}"></div>
        ${renderLoadoutHtml(p.loadout, `ploadout-${p.id}`)}
        <div class="hp-bar"><div class="hp-fill" id="php-${p.id}" style="width:100%"></div></div>
      `;
      const trackBtn = card.querySelector(`#ptrack-${p.id}`);
      if (trackBtn) {
        trackBtn.onclick = (e) => {
          e.stopPropagation();
          if (state.trackingPlayerId === p.id) setTrackingPlayer(null);
          else setTrackingPlayer(p.id);
        };
      }
      card.onclick = () => {
        if (state.selectedPlayerId === p.id) {
          hideUnitInspector();
        } else {
          selectPlayer(p.id, { centerOnce: state.trackingPlayerId !== p.id });
        }
      };
      const parentBody = groupBodies.get(g) || box;
      parentBody.appendChild(card);
    }
    const specWrap = document.createElement("div");
    specWrap.className = "roster-spec-wrap";
    specWrap.id = "rosterSpecWrap";
    specWrap.style.display = "none";
    specWrap.innerHTML = `
      <div class="roster-group-hdr spec" id="rg-hdr-spec">
        <span id="rg-title-spec">${I18N.t("groupSpectator")}</span>
        <span id="rg-cnt-spec">${I18N.t("unitCount", 0)}</span>
      </div>
      <div class="roster-spec-list" id="rosterSpecList"></div>
    `;
    box.appendChild(specWrap);
    updateRosterHighlights();
  }

  function updateRosterHighlights() {
    if (!state.replay) return;
    for (const p of state.replay.players) {
      const card = $id(`pcard-${p.id}`);
      const isSel = state.selectedPlayerId === p.id;
      const isTrk = state.trackingPlayerId === p.id;
      if (card) {
        card.classList.toggle("selected", isSel && !isTrk);
        card.classList.toggle("followed", isTrk);
      }
      const btn = $id(`ptrack-${p.id}`);
      if (btn) {
        btn.classList.toggle("active", isTrk);
        btn.textContent = isTrk ? I18N.t("untrack") : I18N.t("track");
      }
    }
  }

  function interpolatePlayers(tMs, shoutRoeStates) {
    const rep = state.replay;
    if (!rep || !rep.unitTracks) return [];
    const absentSet = (shoutRoeStates && shoutRoeStates.absentPlayerUnits) ? shoutRoeStates.absentPlayerUnits : null;
    const out = [];
    for (const pMeta of rep.players) {
      if (absentSet && absentSet.has(pMeta.id)) continue;
      const tr = rep.unitTracks.get(pMeta.id);
      if (!tr || !tr.length) continue;
      if (tMs < tr[0].t - 250) continue;

      let lo = 0, hi = tr.length - 1;
      while (lo < hi) {
        const mid = (lo + hi) >> 1;
        if (tr[mid].t < tMs) lo = mid + 1; else hi = mid;
      }
      const idx1 = lo;
      const idx0 = Math.max(0, idx1 - 1);
      const s0 = tr[idx0], s1 = tr[idx1];
      const span = Math.max(1, s1.t - s0.t);
      // Do not wildly interpolate across long teleport/respawn jumps (> 3s or > 400 UU)
      const jumpDist = Math.hypot(s1.x - s0.x, s1.y - s0.y);
      const a = (idx0 === idx1 || span > 3500 || jumpDist > 400)
        ? (tMs >= s1.t ? 1 : 0)
        : Math.max(0, Math.min(1, (tMs - s0.t) / span));

      const x = s0.x + (s1.x - s0.x) * a;
      const y = s0.y + (s1.y - s0.y) * a;
      const z = s0.z + (s1.z - s0.z) * a;
      const cur = a < 0.99 ? s0 : s1;
      const isLive0 = Boolean(s0.alive && !s0.incap && !s0.arrested);
      const isLive1 = Boolean(s1.alive && !s1.incap && !s1.arrested);
      const isLiveUnit = Boolean(cur.alive && !cur.incap && !cur.arrested);
      const s0Lean = isLive0 ? (s0.lean || 0) : 0;
      const s1Lean = isLive1 ? (s1.lean || 0) : 0;
      const dyaw = ((s1.yaw - s0.yaw + 540) % 360) - 180;
      // Hold locked body yaw whenever s0 is big-leaning and s1 exits or switches lean side (a < 0.99),
      // including long stationary holds (>500ms), so the leaned-out body never drifts before retracting!
      const holdExitLeanBody = (s0Lean !== 0 && s1Lean !== s0Lean && a < 0.99 && idx0 !== idx1);
      const yaw = holdExitLeanBody ? ((s0.yaw + 360) % 360) : ((s0.yaw + dyaw * a + 360) % 360);
      let liveSquad = (pMeta.role === "sniper" || pMeta.role === "ai_ally")
        ? pMeta.squad
        : (pMeta.team === "swat"
            ? (cur.redSquad ? "red" : (rep.hasFrameRedFlag && rep.is_coop ? "blue" : (pMeta.squad || (rep.is_coop ? "blue" : ""))))
            : "");
      const sqOv = (shoutRoeStates && shoutRoeStates.squadOverrides) ? shoutRoeStates.squadOverrides.get(pMeta.id) : null;
      if (sqOv && sqOv.t >= cur.t && pMeta.team === "swat" && (pMeta.role === "player" || pMeta.role === "ai_officer")) {
        liveSquad = sqOv.squad;
      }
      const liveLeader = cur.leader || (pMeta.leader && !rep.hasFrameLeaderFlag);
      // Authoritative speed-independent motion state from SwatPawn::GetMovementAnimSet()
      // (bIsWalking / ShouldPlayWalkingAnimations / IsLowerBodyInjured / CanBeArrestedNow / HasTheItem).
      // For legacy demos without bits 1024/2048, infer using armor- & direction-aware AnimationSet speed midpoints.
      let isMoving = Boolean(cur.moving);
      let isRunning = Boolean(cur.running);
      if (!rep.hasFrameMotionFlags && cur.alive && !cur.incap && !cur.arrested && idx0 !== idx1 && span > 0 && span <= 2500 && jumpDist <= 400) {
        const dtS = span / 1000;
        const vx = (s1.x - s0.x) / dtS;
        const vy = (s1.y - s0.y) / dtS;
        const vz = Math.abs((s1.z - s0.z) / dtS);
        const estSpd = Math.hypot(vx, vy);
        isMoving = estSpd >= 10;
        if (isMoving && !cur.crouch && !cur.hasItem && (pMeta.role === "player" || cur.stunMask === 0)) {
          const armorStr = String((pMeta.loadout && pMeta.loadout.armor) || "").toLowerCase();
          const armorScale = armorStr.includes("heavy") ? 0.75
            : ((armorStr.includes("no armor") || armorStr === "none") ? 1.125 : 1.0);
          const rad = (yaw * Math.PI) / 180;
          const fwdSpd = vx * Math.cos(rad) + vy * Math.sin(rad);
          const sideSpd = Math.abs(-vx * Math.sin(rad) + vy * Math.cos(rad));
          // SwatPawnAnimationSets.ini: Std fwd Walk=100/Run=200, back Walk=50/Run=100, side Walk=50/Run=80, stairs Walk=50/Run=100
          const onStairs = vz >= 18;
          let runThresh;
          if (onStairs) {
            runThresh = 74 * armorScale;
          } else if (fwdSpd >= sideSpd * 0.7 && fwdSpd >= 0) {
            runThresh = 138 * armorScale;
          } else if (fwdSpd <= -sideSpd * 0.7) {
            runThresh = 74 * armorScale;
          } else {
            runThresh = 66 * armorScale;
          }
          isRunning = estSpd >= runThresh;
        } else {
          isRunning = false;
        }
      }
      const lean = isLiveUnit ? (cur.lean || 0) : 0;
      const tilt = isLiveUnit ? (cur.tilt || 0) : 0;
      const shoulderLook = isLiveUnit && Boolean(cur.shoulderLook);
      const s0HasDelta = isLive0 && Boolean(s0.shoulderLook || s0Lean !== 0);
      const s1HasDelta = isLive1 && Boolean(s1.shoulderLook || s1Lean !== 0);
      const curHasDelta = isLiveUnit && (shoulderLook || lean !== 0);
      const s0View = (s0.yaw + (s0HasDelta ? (s0.headDelta || 0) : 0) + 360) % 360;
      const s1View = (s1.yaw + (s1HasDelta ? (s1.headDelta || 0) : 0) + 360) % 360;
      let headDelta = curHasDelta ? (cur.headDelta || 0) : 0;
      let viewYaw = (yaw + headDelta + 360) % 360;
      if (idx0 !== idx1 && span <= 500) {
        if (s0HasDelta && s1HasDelta && s0Lean === s1Lean) {
          headDelta = (s0.headDelta || 0) + ((s1.headDelta || 0) - (s0.headDelta || 0)) * a;
          viewYaw = (yaw + headDelta + 360) % 360;
        } else if (s0HasDelta || s1HasDelta) {
          const dView = ((s1View - s0View + 540) % 360) - 180;
          viewYaw = (s0View + dView * a + 360) % 360;
          headDelta = curHasDelta ? (((viewYaw - yaw + 540) % 360) - 180) : 0;
        }
      }
      out.push({
        id: pMeta.id,
        name: pMeta.name,
        callsign: pMeta.callsign,
        role: pMeta.role,
        team: pMeta.team,
        squad: liveSquad,
        vip: pMeta.vip || cur.vip,
        leader: liveLeader,
        noReport: Boolean(pMeta.noReport),
        reported: Boolean(cur.reported),
        evacuated: Boolean(cur.evacuated),
        moving: isMoving,
        running: isRunning,
        hasItem: Boolean(cur.hasItem),
        limping: Boolean(cur.limping),
        lean,
        tilt,
        fallLean: isLiveUnit ? 0 : (cur.fallLean || 0),
        fallTilt: isLiveUnit ? 0 : (cur.fallTilt || 0),
        fallYaw: (typeof cur.fallYaw === "number") ? cur.fallYaw : yaw,
        shoulderLook,
        headDelta,
        viewYaw,
        maxHp: pMeta.maxHp || 100,
        threat: pMeta.threat || "",
        x, y, z, yaw,
        hp: cur.hp,
        alive: cur.alive,
        crouch: cur.crouch,
        arrested: cur.arrested,
        incap: cur.incap,
        beingArr: cur.beingArr,
        compliant: cur.compliant,
        stunMask: cur.stunMask,
        weapon: cur.weapon,
        ammo: cur.ammo || "",
        inv: cur.inv || null,
      });
    }
    return out;
  }

  function getDoorStatesAt(tMs) {
    const map = new Map();
    if (!state.replay) return map;
    // Seed initial per-round door states when recorded by server-recorder-dll
    const doorMetaById = new Map();
    if (Array.isArray(state.replay.doors)) {
      for (const d of state.replay.doors) {
        doorMetaById.set(d.id, d);
        const initOpen = Boolean(d.open);
        const initDir = Number(d.open_dir || 0);
        const initMag = initOpen ? ((typeof d.open_angle === "number" && d.open_angle > 1 && d.open_angle <= 130) ? Number(d.open_angle) : 84) : 0;
        const initSigned = initOpen ? (((initDir || 1) === 2 ? 1 : -1) * initMag) : 0;
        map.set(d.id, {
          open: initOpen,
          open_dir: initDir,
          partial: initOpen && initMag < 60,
          curAngleDeg: initSigned,
          animFromAngleDeg: initSigned,
          animDir: initDir || 1,
          animFromOpen: initOpen,
          animStartMs: -1,
          locked: Boolean(d.locked),
          wedged: Boolean(d.wedged),
          broken: Boolean(d.broken),
          brokenFixed: Boolean(d.broken_fixed),
          detached: Boolean(d.detached),
          c2: Boolean(d.c2),
          breachTime: -1,
          breachHasCone: false,
          hasInitial: true,
        });
      }
    }
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs) break;
      if (!ev.door) continue;
      let st = map.get(ev.door);
      if (!st) {
        st = { open: false, open_dir: 0, partial: false, curAngleDeg: 0, animFromAngleDeg: 0, animDir: 1, animFromOpen: false, animStartMs: -1, locked: false, wedged: false, broken: false, brokenFixed: false, detached: false, c2: false, breachTime: -1, breachHasCone: false, hasInitial: false };
        map.set(ev.door, st);
      }
      if (ev.type === "door_open") {
        const targetMag = (typeof ev.angle === "number" && ev.angle > 5 && ev.angle <= 130)
          ? Number(ev.angle)
          : (ev.text === "partial" ? 35 : 84);
        const targetDir = ev.open_dir || st.open_dir || 1;
        const targetSign = (targetDir === 2) ? 1 : -1;
        st.animFromOpen = st.open;
        st.animFromAngleDeg = st.curAngleDeg;
        st.open = true;
        st.open_dir = targetDir;
        st.partial = (targetMag < 60);
        st.curAngleDeg = targetSign * targetMag;
        st.animDir = st.open_dir;
        st.animStartMs = ev.t;
      } else if (ev.type === "door_close") {
        st.animFromOpen = st.open;
        st.animFromAngleDeg = st.curAngleDeg;
        st.open = false;
        st.open_dir = 0;
        st.partial = false;
        st.curAngleDeg = 0;
        st.animStartMs = ev.t;
      } else if (ev.type === "door_lock") { st.locked = true; }
      else if (ev.type === "door_unlock") { st.locked = false; }
      else if (ev.type === "door_wedge") { st.wedged = true; }
      else if (ev.type === "door_unwedge") { st.wedged = false; }
      else if (ev.type === "door_c2_plant") { st.c2 = true; st.c2X = ev.x; st.c2Y = ev.y; }
      else if (ev.type === "door_c2_remove") { st.c2 = false; }
      else if (ev.type === "door_breach") {
        st.broken = true;
        if (ev.text === "fixed") st.brokenFixed = true;
        st.locked = false;
        if (ev.text !== "lock_only" && !ev.keep_wedge) st.wedged = false;
        if (ev.gadget === "c2" || ev.text === "detached") st.c2 = false;
        st.breachTime = ev.t;
        st.breachHasCone = (ev.gadget === "c2" && ev.radius > 0 && ev.angle > 0);
        if (ev.text === "detached") {
          st.detached = true;
          st.brokenFixed = false;
          st.open = true;
          st.partial = false;
        } else if (ev.text === "lock_only") {
          // FRTE2 FRTEIsLockOnlyBreach (SuperShortSG) / non-swing shotgun lock break: door stays shut!
        } else if (ev.text !== "c2_reblast") {
          st.animFromOpen = st.open;
          st.animFromAngleDeg = st.curAngleDeg;
          st.open = true;
          let resolvedDir = ev.open_dir || st.open_dir || 0;
          if (!resolvedDir && ev.gadget === "c2" && typeof ev.yaw === "number") {
            const dm = doorMetaById.get(ev.door);
            if (dm) {
              const doorRad = (Number(dm.yaw || 0) / 65536) * Math.PI * 2;
              const blastRad = (Number(ev.yaw) * Math.PI) / 180;
              resolvedDir = Math.sin(blastRad - doorRad) >= 0 ? 2 : 1;
            }
          }
          st.open_dir = resolvedDir || 1;
          st.partial = false;
          st.curAngleDeg = (st.open_dir === 2 ? 1 : -1) * 84;
          st.animDir = st.open_dir;
          st.animStartMs = ev.t;
        }
      } else if (ev.type === "door_detach") {
        st.broken = true;
        st.brokenFixed = false;
        st.detached = true;
        st.open = true;
        st.partial = false;
        st.locked = false;
        if (!ev.keep_wedge) st.wedged = false;
        st.c2 = false;
        if (st.breachTime < 0) st.breachTime = ev.t;
        if (ev.gadget === "c2" && ev.radius > 0 && ev.angle > 0) st.breachHasCone = true;
      }
    }
    return map;
  }

  function interpolateMovers(tMs) {
    const out = new Map();
    const list = (state.replay && Array.isArray(state.replay.movers) && state.replay.movers.length)
      ? state.replay.movers
      : ((state.meta && Array.isArray(state.meta.movers)) ? state.meta.movers : []);
    if (!list.length) return out;
    const tracks = (state.replay && state.replay.moverTracks) ? state.replay.moverTracks : null;
    const openStartByMover = new Map();
    const mEvs = (state.replay && Array.isArray(state.replay.moverEvents)) ? state.replay.moverEvents : null;
    if (mEvs && mEvs.length) {
      for (let i = 0; i < mEvs.length; i++) {
        const ev = mEvs[i];
        if (ev.t > tMs) break;
        if (ev.type === "mover_open") openStartByMover.set(ev.target, ev.t);
        else openStartByMover.delete(ev.target);
      }
    }
    const lerpAngleDeg = (aDeg, bDeg, u) => {
      let d = ((bDeg - aDeg) % 360 + 540) % 360 - 180;
      return aDeg + d * u;
    };
    for (const m of list) {
      const tr = tracks ? tracks.get(m.id) : null;
      const openStartMs = openStartByMover.has(m.id) ? openStartByMover.get(m.id) : -1;
      if (!tr || !tr.length) {
        out.set(m.id, {
          cx: Number(m.x || 0),
          cy: Number(m.y || 0),
          zMin: Number(typeof m.z_min === "number" ? m.z_min : (m.z || 0)),
          zMax: Number(typeof m.z_max === "number" ? m.z_max : ((m.z || 0) + (m.h || 96))),
          yaw: Number(m.yaw || 0),
          w: Math.max(4, Number(m.w || 64)),
          d: Math.max(2, Number(m.d || 16)),
          key: Number(m.key || 0),
          interp: false,
          dz: 0,
          open: Number(m.key || 0) > 0,
          hidden: false,
          openStartMs,
        });
        continue;
      }
      if (tMs <= tr[0].t) {
        const s0 = tr[0];
        out.set(m.id, { ...s0, interp: false, dz: 0, openStartMs });
        continue;
      }
      const last = tr[tr.length - 1];
      if (tMs >= last.t) {
        const prev = tr.length >= 2 ? tr[tr.length - 2] : last;
        const tailInterp = Boolean(last.interp && (tMs - last.t) <= 120);
        out.set(m.id, { ...last, interp: tailInterp, dz: tailInterp ? (last.zMin - prev.zMin) : 0, openStartMs });
        continue;
      }
      let lo = 0, hi = tr.length - 1;
      while (lo + 1 < hi) {
        const mid = (lo + hi) >> 1;
        if (tr[mid].t <= tMs) lo = mid; else hi = mid;
      }
      const a = tr[lo], b = tr[hi];
      const dt = b.t - a.t;
      if (dt > 600 || dt <= 0) {
        out.set(m.id, { ...a, interp: false, dz: 0, openStartMs });
      } else {
        const u = Math.max(0, Math.min(1, (tMs - a.t) / dt));
        out.set(m.id, {
          cx: a.cx + (b.cx - a.cx) * u,
          cy: a.cy + (b.cy - a.cy) * u,
          zMin: a.zMin + (b.zMin - a.zMin) * u,
          zMax: a.zMax + (b.zMax - a.zMax) * u,
          yaw: lerpAngleDeg(a.yaw, b.yaw, u),
          w: a.w + (b.w - a.w) * u,
          d: a.d + (b.d - a.d) * u,
          key: u < 0.5 ? a.key : b.key,
          interp: Boolean(a.interp || b.interp),
          dz: b.zMin - a.zMin,
          open: u < 0.5 ? a.open : b.open,
          hidden: u < 0.5 ? a.hidden : b.hidden,
          openStartMs,
        });
      }
    }
    return out;
  }

  // Engine-verified trap attachment classifier (SWATDoorAnimation.ukx / SWATdoubleDoorAnimations.ukx):
  // - "leaf":  attached to rotating DoorHinge/DoorHingeL/DoorHingeR (FragTrap, BoomTrap, C2ChargeLeft/Right, BoobyTrapLeft/Right)
  // - "frame": attached to static DoorParent doorframe bone (BoobyTrapTriggerLeft/Right, DoorWedge, DoorParent)
  // - "world": standalone world-placed bomb/trap (BoobyTrap_Claymore, BoobyTrap_Nuke, BoobyTrap_World/BoobyTrap_Bomb, BombBase)
  function inferTrapAttachMode(tr, door) {
    if (!tr) return "world";
    if (tr.attach === "leaf" || tr.attach === "frame" || tr.attach === "world") return tr.attach;
    if (tr.is_bomb || !tr.door || !door) return "world";
    if (tr.kind === "claymore" || tr.kind === "nuke") return "world";
    const sock = String(tr.socket || "");
    if (sock) {
      if (/trigger|parent|wedge|picklock|optiwand|open|knob|towardsclose|awayclose/i.test(sock)) return "frame";
      if (/fragtrap|boomtrap|c2charge|boobytrapleft|boobytrapright|doorhinge|signleft|signright|breachaim/i.test(sock)) return "leaf";
    }
    const lbl = String(tr.label || "");
    if (/boobytrap_bomb(?!_door)/i.test(lbl)) return "world";
    const rad = (Number(door.yaw || 0) / 65536) * Math.PI * 2;
    const ux = Math.cos(rad), uy = Math.sin(rad);
    const isDbl = Boolean(door.dbl) || (Array.isArray(door.models) && door.models.length >= 2);
    const rawW = Number(door.w || 0);
    const hw = ((rawW >= 40 && rawW <= 150) ? rawW : (isDbl ? 120 : 78)) * 0.5;
    const dx = Number(tr.x || 0) - Number(door.x || 0);
    const dy = Number(tr.y || 0) - Number(door.y || 0);
    const along = dx * ux + dy * uy;
    const perp = -dx * uy + dy * ux;
    if (Math.abs(along) > hw + 20 || Math.abs(perp) > 26) return "world";
    return "leaf";
  }

  function computeDoorLeafGeomAt(d, cur, tMs) {
    const rad = (Number(d.yaw || 0) / 65536) * Math.PI * 2;
    const models = Array.isArray(d.models) ? d.models : [];
    const isDbl = Boolean(d.dbl) || models.length >= 2;
    const rawW = Number(d.w || 0);
    const drawW = (rawW >= 40 && rawW <= 150) ? rawW : (isDbl ? 120 : 78);
    const hw = drawW * 0.5;
    const ux = Math.cos(rad), uy = Math.sin(rad);
    const x0W = d.x - ux * hw, y0W = d.y - uy * hw;
    const x1W = d.x + ux * hw, y1W = d.y + uy * hw;

    const easeOut = (u) => 1 - Math.pow(1 - u, 3);
    const initMagDeg = d.open ? ((typeof d.open_angle === "number" && d.open_angle > 1 && d.open_angle <= 130) ? Number(d.open_angle) : 84) : 0;
    const initDirSign = (Number(d.open_dir || 1) === 2) ? 1 : -1;
    const initSignedDeg = d.open ? (initDirSign * initMagDeg) : 0;

    const targetSignedDeg = (typeof cur.curAngleDeg === "number")
      ? cur.curAngleDeg
      : (cur.open ? (((cur.open_dir || cur.animDir || 1) === 2 ? 1 : -1) * 84) : 0);
    const fromSignedDeg = (typeof cur.animFromAngleDeg === "number")
      ? cur.animFromAngleDeg
      : (cur.animFromOpen ? (((cur.animDir || cur.open_dir || 1) === 2 ? 1 : -1) * 84) : 0);

    let curSignedDeg = targetSignedDeg;
    if (cur.animStartMs >= 0) {
      const deltaDeg = Math.abs(targetSignedDeg - fromSignedDeg);
      const animDurMs = (deltaDeg > 1 && deltaDeg <= 50) ? 420 : 650;
      const dtAnim = tMs - cur.animStartMs;
      if (dtAnim >= 0 && dtAnim < animDurMs) {
        curSignedDeg = fromSignedDeg + (targetSignedDeg - fromSignedDeg) * easeOut(dtAnim / animDurMs);
      }
    }
    const swingFrac = Math.min(1.0, Math.abs(curSignedDeg) / 84.0);
    const curSignedRad = curSignedDeg * Math.PI / 180;
    const initSignedRad = initSignedDeg * Math.PI / 180;

    const leaves = [];
    if (isDbl) {
      const sw0 = curSignedRad;
      const sw1 = -curSignedRad;
      const initSw0 = initSignedRad;
      const initSw1 = -initSignedRad;
      leaves.push({ hxW: x0W, hyW: y0W, closedAng: rad, initAng: rad + initSw0, curAng: rad + sw0, sw: sw0, lenW: hw });
      leaves.push({ hxW: x1W, hyW: y1W, closedAng: rad + Math.PI, initAng: rad + Math.PI + initSw1, curAng: rad + Math.PI + sw1, sw: sw1, lenW: hw });
    } else {
      const m0 = models[0] || null;
      let useP1 = false;
      if (m0) {
        const dd0 = Math.hypot(m0.x - x0W, m0.y - y0W);
        const dd1 = Math.hypot(m0.x - x1W, m0.y - y1W);
        useP1 = Math.abs(dd0 - dd1) > 6 ? (dd1 < dd0) : (m0.side === "R");
      }
      const hxW = useP1 ? x1W : x0W, hyW = useP1 ? y1W : y0W;
      const closedAng = useP1 ? (rad + Math.PI) : rad;
      const sw = useP1 ? -curSignedRad : curSignedRad;
      const initSw = useP1 ? -initSignedRad : initSignedRad;
      leaves.push({ hxW, hyW, closedAng, initAng: closedAng + initSw, curAng: closedAng + sw, sw, lenW: drawW, useP1 });
    }
    return { d, cur, rad, ux, uy, drawW, hw, isDbl, swingFrac, detached: Boolean(cur.detached), leaves };
  }

  function transformTrapOnDoorLeaf(tr, geom) {
    if (!geom || !geom.leaves || !geom.leaves.length) return { x: tr.x, y: tr.y, angle: 0 };
    let leaf = geom.leaves[0];
    if (geom.leaves.length >= 2) {
      if (Number(tr.leaf || 0) === 1) {
        leaf = geom.leaves[1];
      } else if (typeof tr.leaf === "undefined") {
        // Legacy double-door fallback: pick whichever leaf midpoint is closer to the trap's initial position
        const l0 = geom.leaves[0], l1 = geom.leaves[1];
        const m0x = l0.hxW + Math.cos(l0.initAng) * l0.lenW * 0.5, m0y = l0.hyW + Math.sin(l0.initAng) * l0.lenW * 0.5;
        const m1x = l1.hxW + Math.cos(l1.initAng) * l1.lenW * 0.5, m1y = l1.hyW + Math.sin(l1.initAng) * l1.lenW * 0.5;
        if (Math.hypot(tr.x - m1x, tr.y - m1y) < Math.hypot(tr.x - m0x, tr.y - m0y)) leaf = l1;
      }
    }
    const dx0 = Number(tr.x || 0) - leaf.hxW;
    const dy0 = Number(tr.y || 0) - leaf.hyW;
    const ca0 = Math.cos(leaf.initAng), sa0 = Math.sin(leaf.initAng);
    const along = dx0 * ca0 + dy0 * sa0;
    const perp = -dx0 * sa0 + dy0 * ca0;
    const ca1 = Math.cos(leaf.curAng), sa1 = Math.sin(leaf.curAng);
    return {
      x: leaf.hxW + ca1 * along - sa1 * perp,
      y: leaf.hyW + sa1 * along + ca1 * perp,
      angle: leaf.curAng,
    };
  }

  function getTrapAndZoneStatesAt(tMs) {
    const traps = new Map();
    const zones = new Map();
    const props = new Map();
    if (!state.replay) return { traps, zones, props };
    const doorById = new Map();
    for (const d of state.replay.doors || []) doorById.set(d.id, d);
    for (const pr of state.replay.props || []) {
      props.set(pr.id, {
        ...pr,
        exploded: false,
        explodeTime: -1,
      });
    }
    for (const tr of state.replay.traps || []) {
      traps.set(tr.id, {
        ...tr,
        active: Boolean(tr.active),
        tripped: false,
        disarmed: false,
        hasLaser: Boolean(tr.laser_armed),
        laserArmed: Boolean(tr.laser_armed),
        hiddenBase: Boolean(tr.hidden_base),
        laserDisTime: -1,
        trigTime: -1,
        trigX: Number(tr.x || 0),
        trigY: Number(tr.y || 0),
        tkStartMs: -1,
        tkDurMs: Math.max(1000, Number(tr.qualify_sec || 4) * 1000),
      });
    }
    const allTraps = state.replay.traps || [];
    const zoneEventIds = new Set();
    for (const ev of state.replay.events || []) {
      if ((ev.type === "zone_disable" || (ev.type === "trap_trigger" && ev.gadget === "zone")) && ev.target) {
        zoneEventIds.add(ev.target);
      }
    }
    // Only CO-OP missions can have functional proximity TriggerVolumes (Claymore trigger zones verified via
    // Scripting.Script -> ActionMoveDoor -> BoobyTrap_Claymore; NEVER story/objective-reveal TriggerVolumes like
    // SP-City_Hall's TriggerVolume0 / SP-Hotel's BombTV/RadioTV/SurveillanceTV, and NEVER BoobyTrap_Nuke!).
    if (state.replay.is_coop) {
      for (const z of state.replay.zones || []) {
        const lbl = String(z.label || "").toLowerCase();
        const linkedObj = z.trap ? traps.get(z.trap) : null;
        // Filter out legacy false SP-City_Hall TriggerVolume0 (hidden objective reveal mistakenly tagged as laser->nuke)
        if (z.kind === "laser" && (!linkedObj || linkedObj.kind === "nuke") && !/laser|infrared/.test(lbl)) {
          continue;
        }
        const namedHazard = /claymore|tripwire|hazard/.test(lbl);
        let linkedTrap = z.trap || "";
        let zoneKind = (z.kind === "claymore" || z.kind === "trap_zone") ? z.kind : (lbl.includes("claymore") ? "claymore" : "trap_zone");
        let matched = Boolean(namedHazard || z.kind === "claymore" || z.kind === "trap_zone" || (linkedObj && linkedObj.kind === "claymore"));
        let bestDxy = Infinity;
        for (const tr of allTraps) {
          if (!tr.active) continue;
          if (tr.kind !== "claymore") continue;
          if (Math.abs((tr.z || 0) - (z.z || 0)) > 120) continue;
          const dx = Math.max(0, Math.abs((tr.x || 0) - (z.x || 0)) - (z.rx || 0));
          const dy = Math.max(0, Math.abs((tr.y || 0) - (z.y || 0)) - (z.ry || 0));
          const dxy = Math.hypot(dx, dy);
          if (dxy <= 140 && dxy < bestDxy) {
            bestDxy = dxy;
            matched = true;
            if (!linkedTrap) linkedTrap = tr.id;
            zoneKind = "claymore";
          }
        }
        if (!matched && !zoneEventIds.has(z.id)) continue;
        zones.set(z.id, {
          ...z,
          zoneKind,
          linkedTrap,
          active: Boolean(z.active),
          triggered: Boolean(z.triggered),
          trigTime: -1,
          disTime: -1,
        });
      }
    }
    const disableLinkedZones = (trapId, tEv) => {
      if (!trapId) return;
      for (const zs of zones.values()) {
        if (zs.linkedTrap === trapId && zs.active) {
          zs.active = false;
          zs.disTime = tEv;
        }
      }
    };
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs) break;
      if ((ev.type === "toolkit_start" || ev.type === "action_start") && ev.target && traps.has(ev.target)) {
        const st = traps.get(ev.target);
        st.tkStartMs = ev.t;
        if (ev.duration > 0) st.tkDurMs = ev.duration * 1000;
      } else if ((ev.type === "toolkit_stop" || ev.type === "action_end") && ev.target && traps.has(ev.target)) {
        traps.get(ev.target).tkStartMs = -1;
      } else if ((ev.type === "trap_disarm" || ev.type === "bomb_defused") && ev.target && traps.has(ev.target)) {
        const st = traps.get(ev.target);
        st.active = false;
        st.disarmed = true;
        st.tkStartMs = -1;
        disableLinkedZones(ev.target, ev.t);
      } else if (ev.type === "trap_trigger") {
        if (ev.target && traps.has(ev.target)) {
          const st = traps.get(ev.target);
          st.active = false;
          st.tripped = true;
          st.trigTime = ev.t;
          st.tkStartMs = -1;
          const dObj = st.door ? doorById.get(st.door) : null;
          const aMode = inferTrapAttachMode(st, dObj);
          const hasEvPos = (typeof ev.x === "number" && typeof ev.y === "number");
          const isLegacyDoorCenter = (!st.attach && aMode === "leaf" && dObj && hasEvPos &&
            Math.hypot(ev.x - Number(dObj.x || 0), ev.y - Number(dObj.y || 0)) <= 2.0);
          if (isLegacyDoorCenter) {
            const dsAtTrig = getDoorStatesAt(ev.t).get(st.door);
            const curAtTrig = dsAtTrig || { open: Boolean(dObj.open), open_dir: Number(dObj.open_dir || 0), animDir: Number(dObj.open_dir || 1), animFromOpen: Boolean(dObj.open), animStartMs: -1, detached: Boolean(dObj.detached) };
            const posAtTrig = transformTrapOnDoorLeaf(st, computeDoorLeafGeomAt(dObj, curAtTrig, ev.t));
            st.trigX = posAtTrig.x;
            st.trigY = posAtTrig.y;
          } else if (hasEvPos) {
            st.trigX = ev.x;
            st.trigY = ev.y;
          }
          disableLinkedZones(ev.target, ev.t);
        }
        if (ev.target && zones.has(ev.target)) {
          const zs = zones.get(ev.target);
          zs.triggered = true;
          zs.trigTime = ev.t;
        }
      } else if (ev.type === "laser_disable" && ev.target && traps.has(ev.target)) {
        const st = traps.get(ev.target);
        st.hasLaser = true;
        st.laserArmed = false;
        st.laserDisTime = ev.t;
      } else if (ev.type === "zone_disable" && ev.target && zones.has(ev.target)) {
        const zs = zones.get(ev.target);
        zs.active = false;
        zs.disTime = ev.t;
      } else if (ev.type === "prop_explode" && ev.target && props.has(ev.target)) {
        const ps = props.get(ev.target);
        ps.exploded = true;
        ps.explodeTime = ev.t;
        if (typeof ev.x === "number" && typeof ev.y === "number") {
          ps.x = ev.x; ps.y = ev.y; ps.z = ev.z;
        }
      }
    }
    return { traps, zones, props };
  }

  function actionStyleInfo(kind) { return I18N.actionStyle(kind); }

  function getActiveActionsAt(tMs) {
    const acts = new Map();
    if (!state.replay) return acts;
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs) break;
      if (ev.type === "action_start" && ev.actor) {
        let kind = ev.gadget || "interact";
        if ((kind === "interact" || kind === "heal") && isHealEquipName(ev.weapon)) {
          kind = (ev.target && ev.target !== ev.actor) ? "heal_other" : "heal_self";
        }
        acts.set(ev.actor, {
          actor: ev.actor,
          kind,
          door: ev.door || "",
          target: ev.target || "",
          startMs: ev.t,
          durMs: Math.max(350, (ev.duration > 0 ? ev.duration : 3.0) * 1000),
          tx: ev.tx,
          ty: ev.ty,
          tz: ev.tz,
          endMs: -1,
          status: "active",
        });
      } else if (ev.type === "action_end" && ev.actor) {
        const cur = acts.get(ev.actor);
        if (cur && cur.status === "active") {
          cur.endMs = ev.t;
          const elapsed = ev.t - cur.startMs;
          const premature = (cur.durMs >= 800 && elapsed < cur.durMs * 0.72);
          cur.status = (ev.text === "interrupted" || premature) ? "interrupted" : "done";
        }
      } else if (ev.type === "toolkit_start" && ev.actor) {
        const prevAct = acts.get(ev.actor);
        if (!prevAct || prevAct.status !== "active") {
          acts.set(ev.actor, {
            actor: ev.actor,
            kind: ev.gadget === "bomb" ? "bomb_defuse" : "trap_disarm",
            door: ev.door || "",
            target: ev.target || "",
            startMs: ev.t,
            durMs: Math.max(500, (ev.duration > 0 ? ev.duration : 4.0) * 1000),
            tx: ev.x,
            ty: ev.y,
            tz: ev.z,
            endMs: -1,
            status: "active",
          });
        }
      } else if ((ev.type === "toolkit_stop" || ev.type === "bomb_defused" || ev.type === "trap_disarm") && ev.actor) {
        const cur = acts.get(ev.actor);
        if (cur && cur.status === "active") {
          cur.endMs = ev.t;
          cur.status = (ev.type === "toolkit_stop") ? "interrupted" : "done";
        }
      }
    }
    return acts;
  }

  let lastObjHudKey = "";
  function updateObjectivesHud(tMs) {
    const hud = $id("objHud");
    const listEl = $id("objList");
    const progEl = $id("objProgress");
    if (!hud || !listEl || !progEl) return;
    if (!state.replay || !Array.isArray(state.replay.objectives) || !state.replay.objectives.length) {
      if (lastObjHudKey !== "") {
        hud.classList.remove("show");
        lastObjHudKey = "";
      }
      return;
    }
    const objs = new Map();
    for (const o of state.replay.objectives) {
      objs.set(o.idx, {
        idx: o.idx,
        name: o.name || "",
        status: Number(o.status || 0),
        hidden: Boolean(o.hidden),
        timed: Boolean(o.timed),
        timerStartMs: 0,
        timerInitSec: Number(o.time_sec || 0),
      });
    }
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs) break;
      if (ev.type !== "objective_update" || ev.obj_idx < 0) continue;
      let o = objs.get(ev.obj_idx);
      if (!o) {
        o = { idx: ev.obj_idx, name: ev.text || "", status: 0, hidden: false, timed: false, timerStartMs: ev.t, timerInitSec: 0 };
        objs.set(ev.obj_idx, o);
      }
      if (ev.text) o.name = ev.text;
      if (ev.obj_state === 3) {
        o.hidden = false;
      } else if (ev.obj_state >= 0 && ev.obj_state <= 2) {
        o.status = ev.obj_state;
        if (ev.obj_state > 0) o.hidden = false;
      }
      if (ev.duration > 0) {
        o.timed = true;
        o.timerStartMs = ev.t;
        o.timerInitSec = Math.round(ev.duration);
      }
    }
    const vis = [...objs.values()].filter(o => !o.hidden && o.name).sort((a, b) => a.idx - b.idx);
    if (!vis.length) {
      if (lastObjHudKey !== "") { hud.classList.remove("show"); lastObjHudKey = ""; }
      return;
    }
    let doneCnt = 0;
    const rows = vis.map(o => {
      if (o.status === 1) doneCnt++;
      let remSec = -1;
      if (o.timed && o.status === 0 && o.timerInitSec > 0) {
        remSec = Math.max(0, Math.ceil(o.timerInitSec - (tMs - o.timerStartMs) / 1000));
      }
      return { idx: o.idx, name: o.name, status: o.status, remSec };
    });
    const key = `${doneCnt}/${vis.length}|` + rows.map(r => `${r.idx}:${r.status}:${r.remSec}`).join(",");
    if (key === lastObjHudKey) return;
    lastObjHudKey = key;
    hud.classList.add("show");
    progEl.textContent = `${doneCnt}/${vis.length}`;
    // Surface the most urgent active countdown timer in the header badge so collapsing never hides bomb timers
    const hdrTimerEl = $id("objHdrTimer");
    if (hdrTimerEl) {
      let minRem = Infinity;
      for (const r of rows) {
        if (r.remSec >= 0 && r.remSec < minRem) minRem = r.remSec;
      }
      if (Number.isFinite(minRem)) {
        const mm = String(Math.floor(minRem / 60)).padStart(2, "0");
        const ss = String(minRem % 60).padStart(2, "0");
        hdrTimerEl.textContent = `${mm}:${ss}`;
        hdrTimerEl.classList.add("show");
      } else {
        hdrTimerEl.textContent = "";
        hdrTimerEl.classList.remove("show");
      }
    }
    listEl.innerHTML = rows.map(r => {
      const cls = r.status === 1 ? "done" : (r.status === 2 ? "fail" : "");
      const ico = r.status === 1 ? "☑" : (r.status === 2 ? "✖" : "☐");
      let timerHtml = "";
      if (r.remSec >= 0) {
        const mm = String(Math.floor(r.remSec / 60)).padStart(2, "0");
        const ss = String(r.remSec % 60).padStart(2, "0");
        timerHtml = `<span class="obj-timer">${mm}:${ss}</span>`;
      }
      return `<div class="obj-row ${cls}"><span class="obj-ico">${ico}</span><span>${escAttr(r.name)}</span>${timerHtml}</div>`;
    }).join("");
  }

  function getBriefcaseStateAt(tMs, players) {
    if (!state.replay) return null;
    const initPoi = (state.replay.pois || []).find(p => p.kind === "briefcase");
    let st = initPoi ? { x: Number(initPoi.x || 0), y: Number(initPoi.y || 0), z: Number(initPoi.z || 0), holder: "", extracted: false } : null;
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs) break;
      if (ev.type === "briefcase_pickup") {
        if (!st) st = { x: ev.x, y: ev.y, z: ev.z, holder: "", extracted: false };
        st.holder = ev.actor || "";
        if (typeof ev.x === "number" && typeof ev.y === "number") { st.x = ev.x; st.y = ev.y; st.z = ev.z; }
      } else if (ev.type === "briefcase_drop") {
        if (!st) st = { x: ev.x, y: ev.y, z: ev.z, holder: "", extracted: false };
        st.holder = "";
        st.x = ev.x; st.y = ev.y; st.z = ev.z;
      } else if (ev.type === "briefcase_move") {
        if (!st) st = { x: ev.x, y: ev.y, z: ev.z, holder: "", extracted: false };
        st.x = ev.x; st.y = ev.y; st.z = ev.z;
      } else if (ev.type === "briefcase_goal") {
        if (!st) st = { x: ev.x, y: ev.y, z: ev.z, holder: "", extracted: true };
        st.extracted = true;
      }
    }
    // Cross-sync with live frame bit 4096 (hasItem) so carrier display is always frame-exact
    if (Array.isArray(players)) {
      const liveCarrier = players.find(p => p.hasItem);
      if (liveCarrier) {
        if (!st) st = { x: liveCarrier.x, y: liveCarrier.y, z: liveCarrier.z, holder: liveCarrier.id, extracted: false };
        else { st.holder = liveCarrier.id; st.x = liveCarrier.x; st.y = liveCarrier.y; st.z = liveCarrier.z; }
      } else if (st && st.holder) {
        const hp = players.find(p => p.id === st.holder);
        if (hp && !hp.alive) st.holder = "";
        else if (hp) { st.x = hp.x; st.y = hp.y; st.z = hp.z; }
      }
    }
    return st;
  }

  // Track active hand-throw states (windup + release) vs launcher fire (GL / RPG) vs suicide vest detonation per unit
  function getThrowAndLaunchStatesAt(tMs) {
    const map = new Map();
    if (!state.replay) return map;
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs + 200) break;
      if (!ev.actor) continue;
      if (ev.type === "suicide_trigger") {
        if (tMs >= ev.t - 120 && tMs <= ev.t + 1250) {
          map.set(ev.actor, { mode: "detonate", gadget: "suicide_vest", startMs: ev.t });
        } else {
          const cur = map.get(ev.actor);
          if (cur && cur.mode === "windup") map.delete(ev.actor);
        }
      } else if (ev.type === "gl_fire" || ev.type === "rpg_fire") {
        if (tMs >= ev.t - 80 && tMs <= ev.t + 1050) {
          map.set(ev.actor, { mode: "launch", gadget: ev.type === "rpg_fire" ? "rpg" : "gl", startMs: ev.t });
        } else {
          const cur = map.get(ev.actor);
          if (cur && cur.mode === "windup") map.delete(ev.actor);
        }
      } else if (ev.type === "throw_windup" && ev.t <= tMs) {
        const cur = map.get(ev.actor);
        if (!cur || (cur.mode !== "detonate" && cur.mode !== "launch")) {
          map.set(ev.actor, { mode: "windup", gadget: ev.gadget || "flash", startMs: ev.t });
        }
      } else if (ev.type === "throw_windup_end" && ev.t <= tMs) {
        const cur = map.get(ev.actor);
        if (cur && cur.mode === "windup") map.delete(ev.actor);
      } else if (ev.type === "throw_release") {
        if (tMs >= ev.t && tMs <= ev.t + 950) {
          const cur = map.get(ev.actor);
          if (!cur || (cur.mode !== "detonate" && cur.mode !== "launch")) {
            map.set(ev.actor, { mode: "throw", gadget: ev.gadget || "flash", startMs: ev.t });
          }
        }
      } else if (ev.type === "gadget_throw") {
        const g = ev.gadget || "flash";
        if (g === "suicide_vest") {
          if (tMs >= ev.t - 120 && tMs <= ev.t + 1250) {
            map.set(ev.actor, { mode: "detonate", gadget: "suicide_vest", startMs: ev.t });
          }
        } else if (g === "rpg" || g === "gl" || g === "baton") {
          if (tMs >= ev.t - 100 && tMs <= ev.t + 1050) {
            map.set(ev.actor, { mode: "launch", gadget: g === "rpg" ? "rpg" : "gl", startMs: ev.t });
          }
        } else if (tMs >= ev.t - 120 && tMs <= ev.t + 1150) {
          const cur = map.get(ev.actor);
          if (!cur || ((cur.mode !== "detonate" && cur.mode !== "launch") || Math.abs(ev.t - cur.startMs) > 450)) {
            map.set(ev.actor, { mode: "throw", gadget: g, startMs: ev.t });
          }
        }
      }
    }
    // Expire stale windups older than 6s (e.g. if unit died/interrupted without end event)
    for (const [uid, st] of map.entries()) {
      if (st.mode === "windup" && (tMs - st.startMs) > 6000) map.delete(uid);
    }
    return map;
  }

  // Track active CO-OP officer compliance shouts (1150ms), live ROE violation callouts (2800ms),
  // per-unit cumulative ROE counts, dynamic equipment reclaim / teammate transfer callouts (2600ms),
  // mid-round team switch callouts (3200ms) + superseded old-team sidebar markers,
  // and dynamic server presence (player_join / player_leave) synchronized with timeline scrubbing
  function getShoutAndRoeStatesAt(tMs) {
    const shouts = new Map();
    const roes = new Map();
    const roeCounts = new Map();
    const itemNotes = new Map();
    const revolts = new Map();
    const surrenders = new Map();
    const teamSwitches = new Map();
    const switchedOutUnits = new Map();
    const supersededUnits = new Map();
    const squadOverrides = new Map();
    const leftUnits = new Map();
    const joinNotes = new Map();
    const leaveNotes = [];
    const activeSpectators = new Map();
    const spectatingUnits = new Set();
    const specNotes = [];
    const absentPlayerUnits = new Set();
    let totalRoe = 0;
    if (!state.replay) {
      return { shouts, roes, roeCounts, totalRoe, itemNotes, revolts, surrenders, teamSwitches, switchedOutUnits, supersededUnits, squadOverrides, leftUnits, joinNotes, leaveNotes, activeSpectators, spectatingUnits, specNotes, absentPlayerUnits };
    }
    const chainMap = state.replay.playerChainMap || new Map();
    const findNextAliveMs = (uid, afterMs) => {
      const tr = state.replay.unitTracks ? state.replay.unitTracks.get(uid) : null;
      if (!tr || !tr.length) return -1;
      for (let i = 0; i < tr.length; i++) {
        if (tr[i].t >= afterMs - 120 && tr[i].alive && !tr[i].incap) return tr[i].t;
      }
      return -1;
    };
    for (const ev of state.replay.events || []) {
      if (ev.t > tMs) break;
      if (!ev.actor && !ev.target) continue;
      if (ev.type === "shout") {
        if (ev.actor && tMs - ev.t <= 1150) {
          shouts.set(ev.actor, {
            startMs: ev.t,
            gadget: ev.gadget || "comply",
            target: ev.target || "",
            yaw: typeof ev.yaw === "number" ? ev.yaw : null,
          });
        }
      } else if (ev.type === "roe_violation") {
        if (!ev.actor) continue;
        totalRoe++;
        roeCounts.set(ev.actor, (roeCounts.get(ev.actor) || 0) + 1);
        if (tMs - ev.t <= 2800) {
          roes.set(ev.actor, {
            startMs: ev.t,
            code: ev.gadget || "uof",
            isMelee: ev.text === "melee",
            target: ev.target || "",
            weapon: ev.weapon || "",
            tx: ev.tx, ty: ev.ty, tz: ev.tz,
          });
        }
      } else if (ev.type === "surrender") {
        if (ev.actor && ev.gadget !== "hostage" && tMs - ev.t <= 2200) {
          surrenders.set(ev.actor, {
            startMs: ev.t,
            kind: ev.gadget || "suspect",
          });
        }
      } else if (ev.type === "revolt") {
        if (ev.actor && tMs - ev.t <= 3800) {
          surrenders.delete(ev.actor);
          revolts.set(ev.actor, {
            startMs: ev.t,
            kind: ev.gadget || "revolt",
            weapon: ev.weapon || "",
          });
        }
      } else if (ev.type === "item_reclaim") {
        if (ev.actor && tMs - ev.t <= 2600) {
          itemNotes.set(ev.actor, {
            startMs: ev.t,
            kind: "reclaim",
            item: transferItemLabelCn(ev.weapon, ev.gadget || "wedge"),
            door: ev.door || "",
          });
        }
      } else if (ev.type === "item_give") {
        if (tMs - ev.t <= 2600) {
          const itNm = transferItemLabelCn(ev.weapon, ev.gadget);
          if (ev.actor) {
            itemNotes.set(ev.actor, {
              startMs: ev.t,
              kind: "give",
              item: itNm,
              peer: ev.target || "",
              tx: ev.tx, ty: ev.ty, tz: ev.tz,
            });
          }
          if (ev.target) {
            itemNotes.set(ev.target, {
              startMs: ev.t,
              kind: "receive",
              item: itNm,
              peer: ev.actor || "",
              tx: ev.x, ty: ev.y, tz: ev.z,
            });
          }
        }
      } else if (ev.type === "team_switch") {
        // CO-OP in-place Blue <-> Red squad switch (works both alive and while dead!)
        if (ev.actor && (!ev.target || ev.target === ev.actor) && (ev.gadget === "red" || ev.gadget === "blue")) {
          squadOverrides.set(ev.actor, { squad: ev.gadget, t: ev.t });
        }
        let respawnStart = Infinity;
        if (ev.target && ev.target !== ev.actor) {
          const nextAlive = findNextAliveMs(ev.target, ev.t);
          if (nextAlive >= 0) {
            respawnStart = Math.max(ev.t, nextAlive);
          } else {
            const firstMap = state.replay.unitFirstAppearMs;
            const firstT = (firstMap && firstMap.has(ev.target)) ? firstMap.get(ev.target) : -1;
            if (firstT >= ev.t - 150) respawnStart = Math.max(ev.t, firstT);
          }
        } else {
          respawnStart = ev.t;
        }
        if (ev.actor && ev.target === ev.actor && (ev.gadget === "swat" || ev.gadget === "sus")) {
          // Player switched back to this unit's original team while dead (before spawning an opposing-team Pawn):
          // immediately clear the pending [已换边] badge so consecutive PVP dead-wait switches stay accurate!
          const actorMeta = state.replay.playerMap ? state.replay.playerMap.get(ev.actor) : null;
          if (!actorMeta || actorMeta.team === ev.gadget) {
            switchedOutUnits.delete(ev.actor);
          }
        } else if (ev.actor && ev.target !== ev.actor) {
          // If player switched while dead (target empty), then switched back and respawned on their original team, clear switched-out badge on respawn
          const actorRejoinedMs = !ev.target ? findNextAliveMs(ev.actor, ev.t + 600) : -1;
          if (!ev.target && actorRejoinedMs >= 0 && tMs >= actorRejoinedMs) {
            switchedOutUnits.delete(ev.actor);
          } else {
            switchedOutUnits.set(ev.actor, {
              toTeam: ev.gadget || "",
              targetId: ev.target || "",
              switchMs: ev.t,
              supersededAtMs: Number.isFinite(respawnStart) ? respawnStart : -1,
            });
          }
          if (ev.target && Number.isFinite(respawnStart) && tMs >= respawnStart) {
            // Once the opposing-team Pawn has actually spawned at respawnStart, swap visibility cleanly:
            // keeps old-team card visible once with [已换边] during dead-wait, then hides it on respawn
            // (also prevents duplicate cards during round-trip switches A -> B -> A!).
            switchedOutUnits.delete(ev.target);
            supersededUnits.delete(ev.target);
            supersededUnits.set(ev.actor, ev.target);
          }
        }
        // Show floating callout on ev.actor right at switch time (works for CO-OP live switch AND PVP instant switch!)
        if (ev.actor && tMs - ev.t <= 3600) {
          teamSwitches.set(ev.actor, {
            startMs: ev.t,
            from: ev.text || "",
            to: ev.gadget || "",
            oldId: ev.actor || "",
            newId: ev.target || "",
          });
        }
        // Also show callout on newly spawned opposing-team unit (ev.target) for 3.6s upon respawn!
        if (ev.target && ev.target !== ev.actor && Number.isFinite(respawnStart)) {
          if (tMs >= respawnStart && tMs - respawnStart <= 3600) {
            teamSwitches.set(ev.target, {
              startMs: respawnStart,
              from: ev.text || "",
              to: ev.gadget || "",
              oldId: ev.actor || "",
              newId: ev.target || "",
            });
          }
        }
      } else if (ev.type === "player_join") {
        if (ev.actor) {
          leftUnits.delete(ev.actor);
          spectatingUnits.delete(ev.actor);
          activeSpectators.delete(ev.actor);
          if (tMs - ev.t <= 2800) {
            joinNotes.set(ev.actor, {
              startMs: ev.t,
              team: ev.gadget || "",
            });
          }
        }
      } else if (ev.type === "spectator_enter") {
        if (ev.actor) {
          const pm = state.replay.playerMap ? state.replay.playerMap.get(ev.actor) : null;
          const spName = pm ? pm.name : (ev.text || ev.actor);
          const linked = chainMap.get(ev.actor);
          if (linked) {
            for (const peerId of linked) {
              activeSpectators.delete(peerId);
              spectatingUnits.add(peerId);
              leftUnits.delete(peerId);
            }
          } else if (pm) {
            spectatingUnits.add(ev.actor);
            leftUnits.delete(ev.actor);
          }
          activeSpectators.set(ev.actor, {
            id: ev.actor,
            name: spName,
            fromUnitId: pm ? ev.actor : "",
            enterMs: ev.t,
            kind: ev.gadget || "pure",
          });
          if (pm && ev.gadget === "switch" && tMs - ev.t <= 3000 && typeof ev.x === "number" && typeof ev.y === "number") {
            specNotes.push({
              uid: ev.actor,
              name: spName,
              startMs: ev.t,
              x: ev.x, y: ev.y, z: typeof ev.z === "number" ? ev.z : 0,
            });
          }
        }
      } else if (ev.type === "spectator_exit") {
        if (ev.actor) {
          activeSpectators.delete(ev.actor);
          spectatingUnits.delete(ev.actor);
          const linked = chainMap.get(ev.actor);
          if (linked) {
            for (const peerId of linked) {
              activeSpectators.delete(peerId);
              spectatingUnits.delete(peerId);
            }
          }
        }
        if (ev.target) {
          activeSpectators.delete(ev.target);
          spectatingUnits.delete(ev.target);
          leftUnits.delete(ev.target);
          const tLinked = chainMap.get(ev.target);
          if (tLinked) {
            for (const peerId of tLinked) {
              activeSpectators.delete(peerId);
              spectatingUnits.delete(peerId);
            }
          }
        }
      } else if (ev.type === "player_leave") {
        if (ev.actor) {
          activeSpectators.delete(ev.actor);
          spectatingUnits.delete(ev.actor);
          const leaveInfo = {
            leaveMs: ev.t,
            wasAlive: ev.text === "alive",
            x: ev.x, y: ev.y, z: ev.z,
            inferred: false,
          };
          const linked = chainMap.get(ev.actor);
          if (linked) {
            for (const peerId of linked) {
              activeSpectators.delete(peerId);
              spectatingUnits.delete(peerId);
              leftUnits.set(peerId, leaveInfo);
            }
          } else {
            leftUnits.set(ev.actor, leaveInfo);
          }
          if (ev.gadget !== "spectator" && tMs - ev.t <= 3000 && typeof ev.x === "number" && typeof ev.y === "number") {
            const pm = state.replay.playerMap ? state.replay.playerMap.get(ev.actor) : null;
            leaveNotes.push({
              uid: ev.actor,
              name: pm ? pm.name : (ev.text || ev.actor),
              callsign: pm ? pm.callsign : ev.actor,
              team: ev.gadget || (pm ? pm.team : "swat"),
              startMs: ev.t,
              x: ev.x, y: ev.y, z: typeof ev.z === "number" ? ev.z : 0,
              wasAlive: ev.text === "alive",
            });
          }
        }
      }
    }
    // Apply legacy alive-disconnect inference for older demos without explicit player_leave events
    const legacyMap = state.replay.legacyLeaveMsMap;
    if (legacyMap && legacyMap.size) {
      for (const [uid, info] of legacyMap.entries()) {
        if (!leftUnits.has(uid) && !spectatingUnits.has(uid) && !switchedOutUnits.has(uid) && tMs >= info.leaveMs) {
          leftUnits.set(uid, {
            leaveMs: info.leaveMs,
            wasAlive: true,
            x: info.x, y: info.y, z: info.z,
            inferred: true,
          });
        }
      }
    }
    // Any human player who has not yet entered the server, is currently in spectator mode,
    // has been superseded by their new-team unit after PVP team_switch, OR has left the server is absent from combat roster/map
    const firstMap = state.replay.unitFirstAppearMs;
    for (const pm of state.replay.players || []) {
      if (pm.role !== "player") continue;
      const firstT = firstMap ? (firstMap.get(pm.id) || 0) : 0;
      if ((firstT > 0 && tMs < firstT - 150) || leftUnits.has(pm.id) || spectatingUnits.has(pm.id) || supersededUnits.has(pm.id)) {
        absentPlayerUnits.add(pm.id);
      }
    }
    return { shouts, roes, roeCounts, totalRoe, itemNotes, revolts, surrenders, teamSwitches, switchedOutUnits, supersededUnits, squadOverrides, leftUnits, joinNotes, leaveNotes, activeSpectators, spectatingUnits, specNotes, absentPlayerUnits };
  }

  function drawSceneForFloor(flIdx, offsetX, players, doorStates, trapZoneStates, actionStates, briefcaseState, throwStates, shoutRoeStates, tMs, moverStates) {
    const fl = state.meta.floors[flIdx];
    const img = state.floorImages[fl.id];
    const cw = state.meta.canvas.width;
    const ch = state.meta.canvas.height;

    ctx.save();
    ctx.translate(offsetX, 0);

    // 1. 静态 SVG 蓝图底图
    if (img) {
      ctx.drawImage(img, 0, 0, cw, ch);
    } else {
      ctx.fillStyle = "#0b1119";
      ctx.fillRect(0, 0, cw, ch);
    }
    if (state.splitMode) {
      ctx.strokeStyle = "#263a52";
      ctx.lineWidth = 2 / state.zoom;
      ctx.strokeRect(0, 0, cw, ch);
      const splitLbl = (state.meta.floor_mode === "relative" || fl.is_relative) ? I18N.t("floorRelShort", flIdx) : `${fl.label} (Z≈${Math.round(fl.z_peak)})`;
      ctx.font = "bold 13px Consolas, sans-serif";
      const boxW = Math.max(115, Math.ceil(ctx.measureText(splitLbl).width) + 18);
      ctx.fillStyle = "rgba(15,23,34,0.85)";
      ctx.fillRect(10, 10, boxW, 26);
      ctx.fillStyle = "#cfe6ff";
      ctx.fillText(splitLbl, 18, 28);
    }

    // 2. 动态门状态覆盖 (无论回放模式还是纯蓝图模式，统一在 Canvas 绘制全部可互动门，彻底消除静态SVG底图残影!)
    const activeDoorList = (state.replay && state.replay.doors) ? state.replay.doors : (state.meta.doors || []);
    const isDoorDrawable = (d) => {
      if (String(d.cls || "").toLowerCase().includes("withoutdoor")) return false;
      if (typeof d.z === "number" && !isZOnPlayableMap(d.z)) return false;
      if (typeof d.interactive !== "undefined") return Boolean(d.interactive);
      if (d.empty || d.no_door) return false;
      if (typeof d.has_model !== "undefined" && !d.has_model) return false;
      return true;
    };
    const liveGasDoors = [];
    const doorByIdOnMap = new Map();
    const doorGeomById = new Map();
    for (const d of activeDoorList) {
      doorByIdOnMap.set(d.id, d);
      if (!isDoorDrawable(d)) continue;
      if (typeof d.z === "number" && getFloorIndexForZ(d.z, d.x, d.y, 80) !== flIdx) continue;
      const st = doorStates.get(d.id);
      const initMagD = d.open ? ((typeof d.open_angle === "number" && d.open_angle > 1 && d.open_angle <= 130) ? Number(d.open_angle) : 84) : 0;
      const initSignedD = d.open ? (((Number(d.open_dir || 1) === 2) ? 1 : -1) * initMagD) : 0;
      const cur = st || { open: Boolean(d.open), open_dir: Number(d.open_dir || 0), partial: Boolean(d.open && initMagD < 60), curAngleDeg: initSignedD, animFromAngleDeg: initSignedD, animDir: Number(d.open_dir || 1), animFromOpen: Boolean(d.open), animStartMs: -1, locked: Boolean(d.locked), wedged: Boolean(d.wedged), broken: Boolean(d.broken), brokenFixed: Boolean(d.broken_fixed), detached: Boolean(d.detached), c2: Boolean(d.c2), breachTime: -1 };

      const geom = computeDoorLeafGeomAt(d, cur, tMs);
      doorGeomById.set(d.id, geom);
      const p = worldToMapPx(d.x, d.y);
      const rad = geom.rad;
      const isDbl = geom.isDbl;
      const drawW = geom.drawW;
      const hw = geom.hw;
      const lenPx = drawW * state.meta.canvas.scale;
      const halfPx = lenPx * 0.5;
      const ux = geom.ux, uy = geom.uy;
      const x0 = p.x - ux * halfPx, y0 = p.y - uy * halfPx;
      const x1 = p.x + ux * halfPx, y1 = p.y + uy * halfPx;

      // Always carve a clean inner doorway opening between jambs so no blueprint wall/SVG line ever shows across an open or detached door
      const dScale = Math.max(0.3, Math.min(1.5, (state.meta.canvas.scale || 0.35) / 0.35));
      const cutInset = Math.min(2.4 * dScale, halfPx * 0.14);
      ctx.save();
      ctx.strokeStyle = "#1a2636";
      ctx.lineWidth = 6.2 * dScale;
      ctx.lineCap = "butt";
      ctx.beginPath();
      ctx.moveTo(x0 + ux * cutInset, y0 + uy * cutInset);
      ctx.lineTo(x1 - ux * cutInset, y1 - uy * cutInset);
      ctx.stroke();
      ctx.restore();

      const swingFrac = geom.swingFrac;

      // Track live doorway state in world coordinates for real-time CS Gas / Smoke dynamic room spread!
      const openStartMs = cur.detached
        ? (cur.breachTime >= 0 ? cur.breachTime : -1)
        : ((cur.open && Math.abs(cur.animFromAngleDeg || 0) < 5 && cur.animStartMs >= 0) ? cur.animStartMs : -1);
      liveGasDoors.push({
        ax: d.x - ux * hw, ay: d.y - uy * hw,
        bx: d.x + ux * hw, by: d.y + uy * hw,
        closed: !cur.detached && ((!cur.open && swingFrac < 0.28) || (cur.open && swingFrac < 0.2)),
        openStartMs,
      });

      const isBrokenFixed = Boolean(cur.broken && cur.brokenFixed);
      const leafColor = isBrokenFixed ? "#e05a47" : (cur.broken ? "#ff7b54" : "#f5b041");
      const arcColor = cur.broken ? "rgba(255, 123, 84, 0.58)" : "rgba(245, 176, 65, 0.55)";
      const hingeColor = isBrokenFixed ? "#e05a47" : (cur.broken ? "#ffb899" : "#ffe4ad");

      const drawLeaf = (hx, hy, lPx, closedAng, swRad, isLocked) => {
        if (Math.abs(swRad) < 0.03) {
          const fx = hx + Math.cos(closedAng) * lPx;
          const fy = hy + Math.sin(closedAng) * lPx;
          ctx.strokeStyle = leafColor;
          ctx.lineWidth = 3.2 * dScale;
          ctx.lineCap = "round";
          ctx.beginPath(); ctx.moveTo(hx, hy); ctx.lineTo(fx, fy); ctx.stroke();
          if (isLocked) {
            const mx = (hx + fx) * 0.5, my = (hy + fy) * 0.5;
            const ldx = Math.cos(closedAng) * Math.min(lPx * 0.22, 6);
            const ldy = Math.sin(closedAng) * Math.min(lPx * 0.22, 6);
            ctx.strokeStyle = "#ff5a5f";
            ctx.lineWidth = 3.6;
            ctx.beginPath(); ctx.moveTo(mx - ldx, my - ldy); ctx.lineTo(mx + ldx, my + ldy); ctx.stroke();
          }
          ctx.fillStyle = hingeColor;
          ctx.beginPath(); ctx.arc(hx, hy, 2.2 * dScale, 0, Math.PI * 2); ctx.fill();
          return;
        }
        const openAng = closedAng + swRad;
        // Vanilla / TSS / SAS permanently breached doors cannot be closed/interacted with -> omit swing arc & draw jammed-hinge '×'
        if (!isBrokenFixed) {
          ctx.save();
          ctx.setLineDash([3, 2.5]);
          ctx.strokeStyle = arcColor;
          ctx.lineWidth = 1.3;
          ctx.beginPath();
          ctx.arc(hx, hy, lPx, closedAng, openAng, swRad < 0);
          ctx.stroke();
          ctx.restore();
        }
        ctx.strokeStyle = leafColor;
        ctx.lineWidth = (isBrokenFixed ? 3.2 : 3.0) * dScale;
        ctx.lineCap = "round";
        ctx.beginPath();
        ctx.moveTo(hx, hy);
        ctx.lineTo(hx + Math.cos(openAng) * lPx, hy + Math.sin(openAng) * lPx);
        ctx.stroke();
        if (isBrokenFixed) {
          ctx.save();
          ctx.fillStyle = "#e05a47";
          ctx.strokeStyle = "#0b1119";
          ctx.lineWidth = 0.8;
          ctx.beginPath(); ctx.arc(hx, hy, 3.0, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
          ctx.strokeStyle = "#fde2e2";
          ctx.lineWidth = 1.3;
          ctx.lineCap = "round";
          ctx.beginPath();
          ctx.moveTo(hx - 1.7, hy - 1.7); ctx.lineTo(hx + 1.7, hy + 1.7);
          ctx.moveTo(hx + 1.7, hy - 1.7); ctx.lineTo(hx - 1.7, hy + 1.7);
          ctx.stroke();
          ctx.restore();
        } else {
          ctx.fillStyle = hingeColor;
          ctx.beginPath(); ctx.arc(hx, hy, 2.2, 0, Math.PI * 2); ctx.fill();
        }
      };

      let c2Px = p.x, c2Py = p.y, c2LeafAng = rad;
      if (cur.detached) {
        // Door panel completely blown off its doorframe (FR/FRTE C2 RemoveDoorFromFrame)
        // Rendered as separated jamb stubs + shattered skewed plank so it never confuses with dead unit icons!
        const nx = -uy, ny = ux;
        ctx.save();
        ctx.fillStyle = "#ff7b54";
        ctx.beginPath(); ctx.arc(x0, y0, 2.0, 0, Math.PI * 2); ctx.fill();
        ctx.beginPath(); ctx.arc(x1, y1, 2.0, 0, Math.PI * 2); ctx.fill();
        const seg = Math.min(7.5, halfPx * 0.65);
        ctx.strokeStyle = "#ff5a5f";
        ctx.lineWidth = 2.2;
        ctx.lineCap = "round";
        ctx.beginPath();
        ctx.moveTo(p.x - ux * seg * 0.85 + nx * 3.8, p.y - uy * seg * 0.85 + ny * 3.8);
        ctx.lineTo(p.x - ux * seg * 0.15 - nx * 3.8, p.y - uy * seg * 0.15 - ny * 3.8);
        ctx.stroke();
        ctx.setLineDash([2.8, 2.0]);
        ctx.beginPath();
        ctx.moveTo(p.x + ux * seg * 0.20 + nx * 4.2, p.y + uy * seg * 0.20 + ny * 4.2);
        ctx.lineTo(p.x + ux * seg * 0.90 - nx * 3.6, p.y + uy * seg * 0.90 - ny * 3.6);
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.restore();
      } else {
        // Both intact doors (gold) and breached-but-hinged doors (orange-red, still interactive in FR/FRTE!)
        if (isDbl) {
          const lp = halfPx - 0.8;
          const sw0 = geom.leaves[0].sw;
          const sw1 = geom.leaves[1].sw;
          drawLeaf(x0, y0, lp, rad, sw0, cur.locked);
          drawLeaf(x1, y1, lp, rad + Math.PI, sw1, cur.locked);
          let useSecond = false;
          if (typeof cur.c2X === "number" && typeof cur.c2Y === "number") {
            const c2p = worldToMapPx(cur.c2X, cur.c2Y);
            const m0x = x0 + Math.cos(rad) * lp * 0.5, m0y = y0 + Math.sin(rad) * lp * 0.5;
            const m1x = x1 + Math.cos(rad + Math.PI) * lp * 0.5, m1y = y1 + Math.sin(rad + Math.PI) * lp * 0.5;
            useSecond = Math.hypot(c2p.x - m1x, c2p.y - m1y) < Math.hypot(c2p.x - m0x, c2p.y - m0y);
          }
          const leafAng = useSecond ? (rad + Math.PI + sw1) : (rad + sw0);
          const lhx = useSecond ? x1 : x0, lhy = useSecond ? y1 : y0;
          c2Px = lhx + Math.cos(leafAng) * lp * 0.58;
          c2Py = lhy + Math.sin(leafAng) * lp * 0.58;
          c2LeafAng = leafAng;
        } else {
          const lf0 = geom.leaves[0];
          const hx = lf0.useP1 ? x1 : x0, hy = lf0.useP1 ? y1 : y0;
          const closedAng = lf0.closedAng;
          const sw = lf0.sw;
          drawLeaf(hx, hy, lenPx, closedAng, sw, cur.locked);
          const openAng = lf0.curAng;
          c2Px = hx + Math.cos(openAng) * lenPx * 0.55;
          c2Py = hy + Math.sin(openAng) * lenPx * 0.55;
          c2LeafAng = openAng;
        }
      }

      if (cur.breachTime >= 0 && !cur.breachHasCone) {
        const age = tMs - cur.breachTime;
        if (age >= 0 && age < 1400) {
          const k = age / 1400;
          const blastUU = cur.detached ? 250 : 140;
          const maxR = Math.max(24, blastUU * state.meta.canvas.scale);
          ctx.beginPath();
          ctx.arc(p.x, p.y, 6 + k * maxR, 0, Math.PI * 2);
          ctx.strokeStyle = `rgba(255, 110, 50, ${1 - k})`;
          ctx.lineWidth = 3.2 * (1 - k);
          ctx.stroke();
        }
      }

      if (cur.wedged) {
        ctx.fillStyle = "#ffd43b";
        ctx.strokeStyle = "#0b1119";
        ctx.lineWidth = 1.2;
        ctx.beginPath();
        ctx.moveTo(p.x, p.y - 6);
        ctx.lineTo(p.x + 5.5, p.y + 4.5);
        ctx.lineTo(p.x - 5.5, p.y + 4.5);
        ctx.closePath();
        ctx.fill(); ctx.stroke();
      }
      if (cur.c2) {
        ctx.save();
        ctx.translate(c2Px, c2Py);
        ctx.rotate(c2LeafAng);
        ctx.fillStyle = "#ff4d4f";
        ctx.strokeStyle = "#ffe2e2";
        ctx.lineWidth = 1.2;
        ctx.fillRect(-4.5, -4.5, 9, 9);
        ctx.strokeRect(-4.5, -4.5, 9, 9);
        ctx.restore();
      }
    }

    // 2a. Interactive Engine.Mover actors (electric doors, rolling gates, rotating/sliding bridges, elevators)
    // Drawn BEFORE the `!state.replay` early return so Movers appear in BOTH pure blueprint previews and animated replays!
    const activeMoverList = (state.replay && Array.isArray(state.replay.movers) && state.replay.movers.length)
      ? state.replay.movers
      : ((state.meta && Array.isArray(state.meta.movers)) ? state.meta.movers : []);
    if (activeMoverList.length) {
      const scM = state.meta.canvas.scale || 0.35;
      const dScaleM = Math.max(0.35, Math.min(1.5, scM / 0.35));
      const drawObbRect = (cxW, cyW, wUU, dUU, yawDeg, minThickPx) => {
        const pt = worldToMapPx(cxW, cyW);
        const wPx = Math.max(4 * dScaleM, wUU * scM);
        const hPx = Math.max(minThickPx, dUU * scM);
        ctx.translate(pt.x, pt.y);
        ctx.rotate((yawDeg * Math.PI) / 180);
        return { wPx, hPx };
      };
      for (const m of activeMoverList) {
        const cur = (moverStates && moverStates.get(m.id)) || {
          cx: Number(m.x || 0),
          cy: Number(m.y || 0),
          zMin: Number(typeof m.z_min === "number" ? m.z_min : (m.z || 0)),
          zMax: Number(typeof m.z_max === "number" ? m.z_max : ((m.z || 0) + (m.h || 96))),
          yaw: Number(m.yaw || 0),
          w: Math.max(4, Number(m.w || 64)),
          d: Math.max(2, Number(m.d || 16)),
          key: Number(m.key || 0),
          interp: false,
          open: Number(m.key || 0) > 0,
          hidden: false,
          openStartMs: -1,
        };
        if (cur.hidden) continue;
        if (!isZOnPlayableMap(cur.zMin) && !isZOnPlayableMap(cur.zMax)) continue;
        const kind = String(m.kind || "slide_door");
        const keys = Array.isArray(m.keys) ? m.keys : [];
        const k0 = (keys.length >= 1 && Array.isArray(keys[0]) && keys[0].length >= 7) ? keys[0] : null;
        const k1 = (keys.length >= 2 && Array.isArray(keys[1]) && keys[1].length >= 7) ? keys[1] : null;
        const curFl = getFloorIndexForZ(cur.zMin, cur.cx, cur.cy, 0);
        const homeFl = k0 ? getFloorIndexForZ(k0[2], k0[0], k0[1], 0) : curFl;

        if (kind === "elevator") {
          if (curFl === flIdx) {
            // Subtle dashed shaft boundary at k0 if present
            if (k0) {
              ctx.save();
              const { wPx, hPx } = drawObbRect(k0[0], k0[1], k0[5], k0[6], k0[4], 6 * dScaleM);
              ctx.setLineDash([4, 3]);
              ctx.strokeStyle = "rgba(56, 189, 248, 0.32)";
              ctx.lineWidth = 1.1;
              ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
              ctx.restore();
            }
            ctx.save();
            const { wPx, hPx } = drawObbRect(cur.cx, cur.cy, cur.w, cur.d, cur.yaw, 8 * dScaleM);
            ctx.fillStyle = cur.interp ? "rgba(56, 189, 248, 0.30)" : "rgba(56, 189, 248, 0.18)";
            ctx.strokeStyle = cur.interp ? "#7dd3fc" : "#38bdf8";
            ctx.lineWidth = (cur.interp ? 2.1 : 1.5) * dScaleM;
            ctx.fillRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
            ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
            // Inner diagonal cross truss for lift deck readability
            ctx.strokeStyle = "rgba(125, 211, 252, 0.34)";
            ctx.lineWidth = 1.0;
            ctx.beginPath();
            ctx.moveTo(-wPx * 0.44, -hPx * 0.44); ctx.lineTo(wPx * 0.44, hPx * 0.44);
            ctx.moveTo(wPx * 0.44, -hPx * 0.44); ctx.lineTo(-wPx * 0.44, hPx * 0.44);
            ctx.stroke();
            ctx.restore();
            if (cur.interp) {
              const pt = worldToMapPx(cur.cx, cur.cy);
              const goingUp = (typeof cur.dz === "number" && Math.abs(cur.dz) >= 0.01)
                ? (cur.dz > 0)
                : ((k0 && k1) ? (k1[2] >= k0[2]) : true);
              ctx.save();
              ctx.font = "bold 10px Consolas, sans-serif";
              ctx.fillStyle = "#bae6fd";
              ctx.textAlign = "center";
              ctx.textBaseline = "middle";
              ctx.fillText(goingUp ? "▲" : "▼", pt.x, pt.y);
              ctx.restore();
            }
          } else if (keys.length >= 2) {
            // Draw faint dashed elevator shaft footprint on other floors visited by this lift
            let matchKey = null;
            for (const ko of keys) {
              if (Array.isArray(ko) && ko.length >= 7 && getFloorIndexForZ(ko[2], ko[0], ko[1], 0) === flIdx) {
                matchKey = ko;
                break;
              }
            }
            if (matchKey) {
              ctx.save();
              const { wPx, hPx } = drawObbRect(matchKey[0], matchKey[1], matchKey[5], matchKey[6], matchKey[4], 6 * dScaleM);
              ctx.setLineDash([4, 3]);
              ctx.fillStyle = "rgba(56, 189, 248, 0.05)";
              ctx.strokeStyle = "rgba(56, 189, 248, 0.34)";
              ctx.lineWidth = 1.2;
              ctx.fillRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
              ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
              ctx.restore();
              const pt = worldToMapPx(matchKey[0], matchKey[1]);
              ctx.save();
              ctx.font = "bold 9px Consolas, sans-serif";
              ctx.fillStyle = "rgba(125, 211, 252, 0.65)";
              ctx.textAlign = "center";
              ctx.textBaseline = "middle";
              ctx.fillText(cur.zMin > matchKey[2] ? "▲" : "▼", pt.x, pt.y);
              ctx.restore();
            }
          }
          continue;
        }

        if (kind === "bridge" || kind === "hatch") {
          const onThisFl = (curFl === flIdx) || (kind === "hatch" && homeFl === flIdx);
          if (!onThisFl) continue;
          // Draw alternate docked keyframe ghost when present
          const ghostKey = (cur.open && k0) ? k0 : ((!cur.open && k1) ? k1 : null);
          const ghostYawDiff = ghostKey ? Math.abs((((ghostKey[4] - cur.yaw) % 360) + 540) % 360 - 180) : 0;
          if (ghostKey && (Math.hypot(ghostKey[0] - cur.cx, ghostKey[1] - cur.cy) > 10 || ghostYawDiff > 8)) {
            ctx.save();
            const { wPx, hPx } = drawObbRect(ghostKey[0], ghostKey[1], ghostKey[5], ghostKey[6], ghostKey[4], 4 * dScaleM);
            ctx.setLineDash([3.5, 3]);
            ctx.strokeStyle = "rgba(56, 189, 248, 0.28)";
            ctx.lineWidth = 1.1;
            ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
            ctx.restore();
          }
          ctx.save();
          const { wPx, hPx } = drawObbRect(cur.cx, cur.cy, cur.w, cur.d, cur.yaw, 5 * dScaleM);
          ctx.fillStyle = cur.interp ? "rgba(56, 189, 248, 0.30)" : "rgba(56, 189, 248, 0.20)";
          ctx.strokeStyle = cur.interp ? "#7dd3fc" : "#38bdf8";
          ctx.lineWidth = (cur.interp ? 2.0 : 1.5) * dScaleM;
          ctx.fillRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
          ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
          // Structural diagonal hatch stripes inside deck
          ctx.beginPath();
          const stepH = Math.max(6, Math.min(14, wPx * 0.25));
          for (let xh = -wPx * 0.5 + stepH * 0.5; xh < wPx * 0.5; xh += stepH) {
            ctx.moveTo(xh, -hPx * 0.45);
            ctx.lineTo(Math.min(wPx * 0.5, xh + hPx * 0.55), hPx * 0.45);
          }
          ctx.strokeStyle = "rgba(125, 211, 252, 0.34)";
          ctx.lineWidth = 1.0;
          ctx.stroke();
          ctx.restore();
          continue;
        }

        // Barrier Movers: slide_door, rot_door, gate
        const isGate = (kind === "gate");
        const sameHorizFl = (!isGate && k0 && Math.abs(cur.zMin - k0[2]) < 40);
        const onThisFl = sameHorizFl ? (homeFl === flIdx) : (homeFl === flIdx || curFl === flIdx);
        if (!onThisFl) continue;

        const liftedHigh = isGate && k0 && (cur.zMin - k0[2]) >= 40;
        const isPassable = Boolean(cur.open || liftedHigh);

        // Dynamic CS Gas / Smoke occlusion anchored strictly at closed doorway k0
        // (keeps doorway sealed during initial slide and prevents ghost blockers at retracted pockets)
        if (homeFl === flIdx) {
          const refCx = k0 ? k0[0] : cur.cx;
          const refCy = k0 ? k0[1] : cur.cy;
          const refYaw = k0 ? k0[4] : cur.yaw;
          const refW = k0 ? Math.max(4, Number(k0[5] || cur.w)) : cur.w;
          const radM = (refYaw * Math.PI) / 180;
          const uxM = Math.cos(radM), uyM = Math.sin(radM);
          const hwM = refW * 0.5;
          liveGasDoors.push({
            ax: refCx - uxM * hwM, ay: refCy - uyM * hwM,
            bx: refCx + uxM * hwM, by: refCy + uyM * hwM,
            closed: !isPassable,
            openStartMs: (isPassable && cur.openStartMs >= 0) ? cur.openStartMs : -1,
          });
        }

        // Faint dashed threshold / motion guide when closed or open
        if (k0 && k1) {
          const p0 = worldToMapPx(k0[0], k0[1]);
          const p1 = worldToMapPx(k1[0], k1[1]);
          const slideDist = Math.hypot(k1[0] - k0[0], k1[1] - k0[1]);
          if (kind === "slide_door" && slideDist > 8) {
            ctx.save();
            ctx.setLineDash([3, 3]);
            ctx.strokeStyle = "rgba(56, 189, 248, 0.34)";
            ctx.lineWidth = 1.1;
            ctx.beginPath();
            ctx.moveTo(p0.x, p0.y);
            ctx.lineTo(p1.x, p1.y);
            ctx.stroke();
            ctx.restore();
          }
          // When door has retracted away from k0 (or gate is lifted up), draw faint dashed open doorway marker at k0
          if (isPassable && homeFl === flIdx) {
            ctx.save();
            const { wPx, hPx } = drawObbRect(k0[0], k0[1], k0[5], k0[6], k0[4], 3.2 * dScaleM);
            ctx.setLineDash([3.5, 2.5]);
            ctx.strokeStyle = "rgba(56, 189, 248, 0.42)";
            ctx.lineWidth = 1.1;
            ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
            ctx.restore();
          }
        }

        // Vertically lifted rolling gate: show open raised indicator on home floor, skip solid slab on ceiling
        if (liftedHigh) {
          if (homeFl === flIdx && k0) {
            const pt0 = worldToMapPx(k0[0], k0[1]);
            ctx.save();
            ctx.font = "bold 8.5px Consolas, sans-serif";
            ctx.fillStyle = "rgba(125, 211, 252, 0.72)";
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText("▲", pt0.x, pt0.y);
            ctx.restore();
          }
          continue;
        }

        // Draw live metallic slab at exact OBB pose (moves smoothly frame-by-frame during 32Hz animation!)
        if (sameHorizFl ? (homeFl === flIdx) : (curFl === flIdx || (isGate && homeFl === flIdx))) {
          ctx.save();
          const { wPx, hPx } = drawObbRect(cur.cx, cur.cy, cur.w, cur.d, cur.yaw, 3.6 * dScaleM);
          ctx.fillStyle = cur.interp ? "#0c4a6e" : (isPassable ? "rgba(30, 58, 95, 0.62)" : "#1e3a5f");
          ctx.strokeStyle = cur.interp ? "#7dd3fc" : (isPassable ? "rgba(56, 189, 248, 0.72)" : "#38bdf8");
          ctx.lineWidth = (cur.interp ? 1.9 : 1.4) * dScaleM;
          ctx.fillRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
          ctx.strokeRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);
          if (isGate) {
            // Security shutter grille ticks
            ctx.beginPath();
            const gStep = Math.max(4, Math.min(9, wPx * 0.2));
            for (let gx = -wPx * 0.5 + gStep; gx < wPx * 0.5; gx += gStep) {
              ctx.moveTo(gx, -hPx * 0.48);
              ctx.lineTo(gx, hPx * 0.48);
            }
            ctx.strokeStyle = "rgba(186, 230, 253, 0.55)";
            ctx.lineWidth = 0.9;
            ctx.stroke();
          } else {
            // Electric door center motor/seam accent
            ctx.strokeStyle = cur.interp ? "#e0f2fe" : "rgba(186, 230, 253, 0.65)";
            ctx.lineWidth = 1.0;
            ctx.beginPath();
            ctx.moveTo(-wPx * 0.28, 0);
            ctx.lineTo(wPx * 0.28, 0);
            ctx.stroke();
          }
          ctx.restore();
        }
      }
    }

    if (!state.replay) {
      ctx.restore();
      return;
    }

    // 2b. Functional TriggerVolume Hazard / Infrared Zones (e.g. SP-City_Hall bomb laser perimeter)
    const tz = trapZoneStates || { traps: new Map(), zones: new Map() };
    const scMap = state.meta.canvas.scale;
    for (const z of tz.zones.values()) {
      if (typeof z.z === "number" && !isZOnPlayableMap(z.z)) continue;
      if (getFloorIndexForZ(Number(z.z || 0), z.x, z.y, 16) !== flIdx) continue;
      const disAge = z.disTime >= 0 ? (tMs - z.disTime) : -1;
      if (!z.active && !z.triggered && disAge > 4500) continue;
      const p = worldToMapPx(z.x, z.y);
      const rw = Math.max(12, z.rx * scMap);
      const rh = Math.max(12, z.ry * scMap);
      ctx.save();
      if (z.triggered && z.trigTime >= 0 && (tMs - z.trigTime) < 2500) {
        const pulse = 0.5 + 0.5 * Math.sin((tMs - z.trigTime) * 0.025);
        ctx.fillStyle = `rgba(255, 25, 65, ${0.22 + 0.25 * pulse})`;
        ctx.strokeStyle = "#ff2a55";
        ctx.lineWidth = 2.2;
        ctx.fillRect(p.x - rw, p.y - rh, rw * 2, rh * 2);
        ctx.strokeRect(p.x - rw, p.y - rh, rw * 2, rh * 2);
      } else if (z.active) {
        const isClay = (z.zoneKind === "claymore");
        ctx.fillStyle = isClay ? "rgba(255, 112, 48, 0.13)" : "rgba(255, 42, 85, 0.12)";
        ctx.fillRect(p.x - rw, p.y - rh, rw * 2, rh * 2);
        // Subtle laser / claymore tripwire cross-beams
        ctx.strokeStyle = isClay ? "rgba(255, 130, 60, 0.46)" : "rgba(255, 60, 90, 0.42)";
        ctx.lineWidth = 1.0;
        ctx.beginPath();
        ctx.moveTo(p.x - rw, p.y - rh); ctx.lineTo(p.x + rw, p.y + rh);
        ctx.moveTo(p.x + rw, p.y - rh); ctx.lineTo(p.x - rw, p.y + rh);
        ctx.moveTo(p.x - rw, p.y); ctx.lineTo(p.x + rw, p.y);
        ctx.stroke();
        ctx.setLineDash([5, 3]);
        ctx.strokeStyle = isClay ? "rgba(255, 128, 56, 0.88)" : "rgba(255, 70, 100, 0.85)";
        ctx.lineWidth = 1.5;
        ctx.strokeRect(p.x - rw, p.y - rh, rw * 2, rh * 2);
        ctx.setLineDash([]);
        ctx.font = "bold 9.5px Consolas, sans-serif";
        ctx.fillStyle = isClay ? "#ffb074" : "#ff8fa3";
        ctx.textAlign = "center";
        ctx.fillText(isClay ? I18N.t("cvClaymoreZone") : I18N.t("cvTrapZone"), p.x, p.y - rh - 4);
      } else if (disAge >= 0 && disAge <= 4500) {
        const fa = Math.max(0, 1 - disAge / 4500);
        ctx.setLineDash([4, 4]);
        ctx.strokeStyle = `rgba(61, 220, 132, ${fa * 0.75})`;
        ctx.lineWidth = 1.4;
        ctx.strokeRect(p.x - rw, p.y - rh, rw * 2, rh * 2);
        ctx.setLineDash([]);
        ctx.font = "bold 9px Consolas, sans-serif";
        ctx.fillStyle = `rgba(111, 227, 163, ${fa})`;
        ctx.textAlign = "center";
        ctx.fillText(I18N.t("cvZoneDisabled"), p.x, p.y - rh - 4);
      }
      ctx.restore();
    }

    // 2c. Interactive Bombs & Door/World Traps + Live Toolkit Defusal Progress Ring
    let hasStatefulBomb = false;
    for (const tr of tz.traps.values()) {
      if (tr.is_bomb) hasStatefulBomb = true;
      if (typeof tr.z === "number" && !isZOnPlayableMap(tr.z)) continue;
      if (getFloorIndexForZ(Number(tr.z || 0), tr.x, tr.y, 16) !== flIdx) continue;
      // Hidden pedestal nuke/base traps (e.g. SP-City_Hall BoobyTrap_Nuke0 tucked inside Bomb4) stay invisible unless triggered!
      if (tr.hiddenBase && !tr.tripped) continue;
      const dObj = tr.door ? doorByIdOnMap.get(tr.door) : null;
      const dGeom = tr.door ? doorGeomById.get(tr.door) : null;
      const attachMode = inferTrapAttachMode(tr, dObj);
      let drawWx = Number(tr.x || 0), drawWy = Number(tr.y || 0);
      if (tr.tripped) {
        // Keep detonation mark frozen at exact blast origin even if the door opens/closes afterwards!
        drawWx = Number(typeof tr.trigX === "number" ? tr.trigX : tr.x || 0);
        drawWy = Number(typeof tr.trigY === "number" ? tr.trigY : tr.y || 0);
      } else if (attachMode === "leaf" && dGeom) {
        // Matches SingleDoor/DoubleDoor::RemoveDoorFromFrame() hiding BoobyTrap attached to detached door leaf
        if (dGeom.detached) continue;
        const moved = transformTrapOnDoorLeaf(tr, dGeom);
        drawWx = moved.x;
        drawWy = moved.y;
      }
      const tp = worldToMapPx(drawWx, drawWy);
      ctx.save();
      if (tr.disarmed) {
        ctx.fillStyle = "rgba(61, 220, 132, 0.16)";
        ctx.strokeStyle = "rgba(61, 220, 132, 0.72)";
        ctx.lineWidth = 1.4;
        ctx.beginPath(); ctx.arc(tp.x, tp.y, 7.5, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
        ctx.fillStyle = "#7ff0b0";
        ctx.font = "bold 9.5px Consolas, sans-serif";
        ctx.textAlign = "center"; ctx.textBaseline = "middle";
        ctx.fillText("✓", tp.x, tp.y + 0.5);
      } else if (tr.tripped) {
        ctx.strokeStyle = "rgba(255, 90, 95, 0.7)";
        ctx.lineWidth = 1.6;
        ctx.beginPath();
        ctx.moveTo(tp.x - 4.5, tp.y - 4.5); ctx.lineTo(tp.x + 4.5, tp.y + 4.5);
        ctx.moveTo(tp.x + 4.5, tp.y - 4.5); ctx.lineTo(tp.x - 4.5, tp.y + 4.5);
        ctx.stroke();
      } else if (tr.active) {
        if (tr.is_bomb) {
          const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.008);
          ctx.fillStyle = `rgba(255, 59, 48, ${0.22 + 0.18 * pulse})`;
          ctx.strokeStyle = "#ff5a5f";
          ctx.lineWidth = 1.9;
          ctx.beginPath(); ctx.arc(tp.x, tp.y, 10.5, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
          ctx.fillStyle = "#ffe0e0"; ctx.font = "bold 10px Consolas, sans-serif";
          ctx.textAlign = "center"; ctx.textBaseline = "middle";
          ctx.fillText("B", tp.x, tp.y + 0.5);
          // Script-verified Nuke / Bomb Laser Security Interlock indicator (no fake walk-in zone — direct armed/disarmed status + switch!)
          if (tr.hasLaser) {
            const hasSw = (typeof tr.sw_x === "number" && typeof tr.sw_y === "number");
            const swp = hasSw ? worldToMapPx(tr.sw_x, tr.sw_y) : null;
            if (tr.laserArmed) {
              // Pulsing crimson laser-interlock outer ring
              ctx.save();
              ctx.setLineDash([4, 2.5]);
              ctx.strokeStyle = `rgba(255, 42, 85, ${0.68 + 0.32 * pulse})`;
              ctx.lineWidth = 2.0;
              ctx.beginPath(); ctx.arc(tp.x, tp.y, 15.5, 0, Math.PI * 2); ctx.stroke();
              ctx.setLineDash([]);
              // Crisp red pill above bomb: "激光未解除"
              const pillTxt = I18N.t("cvLaserArmed");
              ctx.font = "bold 9px 'Microsoft YaHei', sans-serif";
              const pw = ctx.measureText(pillTxt).width + 10;
              const px = tp.x - pw * 0.5, py = tp.y - 31;
              ctx.fillStyle = "rgba(180, 18, 48, 0.9)";
              ctx.strokeStyle = "#ff6b81";
              ctx.lineWidth = 1.0;
              ctx.beginPath(); ctx.roundRect(px, py, pw, 14, 3); ctx.fill(); ctx.stroke();
              ctx.fillStyle = "#fff1f2";
              ctx.textAlign = "center"; ctx.textBaseline = "middle";
              ctx.fillText(pillTxt, tp.x, py + 7.2);
              // Laser switch console marker + thin dashed link
              if (swp) {
                const sdx = swp.x - tp.x, sdy = swp.y - tp.y;
                const sdist = Math.hypot(sdx, sdy);
                if (sdist > 22) {
                  ctx.setLineDash([3, 2.5]);
                  ctx.strokeStyle = "rgba(255, 77, 109, 0.7)";
                  ctx.lineWidth = 1.2;
                  ctx.beginPath();
                  ctx.moveTo(tp.x + (sdx / sdist) * 15.5, tp.y + (sdy / sdist) * 15.5);
                  ctx.lineTo(swp.x - (sdx / sdist) * 6.5, swp.y - (sdy / sdist) * 6.5);
                  ctx.stroke();
                  ctx.setLineDash([]);
                }
                ctx.fillStyle = "rgba(255, 42, 85, 0.35)";
                ctx.strokeStyle = "#ff4d6d";
                ctx.lineWidth = 1.4;
                ctx.beginPath(); ctx.roundRect(swp.x - 5.5, swp.y - 5.5, 11, 11, 2); ctx.fill(); ctx.stroke();
                ctx.fillStyle = "#ffe4e6";
                ctx.font = "bold 8px Consolas, sans-serif";
                ctx.fillText("⚡", swp.x, swp.y + 0.5);
                ctx.font = "bold 8.5px 'Microsoft YaHei', sans-serif";
                ctx.fillStyle = "#fda4af";
                ctx.fillText(I18N.t("cvLaserSwitch"), swp.x, swp.y + 12.5);
              }
              ctx.restore();
            } else {
              // Laser disabled -> green unlocked badge on bomb + green switch marker!
              ctx.save();
              const pillTxt = I18N.t("cvLaserDisarmed");
              ctx.font = "bold 9px 'Microsoft YaHei', sans-serif";
              const pw = ctx.measureText(pillTxt).width + 10;
              const px = tp.x - pw * 0.5, py = tp.y - 29;
              ctx.fillStyle = "rgba(18, 92, 54, 0.88)";
              ctx.strokeStyle = "#3ddc84";
              ctx.lineWidth = 1.0;
              ctx.beginPath(); ctx.roundRect(px, py, pw, 14, 3); ctx.fill(); ctx.stroke();
              ctx.fillStyle = "#d1fae5";
              ctx.textAlign = "center"; ctx.textBaseline = "middle";
              ctx.fillText(pillTxt, tp.x, py + 7.2);
              if (swp) {
                ctx.fillStyle = "rgba(61, 220, 132, 0.22)";
                ctx.strokeStyle = "#3ddc84";
                ctx.lineWidth = 1.3;
                ctx.beginPath(); ctx.roundRect(swp.x - 5.5, swp.y - 5.5, 11, 11, 2); ctx.fill(); ctx.stroke();
                ctx.fillStyle = "#86efac";
                ctx.font = "bold 8.5px Consolas, sans-serif";
                ctx.fillText("✓", swp.x, swp.y + 0.5);
              }
              ctx.restore();
            }
          }
        } else {
          const isAlarm = (tr.kind === "alarm");
          const isFlash = (tr.kind === "flash");
          const fillCol = isAlarm ? "rgba(255, 212, 59, 0.34)" : (isFlash ? "rgba(166, 240, 255, 0.34)" : "rgba(255, 56, 68, 0.42)");
          const strkCol = isAlarm ? "#ffd43b" : (isFlash ? "#a6f0ff" : "#ff5a5f");
          const code = isAlarm ? "A" : (isFlash ? "F" : (tr.kind === "nuke" ? "N" : (tr.kind === "claymore" ? "C" : "!")));
          const rad = 7.5;
          if (attachMode === "frame") {
            ctx.save();
            ctx.setLineDash([2.5, 1.8]);
            ctx.strokeStyle = "rgba(226, 238, 255, 0.78)";
            ctx.lineWidth = 1.1;
            ctx.strokeRect(tp.x - rad - 1.8, tp.y - rad - 1.8, (rad + 1.8) * 2, (rad + 1.8) * 2);
            ctx.restore();
          }
          ctx.fillStyle = fillCol;
          ctx.strokeStyle = strkCol;
          ctx.lineWidth = 1.6;
          ctx.beginPath();
          ctx.moveTo(tp.x, tp.y - rad);
          ctx.lineTo(tp.x + rad, tp.y);
          ctx.lineTo(tp.x, tp.y + rad);
          ctx.lineTo(tp.x - rad, tp.y);
          ctx.closePath();
          ctx.fill(); ctx.stroke();
          ctx.fillStyle = "#ffffff";
          ctx.font = "bold 8.5px Consolas, sans-serif";
          ctx.textAlign = "center"; ctx.textBaseline = "middle";
          ctx.fillText(code, tp.x, tp.y + 0.5);
        }
        // Live Toolkit Defusal Progress Ring
        if (tr.tkStartMs >= 0) {
          const prog = Math.max(0, Math.min(1, (tMs - tr.tkStartMs) / Math.max(500, tr.tkDurMs)));
          const ringR = tr.is_bomb ? 15.5 : 12.5;
          ctx.beginPath();
          ctx.arc(tp.x, tp.y, ringR, 0, Math.PI * 2);
          ctx.strokeStyle = "rgba(61, 220, 132, 0.25)";
          ctx.lineWidth = 3.0;
          ctx.stroke();
          ctx.beginPath();
          ctx.arc(tp.x, tp.y, ringR, -Math.PI * 0.5, -Math.PI * 0.5 + prog * Math.PI * 2);
          ctx.strokeStyle = "#3ddc84";
          ctx.lineWidth = 3.0;
          ctx.stroke();
        }
      }
      ctx.restore();
    }

    // 2c-2. Explosive World Props (Gas Canisters, Propane Tanks, Fuel Barrels)
    if (tz.props) {
      for (const pr of tz.props.values()) {
        if (typeof pr.z === "number" && !isZOnPlayableMap(pr.z)) continue;
        if (getFloorIndexForZ(Number(pr.z || 0), pr.x, pr.y, 16) !== flIdx) continue;
        const pp = worldToMapPx(pr.x, pr.y);
        ctx.save();
        if (pr.exploded) {
          ctx.strokeStyle = "rgba(255, 110, 60, 0.55)";
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.moveTo(pp.x - 4, pp.y - 4); ctx.lineTo(pp.x + 4, pp.y + 4);
          ctx.moveTo(pp.x + 4, pp.y - 4); ctx.lineTo(pp.x - 4, pp.y + 4);
          ctx.stroke();
        } else {
          // Crisp orange-red canister / fuel barrel icon
          ctx.fillStyle = "rgba(255, 112, 48, 0.34)";
          ctx.strokeStyle = "#ff7b3b";
          ctx.lineWidth = 1.4;
          ctx.beginPath();
          ctx.rect(pp.x - 4.5, pp.y - 5.5, 9, 11);
          ctx.fill(); ctx.stroke();
          ctx.strokeStyle = "#ffd43b";
          ctx.lineWidth = 1.6;
          ctx.beginPath();
          ctx.moveTo(pp.x - 2.5, pp.y - 6.8); ctx.lineTo(pp.x + 2.5, pp.y - 6.8);
          ctx.stroke();
        }
        ctx.restore();
      }
    }

    // 2c-3. CO-OP Collectible Evidence (Dropped Weapons + Drugs / World Evidence — unified as "证物")
    // Supports real-time sparse trajectory interpolation (ev.path) when dropped weapons roll, fall across floors,
    // or get blasted across rooms by C2 / grenades / gunfire, with brief fading motion trails while moving!
    if (Array.isArray(state.replay.evidence) && state.replay.evidence.length) {
      const resolveEvidencePose = (ev, sampleT) => {
        const path = ev.path;
        if (!Array.isArray(path) || path.length < 2) {
          return { x: ev.x, y: ev.y, z: ev.z, moving: false, trailPts: null, trailFade: 0 };
        }
        const first = path[0];
        const last = path[path.length - 1];
        if (sampleT <= first[0]) {
          return { x: first[1], y: first[2], z: first[3], moving: false, trailPts: null, trailFade: 0 };
        }
        let ex = last[1], ey = last[2], ez = last[3];
        let moving = false;
        let segIdx = path.length - 1;
        let lastMoveEndT = last[0];
        for (let i = 1; i < path.length; i++) {
          const p0 = path[i - 1], p1 = path[i];
          const segDist = Math.hypot(p1[1] - p0[1], p1[2] - p0[2]) + Math.abs(p1[3] - p0[3]);
          if (sampleT <= p1[0]) {
            const span = Math.max(1, p1[0] - p0[0]);
            const f = Math.max(0, Math.min(1, (sampleT - p0[0]) / span));
            ex = p0[1] + (p1[1] - p0[1]) * f;
            ey = p0[2] + (p1[2] - p0[2]) * f;
            ez = p0[3] + (p1[3] - p0[3]) * f;
            segIdx = i;
            if (segDist >= 4) {
              moving = true;
              lastMoveEndT = sampleT;
            } else {
              // Currently sitting still between pre-move anchor and prior settle point
              lastMoveEndT = p0[0];
            }
            break;
          }
          if (segDist >= 4) lastMoveEndT = p1[0];
        }
        // Fade motion trail smoothly over 650ms after settling so rolling/blasted weapons read crisply without permanent clutter
        const trailAge = moving ? 0 : (sampleT - lastMoveEndT);
        let trailPts = null;
        let trailFade = 0;
        if (trailAge >= 0 && trailAge < 650) {
          trailFade = moving ? 1.0 : Math.max(0, 1 - trailAge / 650);
          // Collect only the current continuous movement burst (stopping at any prior stationary pause > 220ms)
          const pts = [];
          const windowStart = Math.max(first[0], lastMoveEndT - 2400);
          for (let k = segIdx; k >= 1; k--) {
            const pa = path[k - 1], pb = path[k];
            const d = Math.hypot(pb[1] - pa[1], pb[2] - pa[2]) + Math.abs(pb[3] - pa[3]);
            if (k < segIdx && d < 2 && (pb[0] - pa[0]) > 220) break;
            if (pa[0] < windowStart && pts.length > 0) break;
            if (k === segIdx) {
              pts.push([ex, ey, ez]);
            } else {
              pts.push([pb[1], pb[2], pb[3]]);
            }
            pts.push([pa[1], pa[2], pa[3]]);
          }
          if (pts.length >= 2) {
            pts.reverse();
            trailPts = pts;
          }
        }
        return { x: ex, y: ey, z: ez, moving, trailPts, trailFade };
      };

      for (const ev of state.replay.evidence) {
        if (tMs < ev.spawn_ms) continue;
        const isSecured = (ev.secure_ms >= 0 && tMs >= ev.secure_ms);
        const isDestroyed = (ev.destroy_ms >= 0 && tMs >= ev.destroy_ms);
        const isReclaimed = (ev.reclaim_ms >= 0 && tMs >= ev.reclaim_ms);
        const poseT = isSecured ? ev.secure_ms : (isDestroyed ? ev.destroy_ms : (isReclaimed ? ev.reclaim_ms : tMs));
        const pose = resolveEvidencePose(ev, poseT);
        const curEvFl = getFloorIndexForZ(Number(pose.z || 0), pose.x, pose.y, 16);

        // Draw brief fading dashed motion trail while evidence is rolling / flying (even across floors!)
        if (!isSecured && !isDestroyed && !isReclaimed && pose.trailPts && pose.trailPts.length >= 2 && pose.trailFade > 0.03) {
          const touchesCurFl = pose.trailPts.some(pt => getFloorIndexForZ(pt[2], pt[0], pt[1], 16) === flIdx);
          if (touchesCurFl) {
            ctx.save();
            ctx.setLineDash([3.5, 3]);
            ctx.lineCap = "round";
            for (let k = 0; k < pose.trailPts.length - 1; k++) {
              const a = pose.trailPts[k], b = pose.trailPts[k + 1];
              const aFl = getFloorIndexForZ(a[2], a[0], a[1], 16);
              const bFl = getFloorIndexForZ(b[2], b[0], b[1], 16);
              if (aFl !== flIdx && bFl !== flIdx) continue;
              const pA = worldToMapPx(a[0], a[1]);
              const pB = worldToMapPx(b[0], b[1]);
              const onSame = (aFl === flIdx && bFl === flIdx);
              ctx.globalAlpha = pose.trailFade * (onSame ? 0.75 : 0.32);
              ctx.strokeStyle = "#d8b4fe";
              ctx.lineWidth = onSame ? 1.8 : 1.2;
              ctx.beginPath();
              ctx.moveTo(pA.x, pA.y);
              ctx.lineTo(pB.x, pB.y);
              ctx.stroke();
            }
            ctx.restore();
          }
        }

        if (curEvFl !== flIdx) continue;
        const ep = worldToMapPx(pose.x, pose.y);
        if (isReclaimed) {
          // Dropped weapon reclaimed by a standing suspect: brief amber expanding ring, then cleanly disappears (NOT destroyed!)
          const age = tMs - ev.reclaim_ms;
          if (age < 1400) {
            const k = age / 1400;
            ctx.save();
            ctx.globalAlpha = (1 - k) * 0.85;
            ctx.beginPath();
            ctx.arc(ep.x, ep.y, 5.5 + k * 11, 0, Math.PI * 2);
            ctx.strokeStyle = "#fb923c";
            ctx.lineWidth = 1.6;
            ctx.stroke();
            ctx.restore();
          }
          continue;
        }
        ctx.save();
        if (isDestroyed) {
          const age = tMs - ev.destroy_ms;
          ctx.globalAlpha = age < 2500 ? 0.85 : 0.42;
          ctx.strokeStyle = "#ff5a5f";
          ctx.lineWidth = 1.8;
          ctx.beginPath();
          ctx.moveTo(ep.x - 4.5, ep.y - 4.5); ctx.lineTo(ep.x + 4.5, ep.y + 4.5);
          ctx.moveTo(ep.x + 4.5, ep.y - 4.5); ctx.lineTo(ep.x - 4.5, ep.y + 4.5);
          ctx.stroke();
          if (age < 2400) {
            const fa = Math.max(0, 1 - age / 2400);
            ctx.globalAlpha = fa;
            ctx.font = "bold 9px Segoe UI, sans-serif";
            ctx.fillStyle = "#ff8fa3";
            ctx.textAlign = "center";
            ctx.fillText(I18N.t("cvEvDestroyed"), ep.x, ep.y - 9);
          }
        } else if (isSecured) {
          const age = tMs - ev.secure_ms;
          if (age < 2400) {
            const k = age / 2400;
            ctx.globalAlpha = 1 - k;
            ctx.beginPath();
            ctx.arc(ep.x, ep.y, 7 + k * 14, 0, Math.PI * 2);
            ctx.strokeStyle = "#3ddc84";
            ctx.lineWidth = 1.8;
            ctx.stroke();
            ctx.font = "bold 9px Segoe UI, sans-serif";
            ctx.fillStyle = "#86efac";
            ctx.textAlign = "center";
            ctx.fillText(I18N.t("cvEvSecured"), ep.x, ep.y - 10 - k * 4);
          }
          ctx.globalAlpha = 0.42;
          ctx.fillStyle = "rgba(34, 197, 94, 0.24)";
          ctx.strokeStyle = "#3ddc84";
          ctx.lineWidth = 1.1;
          ctx.beginPath(); ctx.arc(ep.x, ep.y, 5.2, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
          ctx.fillStyle = "#bbf7d0";
          ctx.font = "bold 7.5px Consolas, sans-serif";
          ctx.textAlign = "center"; ctx.textBaseline = "middle";
          ctx.fillText("✓", ep.x, ep.y + 0.5);
        } else {
          // Active uncollected evidence ("证物") — distinct violet bag icon with gentle pulse (brighter halo while moving!)
          const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.007 + ep.x * 0.03);
          ctx.beginPath();
          ctx.arc(ep.x, ep.y, (pose.moving ? 11.2 : 9.5) + pulse * 2.2, 0, Math.PI * 2);
          ctx.strokeStyle = pose.moving ? "rgba(233, 213, 255, 0.85)" : `rgba(192, 132, 252, ${0.28 + 0.34 * pulse})`;
          ctx.lineWidth = pose.moving ? 1.8 : 1.3;
          ctx.stroke();

          ctx.fillStyle = pose.moving ? "rgba(168, 85, 247, 0.52)" : "rgba(168, 85, 247, 0.36)";
          ctx.strokeStyle = pose.moving ? "#f3e8ff" : "#d8b4fe";
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.rect(ep.x - 6, ep.y - 5.5, 12, 11);
          ctx.fill(); ctx.stroke();
          ctx.fillStyle = "#faf5ff";
          ctx.font = "bold 8.5px Microsoft YaHei, Segoe UI, sans-serif";
          ctx.textAlign = "center"; ctx.textBaseline = "middle";
          ctx.fillText(I18N.t("cvEvIcon"), ep.x, ep.y + 0.5);
        }
        ctx.restore();
      }
    }

    // 2d. Extraction Goals (VIP / Smash&Grab with real trigger range), Live Ground Briefcase, & Bomb POI fallback
    for (const poi of state.replay.pois || []) {
      if (poi.kind === "bomb" && hasStatefulBomb) continue;
      if (poi.kind === "briefcase") continue; // Rendered dynamically below via briefcaseState!
      if (typeof poi.z === "number" && !isZOnPlayableMap(poi.z)) continue;
      if (getFloorIndexForZ(Number(poi.z || 0), poi.x, poi.y, 80) !== flIdx) continue;
      const pp = worldToMapPx(poi.x, poi.y);
      ctx.save();
      if (poi.kind === "bomb") {
        ctx.fillStyle = "rgba(217, 72, 72, 0.28)";
        ctx.strokeStyle = "#ff6b6b";
        ctx.lineWidth = 1.8;
        ctx.beginPath(); ctx.arc(pp.x, pp.y, 10, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
        ctx.fillStyle = "#ffd2d2"; ctx.font = "bold 10px Consolas, sans-serif";
        ctx.textAlign = "center"; ctx.textBaseline = "middle";
        ctx.fillText("B", pp.x, pp.y + 0.5);
      } else if (poi.kind === "vip_goal" || poi.kind === "item_goal") {
        const isVip = (poi.kind === "vip_goal");
        const rawRad = (Number(poi.radius) >= 10) ? Number(poi.radius) : (isVip ? 42 : 52);
        // Effective UE2 cylinder Touch reach = Goal.CollisionRadius + Pawn.CollisionRadius (~24 UU)
        const reachPx = Math.max(16, (rawRad + 24) * scMap);
        const corePx = Math.max(11, rawRad * scMap);
        const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.006);
        const fillCol = isVip ? `rgba(52, 211, 153, ${0.14 + 0.08 * pulse})` : `rgba(251, 191, 36, ${0.14 + 0.08 * pulse})`;
        const strokeCol = isVip ? "#34d399" : "#fbbf24";
        const textCol = isVip ? "#d1fae5" : "#fef3c7";

        // Outer effective extraction trigger range
        ctx.beginPath(); ctx.arc(pp.x, pp.y, reachPx, 0, Math.PI * 2);
        ctx.fillStyle = fillCol; ctx.fill();
        ctx.setLineDash([5, 3]);
        ctx.strokeStyle = strokeCol; ctx.lineWidth = 1.7; ctx.stroke();
        ctx.setLineDash([]);

        // Inner goal object boundary
        ctx.beginPath(); ctx.arc(pp.x, pp.y, corePx, 0, Math.PI * 2);
        ctx.strokeStyle = isVip ? "rgba(110, 231, 183, 0.55)" : "rgba(253, 224, 71, 0.55)";
        ctx.lineWidth = 1.0; ctx.stroke();

        // Center extraction icon & label
        ctx.fillStyle = isVip ? "rgba(6, 78, 59, 0.9)" : "rgba(120, 53, 15, 0.9)";
        ctx.strokeStyle = strokeCol; ctx.lineWidth = 1.5;
        ctx.beginPath(); ctx.arc(pp.x, pp.y, 9.5, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
        ctx.fillStyle = textCol; ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
        ctx.textAlign = "center"; ctx.textBaseline = "middle";
        ctx.fillText(I18N.t("cvExtractIcon"), pp.x, pp.y + 0.5);

        const gLbl = isVip ? I18N.t("cvVipExtract") : I18N.t("cvCaseExtract");
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const lw = ctx.measureText(gLbl).width + 8;
        ctx.fillStyle = "rgba(8, 13, 20, 0.85)";
        ctx.fillRect(pp.x - lw * 0.5, pp.y + Math.max(12, reachPx * 0.55), lw, 13);
        ctx.fillStyle = textCol;
        ctx.fillText(gLbl, pp.x, pp.y + Math.max(12, reachPx * 0.55) + 6.5);
      }
      ctx.restore();
    }

    // 2e. Dynamic Smash & Grab Briefcase (when dropped / sitting on ground; when carried it renders on the carrier!)
    if (briefcaseState && !briefcaseState.holder && !briefcaseState.extracted) {
      const bFl = getFloorIndexForZ(Number(briefcaseState.z || 0), briefcaseState.x, briefcaseState.y, 16);
      if (bFl === flIdx) {
        const bp = worldToMapPx(briefcaseState.x, briefcaseState.y);
        const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.01);
        ctx.save();
        // Pulsing amber beacon ring
        ctx.beginPath();
        ctx.arc(bp.x, bp.y, 11 + pulse * 6, 0, Math.PI * 2);
        ctx.strokeStyle = `rgba(251, 191, 36, ${0.75 - pulse * 0.45})`;
        ctx.lineWidth = 1.6;
        ctx.stroke();
        // Briefcase body + handle
        ctx.fillStyle = "#f59e0b";
        ctx.strokeStyle = "#fef3c7";
        ctx.lineWidth = 1.4;
        ctx.fillRect(bp.x - 7.5, bp.y - 5, 15, 10.5);
        ctx.strokeRect(bp.x - 7.5, bp.y - 5, 15, 10.5);
        ctx.beginPath();
        ctx.moveTo(bp.x - 3, bp.y - 5);
        ctx.lineTo(bp.x - 3, bp.y - 7.8);
        ctx.lineTo(bp.x + 3, bp.y - 7.8);
        ctx.lineTo(bp.x + 3, bp.y - 5);
        ctx.stroke();
        // Label
        ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
        const bcTxt = I18N.t("cvBriefcase"); const tw = ctx.measureText(bcTxt).width + 6;
        ctx.fillStyle = "rgba(8, 13, 20, 0.86)";
        ctx.fillRect(bp.x - tw * 0.5, bp.y + 8, tw, 12);
        ctx.fillStyle = "#fde68a";
        ctx.textAlign = "center"; ctx.textBaseline = "middle";
        ctx.fillText(bcTxt, bp.x, bp.y + 14);
        ctx.restore();
      }
    }

    // 3. 移动轨迹尾迹（死亡复活后自动重置，仅展示当前本次生命周期的行动轨迹）
    if (state.showTrails) {
      const absentTrails = (shoutRoeStates && shoutRoeStates.absentPlayerUnits) ? shoutRoeStates.absentPlayerUnits : null;
      for (const pMeta of state.replay.players) {
        if (pMeta.role === "sniper") continue;
        if (absentTrails && absentTrails.has(pMeta.id)) continue;
        const tr = state.replay.unitTracks.get(pMeta.id);
        if (!tr || tr.length < 2) continue;
        // Locate latest sample <= tMs
        let endIdx = -1;
        for (let i = 0; i < tr.length; i++) {
          if (tr[i].t <= tMs) endIdx = i; else break;
        }
        if (endIdx < 1) continue;
        // If unit is currently dead, anchor at the end of the life they just died in (unless dead > 10s)
        let anchorIdx = endIdx;
        if (!tr[endIdx].alive) {
          let lastAlive = -1;
          for (let i = endIdx - 1; i >= 0; i--) {
            if (tr[i].alive) { lastAlive = i; break; }
          }
          if (lastAlive < 1 || (tMs - tr[lastAlive].t) > 10000) continue;
          anchorIdx = lastAlive;
        }
        // Scan backward to find exact start of THIS life (reset after death, teleport respawn, or despawn gap!)
        let lifeStartIdx = 0;
        for (let i = anchorIdx; i > 0; i--) {
          const cur = tr[i], prev = tr[i - 1];
          const dtGap = cur.t - prev.t;
          const jumpXY = Math.hypot(cur.x - prev.x, cur.y - prev.y);
          const jumpZ = Math.abs(cur.z - prev.z);
          if (!prev.alive || dtGap > 4000 || jumpXY > 320 || jumpZ > 180) {
            lifeStartIdx = i;
            break;
          }
        }

        const isFollow = (state.selectedPlayerId === pMeta.id || state.trackingPlayerId === pMeta.id);
        ctx.beginPath();
        let started = false;
        for (let i = lifeStartIdx; i <= anchorIdx; i++) {
          const s = tr[i];
          if (!isFollow && tMs - s.t > 14000) continue;
          if (getUnitFloorIdx(s) !== flIdx) { started = false; continue; }
          const pt = worldToMapPx(s.x, s.y);
          if (!started) { ctx.moveTo(pt.x, pt.y); started = true; } else { ctx.lineTo(pt.x, pt.y); }
        }
        const anchorSquad = (pMeta.role === "sniper" || pMeta.role === "ai_ally")
          ? pMeta.squad
          : (pMeta.team === "swat"
              ? (tr[anchorIdx].redSquad ? "red" : (state.replay.hasFrameRedFlag ? (state.replay.is_coop ? "blue" : "") : pMeta.squad))
              : "");
        const palT = unitPalette(pMeta.team, anchorSquad);
        ctx.strokeStyle = isFollow ? palT.trailFollow : palT.trail;
        ctx.lineWidth = isFollow ? 2.5 : 1.5;
        ctx.stroke();
      }
    }

    // 3b. 实时飞行中的投掷物轨迹 (v2 projectiles[], 60fps 连续插值 + 跨楼层全程可视化与楼层穿越标记)
    for (const pr of state.replay.projectiles || []) {
      if (!pr.path || !pr.path.length) continue;
      const isGlow = (pr.kind === "lightstick");
      const isBaton = (pr.kind === "baton");
      const lastRaw = pr.path[pr.path.length - 1];
      const glowDurMs = (Number(pr.duration || 0) > 0) ? Number(pr.duration) * 1000 : Infinity;
      const endMs = isGlow ? (pr.start_ms + glowDurMs) : (pr.det_ms >= 0 ? pr.det_ms : lastRaw[0] + 600);
      const trailKeepMs = isBaton ? 650 : 220;
      if (tMs < pr.start_ms || tMs > endMs + trailKeepMs) continue;

      if (isGlow) {
        // Lightsticks land on the floor within ~0.5..1.2s; later Karma physics bumps/kicks by walking officers
        // should NOT keep it stuck in flight-trail mode for 10-40s! Detect landing and render crisp lightstick icon.
        let landIdx = pr.path.length - 1;
        if (pr.det_ms >= pr.start_ms) {
          for (let i = 0; i < pr.path.length; i++) {
            landIdx = i;
            if (pr.path[i][0] >= pr.det_ms) break;
          }
        } else {
          const z0 = pr.path[0][3];
          for (let i = 1; i < pr.path.length; i++) {
            const curP = pr.path[i];
            const dtFromStart = curP[0] - pr.start_ms;
            if (dtFromStart < 280) continue;
            const nextP = (i + 1 < pr.path.length) ? pr.path[i + 1] : null;
            const zSettled = !nextP || (Math.abs(nextP[3] - curP[3]) < 3.5 && curP[3] < z0 - 18);
            if (zSettled || dtFromStart >= 1300) {
              landIdx = i;
              break;
            }
          }
        }
        const landPt = pr.path[landIdx];
        const landMs = (pr.det_ms >= pr.start_ms) ? pr.det_ms : Math.min(landPt[0], pr.start_ms + 1350);
        if (tMs >= landMs) {
          // After landing, NEVER draw a flight trajectory line — render the glowing Lightstick icon directly,
          // and smoothly follow any later real floor displacement (e.g. kicked by an officer / pushed by C2 / down stairs)!
          let gx = landPt[1], gy = landPt[2], gz = landPt[3];
          if (tMs >= lastRaw[0]) {
            gx = lastRaw[1]; gy = lastRaw[2]; gz = lastRaw[3];
          } else {
            for (let i = landIdx; i < pr.path.length - 1; i++) {
              const pA = pr.path[i], pB = pr.path[i + 1];
              if (tMs < pB[0]) {
                const span = Math.max(1, pB[0] - pA[0]);
                // Hold stationary across long idle gaps (legacy demos without pre-move anchor) to avoid ghost-gliding
                let f = 0;
                if (span <= 600) {
                  f = Math.max(0, Math.min(1, (tMs - pA[0]) / span));
                } else if (tMs >= pB[0] - 180) {
                  f = Math.max(0, Math.min(1, (tMs - (pB[0] - 180)) / 180));
                }
                gx = pA[1] + (pB[1] - pA[1]) * f;
                gy = pA[2] + (pB[2] - pA[2]) * f;
                gz = pA[3] + (pB[3] - pA[3]) * f;
                break;
              }
            }
          }
          if (getFloorIndexForZ(gz, gx, gy, 16) === flIdx) {
            const gp = worldToMapPx(gx, gy);
            const glowFade = Number.isFinite(endMs) ? Math.max(0, Math.min(1, (endMs - tMs) / 3000)) : 1.0;
            if (glowFade > 0.01) {
              ctx.save();
              ctx.globalAlpha = glowFade;
              const grad = ctx.createRadialGradient(gp.x, gp.y, 1.5, gp.x, gp.y, 13);
              grad.addColorStop(0, "rgba(190, 242, 100, 0.55)");
              grad.addColorStop(0.55, "rgba(163, 230, 53, 0.24)");
              grad.addColorStop(1, "rgba(163, 230, 53, 0)");
              ctx.fillStyle = grad;
              ctx.beginPath(); ctx.arc(gp.x, gp.y, 13, 0, Math.PI * 2); ctx.fill();
              ctx.translate(gp.x, gp.y);
              ctx.rotate(-0.45);
              ctx.fillStyle = "#bef264";
              ctx.strokeStyle = "#1a2e05";
              ctx.lineWidth = 0.9;
              ctx.beginPath();
              ctx.roundRect ? ctx.roundRect(-4.6, -1.7, 9.2, 3.4, 1.5) : ctx.rect(-4.6, -1.7, 9.2, 3.4);
              ctx.fill();
              ctx.stroke();
              ctx.fillStyle = "#f7fee7";
              ctx.fillRect(-3.0, -0.6, 6.0, 1.2);
              ctx.restore();
            }
          }
          continue;
        }
      }

      // Check whether this projectile ever visits this floor (so unrelated floors stay uncluttered)
      const touchesThisFloor = pr.path.some(pt => getFloorIndexForZ(pt[3], pt[1], pt[2], 16) === flIdx);
      if (!touchesThisFloor) continue;

      const pCol = pr.kind === "gas" ? "#52e39a"
        : (pr.kind === "sting" ? "#ff7043"
        : (pr.kind === "baton" ? "#d8b4fe"
        : (pr.kind === "rpg" ? "#ff4500"
        : (pr.kind === "gl_frag" ? "#ff6b35"
        : (pr.kind === "suicide_vest" ? "#ff1744"
        : (pr.kind === "frag" ? "#ff5a5f"
        : (pr.kind === "smoke" ? "#cbd5e1"
        : (isGlow ? "#a3e635" : "#a6f0ff"))))))));

      // Build continuous 60fps-interpolated polyline from thrower origin to current live position
      const pts = [];
      for (let i = 0; i < pr.path.length; i++) {
        const pt = pr.path[i];
        if (pt[0] > tMs) {
          if (i > 0) {
            const prev = pr.path[i - 1];
            const span = Math.max(1, pt[0] - prev[0]);
            const a = Math.max(0, Math.min(1, (tMs - prev[0]) / span));
            const ix = prev[1] + (pt[1] - prev[1]) * a;
            const iy = prev[2] + (pt[2] - prev[2]) * a;
            const iz = prev[3] + (pt[3] - prev[3]) * a;
            const mp = worldToMapPx(ix, iy);
            pts.push({ x: mp.x, y: mp.y, z: iz, fl: getFloorIndexForZ(iz, ix, iy, 16) });
          }
          break;
        }
        const mp = worldToMapPx(pt[1], pt[2]);
        pts.push({ x: mp.x, y: mp.y, z: pt[3], fl: getFloorIndexForZ(pt[3], pt[1], pt[2], 16) });
      }
      if (!pts.length) continue;

      ctx.save();
      if (pr.kind === "suicide_vest") {
        // Suicide Vest charge detonates in-place on the bomber (never thrown) -> pulsing crimson ignition core
        const head = pts[pts.length - 1];
        if (head.fl === flIdx && (pr.det_ms < 0 || tMs <= pr.det_ms + 80)) {
          const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.06);
          ctx.globalAlpha = 0.95;
          ctx.beginPath(); ctx.arc(head.x, head.y, 7 + pulse * 5, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(255, 23, 68, 0.36)"; ctx.fill();
          ctx.strokeStyle = "#ff1744"; ctx.lineWidth = 2.0; ctx.stroke();
          ctx.beginPath(); ctx.arc(head.x, head.y, 3.4, 0, Math.PI * 2);
          ctx.fillStyle = "#fff1f2"; ctx.fill();
        }
        ctx.restore();
        continue;
      }

      // Draw launch/throw-origin anchor dot on operator's start point
      const p0 = pts[0];
      ctx.globalAlpha = (p0.fl === flIdx) ? 0.85 : 0.35;
      ctx.strokeStyle = pCol;
      ctx.lineWidth = 1.4;
      ctx.beginPath(); ctx.arc(p0.x, p0.y, 3.0, 0, Math.PI * 2); ctx.stroke();

      // Draw each segment: solid rocket trail for RPG, dashed arc for thrown/GL projectiles
      const isRpgRocket = (pr.kind === "rpg");
      for (let i = 1; i < pts.length; i++) {
        const a = pts[i - 1], b = pts[i];
        const onCur = (a.fl === flIdx || b.fl === flIdx);
        ctx.globalAlpha = onCur ? 0.95 : 0.32;
        ctx.strokeStyle = pCol;
        ctx.lineWidth = onCur ? (isRpgRocket ? 2.8 : 2.0) : 1.3;
        ctx.setLineDash(isRpgRocket ? (onCur ? [] : [3, 3]) : (onCur ? [5, 3] : [2, 4]));
        ctx.beginPath();
        ctx.moveTo(a.x, a.y);
        ctx.lineTo(b.x, b.y);
        ctx.stroke();

        // Cross-floor transition badge (e.g. ▲2F or ▼1F)
        if (a.fl !== b.fl) {
          const mx = (a.x + b.x) * 0.5, my = (a.y + b.y) * 0.5;
          const targetFl = state.meta.floors[b.fl];
          const arrow = b.fl > a.fl ? "▲" : "▼";
          const lbl = `${arrow}${targetFl ? targetFl.label : ""}`;
          ctx.save();
          ctx.setLineDash([]);
          ctx.globalAlpha = 0.9;
          ctx.font = "bold 9px Consolas, sans-serif";
          const tw = ctx.measureText(lbl).width + 6;
          ctx.fillStyle = "rgba(8, 13, 20, 0.85)";
          ctx.fillRect(mx - tw * 0.5, my - 7, tw, 13);
          ctx.strokeStyle = pCol;
          ctx.lineWidth = 0.9;
          ctx.strokeRect(mx - tw * 0.5, my - 7, tw, 13);
          ctx.fillStyle = pCol;
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText(lbl, mx, my);
          ctx.restore();
        }
      }

      ctx.setLineDash([]);
      const head = pts[pts.length - 1];
      if (pr.det_ms < 0 || tMs <= pr.det_ms) {
        if (head.fl === flIdx) {
          ctx.globalAlpha = 1.0;
          if (isRpgRocket) {
            ctx.fillStyle = "rgba(255, 160, 48, 0.45)";
            ctx.beginPath(); ctx.arc(head.x, head.y, 7.2, 0, Math.PI * 2); ctx.fill();
            ctx.fillStyle = "#ff5722";
            ctx.strokeStyle = "#fff3e0";
            ctx.lineWidth = 1.4;
            ctx.beginPath(); ctx.arc(head.x, head.y, 4.4, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
          } else {
            ctx.fillStyle = pCol;
            ctx.strokeStyle = "#080d14";
            ctx.lineWidth = 1.3;
            ctx.beginPath(); ctx.arc(head.x, head.y, isBaton ? 3.5 : 4.3, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
          }
        } else {
          ctx.globalAlpha = 0.45;
          ctx.strokeStyle = pCol;
          ctx.lineWidth = 1.6;
          ctx.beginPath(); ctx.arc(head.x, head.y, 4.0, 0, Math.PI * 2); ctx.stroke();
        }
      } else if (isBaton && head.fl === flIdx) {
        const settleFade = Math.max(0, 1 - (tMs - pr.det_ms) / 650);
        if (settleFade > 0.02) {
          ctx.globalAlpha = settleFade * 0.9;
          ctx.fillStyle = "#d8b4fe";
          ctx.strokeStyle = "#2e1065";
          ctx.lineWidth = 1.1;
          ctx.beginPath(); ctx.arc(head.x, head.y, 3.0, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
        }
      }
      ctx.restore();
    }

    // Helper: trace true wall-occluded blast polygon when poly[] (72 rays in UU) is present, else circle.
    // For persistent clouds (gas/smoke), liveGasClip dynamically clips closed doors AND smoothly spreads gas into newly opened doors!
    const traceBlastArea = (cx, cy, clipUU, poly, liveGasClip) => {
      const sc = state.meta.canvas.scale;
      ctx.beginPath();
      if (Array.isArray(poly) && poly.length >= 8) {
        const n = poly.length;
        const useDynDoors = Boolean(liveGasClip && liveGasClip.doors && liveGasClip.doors.length);
        for (let k = 0; k < n; k++) {
          const ang = (k * Math.PI * 2) / n;
          let rayUU = Math.min(poly[k], clipUU);
          if (useDynDoors && rayUU > 4) {
            const dx = Math.cos(ang), dy = Math.sin(ang);
            const ox = liveGasClip.wx, oy = liveGasClip.wy;
            for (let di = 0; di < liveGasClip.doors.length; di++) {
              const dr = liveGasClip.doors[di];
              const sx = dr.bx - dr.ax, sy = dr.by - dr.ay;
              const denom = dx * sy - dy * sx;
              if (Math.abs(denom) < 1e-5) continue;
              const qpx = dr.ax - ox, qpy = dr.ay - oy;
              const t = (qpx * sy - qpy * sx) / denom;
              const u = (qpx * dy - qpy * dx) / denom;
              if (t > 2 && t < rayUU && u >= -0.06 && u <= 1.06) {
                if (dr.closed) {
                  rayUU = t;
                } else if (dr.openStartMs >= liveGasClip.evT) {
                  // Door opened AFTER gas detonated -> smoothly billow gas through doorway over 1400ms!
                  const dtOpen = liveGasClip.tMs - dr.openStartMs;
                  if (dtOpen <= 0) {
                    rayUU = t;
                  } else if (dtOpen < 1400) {
                    const e = 1 - Math.pow(1 - dtOpen / 1400, 2.2);
                    rayUU = t + (rayUU - t) * e;
                  }
                }
              }
            }
          }
          const rPx = rayUU * sc;
          const vx = cx + Math.cos(ang) * rPx;
          const vy = cy + Math.sin(ang) * rPx;
          if (k === 0) ctx.moveTo(vx, vy); else ctx.lineTo(vx, vy);
        }
        ctx.closePath();
      } else {
        ctx.arc(cx, cy, clipUU * sc, 0, Math.PI * 2);
      }
    };

    // Helper: trace wall-occluded directional cone (for C2 breach lethal & stun sectors)
    const traceBlastCone = (cx, cy, clipUU, centerYawDeg, coneAngleDeg, poly) => {
      const sc = state.meta.canvas.scale;
      const centerRad = (centerYawDeg * Math.PI) / 180;
      const halfRad = (Math.min(360, Math.max(5, coneAngleDeg)) * 0.5 * Math.PI) / 180;
      const steps = Math.max(16, Math.round(coneAngleDeg / 3));
      const hasPoly = Array.isArray(poly) && poly.length >= 8;
      const samplePoly = (ang) => {
        if (!hasPoly) return clipUU;
        const n = poly.length;
        const norm = ((ang % (Math.PI * 2)) + Math.PI * 2) % (Math.PI * 2);
        const f = (norm / (Math.PI * 2)) * n;
        const i0 = Math.floor(f) % n;
        const i1 = (i0 + 1) % n;
        const t = f - Math.floor(f);
        const d = poly[i0] + (poly[i1] - poly[i0]) * t;
        return Math.min(clipUU, d);
      };
      ctx.beginPath();
      ctx.moveTo(cx, cy);
      for (let i = 0; i <= steps; i++) {
        const ang = centerRad - halfRad + (i / steps) * (halfRad * 2);
        const rPx = samplePoly(ang) * sc;
        ctx.lineTo(cx + Math.cos(ang) * rPx, cy + Math.sin(ang) * rPx);
      }
      ctx.closePath();
    };

    // 3c. 预计算本帧所有单位的立足点与侧身/侧头实际探出位置（含大侧身/侧头阵亡倒地保留），确保弹道、受击与单位渲染像素级对齐
    const playerVisualMap = new Map();
    for (const pl of players) {
      const footPt = worldToMapPx(pl.x, pl.y);
      const bodyRad = (pl.yaw * Math.PI) / 180;
      const viewRad = ((typeof pl.viewYaw === "number" ? pl.viewYaw : pl.yaw) * Math.PI) / 180;
      const isAliveActive = Boolean(pl.alive && !pl.incap && !pl.arrested);
      const leanDir = isAliveActive ? (pl.lean || 0) : 0;
      const tiltDir = isAliveActive ? (pl.tilt || 0) : 0;
      const hasPeek = (leanDir !== 0 || tiltDir !== 0);
      const fallLeanDir = !isAliveActive ? (pl.fallLean || 0) : 0;
      const fallTiltDir = !isAliveActive ? (pl.fallTilt || 0) : 0;
      const hasFallLean = (fallLeanDir !== 0 || fallTiltDir !== 0);
      const effLeanDir = hasPeek ? leanDir : fallLeanDir;
      const effTiltDir = hasPeek ? tiltDir : fallTiltDir;
      const effLeanRad = hasPeek
        ? bodyRad
        : (((typeof pl.fallYaw === "number" ? pl.fallYaw : pl.yaw) * Math.PI) / 180);
      const rightX = -Math.sin(effLeanRad), rightY = Math.cos(effLeanRad);
      let signedLeanPx = 0;
      if (effLeanDir !== 0) {
        const extra = (effTiltDir === effLeanDir) ? 1.15 : 1.0;
        // Match SWAT4 SwatPawn.ini LeanHorizontalDistance = 44.0 UU (and recorder ComputeLeanedFireOrigin = 44.0f)
        signedLeanPx = effLeanDir * Math.max(9.5, 44 * scMap) * extra;
      } else if (effTiltDir !== 0) {
        signedLeanPx = effTiltDir * Math.max(5.5, 18 * scMap);
      }
      const drawPt = (hasPeek || hasFallLean)
        ? { x: footPt.x + rightX * signedLeanPx, y: footPt.y + rightY * signedLeanPx }
        : footPt;
      pl._drawPt = drawPt;
      playerVisualMap.set(pl.id, {
        pl, footPt, drawPt, bodyRad, viewRad, isAliveActive, leanDir, tiltDir, hasPeek, hasFallLean,
        flIdx: getUnitFloorIdx(pl),
      });
    }
    const resolveFireOriginPx = (ev, wx, wy, wz) => {
      const rawPt = worldToMapPx(wx, wy);
      const vis = ev && ev.actor ? playerVisualMap.get(ev.actor) : null;
      if (vis && (vis.hasPeek || vis.hasFallLean) && vis.flIdx === getFloorIndexForZ(wz, wx, wy, vis.pl.crouch ? 56 : 72)) {
        if (Math.hypot(wx - vis.pl.x, wy - vis.pl.y) <= 68) {
          return vis.drawPt;
        }
      }
      return rawPt;
    };

    // 4. 战术道具、开火、喷雾与电击事件动效 (支持 3D 俯仰落点 tz、跨楼层弹道、以及空中/叠层爆炸 ▲/▼ 叠加展示)
    const blastExpandFrac = (ageMs, expandMs) => {
      const u = Math.max(0, Math.min(1, ageMs / Math.max(1, expandMs)));
      return 0.22 + 0.78 * (1 - Math.pow(1 - u, 3));
    };
    const drawBlastFloorArrow = (px, py, srcFl, curFl, accentColor, fadeAlpha, isImpacted) => {
      if (srcFl === curFl || fadeAlpha <= 0.04) return;
      const arrow = srcFl > curFl ? "▲" : "▼";
      const srcLbl = (state.meta && state.meta.floors && state.meta.floors[srcFl])
        ? state.meta.floors[srcFl].label : `#${srcFl + 1}`;
      const txt = `${arrow} ${srcLbl}`;
      ctx.save();
      ctx.globalAlpha = Math.max(0.22, Math.min(1, fadeAlpha * (isImpacted ? 0.98 : 0.78)));
      const fs = Math.max(11, Math.min(18, 11 / Math.max(0.45, Math.min(1.0, state.zoom || 1))));
      ctx.font = `bold ${fs.toFixed(1)}px Consolas, Microsoft YaHei, sans-serif`;
      const tw = ctx.measureText(txt).width + 12;
      const bh = fs + 7;
      ctx.fillStyle = "rgba(8, 13, 20, 0.90)";
      ctx.fillRect(px - tw * 0.5, py - bh * 0.5, tw, bh);
      ctx.strokeStyle = accentColor;
      ctx.lineWidth = Math.max(1.3, 1.4 / Math.max(0.5, Math.min(1.0, state.zoom || 1)));
      ctx.strokeRect(px - tw * 0.5, py - bh * 0.5, tw, bh);
      ctx.fillStyle = "#f4f9ff";
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(txt, px, py + 0.5);
      ctx.restore();
    };
    for (const ev of state.replay.events || []) {
      const evT = ev.t;
      const age = tMs - evT;
      if (age < 0) break;
      const startFl = getFloorIndexForZ(ev.z, ev.x, ev.y, getEventZOff(ev));
      const effFl = (typeof ev.eff_z === "number") ? getFloorIndexForZ(ev.eff_z, ev.x, ev.y, 16) : startFl;
      const has3DEnd = (ev.tx !== null && ev.ty !== null);
      const endFl = has3DEnd ? getFloorIndexForZ(typeof ev.tz === "number" ? ev.tz : ev.z, ev.tx, ev.ty, 12) : startFl;
      const sameFloor = (startFl === flIdx);
      const endsHere = (endFl === flIdx);
      const hasMultiPath = (ev.type === "fire" && Array.isArray(ev.bpath) && ev.bpath.length >= 3);
      const pathTouchesFloor = hasMultiPath && ev.bpath.some(n => getFloorIndexForZ(n[2], n[0], n[1], 12) === flIdx);
      const isBlastEvent =
        (ev.type === "grenade_detonate" && ev.gadget !== "lightstick") ||
        ev.type === "prop_explode" ||
        (ev.type === "trap_trigger" && ev.gadget !== "zone") ||
        ev.type === "script_blast" ||
        ((ev.type === "door_breach" || ev.type === "door_detach") && ev.gadget === "c2" && ev.radius > 0 && ev.angle > 0);
      const isZeroBlastPoly = Boolean(ev._zeroPoly);
      const hitsThisFloor = !isZeroBlastPoly && (Boolean(ev._affectedFloors && ev._affectedFloors.has(flIdx)) || (effFl === flIdx));
      const originImpactedOtherFl = isZeroBlastPoly
        ? startFl
        : ((effFl !== startFl)
          ? effFl
          : ((ev._affectedFloors && ev._affectedFloors.size) ? ev._affectedFloors.values().next().value : startFl));
      const showCrossFloorBlast = !isZeroBlastPoly && isBlastEvent && !sameFloor && state.meta.floors.length > 1 && (hitsThisFloor || !state.splitMode);
      if (!sameFloor && !endsHere && !pathTouchesFloor && !showCrossFloorBlast) continue;

      const isTaserShot = (ev.type === "taser") || (ev.type === "fire" && (ev.gadget === "taser" || isTaserWeaponName(ev.weapon)));
      const fireActorMeta = (ev.actor && state.replay.playerMap) ? state.replay.playerMap.get(ev.actor) : null;
      const isSniperShot = !isTaserShot && ev.type === "fire" &&
        (ev.gadget === "sniper" || isSniperWeaponName(ev.weapon) || (fireActorMeta && fireActorMeta.role === "sniper"));
      if (!isTaserShot && (ev.type === "fire" || ev.type === "gl_fire" || ev.type === "rpg_fire")) {
        const isRpg = (ev.type === "rpg_fire");
        const life = isSniperShot ? 920 : (isRpg ? 680 : (ev.type === "gl_fire" ? 550 : (hasMultiPath ? 520 : 340)));
        if (age < life && has3DEnd) {
          const alpha = 1 - age / life;
          ctx.save();
          if (hasMultiPath) {
            // Multi-segment bullet tracer: supports door/cover penetration (tag=1) & SEF/FR/FRTE ricochet bounces (tag=2)!
            let bounced = false;
            let penetrated = false;
            for (let k = 0; k < ev.bpath.length - 1; k++) {
              const a = ev.bpath[k], b = ev.bpath[k + 1];
              const aFl = getFloorIndexForZ(a[2], a[0], a[1], k === 0 ? 64 : 12), bFl = getFloorIndexForZ(b[2], b[0], b[1], 12);
              const segOnCur = (aFl === flIdx || bFl === flIdx);
              if (!segOnCur) {
                if (b[3] === 1) penetrated = true;
                if (b[3] === 2) bounced = true;
                continue;
              }
              const pa = (k === 0) ? resolveFireOriginPx(ev, a[0], a[1], a[2]) : worldToMapPx(a[0], a[1]);
              const pb = worldToMapPx(b[0], b[1]);
              const segCross = (aFl !== bFl);
              const segAlpha = (segCross && aFl !== flIdx && !isSniperShot) ? alpha * 0.58 : alpha;
              if (bounced) {
                // Ricocheted bounce leg: vivid cyan-white dashed ray
                ctx.setLineDash([5, 3]);
                ctx.strokeStyle = `rgba(110, 238, 255, ${segAlpha * 0.96})`;
                ctx.lineWidth = 2.0;
              } else if (penetrated) {
                // Post-penetration leg behind door/cover: bright amber-orange tracer (lime-gold for sniper)
                ctx.setLineDash(segCross ? [4, 3] : [7, 2]);
                ctx.strokeStyle = isSniperShot
                  ? `rgba(163, 230, 53, ${segAlpha * 0.96})`
                  : `rgba(255, 168, 72, ${segAlpha * 0.94})`;
                ctx.lineWidth = isSniperShot ? 2.4 : 1.95;
              } else if (isSniperShot) {
                // High-visibility sniper laser-emerald tracer with bright white core
                ctx.setLineDash(segCross ? [10, 3] : []);
                ctx.strokeStyle = `rgba(52, 211, 153, ${segAlpha * 0.96})`;
                ctx.lineWidth = 3.2;
                ctx.beginPath(); ctx.moveTo(pa.x, pa.y); ctx.lineTo(pb.x, pb.y); ctx.stroke();
                ctx.strokeStyle = `rgba(236, 253, 245, ${segAlpha * 0.92})`;
                ctx.lineWidth = 1.25;
              } else {
                ctx.setLineDash(segCross ? [6, 3] : []);
                ctx.strokeStyle = `rgba(255, 224, 102, ${segAlpha * 0.95})`;
                ctx.lineWidth = 2.15;
              }
              ctx.beginPath(); ctx.moveTo(pa.x, pa.y); ctx.lineTo(pb.x, pb.y); ctx.stroke();
              ctx.setLineDash([]);

              // Muzzle flash on hop 0
              if (k === 0 && aFl === flIdx) {
                ctx.fillStyle = isSniperShot ? `rgba(167, 243, 208, ${alpha})` : `rgba(255, 245, 180, ${alpha})`;
                ctx.beginPath(); ctx.arc(pa.x, pa.y, (isSniperShot ? 5.8 : 4.5) * alpha + 1.5, 0, Math.PI * 2); ctx.fill();
              }

              // Intermediate penetration (tag=1) or ricochet (tag=2) spark marker
              const bTag = b[3];
              if (bFl === flIdx) {
                if (bTag === 1) {
                  // Door / cover penetration diamond ◆
                  const d = 3.2 * alpha + 2.0;
                  ctx.fillStyle = isSniperShot ? `rgba(110, 231, 183, ${alpha})` : `rgba(255, 160, 56, ${alpha})`;
                  ctx.strokeStyle = `rgba(255, 240, 200, ${alpha * 0.9})`;
                  ctx.lineWidth = 1.0;
                  ctx.beginPath();
                  ctx.moveTo(pb.x, pb.y - d); ctx.lineTo(pb.x + d, pb.y);
                  ctx.lineTo(pb.x, pb.y + d); ctx.lineTo(pb.x - d, pb.y);
                  ctx.closePath(); ctx.fill(); ctx.stroke();
                } else if (bTag === 2) {
                  // Ricochet 4-point star spark ✦
                  const sr = 4.6 * alpha + 2.4;
                  ctx.strokeStyle = `rgba(140, 245, 255, ${alpha})`;
                  ctx.lineWidth = 1.6;
                  ctx.beginPath();
                  ctx.moveTo(pb.x - sr, pb.y); ctx.lineTo(pb.x + sr, pb.y);
                  ctx.moveTo(pb.x, pb.y - sr); ctx.lineTo(pb.x, pb.y + sr);
                  ctx.moveTo(pb.x - sr * 0.65, pb.y - sr * 0.65); ctx.lineTo(pb.x + sr * 0.65, pb.y + sr * 0.65);
                  ctx.moveTo(pb.x + sr * 0.65, pb.y - sr * 0.65); ctx.lineTo(pb.x - sr * 0.65, pb.y + sr * 0.65);
                  ctx.stroke();
                  ctx.fillStyle = `rgba(240, 253, 255, ${alpha})`;
                  ctx.beginPath(); ctx.arc(pb.x, pb.y, 2.2 * alpha + 0.8, 0, Math.PI * 2); ctx.fill();
                } else if (k === ev.bpath.length - 2) {
                  // Final impact dot / sniper crosshair reticle
                  if (isSniperShot) {
                    const cr = 5.5 * alpha + 3.0;
                    ctx.strokeStyle = `rgba(110, 231, 183, ${alpha})`;
                    ctx.lineWidth = 1.5;
                    ctx.beginPath(); ctx.arc(pb.x, pb.y, cr, 0, Math.PI * 2); ctx.stroke();
                    ctx.beginPath();
                    ctx.moveTo(pb.x - cr - 2.5, pb.y); ctx.lineTo(pb.x + cr + 2.5, pb.y);
                    ctx.moveTo(pb.x, pb.y - cr - 2.5); ctx.lineTo(pb.x, pb.y + cr + 2.5);
                    ctx.stroke();
                    ctx.font = "bold 9px Consolas, sans-serif";
                    ctx.fillStyle = `rgba(167, 243, 208, ${alpha})`;
                    ctx.textAlign = "center";
                    ctx.fillText(`🎯${I18N.localizeGameText(getPlayerName(ev.actor)) || I18N.t("cvSniperFallback")}`, pb.x, pb.y - cr - 5);
                  } else {
                    ctx.fillStyle = bounced ? `rgba(110, 238, 255, ${alpha * 0.92})` : `rgba(255, 210, 120, ${alpha * 0.9})`;
                    ctx.beginPath(); ctx.arc(pb.x, pb.y, 2.6 * alpha + 1.0, 0, Math.PI * 2); ctx.fill();
                  }
                }
              }
              if (bTag === 1) penetrated = true;
              if (bTag === 2) bounced = true;
            }
          } else {
            const p0 = resolveFireOriginPx(ev, ev.x, ev.y, ev.z);
            const p1 = worldToMapPx(ev.tx, ev.ty);
            const crossFloor = (startFl !== endFl);
            if (isSniperShot) {
              if (crossFloor) ctx.setLineDash(sameFloor ? [10, 3] : [8, 3]);
              ctx.strokeStyle = `rgba(52, 211, 153, ${alpha * 0.95})`;
              ctx.lineWidth = 3.2;
              ctx.beginPath(); ctx.moveTo(p0.x, p0.y); ctx.lineTo(p1.x, p1.y); ctx.stroke();
              ctx.strokeStyle = `rgba(236, 253, 245, ${alpha * 0.92})`;
              ctx.lineWidth = 1.25;
              ctx.beginPath(); ctx.moveTo(p0.x, p0.y); ctx.lineTo(p1.x, p1.y); ctx.stroke();
              ctx.setLineDash([]);
              if (sameFloor) {
                ctx.fillStyle = `rgba(167, 243, 208, ${alpha})`;
                ctx.beginPath(); ctx.arc(p0.x, p0.y, 5.8 * alpha + 1.5, 0, Math.PI * 2); ctx.fill();
              }
              if (endsHere) {
                const cr = 5.5 * alpha + 3.0;
                ctx.strokeStyle = `rgba(110, 231, 183, ${alpha})`;
                ctx.lineWidth = 1.5;
                ctx.beginPath(); ctx.arc(p1.x, p1.y, cr, 0, Math.PI * 2); ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(p1.x - cr - 2.5, p1.y); ctx.lineTo(p1.x + cr + 2.5, p1.y);
                ctx.moveTo(p1.x, p1.y - cr - 2.5); ctx.lineTo(p1.x, p1.y + cr + 2.5);
                ctx.stroke();
                ctx.font = "bold 9px Consolas, sans-serif";
                ctx.fillStyle = `rgba(167, 243, 208, ${alpha})`;
                ctx.textAlign = "center";
                ctx.fillText(`🎯${I18N.localizeGameText(getPlayerName(ev.actor)) || I18N.t("cvSniperFallback")}`, p1.x, p1.y - cr - 5);
              }
            } else {
              const isGl = (ev.type === "gl_fire");
              // When a real 3D physical ProjectileTrack exists for this GL/RPG shot, let the projectile track draw
              // the true parabolic flight + bounces + 3D landing instead of overlaying a straight hitscan laser!
              const hasRealProj = (isGl || isRpg) && Boolean(ev.actor) &&
                (state.replay.projectiles || []).some(pr =>
                  pr.thrower === ev.actor && pr.kind !== "lightstick" &&
                  pr.start_ms >= ev.t - 150 && pr.start_ms <= ev.t + 450 &&
                  pr.path && pr.path.length >= 2);
              if (hasRealProj) {
                if (sameFloor) {
                  ctx.fillStyle = isRpg ? `rgba(255, 160, 80, ${alpha})` : `rgba(140, 238, 255, ${alpha * 0.9})`;
                  ctx.beginPath(); ctx.arc(p0.x, p0.y, (isRpg ? 6.5 : 5.0) * alpha + 1.5, 0, Math.PI * 2); ctx.fill();
                }
              } else {
                if (isGl) ctx.setLineDash([5, 3]);
                else if (crossFloor) ctx.setLineDash(sameFloor ? [6, 3] : [3, 4]);
                ctx.strokeStyle = isRpg ? `rgba(255, 87, 34, ${crossFloor && !sameFloor ? alpha * 0.55 : alpha})`
                  : (isGl ? `rgba(110, 231, 255, ${crossFloor && !sameFloor ? alpha * 0.55 : alpha * 0.88})`
                  : `rgba(255, 224, 102, ${(crossFloor && !sameFloor ? alpha * 0.5 : alpha) * 0.95})`);
                ctx.lineWidth = isRpg ? 3.8 : (isGl ? 2.4 : 2.1);
                ctx.beginPath(); ctx.moveTo(p0.x, p0.y); ctx.lineTo(p1.x, p1.y); ctx.stroke();
                ctx.setLineDash([]);
                if (sameFloor) {
                  ctx.fillStyle = isRpg ? `rgba(255, 160, 80, ${alpha})` : (isGl ? `rgba(140, 238, 255, ${alpha})` : `rgba(255, 245, 180, ${alpha})`);
                  ctx.beginPath(); ctx.arc(p0.x, p0.y, (isRpg ? 6.5 : 4.5) * alpha + 1.5, 0, Math.PI * 2); ctx.fill();
                }
                // 3D Impact spark dot (clearly marks floor/wall landing point, including downward shots & ballistic drops!)
                if (endsHere) {
                  ctx.fillStyle = isRpg ? `rgba(255, 110, 60, ${alpha})` : (isGl ? `rgba(110, 231, 255, ${alpha})` : `rgba(255, 235, 140, ${alpha * 0.9})`);
                  ctx.beginPath(); ctx.arc(p1.x, p1.y, (isGl ? 3.4 : 2.6) * alpha + 1.0, 0, Math.PI * 2); ctx.fill();
                }
                if (crossFloor && sameFloor) {
                  const tgtFl = state.meta.floors[endFl];
                  const lbl = `${endFl > startFl ? "▲" : "▼"}${tgtFl ? tgtFl.label : ""}`;
                  ctx.font = "bold 8.5px Consolas, sans-serif";
                  ctx.fillStyle = isGl ? `rgba(110, 231, 255, ${alpha * 0.95})` : `rgba(255, 224, 102, ${alpha * 0.9})`;
                  ctx.textAlign = "center";
                  ctx.fillText(lbl, p1.x, p1.y - 5);
                }
              }
            }
          }
          ctx.restore();
        }
      } else if (ev.type === "pepper_ball" || ev.type === "pepper_cloud") {
        const drawPersistentPepperCloud = (pCenter, wx, wy, rawRad, poly, cAge, cDurMs, cEvT) => {
          if (cAge < 0 || cAge >= cDurMs) return;
          const sc = state.meta.canvas.scale;
          const expK = Math.min(1, cAge / 160);
          const expEase = 1 - Math.pow(1 - expK, 2);
          const curUU = rawRad * (0.35 + 0.65 * expEase);
          const fadeIn = Math.min(1, 0.45 + 0.55 * (cAge / 140));
          const fadeOut = cAge > (cDurMs - 450) ? Math.max(0, (cDurMs - cAge) / 450) : 1.0;
          const fade = fadeIn * fadeOut;
          const pulse = 0.90 + 0.10 * Math.sin(cAge * 0.014);
          ctx.save();
          traceBlastArea(pCenter.x, pCenter.y, curUU, poly, { wx, wy, doors: liveGasDoors, evT: cEvT, tMs });
          const rPx = Math.max(4, curUU * sc);
          const grad = ctx.createRadialGradient(pCenter.x, pCenter.y, 1, pCenter.x, pCenter.y, rPx);
          grad.addColorStop(0, `rgba(255, 138, 0, ${fade * 0.44 * pulse})`);
          grad.addColorStop(0.62, `rgba(255, 152, 0, ${fade * 0.30 * pulse})`);
          grad.addColorStop(1, `rgba(255, 183, 77, ${fade * 0.14 * pulse})`);
          ctx.fillStyle = grad;
          ctx.fill();
          ctx.setLineDash([3.5, 2.5]);
          ctx.strokeStyle = `rgba(255, 179, 64, ${fade * 0.90})`;
          ctx.lineWidth = 1.35;
          ctx.stroke();
          ctx.setLineDash([]);
          // Crisp impact dust center + subtle remaining-duration progress micro-ring
          ctx.fillStyle = `rgba(255, 224, 150, ${fade * 0.88})`;
          ctx.beginPath(); ctx.arc(pCenter.x, pCenter.y, 1.9, 0, Math.PI * 2); ctx.fill();
          const remFrac = Math.max(0, 1 - cAge / cDurMs);
          if (rPx >= 6 && remFrac > 0.03) {
            ctx.strokeStyle = `rgba(255, 214, 112, ${fade * 0.82})`;
            ctx.lineWidth = 1.25;
            ctx.beginPath();
            ctx.arc(pCenter.x, pCenter.y, Math.min(4.8, rPx * 0.45), -Math.PI * 0.5, -Math.PI * 0.5 + remFrac * Math.PI * 2);
            ctx.stroke();
          }
          ctx.restore();
        };

        const cloudLife = Math.max(600, (ev.duration > 0 ? ev.duration : 2.0) * 1000);
        if (ev.type === "pepper_cloud") {
          if (age < cloudLife && sameFloor) {
            const p = worldToMapPx(ev.x, ev.y);
            drawPersistentPepperCloud(p, ev.x, ev.y, ev.radius || 50, ev.poly, age, cloudLife, evT);
          }
        } else if (has3DEnd) {
          // 1) Pepper-ball flight tracer from muzzle (or lean position) to exact 3D impact point
          if (age < 360 && (sameFloor || endsHere)) {
            const p0 = resolveFireOriginPx(ev, ev.x, ev.y, ev.z);
            const p1 = worldToMapPx(ev.tx, ev.ty);
            const a = (1 - age / 360) * (sameFloor ? 1.0 : 0.55);
            ctx.save();
            if (startFl !== endFl) ctx.setLineDash([4, 3]);
            ctx.strokeStyle = `rgba(255, 167, 38, ${a})`;
            ctx.lineWidth = 2.0;
            ctx.beginPath(); ctx.moveTo(p0.x, p0.y); ctx.lineTo(p1.x, p1.y); ctx.stroke();
            ctx.fillStyle = `rgba(255, 224, 140, ${a * 0.9})`;
            ctx.beginPath(); ctx.arc(p1.x, p1.y, 2.2 * a + 0.8, 0, Math.PI * 2); ctx.fill();
            ctx.restore();
          }
          // 2) Legacy / unmatched fallback cloud ONLY when no dedicated pepper_cloud event exists for this shot
          if (age < cloudLife && endsHere) {
            let hasDedicatedCloud = false;
            const allEvs = state.replay.events || [];
            for (let ci = 0; ci < allEvs.length; ci++) {
              const ce = allEvs[ci];
              if (ce.type !== "pepper_cloud") continue;
              if (ce.t < evT - 40) continue;
              if (ce.t > evT + 1400) break;
              if ((!ev.actor || !ce.actor || ce.actor === ev.actor) &&
                  Math.hypot(ce.x - ev.tx, ce.y - ev.ty) <= 45) {
                hasDedicatedCloud = true;
                break;
              }
            }
            if (!hasDedicatedCloud) {
              const p1 = worldToMapPx(ev.tx, ev.ty);
              drawPersistentPepperCloud(p1, ev.tx, ev.ty, ev.radius || 50, ev.poly, age, cloudLife, evT);
            }
          }
        }
      } else if (ev.type === "melee_hit" || ev.type === "melee_taser") {
        const isMt = (ev.type === "melee_taser");
        const durMs = isMt ? 720 : 520;
        if (age < durMs && (sameFloor || endsHere)) {
          const a = (1 - age / durMs) * (endsHere ? 1.0 : 0.65);
          const p0 = worldToMapPx(ev.x, ev.y);
          const p1 = has3DEnd ? worldToMapPx(ev.tx, ev.ty) : p0;
          ctx.save();
          if (has3DEnd) {
            if (isMt) {
              ctx.strokeStyle = `rgba(56, 249, 255, ${a})`;
              ctx.lineWidth = 2.4;
              ctx.beginPath();
              ctx.moveTo(p0.x, p0.y);
              for (let k = 1; k < 5; k++) {
                const f = k / 5;
                const jx = (k % 2 === 0 ? 1 : -1) * 3.8;
                const jy = (k % 2 === 0 ? -1 : 1) * 3.8;
                ctx.lineTo(p0.x + (p1.x - p0.x) * f + jx, p0.y + (p1.y - p0.y) * f + jy);
              }
              ctx.lineTo(p1.x, p1.y);
              ctx.stroke();
            } else {
              ctx.strokeStyle = `rgba(251, 113, 133, ${a * 0.9})`;
              ctx.lineWidth = 2.4;
              ctx.setLineDash([4, 2.5]);
              ctx.beginPath(); ctx.moveTo(p0.x, p0.y); ctx.lineTo(p1.x, p1.y); ctx.stroke();
              ctx.setLineDash([]);
            }
          }
          // Impact shockwave ring around victim
          const rr = 8 + (age / durMs) * (isMt ? 16 : 13);
          ctx.beginPath();
          ctx.arc(p1.x, p1.y, rr, 0, Math.PI * 2);
          ctx.strokeStyle = isMt ? `rgba(167, 139, 250, ${a * 0.95})` : `rgba(251, 113, 133, ${a * 0.95})`;
          ctx.lineWidth = 2.0;
          ctx.stroke();
          ctx.restore();
        }
      } else if (ev.type === "nonlethal_hit") {
        const durMs = 620;
        if (age < durMs && (sameFloor || endsHere)) {
          const a = (1 - age / durMs) * (endsHere ? 1.0 : 0.65);
          const p1 = has3DEnd ? worldToMapPx(ev.tx, ev.ty) : worldToMapPx(ev.x, ev.y);
          const nlCol = ev.gadget === "baton" ? `rgba(216, 180, 254, ${a * 0.96})`
            : (ev.gadget === "pepper_ball" ? `rgba(255, 145, 0, ${a * 0.96})`
            : (ev.gadget === "pepper_spray" ? `rgba(255, 167, 38, ${a * 0.96})`
            : `rgba(250, 204, 21, ${a * 0.96})`));
          ctx.save();
          const rr = 8 + (age / durMs) * 16;
          ctx.beginPath();
          ctx.arc(p1.x, p1.y, rr, 0, Math.PI * 2);
          ctx.strokeStyle = nlCol;
          ctx.lineWidth = 2.2;
          ctx.stroke();
          ctx.beginPath();
          ctx.arc(p1.x, p1.y, 4 + (age / durMs) * 6, 0, Math.PI * 2);
          ctx.fillStyle = nlCol.replace(/[\d.]+\)$/, `${(a * 0.28).toFixed(2)})`);
          ctx.fill();
          ctx.restore();
        }
      } else if (isTaserShot) {
        if (age < 750 && has3DEnd && (sameFloor || endsHere)) {
          const p0 = resolveFireOriginPx(ev, ev.x, ev.y, ev.z);
          // Taser / Stingray / X12SG probes never penetrate: snap to first hit point if legacy bpath exists
          const endX = (Array.isArray(ev.bpath) && ev.bpath.length >= 2) ? ev.bpath[1][0] : ev.tx;
          const endY = (Array.isArray(ev.bpath) && ev.bpath.length >= 2) ? ev.bpath[1][1] : ev.ty;
          const p1 = worldToMapPx(endX, endY);
          const dx = p1.x - p0.x, dy = p1.y - p0.y;
          const distPx = Math.hypot(dx, dy);
          const nx = distPx > 0.5 ? (-dy / distPx) : 0;
          const ny = distPx > 0.5 ? (dx / distPx) : 1;
          const segs = Math.max(4, Math.min(24, Math.round(distPx / 18)));
          const amp = Math.min(4.4, Math.max(2.0, distPx * 0.045));
          const crossFloor = (startFl !== endFl);
          const a = (1 - age / 750) * (sameFloor ? 1.0 : 0.62);
          ctx.save();
          if (crossFloor) ctx.setLineDash([7, 3]);
          ctx.beginPath();
          ctx.moveTo(p0.x, p0.y);
          for (let k = 1; k < segs; k++) {
            const f = k / segs;
            const side = (k % 2 === 0 ? 1 : -1) * amp;
            ctx.lineTo(p0.x + dx * f + nx * side, p0.y + dy * f + ny * side);
          }
          ctx.lineTo(p1.x, p1.y);
          ctx.strokeStyle = `rgba(56, 232, 255, ${a * 0.35})`;
          ctx.lineWidth = 4.6;
          ctx.stroke();
          ctx.strokeStyle = `rgba(110, 246, 255, ${a * 0.96})`;
          ctx.lineWidth = 2.0;
          ctx.stroke();
          ctx.setLineDash([]);
          if (sameFloor) {
            ctx.fillStyle = `rgba(190, 252, 255, ${a * 0.95})`;
            ctx.beginPath(); ctx.arc(p0.x, p0.y, 3.0 * a + 1.1, 0, Math.PI * 2); ctx.fill();
          }
          if (endsHere) {
            ctx.fillStyle = `rgba(215, 253, 255, ${a * 0.96})`;
            ctx.beginPath(); ctx.arc(p1.x, p1.y, 2.8 * a + 1.2, 0, Math.PI * 2); ctx.fill();
            ctx.strokeStyle = `rgba(77, 240, 255, ${a * 0.85})`;
            ctx.lineWidth = 1.4;
            ctx.beginPath(); ctx.arc(p1.x, p1.y, 5.2 + (age / 750) * 5.0, 0, Math.PI * 2); ctx.stroke();
          }
          if (crossFloor && sameFloor) {
            const tgtFl = state.meta.floors[endFl];
            const lbl = `${endFl > startFl ? "▲" : "▼"}${tgtFl ? tgtFl.label : ""}`;
            ctx.font = "bold 8.5px Consolas, sans-serif";
            ctx.fillStyle = `rgba(110, 246, 255, ${a * 0.95})`;
            ctx.textAlign = "center";
            ctx.fillText(lbl, p1.x, p1.y - 6);
          }
          ctx.restore();
        }
      } else if (!sameFloor && !showCrossFloorBlast) {
        continue;
      } else if (ev.type === "prop_explode") {
        const durMs = Math.max(2400, (ev.duration > 0 ? ev.duration * 1000 : 2400));
        if (age < durMs) {
          const p = worldToMapPx(ev.x, ev.y);
          const k = age / durMs;
          const isCross = !sameFloor;
          const flAlpha = isCross ? (hitsThisFloor ? 0.78 : 0.34) : 1.0;
          const fade = (1 - k) * flAlpha;
          if (isZeroBlastPoly) {
            // Prop embedded in solid BSP geometry: engine FastTrace blocked at origin (0 damage radius)
            if (!isCross && age < 900) {
              const pk = age / 900;
              ctx.save();
              ctx.beginPath();
              ctx.arc(p.x, p.y, 3.5 + pk * 5.5, 0, Math.PI * 2);
              ctx.fillStyle = `rgba(255, 160, 64, ${(1 - pk) * 0.55})`;
              ctx.fill();
              ctx.strokeStyle = `rgba(255, 196, 112, ${(1 - pk) * 0.85})`;
              ctx.lineWidth = 1.4;
              ctx.stroke();
              ctx.restore();
            }
          } else {
            const rawRad = ev.radius || 280;
            const curUU = rawRad * blastExpandFrac(age, 150);
            const sc = state.meta.canvas.scale;
            ctx.save();
            traceBlastArea(p.x, p.y, curUU, ev.poly);
            const grad = ctx.createRadialGradient(p.x, p.y, 4, p.x, p.y, Math.max(12, curUU * sc));
            grad.addColorStop(0, `rgba(255, 235, 130, ${fade * 0.62})`);
            grad.addColorStop(0.45, `rgba(255, 110, 35, ${fade * 0.42})`);
            grad.addColorStop(1, `rgba(255, 38, 38, ${fade * 0.16})`);
            ctx.fillStyle = grad;
            ctx.fill();
            if (isCross) ctx.setLineDash([6, 4]);
            ctx.strokeStyle = `rgba(255, 128, 56, ${fade * 0.96})`;
            ctx.lineWidth = isCross ? 1.9 : 2.4;
            ctx.stroke();
            ctx.setLineDash([]);
            // Fast crisp shockwave ring (wall/door occluded)
            if (age < 340) {
              const wk = age / 340;
              const ringUU = Math.max(24 / Math.max(0.01, sc), rawRad * (0.14 + (1 - Math.pow(1 - wk, 2.4)) * 0.84));
              traceBlastArea(p.x, p.y, ringUU, ev.poly);
              ctx.strokeStyle = `rgba(255, 220, 140, ${(1 - wk) * 0.85 * flAlpha})`;
              ctx.lineWidth = 2.2 * (1 - wk);
              ctx.stroke();
            }
            ctx.restore();
            if (isCross) drawBlastFloorArrow(p.x, p.y, startFl, flIdx, "#ff8038", 1 - k, hitsThisFloor);
            else if (originImpactedOtherFl !== startFl) drawBlastFloorArrow(p.x, p.y, originImpactedOtherFl, flIdx, "#ff8038", 1 - k, true);
          }
        }
      } else if (ev.type === "trap_trigger" || ev.type === "script_blast") {
        const g = ev.gadget || "explosive";
        const isAlarm = (g === "alarm");
        const isFlash = (g === "flash");
        const durMs = isAlarm ? 3600 : (ev.type === "script_blast" ? 2800 : 2500);
        if (age < durMs) {
          const p = worldToMapPx(ev.x, ev.y);
          const k = age / durMs;
          const isCross = !sameFloor;
          const flAlpha = isCross ? (hitsThisFloor ? 0.78 : 0.34) : 1.0;
          const sc = state.meta.canvas.scale;
          ctx.save();
          if (isAlarm) {
            for (let w = 0; w < 3; w++) {
              const wk = (k * 3 - w * 0.65);
              if (wk <= 0 || wk >= 1) continue;
              ctx.beginPath();
              ctx.arc(p.x, p.y, 10 + wk * Math.max(60, (ev.radius || 360) * sc), 0, Math.PI * 2);
              if (isCross) ctx.setLineDash([5, 4]);
              ctx.strokeStyle = `rgba(255, 212, 59, ${(1 - wk) * 0.85 * flAlpha})`;
              ctx.lineWidth = 2.2;
              ctx.stroke();
            }
          } else if (isFlash) {
            const rawRad = ev.radius || 500;
            const curUU = rawRad * blastExpandFrac(age, 110);
            traceBlastArea(p.x, p.y, curUU, ev.poly);
            ctx.fillStyle = `rgba(180, 245, 255, ${(1 - k) * 0.42 * flAlpha})`;
            ctx.fill();
            if (isCross) ctx.setLineDash([6, 4]);
            ctx.strokeStyle = `rgba(210, 250, 255, ${(1 - k) * 0.92 * flAlpha})`;
            ctx.lineWidth = isCross ? 1.7 : 2.0;
            ctx.stroke();
          } else if (g !== "zone") {
            const rawRad = ev.radius || 350;
            const curUU = rawRad * blastExpandFrac(age, 150);
            const fade = (1 - k) * flAlpha;
            traceBlastArea(p.x, p.y, curUU, ev.poly);
            const grad = ctx.createRadialGradient(p.x, p.y, 4, p.x, p.y, Math.max(14, curUU * sc));
            grad.addColorStop(0, `rgba(255, 240, 150, ${fade * 0.65})`);
            grad.addColorStop(0.42, `rgba(255, 92, 42, ${fade * 0.44})`);
            grad.addColorStop(1, `rgba(255, 28, 48, ${fade * 0.16})`);
            ctx.fillStyle = grad;
            ctx.fill();
            if (isCross) ctx.setLineDash([6, 4]);
            ctx.strokeStyle = `rgba(255, 118, 56, ${fade * 0.96})`;
            ctx.lineWidth = isCross ? 1.9 : 2.5;
            ctx.stroke();
            ctx.setLineDash([]);
            if (age < 340) {
              const wk = age / 340;
              const ringUU = Math.max(26 / Math.max(0.01, sc), rawRad * (0.14 + (1 - Math.pow(1 - wk, 2.4)) * 0.84));
              traceBlastArea(p.x, p.y, ringUU, ev.poly);
              ctx.strokeStyle = `rgba(255, 224, 148, ${(1 - wk) * 0.88 * flAlpha})`;
              ctx.lineWidth = 2.3 * (1 - wk);
              ctx.stroke();
            }
          }
          ctx.restore();
          if (g !== "zone") {
            const aCol = isAlarm ? "#ffd43b" : (isFlash ? "#a6f0ff" : "#ff7638");
            if (isCross) drawBlastFloorArrow(p.x, p.y, startFl, flIdx, aCol, 1 - k, hitsThisFloor);
            else if (originImpactedOtherFl !== startFl) drawBlastFloorArrow(p.x, p.y, originImpactedOtherFl, flIdx, aCol, 1 - k, true);
          }
        }
      } else if (ev.type === "pepper_spray" && sameFloor) {
        const life = Math.max(900, (ev.duration || 1.2) * 1000);
        if (age < life) {
          const p0 = resolveFireOriginPx(ev, ev.x, ev.y, ev.z);
          let sprayUU = ev.radius || 300;
          const hasPoly = Array.isArray(ev.poly) && ev.poly.length >= 8;
          if (!hasPoly && ev.tx !== null && ev.ty !== null) {
            const wallD = Math.hypot(ev.tx - ev.x, ev.ty - ev.y);
            if (wallD > 12) sprayUU = Math.min(sprayUU, wallD);
          }
          const alpha = 1 - age / life;
          ctx.save();
          ctx.fillStyle = `rgba(255, 152, 0, ${alpha * 0.34})`;
          ctx.strokeStyle = `rgba(255, 183, 77, ${alpha * 0.85})`;
          ctx.lineWidth = 1.4;
          traceBlastCone(p0.x, p0.y, sprayUU, ev.yaw, ev.angle > 0 ? ev.angle : 34, ev.poly);
          ctx.fill(); ctx.stroke();
          ctx.restore();
        }
      } else if ((ev.type === "door_breach" || ev.type === "door_detach") && ev.gadget === "c2" && ev.radius > 0 && ev.angle > 0) {
        const durMs = 2400;
        if (age < durMs) {
          const p = worldToMapPx(ev.x, ev.y);
          const k = age / durMs;
          const isCross = !sameFloor;
          const flAlpha = isCross ? (hitsThisFloor ? 0.78 : 0.34) : 1.0;
          const fade = (1 - k) * flAlpha;
          const curStunUU = ev.radius * blastExpandFrac(age, 150);
          ctx.save();
          // Outer directional C2 stun cone (DeployedC2ChargeBase::AffectVictims ignores walls/doors completely!)
          traceBlastCone(p.x, p.y, curStunUU, ev.yaw, ev.angle, null);
          ctx.fillStyle = `rgba(255, 165, 50, ${fade * 0.20})`;
          ctx.fill();
          ctx.setLineDash([5, 3]);
          ctx.strokeStyle = `rgba(255, 185, 70, ${fade * 0.85})`;
          ctx.lineWidth = 1.8;
          ctx.stroke();
          ctx.setLineDash([]);
          // Inner directional C2 lethal cone (DamageRadius x DamageAngle)
          if (ev.min_radius > 0) {
            const curDmgUU = ev.min_radius * blastExpandFrac(age, 120);
            const dmgAng = ev.dmg_angle > 0 ? ev.dmg_angle : 85;
            traceBlastCone(p.x, p.y, curDmgUU, ev.yaw, dmgAng, null);
            ctx.fillStyle = `rgba(255, 65, 55, ${fade * 0.42})`;
            ctx.fill();
            if (isCross) ctx.setLineDash([5, 3]);
            ctx.strokeStyle = `rgba(255, 95, 85, ${fade * 0.96})`;
            ctx.lineWidth = 2.0;
            ctx.stroke();
          }
          ctx.restore();
          if (isCross) drawBlastFloorArrow(p.x, p.y, startFl, flIdx, "#ff5f55", 1 - k, hitsThisFloor);
        }
      } else if (ev.type === "suicide_trigger" && sameFloor) {
        if (age < 1350) {
          const p = worldToMapPx(ev.x, ev.y);
          const k = age / 1350;
          const fade = Math.max(0, 1 - k);
          ctx.save();
          // Expanding crimson ignition ring right at bomber trigger site (remains visible even after bomber dies!)
          ctx.beginPath();
          ctx.arc(p.x, p.y, 12 + k * 44, 0, Math.PI * 2);
          ctx.strokeStyle = `rgba(255, 23, 68, ${fade * 0.95})`;
          ctx.lineWidth = 2.6;
          ctx.stroke();
          ctx.beginPath();
          ctx.arc(p.x, p.y, 7 + k * 24, 0, Math.PI * 2);
          ctx.fillStyle = `rgba(255, 23, 68, ${fade * 0.28})`;
          ctx.fill();
          // Crisp crimson tactical alert pill right above blast origin (shown once bomber dies/incaps so it never duplicates the live overhead pill)
          const trigPl = ev.actor ? players.find(u => u.id === ev.actor) : null;
          const liveHasPill = Boolean(trigPl && trigPl.alive && !trigPl.incap && !trigPl.arrested && getUnitFloorIdx(trigPl) === flIdx);
          if (!liveHasPill) {
            const sTxt = I18N.t("cvVestBlast");
            ctx.globalAlpha = Math.min(1, fade * 1.45);
            ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
            const sw = ctx.measureText(sTxt).width + 12;
            const sy = p.y - 24;
            ctx.fillStyle = "rgba(180, 14, 48, 0.94)";
            ctx.fillRect(p.x - sw * 0.5, sy - 7, sw, 14);
            ctx.strokeStyle = "#ffd0da";
            ctx.lineWidth = 1.2;
            ctx.strokeRect(p.x - sw * 0.5, sy - 7, sw, 14);
            ctx.fillStyle = "#ffffff";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(sTxt, p.x, sy + 0.5);
          }
          ctx.restore();
        }
      } else if (ev.type === "gadget_throw" && sameFloor && ev.tx !== null && ev.ty !== null && ev.gadget !== "suicide_vest" && ev.gadget !== "rpg") {
        if (age < 1100) {
          const p0 = worldToMapPx(ev.x, ev.y);
          const p1 = worldToMapPx(ev.tx, ev.ty);
          const prog = Math.min(1, age / 1000);
          ctx.save();
          ctx.setLineDash([4, 4]);
          ctx.strokeStyle = ev.gadget === "gas" ? "rgba(82,227,154,0.75)" : (ev.gadget === "sting" ? "rgba(255,112,67,0.78)" : "rgba(166,240,255,0.75)");
          ctx.lineWidth = 1.6;
          ctx.beginPath(); ctx.moveTo(p0.x, p0.y); ctx.lineTo(p0.x + (p1.x - p0.x) * prog, p0.y + (p1.y - p0.y) * prog); ctx.stroke();
          ctx.restore();
        }
      } else if (ev.type === "grenade_detonate") {
        const g = ev.gadget;
        const durMs = g === "gas" ? Math.max(8000, (ev.duration || 18) * 1000)
          : (g === "smoke" ? Math.max(12000, (ev.duration || 20) * 1000)
          : (g === "ninebang" ? Math.max(3200, (ev.duration || 3.6) * 1000)
          : (g === "lightstick" ? 60000 : 2200)));
        if (age < durMs) {
          const p = worldToMapPx(ev.x, ev.y);
          const rawRad = ev.radius || (g === "gas" ? 400 : 600);
          const sc = state.meta.canvas.scale;
          const isCross = !sameFloor;
          const flAlpha = isCross ? (hitsThisFloor ? 0.78 : 0.34) : 1.0;
          // For legacy mid-air cross-floor blasts without eff_z, compute 3D spherical horizontal radius slice at target floor
          let effRawRad = rawRad;
          let drawPoly = ev.poly;
          if (isCross && effFl !== flIdx && typeof fl.z_peak === "number") {
            const dz = Math.abs(ev.z - (fl.z_peak + 66));
            if (dz < rawRad * 0.98) {
              effRawRad = Math.max(rawRad * 0.45, Math.sqrt(Math.max(0, rawRad * rawRad - dz * dz)));
            }
          }
          if (g === "flash" || g === "ninebang") {
            const k = age / durMs;
            const pulse = (g === "ninebang") ? (0.55 + 0.45 * Math.abs(Math.sin(age * 0.015))) : 1.0;
            const curUU = effRawRad * blastExpandFrac(age, 110);
            ctx.save();
            traceBlastArea(p.x, p.y, curUU, drawPoly);
            const grad = ctx.createRadialGradient(p.x, p.y, 4, p.x, p.y, Math.max(10, curUU * sc));
            grad.addColorStop(0, `rgba(240, 252, 255, ${(1 - k) * 0.55 * pulse * flAlpha})`);
            grad.addColorStop(0.55, `rgba(170, 238, 255, ${(1 - k) * 0.28 * pulse * flAlpha})`);
            grad.addColorStop(1, `rgba(130, 225, 255, ${(1 - k) * 0.12 * pulse * flAlpha})`);
            ctx.fillStyle = grad;
            ctx.fill();
            if (isCross) ctx.setLineDash([6, 4]);
            ctx.strokeStyle = `rgba(180, 242, 255, ${(1 - k) * 0.92 * pulse * flAlpha})`;
            ctx.lineWidth = isCross ? 1.6 : 2.0;
            ctx.stroke();
            ctx.restore();
            if (isCross) drawBlastFloorArrow(p.x, p.y, startFl, flIdx, "#a6f0ff", 1 - k, hitsThisFloor);
            else if (originImpactedOtherFl !== startFl) drawBlastFloorArrow(p.x, p.y, originImpactedOtherFl, flIdx, "#a6f0ff", 1 - k, true);
          } else if (g === "gas" || g === "smoke") {
            const minR = ev.min_radius > 0 ? ev.min_radius : effRawRad * 0.2;
            const expMs = (ev.expand > 0 ? ev.expand : 6.0) * 1000;
            const curUU = minR + (effRawRad - minR) * Math.min(1, age / expMs);
            const fade = (age < 800 ? (age / 800) : (age > durMs - 2500 ? (durMs - age) / 2500 : 1)) * flAlpha;
            ctx.save();
            traceBlastArea(p.x, p.y, curUU, drawPoly, !isCross ? { wx: ev.x, wy: ev.y, doors: liveGasDoors, evT, tMs } : null);
            if (g === "smoke") {
              ctx.fillStyle = `rgba(180, 196, 214, ${fade * 0.28})`;
              ctx.strokeStyle = `rgba(203, 213, 225, ${fade * 0.65})`;
            } else {
              ctx.fillStyle = `rgba(61, 220, 132, ${fade * 0.23})`;
              ctx.strokeStyle = `rgba(82, 227, 154, ${fade * 0.72})`;
            }
            if (isCross) ctx.setLineDash([6, 4]);
            ctx.lineWidth = 1.6;
            ctx.fill();
            ctx.stroke();
            ctx.restore();
            if (isCross) drawBlastFloorArrow(p.x, p.y, startFl, flIdx, g === "smoke" ? "#cbd5e1" : "#52e39a", fade / Math.max(0.01, flAlpha), hitsThisFloor);
          } else if (g === "sting" || g === "frag" || g === "gl_frag" || g === "rpg" || g === "suicide_vest") {
            const k = age / durMs;
            const isVest = (g === "suicide_vest");
            const isRpg = (g === "rpg");
            const isGlFrag = (g === "gl_frag");
            const isLethalHeavy = (isVest || isRpg);
            const isFrag = (g === "frag" || isGlFrag || isLethalHeavy);
            const curUU = effRawRad * blastExpandFrac(age, isLethalHeavy ? 175 : 150);
            const fade = (1 - k) * flAlpha;
            ctx.save();
            traceBlastArea(p.x, p.y, curUU, drawPoly);
            ctx.fillStyle = isVest ? `rgba(255, 20, 60, ${fade * 0.44})`
              : (isRpg ? `rgba(255, 78, 28, ${fade * 0.40})`
              : (isGlFrag ? `rgba(255, 107, 53, ${fade * 0.36})`
              : (isFrag ? `rgba(255, 80, 60, ${fade * 0.34})` : `rgba(255, 112, 67, ${fade * 0.26})`)));
            ctx.fill();
            ctx.setLineDash((isLethalHeavy && !isCross) ? [] : (isCross ? [6, 4] : [5, 3]));
            ctx.strokeStyle = isVest ? `rgba(255, 45, 85, ${fade * 0.98})`
              : (isRpg ? `rgba(255, 110, 48, ${fade * 0.98})`
              : (isGlFrag ? `rgba(255, 118, 56, ${fade * 0.96})`
              : (isFrag ? `rgba(255, 90, 95, ${fade * 0.95})` : `rgba(255, 128, 72, ${fade * 0.92})`)));
            ctx.lineWidth = isLethalHeavy ? 2.8 : (isCross ? 1.9 : 2.2);
            ctx.stroke();
            ctx.setLineDash([]);
            // Frag / 40mm GL / RPG / SuicideVest inner lethal DamageRadius zone
            if (isFrag && ev.min_radius > 0 && ev.min_radius < effRawRad) {
              const curLethalUU = ev.min_radius * blastExpandFrac(age, isLethalHeavy ? 135 : 120);
              traceBlastArea(p.x, p.y, curLethalUU, drawPoly);
              ctx.fillStyle = isVest ? `rgba(255, 23, 68, ${fade * 0.38})` : `rgba(255, 45, 45, ${fade * 0.34})`;
              ctx.fill();
              ctx.strokeStyle = isVest ? `rgba(255, 130, 155, ${fade * 0.96})` : `rgba(255, 120, 110, ${fade * 0.95})`;
              ctx.lineWidth = 1.6;
              ctx.stroke();
            }
            // Wall-occluded radial stinger pellet / shrapnel spikes
            const nSpikes = isVest ? 16 : 12;
            for (let s = 0; s < nSpikes; s++) {
              const ang = (s * Math.PI * 2) / nSpikes;
              let rayUU = curUU;
              if (Array.isArray(drawPoly) && drawPoly.length >= 8) {
                const idx = Math.round((s / nSpikes) * drawPoly.length) % drawPoly.length;
                rayUU = Math.min(curUU, drawPoly[idx]);
              }
              const rPx = rayUU * sc;
              if (rPx < 8) continue;
              ctx.beginPath();
              ctx.moveTo(p.x + Math.cos(ang) * rPx * 0.42, p.y + Math.sin(ang) * rPx * 0.42);
              ctx.lineTo(p.x + Math.cos(ang) * rPx, p.y + Math.sin(ang) * rPx);
              ctx.strokeStyle = isVest ? `rgba(255, 180, 195, ${fade * 0.92})` : `rgba(255, 190, 120, ${fade * 0.88})`;
              ctx.lineWidth = isVest ? 1.8 : 1.5;
              ctx.stroke();
            }
            // Distinct blast center core emblem for Suicide Vest / RPG / 40mm GL (on origin floor)
            if (!isCross && (isLethalHeavy || isGlFrag) && age < 1650) {
              const coreFade = Math.max(0, 1 - age / 1650);
              ctx.globalAlpha = coreFade;
              ctx.beginPath();
              ctx.arc(p.x, p.y, 10 + (age / 1650) * 14, 0, Math.PI * 2);
              ctx.fillStyle = isVest ? "rgba(255, 225, 232, 0.55)" : "rgba(255, 232, 190, 0.55)";
              ctx.fill();
              const bTxt = isVest ? I18N.t("cvVestTag") : (isRpg ? I18N.t("cvRpgTag") : I18N.t("cvGlTag"));
              ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
              const bw = ctx.measureText(bTxt).width + 10;
              ctx.fillStyle = isVest ? "rgba(205, 14, 52, 0.95)" : (isRpg ? "rgba(218, 66, 22, 0.95)" : "rgba(214, 84, 24, 0.95)");
              ctx.fillRect(p.x - bw * 0.5, p.y - 6.5, bw, 13);
              ctx.strokeStyle = isVest ? "#ffd6e0" : "#ffe0c4";
              ctx.lineWidth = 1.1;
              ctx.strokeRect(p.x - bw * 0.5, p.y - 6.5, bw, 13);
              ctx.fillStyle = "#ffffff";
              ctx.textAlign = "center"; ctx.textBaseline = "middle";
              ctx.fillText(bTxt, p.x, p.y + 0.5);
            }
            ctx.restore();
            const arrowCol = isVest ? "#ff2d55" : (isRpg || isGlFrag ? "#ff6b35" : (isFrag ? "#ff5a5f" : "#ff8048"));
            if (isCross) drawBlastFloorArrow(p.x, p.y, startFl, flIdx, arrowCol, 1 - k, hitsThisFloor);
            else if (originImpactedOtherFl !== startFl) drawBlastFloorArrow(p.x, p.y, originImpactedOtherFl, flIdx, arrowCol, 1 - k, true);
          } else if (g === "lightstick" && sameFloor) {
            ctx.fillStyle = "rgba(163, 230, 53, 0.35)";
            ctx.beginPath(); ctx.arc(p.x, p.y, 12, 0, Math.PI * 2); ctx.fill();
            ctx.fillStyle = "#bef264";
            ctx.fillRect(p.x - 4, p.y - 1.5, 8, 3);
          }
        }
      } else if (ev.type === "bomb_defused" && sameFloor && age < 4000) {
        const p = worldToMapPx(ev.x, ev.y);
        const k = (age % 1000) / 1000;
        ctx.beginPath();
        ctx.arc(p.x, p.y, 12 + k * 42, 0, Math.PI * 2);
        ctx.strokeStyle = `rgba(61, 220, 132, ${1 - k})`;
        ctx.lineWidth = 2.5;
        ctx.stroke();
      }
    }

    // 4b. 玩家离场瞬态提示（已从玩家列表和地图移除，原地留 3 秒淡出虚线环与离场提示便于定位事件）
    if (shoutRoeStates && shoutRoeStates.leaveNotes && shoutRoeStates.leaveNotes.length) {
      for (const ln of shoutRoeStates.leaveNotes) {
        const lnFl = getFloorIndexForZ(ln.z, ln.x, ln.y, 72);
        if (lnFl !== flIdx) continue;
        const ageL = Math.max(0, tMs - ln.startMs);
        const kL = Math.min(1, ageL / 3000);
        const fadeL = kL < 0.65 ? 1.0 : Math.max(0, (1 - kL) / 0.35);
        const lp = worldToMapPx(ln.x, ln.y);
        const lTxt = I18N.t("cvPlayerLeave", I18N.localizeGameText(ln.name));
        ctx.save();
        ctx.globalAlpha = fadeL * 0.85;
        ctx.setLineDash([3.5, 3]);
        ctx.beginPath();
        ctx.arc(lp.x, lp.y, 10 + kL * 10, 0, Math.PI * 2);
        ctx.strokeStyle = "#94a3b8";
        ctx.lineWidth = 1.6;
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const lw = ctx.measureText(lTxt).width + 12;
        ctx.fillStyle = `rgba(15, 23, 42, ${0.9 * fadeL})`;
        ctx.fillRect(lp.x - lw * 0.5, lp.y - 24, lw, 15);
        ctx.strokeStyle = "#94a3b8";
        ctx.lineWidth = 1.2;
        ctx.strokeRect(lp.x - lw * 0.5, lp.y - 24, lw, 15);
        ctx.fillStyle = "#e2e8f0";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(lTxt, lp.x, lp.y - 16.5);
        ctx.restore();
      }
    }
    // 4c. 参战玩家转入观察者瞬态提示（原地留 3 秒淡出紫灰虚线环与进入观察者提示）
    if (shoutRoeStates && shoutRoeStates.specNotes && shoutRoeStates.specNotes.length) {
      for (const sn of shoutRoeStates.specNotes) {
        const snFl = getFloorIndexForZ(sn.z, sn.x, sn.y, 72);
        if (snFl !== flIdx) continue;
        const ageS = Math.max(0, tMs - sn.startMs);
        const kS = Math.min(1, ageS / 3000);
        const fadeS = kS < 0.65 ? 1.0 : Math.max(0, (1 - kS) / 0.35);
        const sp = worldToMapPx(sn.x, sn.y);
        const sTxt = I18N.t("cvSpectatorEnter", I18N.localizeGameText(sn.name));
        ctx.save();
        ctx.globalAlpha = fadeS * 0.88;
        ctx.setLineDash([3.5, 3]);
        ctx.beginPath();
        ctx.arc(sp.x, sp.y, 10 + kS * 9, 0, Math.PI * 2);
        ctx.strokeStyle = "#a78bfa";
        ctx.lineWidth = 1.6;
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const sw = ctx.measureText(sTxt).width + 12;
        ctx.fillStyle = `rgba(46, 16, 101, ${0.9 * fadeS})`;
        ctx.fillRect(sp.x - sw * 0.5, sp.y - 24, sw, 15);
        ctx.strokeStyle = "#a78bfa";
        ctx.lineWidth = 1.2;
        ctx.strokeRect(sp.x - sw * 0.5, sp.y - 24, sw, 15);
        ctx.fillStyle = "#ede9fe";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(sTxt, sp.x, sp.y - 16.5);
        ctx.restore();
      }
    }

    // 5. 全视角单位渲染（SWAT / 嫌犯 / 人质，暂不做阵营战争迷雾屏蔽）
    for (const pl of players) {
      const plFlIdx = getUnitFloorIdx(pl);
      const sameFloor = (plFlIdx === flIdx);
      if (state.splitMode && !sameFloor) continue;

      const vis = playerVisualMap.get(pl.id);
      const footPt = vis ? vis.footPt : worldToMapPx(pl.x, pl.y);
      const isDead = !pl.alive;
      const isIncap = pl.incap;
      const isArrested = pl.arrested;
      const isCrouch = pl.crouch;
      const isFollow = state.trackingPlayerId === pl.id;
      const isInspected = state.selectedPlayerId === pl.id;
      const pal = unitPalette(pl.team, pl.squad);
      const baseColor = pal.fill;
      const alpha = (sameFloor ? 1.0 : 0.24) * (pl.evacuated ? 0.52 : 1.0);

      const bodyRad = vis ? vis.bodyRad : ((pl.yaw * Math.PI) / 180);
      const viewRad = vis ? vis.viewRad : (((typeof pl.viewYaw === "number" ? pl.viewYaw : pl.yaw) * Math.PI) / 180);
      const isAliveActive = vis ? vis.isAliveActive : (!isDead && !isIncap && !isArrested);
      const leanDir = vis ? vis.leanDir : 0;
      const tiltDir = vis ? vis.tiltDir : 0;
      const hasPeek = vis ? vis.hasPeek : false;
      const pt = vis ? vis.drawPt : footPt;

      ctx.save();
      ctx.globalAlpha = alpha;

      // 侧身/侧头时的脚下立足锚点与横向探出连线（一眼区分立足掩体与实际探出位置）
      if (hasPeek) {
        const peekColor = leanDir !== 0 ? "#38bdf8" : "#c084fc";
        ctx.save();
        ctx.beginPath();
        ctx.setLineDash([2.5, 2.2]);
        ctx.arc(footPt.x, footPt.y, 5.6, 0, Math.PI * 2);
        ctx.fillStyle = leanDir !== 0 ? "rgba(56, 189, 248, 0.14)" : "rgba(192, 132, 252, 0.14)";
        ctx.fill();
        ctx.strokeStyle = peekColor;
        ctx.lineWidth = 1.35;
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.beginPath();
        ctx.moveTo(footPt.x, footPt.y);
        ctx.lineTo(pt.x, pt.y);
        ctx.strokeStyle = peekColor;
        ctx.lineWidth = leanDir !== 0 ? 2.2 : 1.6;
        ctx.globalAlpha *= 0.78;
        ctx.stroke();
        ctx.restore();
      }

      // 视线扇形光锥 (非人质、存活、未被捕且未投降；狙击手显示窄长激光瞄准锥)
      if (state.showFov && pl.team !== "hostage" && !isDead && !isIncap && !isArrested && !pl.compliant) {
        const isSniperUnit = (pl.role === "sniper");
        const halfFov = ((isSniperUnit ? 14 : 36) * Math.PI) / 180;
        const len = isSniperUnit ? 130 : (pl.role === "ai_suspect" ? 64 : 78);
        const grad = ctx.createRadialGradient(pt.x, pt.y, 6, pt.x, pt.y, len);
        grad.addColorStop(0, pl.shoulderLook ? "rgba(45, 212, 191, 0.34)" : pal.fov);
        grad.addColorStop(1, "rgba(0,0,0,0)");
        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.moveTo(pt.x, pt.y);
        ctx.arc(pt.x, pt.y, len, viewRad - halfFov, viewRad + halfFov);
        ctx.closePath();
        ctx.fill();
      }

      const isCoopReportable = isUnitCoopReportable(pl, isDead, isIncap, isArrested);
      const drawTocReportBadge = (baseR) => {
        if (pl.evacuated) {
          const bx = pt.x + baseR * 0.88;
          const by = pt.y - baseR * 0.88;
          ctx.save();
          ctx.globalAlpha = sameFloor ? 0.92 : 0.28;
          ctx.setLineDash([2.8, 2.2]);
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, baseR + 3.6, 0, Math.PI * 2);
          ctx.strokeStyle = "#38bdf8";
          ctx.lineWidth = 1.4;
          ctx.stroke();
          ctx.setLineDash([]);
          ctx.fillStyle = "#0284c7";
          ctx.strokeStyle = "#080d14";
          ctx.lineWidth = 1.2;
          ctx.fillRect(bx - 10, by - 4.8, 20, 9.6);
          ctx.strokeRect(bx - 10, by - 4.8, 20, 9.6);
          ctx.fillStyle = "#e0f2fe";
          ctx.font = "bold 6.4px Consolas, sans-serif";
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText("EMT", bx, by + 0.3);
          ctx.restore();
          return;
        }
        if (!isCoopReportable) return;
        const bx = pt.x + baseR * 0.82;
        const by = pt.y - baseR * 0.82;
        ctx.save();
        if (pl.reported) {
          ctx.beginPath();
          ctx.arc(bx, by, 4.8, 0, Math.PI * 2);
          ctx.fillStyle = "#22c55e";
          ctx.fill();
          ctx.strokeStyle = "#080d14";
          ctx.lineWidth = 1.3;
          ctx.stroke();
          ctx.fillStyle = "#ffffff";
          ctx.font = "bold 7.2px Consolas, sans-serif";
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText("✓", bx, by + 0.4);
        } else {
          const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.011 + pt.x * 0.02);
          ctx.setLineDash([3.5, 2.5]);
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, baseR + 4.2 + pulse * 1.4, 0, Math.PI * 2);
          ctx.strokeStyle = `rgba(250, 204, 21, ${0.52 + 0.42 * pulse})`;
          ctx.lineWidth = 1.6;
          ctx.stroke();
          ctx.setLineDash([]);

          ctx.beginPath();
          ctx.arc(bx, by, 5.2, 0, Math.PI * 2);
          ctx.fillStyle = "#f59e0b";
          ctx.fill();
          ctx.strokeStyle = "#080d14";
          ctx.lineWidth = 1.3;
          ctx.stroke();
          ctx.fillStyle = "#080d14";
          ctx.font = "bold 8.5px Consolas, sans-serif";
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText("!", bx, by + 0.4);
        }
        ctx.restore();
      };

      if (pl.role === "sniper") {
        // 狙击手高点瞄准镜图标（翠绿十字准星 + 瞄准轴线）
        const sr = 9.5;
        if (isFollow || isInspected) {
          ctx.beginPath(); ctx.arc(pt.x, pt.y, sr + 5.5, 0, Math.PI * 2);
          ctx.strokeStyle = isFollow ? "#f5b041" : "#36d1dc"; ctx.lineWidth = 2; ctx.stroke();
        }
        ctx.beginPath(); ctx.arc(pt.x, pt.y, sr, 0, Math.PI * 2);
        ctx.fillStyle = "rgba(10, 28, 24, 0.90)";
        ctx.fill();
        ctx.strokeStyle = "#34d399";
        ctx.lineWidth = 2.0;
        ctx.stroke();
        ctx.strokeStyle = "#a7f3d0";
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.moveTo(pt.x - sr - 3.5, pt.y); ctx.lineTo(pt.x - sr + 3.2, pt.y);
        ctx.moveTo(pt.x + sr - 3.2, pt.y); ctx.lineTo(pt.x + sr + 3.5, pt.y);
        ctx.moveTo(pt.x, pt.y - sr - 3.5); ctx.lineTo(pt.x, pt.y - sr + 3.2);
        ctx.moveTo(pt.x, pt.y + sr - 3.2); ctx.lineTo(pt.x, pt.y + sr + 3.5);
        ctx.stroke();
        ctx.beginPath();
        ctx.arc(pt.x + Math.cos(viewRad) * (sr + 1.5), pt.y + Math.sin(viewRad) * (sr + 1.5), 2.5, 0, Math.PI * 2);
        ctx.fillStyle = "#ecfdf5";
        ctx.fill();
        ctx.fillStyle = "#ecfdf5";
        ctx.font = "bold 8px Consolas, sans-serif";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(pl.callsign || "S1", pt.x, pt.y + 0.5);
      } else if (isDead || isIncap) {
        const deadR = isDead ? 8.6 : 9.0;
        if (isFollow || isInspected) {
          ctx.beginPath(); ctx.arc(pt.x, pt.y, deadR + 4.5, 0, Math.PI * 2);
          ctx.strokeStyle = isFollow ? "#f5b041" : "#36d1dc"; ctx.lineWidth = 2; ctx.stroke();
        }
        ctx.save();
        if (isCoopReportable && pl.reported) ctx.globalAlpha *= 0.68;
        if (isDead) {
          // 阵亡图示：暗底阵营色圆徽 + 白色骷髅轮廓（与“门板炸飞”和“重伤倒地”彻底区分）
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, deadR, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(12, 18, 28, 0.90)";
          ctx.fill();
          ctx.strokeStyle = baseColor;
          ctx.lineWidth = 2.0;
          ctx.stroke();
          // Geometric skull cranium + jaw + eyes
          ctx.fillStyle = "#e2ecf8";
          ctx.beginPath();
          ctx.arc(pt.x, pt.y - 1.3, 3.7, 0, Math.PI * 2);
          ctx.fill();
          ctx.fillRect(pt.x - 2.2, pt.y + 1.4, 4.4, 2.7);
          ctx.fillStyle = "#0c121c";
          ctx.beginPath();
          ctx.arc(pt.x - 1.4, pt.y - 1.4, 1.05, 0, Math.PI * 2);
          ctx.arc(pt.x + 1.4, pt.y - 1.4, 1.05, 0, Math.PI * 2);
          ctx.fill();
          ctx.strokeStyle = "#0c121c";
          ctx.lineWidth = 0.7;
          ctx.beginPath();
          ctx.moveTo(pt.x - 0.7, pt.y + 2.3); ctx.lineTo(pt.x - 0.7, pt.y + 4.1);
          ctx.moveTo(pt.x + 0.7, pt.y + 2.3); ctx.lineTo(pt.x + 0.7, pt.y + 4.1);
          ctx.stroke();
        } else {
          // 重伤倒地图示：琥珀警示圆徽 + 阵营内虚环 + 醒目医疗十字 ✚
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, deadR, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(245, 158, 11, 0.30)";
          ctx.fill();
          ctx.strokeStyle = "#fbbf24";
          ctx.lineWidth = 2.0;
          ctx.stroke();
          ctx.beginPath();
          ctx.setLineDash([2.2, 2.0]);
          ctx.arc(pt.x, pt.y, deadR - 2.3, 0, Math.PI * 2);
          ctx.strokeStyle = baseColor;
          ctx.lineWidth = 1.1;
          ctx.stroke();
          ctx.setLineDash([]);
          ctx.strokeStyle = "#fef08a";
          ctx.lineWidth = 2.4;
          ctx.lineCap = "round";
          ctx.beginPath();
          ctx.moveTo(pt.x, pt.y - 4.2); ctx.lineTo(pt.x, pt.y + 4.2);
          ctx.moveTo(pt.x - 4.2, pt.y); ctx.lineTo(pt.x + 4.2, pt.y);
          ctx.stroke();
        }
        ctx.restore();
        drawTocReportBadge(deadR);
      } else {
        const uScaleR = Math.max(0.35, Math.min(1.4, (state.meta.canvas.scale || 0.35) / 0.35));
        const r = (pl.team === "hostage" ? 8.2 : (isCrouch ? 8.5 : 10)) * uScaleR;
        if (isFollow || isInspected) {
          ctx.beginPath(); ctx.arc(pt.x, pt.y, r + 5, 0, Math.PI * 2);
          ctx.strokeStyle = isFollow ? "#f5b041" : "#36d1dc"; ctx.lineWidth = 2; ctx.stroke();
        }
        // 高危嫌犯标识 (FRTE 自爆背心 / RPG / 致命榴弹)
        if (!isArrested && pl.threat) {
          if (pl.threat === "bomber") {
            const pulse = 0.5 + 0.5 * Math.sin(tMs * 0.014);
            ctx.save();
            // 当自爆客掏出背心引爆器时，显示 250 UU 近炸触发警戒圈
            const wl = String(pl.weapon || "").toLowerCase();
            if (wl.includes("suicide") || wl.includes("explosive") || wl.includes("killself")) {
              ctx.setLineDash([4, 4]);
              ctx.strokeStyle = `rgba(255, 23, 68, ${0.25 + 0.2 * pulse})`;
              ctx.lineWidth = 1.2;
              ctx.beginPath(); ctx.arc(pt.x, pt.y, 250 * scMap, 0, Math.PI * 2); ctx.stroke();
              ctx.setLineDash([]);
            }
            ctx.beginPath(); ctx.arc(pt.x, pt.y, r + 4.5 + pulse * 1.5, 0, Math.PI * 2);
            ctx.strokeStyle = `rgba(255, 23, 68, ${0.7 + 0.3 * pulse})`;
            ctx.lineWidth = 2.2;
            ctx.stroke();
            ctx.font = "bold 8px Consolas, sans-serif";
            ctx.fillStyle = "#ff1744";
            ctx.fillRect(pt.x - 13, pt.y - r - 14, 26, 10);
            ctx.fillStyle = "#ffffff";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText("VEST", pt.x, pt.y - r - 9);
            ctx.restore();
          } else if (pl.threat === "rpg" || pl.threat === "gl") {
            const isRpg = (pl.threat === "rpg");
            ctx.save();
            ctx.beginPath(); ctx.arc(pt.x, pt.y, r + 3.8, 0, Math.PI * 2);
            ctx.strokeStyle = isRpg ? "#ff5722" : "#f59e0b";
            ctx.lineWidth = 1.8;
            ctx.stroke();
            ctx.font = "bold 8px Consolas, sans-serif";
            ctx.fillStyle = isRpg ? "#ff5722" : "#d97706";
            const bw = isRpg ? 20 : 16;
            ctx.fillRect(pt.x - bw * 0.5, pt.y - r - 13, bw, 10);
            ctx.fillStyle = "#ffffff";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(isRpg ? "RPG" : "GL", pt.x, pt.y - r - 8);
            ctx.restore();
          }
        }
        // 实时受控道具状态光环 (闪光/催泪/胡椒喷雾/胡椒子弹/豆袋/橡胶弹/震撼/电击/C2/近战受击/近战电击)
        if (pl.stunMask) {
          let stunFill = "rgba(255,255,255,0.42)", stunStroke = "#e0f7ff";
          if (pl.stunMask & 128) { stunFill = "rgba(139,92,246,0.42)"; stunStroke = "#38f9ff"; }
          else if (pl.stunMask & 64) { stunFill = "rgba(251,113,133,0.40)"; stunStroke = "#fb7185"; }
          else if (pl.stunMask & 16) { stunFill = "rgba(77,240,255,0.36)"; stunStroke = "#4df0ff"; }
          else if (pl.stunMask & 256) { stunFill = "rgba(250,204,21,0.38)"; stunStroke = "#facc15"; }
          else if (pl.stunMask & 512) { stunFill = "rgba(192,132,252,0.38)"; stunStroke = "#d8b4fe"; }
          else if (pl.stunMask & 1024) { stunFill = "rgba(255,145,0,0.40)"; stunStroke = "#ff9100"; }
          else if (pl.stunMask & 4) { stunFill = "rgba(255,167,38,0.38)"; stunStroke = "#ffa726"; }
          else if (pl.stunMask & 8) { stunFill = "rgba(255,112,67,0.36)"; stunStroke = "#ff7043"; }
          else if (pl.stunMask & 2) { stunFill = "rgba(82,227,154,0.34)"; stunStroke = "#52e39a"; }
          ctx.beginPath(); ctx.arc(pt.x, pt.y, r + 5.5, 0, Math.PI * 2);
          ctx.fillStyle = stunFill; ctx.fill();
          ctx.strokeStyle = stunStroke; ctx.lineWidth = 1.7; ctx.stroke();
        }
        // 主圆体（SWAT红队带亮白外环描边，与深红黑边的嫌犯一目了然区分）
        ctx.beginPath(); ctx.arc(pt.x, pt.y, r, 0, Math.PI * 2);
        ctx.fillStyle = isArrested ? "#b5852a" : baseColor;
        ctx.fill();
        ctx.strokeStyle = pl.vip ? "#ffd43b" : (isArrested ? "#ffe29a" : pal.stroke);
        ctx.lineWidth = pl.vip ? 2.6 : pal.strokeW;
        ctx.stroke();

        // 跪地投降/顺从实时地图标识（琥珀虚线环 + 嫌犯右上角“降/S”角标，区别于站立交战与已拷“C”）
        if (!isArrested && pl.compliant) {
          ctx.save();
          ctx.setLineDash([3.2, 2.4]);
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, r + 3.4, 0, Math.PI * 2);
          ctx.strokeStyle = (pl.team === "hostage") ? "#6ee7b7" : "#facc15";
          ctx.lineWidth = 1.75;
          ctx.stroke();
          ctx.setLineDash([]);
          if (pl.team !== "hostage") {
            const bx = pt.x + r * 0.78;
            const by = pt.y - r * 0.78;
            ctx.beginPath();
            ctx.arc(bx, by, 4.9, 0, Math.PI * 2);
            ctx.fillStyle = "#ca8a04";
            ctx.fill();
            ctx.strokeStyle = "#fef08a";
            ctx.lineWidth = 1.1;
            ctx.stroke();
            ctx.fillStyle = "#ffffff";
            ctx.font = "bold 6.8px Microsoft YaHei, Segoe UI, sans-serif";
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText(I18N.t("cvSurrenderBadge"), bx, by + 0.4);
          }
          ctx.restore();
        }

        // CO-OP 小队队长金色星标
        if (pl.leader && !isArrested && pl.team === "swat") {
          ctx.save();
          ctx.font = "bold 9px Segoe UI, sans-serif";
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillStyle = "#ffd43b";
          ctx.strokeStyle = "#080d14";
          ctx.lineWidth = 2.2;
          ctx.strokeText("★", pt.x, pt.y - r - 5.5);
          ctx.fillText("★", pt.x, pt.y - r - 5.5);
          ctx.restore();
        }

        // 外环血量弧（仅在真实受伤时绘制，满血或引擎负伤害溢出时不显示误导残血环）
        const maxHp = Math.max(1, pl.maxHp || 100);
        if (!isArrested && pl.alive && pl.hp < maxHp && pl.hp > 0) {
          const hpFrac = Math.max(0, Math.min(1, pl.hp / maxHp));
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, r + 2.5, -Math.PI * 0.5, -Math.PI * 0.5 + hpFrac * Math.PI * 2);
          ctx.strokeStyle = hpFrac <= 0.30 ? "#ff5a5f" : (hpFrac <= 0.65 ? "#f5b041" : "#3ddc84");
          ctx.lineWidth = 2;
          ctx.stroke();
        }

        // 朝向尖端指示（自由转头时区分“身体朝向”与“头部视线方向”，侧身/侧头时叠加侧探弧线）
        const rad = viewRad;
        if (hasPeek) {
          const sideSign = leanDir !== 0 ? leanDir : tiltDir;
          const sideAng = bodyRad + sideSign * (Math.PI * 0.5);
          const peekCol = leanDir !== 0 ? "#38bdf8" : "#c084fc";
          ctx.save();
          ctx.strokeStyle = peekCol;
          ctx.lineWidth = 1.9;
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, r + 3.2, sideAng - 0.52, sideAng + 0.52);
          ctx.stroke();
          if (leanDir !== 0) {
            ctx.lineWidth = 1.35;
            ctx.globalAlpha *= 0.72;
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, r + 6.0, sideAng - 0.42, sideAng + 0.42);
            ctx.stroke();
          }
          ctx.restore();
        }
        if (isAliveActive && pl.shoulderLook) {
          // Locked torso tick (dim white)
          ctx.beginPath();
          ctx.arc(pt.x + Math.cos(bodyRad) * (r + 1), pt.y + Math.sin(bodyRad) * (r + 1), 2.1, 0, Math.PI * 2);
          ctx.fillStyle = "rgba(255, 255, 255, 0.48)";
          ctx.fill();
          // Dotted head-turn arc from bodyRad to viewRad
          const dRad = ((pl.headDelta || 0) * Math.PI) / 180;
          if (Math.abs(dRad) > 0.08) {
            ctx.save();
            ctx.setLineDash([2.2, 2]);
            ctx.strokeStyle = "#2dd4bf";
            ctx.lineWidth = 1.6;
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, r + 4.4, bodyRad, bodyRad + dRad, dRad < 0);
            ctx.stroke();
            ctx.setLineDash([]);
            ctx.restore();
          }
          // Cyan free-look head direction tip
          ctx.beginPath();
          ctx.arc(pt.x + Math.cos(viewRad) * (r + 2.2), pt.y + Math.sin(viewRad) * (r + 2.2), 2.7, 0, Math.PI * 2);
          ctx.fillStyle = "#5eead4";
          ctx.strokeStyle = "#080d14";
          ctx.lineWidth = 1.0;
          ctx.fill();
          ctx.stroke();
        } else {
          ctx.beginPath();
          ctx.arc(pt.x + Math.cos(rad) * (r + 1), pt.y + Math.sin(rad) * (r + 1), 2.4, 0, Math.PI * 2);
          ctx.fillStyle = "#ffffff";
          ctx.fill();
        }

        // 呼号
        ctx.fillStyle = "#ffffff";
        ctx.font = "bold 8.5px Consolas, sans-serif";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(isArrested ? "C" : pl.callsign, pt.x, pt.y + 0.5);

        // 抢劫模式携带公文包金色光环 + 右上角公文包徽标
        if (pl.hasItem || (briefcaseState && briefcaseState.holder === pl.id)) {
          const bpulse = 0.5 + 0.5 * Math.sin(tMs * 0.013);
          ctx.save();
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, r + 4.5 + bpulse * 2.0, 0, Math.PI * 2);
          ctx.strokeStyle = `rgba(251, 191, 36, ${0.65 + 0.35 * bpulse})`;
          ctx.lineWidth = 2.0;
          ctx.stroke();
          const cx = pt.x + r * 0.85, cy = pt.y - r * 0.85;
          ctx.fillStyle = "#f59e0b";
          ctx.strokeStyle = "#fef3c7";
          ctx.lineWidth = 1.2;
          ctx.fillRect(cx - 5, cy - 3.5, 10, 7);
          ctx.strokeRect(cx - 5, cy - 3.5, 10, 7);
          ctx.beginPath();
          ctx.moveTo(cx - 2, cy - 3.5); ctx.lineTo(cx - 2, cy - 5.4);
          ctx.lineTo(cx + 2, cy - 5.4); ctx.lineTo(cx + 2, cy - 3.5);
          ctx.stroke();
          ctx.restore();
        }

        // 动态投掷战术道具 vs 发射榴弹/RPG vs 引爆自爆背心 状态标识
        const tSt = (sameFloor && throwStates && !isArrested) ? throwStates.get(pl.id) : null;
        if (tSt) {
          ctx.save();
          const g = tSt.gadget || "flash";
          const gColor = g === "suicide_vest" ? "#ff1744"
            : (g === "gas" ? "#52e39a"
            : (g === "sting" ? "#ff7043"
            : (g === "frag" ? "#ff5a5f"
            : (g === "smoke" ? "#cbd5e1"
            : (g === "lightstick" ? "#bef264"
            : (g === "rpg" ? "#ff5722"
            : (g === "gl" ? "#ffd43b" : "#a6f0ff")))))));
          const ageT = Math.max(0, tMs - tSt.startMs);
          const pillY = pt.y - r - (pl.threat ? 25 : 18);
          if (tSt.mode === "detonate" || g === "suicide_vest") {
            // Suicide Vest detonation: pulsing crimson danger burst + unmistakable "引爆自爆背心" alert pill!
            const fadeD = Math.max(0.2, 1 - ageT / 1250);
            ctx.globalAlpha = fadeD;
            const burstR = r + 7 + (ageT / 1250) * 18;
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, burstR, 0, Math.PI * 2);
            ctx.strokeStyle = "#ff1744";
            ctx.lineWidth = 2.4;
            ctx.stroke();
            const dTxt = I18N.t("cvVestBlast");
            ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
            const pw = ctx.measureText(dTxt).width + 12;
            ctx.fillStyle = "rgba(185, 14, 48, 0.94)";
            ctx.fillRect(pt.x - pw * 0.5, pillY - 6.5, pw, 14);
            ctx.strokeStyle = "#ffd0da"; ctx.lineWidth = 1.2;
            ctx.strokeRect(pt.x - pw * 0.5, pillY - 6.5, pw, 14);
            ctx.fillStyle = "#ffffff";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(dTxt, pt.x, pillY + 0.5);
          } else if (tSt.mode === "launch" || g === "rpg" || g === "gl" || g === "baton") {
            // Launcher firing (GL / RPG): sharp forward muzzle chevron + "发射RPG"/"发射榴弹" badge (never "投掷"!)
            const fadeL = Math.max(0.15, 1 - ageT / 1050);
            ctx.globalAlpha = fadeL;
            const tipD = r + 13;
            const fx = pt.x + Math.cos(rad) * tipD, fy = pt.y + Math.sin(rad) * tipD;
            ctx.beginPath();
            ctx.moveTo(fx, fy);
            ctx.lineTo(pt.x + Math.cos(rad - 0.32) * (r + 5), pt.y + Math.sin(rad - 0.32) * (r + 5));
            ctx.lineTo(pt.x + Math.cos(rad + 0.32) * (r + 5), pt.y + Math.sin(rad + 0.32) * (r + 5));
            ctx.closePath();
            ctx.fillStyle = gColor; ctx.fill();
            const lTxt = g === "rpg" ? I18N.t("cvLaunchRpg") : I18N.t("cvLaunchGl");
            ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
            const pw = ctx.measureText(lTxt).width + 10;
            ctx.fillStyle = "rgba(8, 13, 20, 0.92)";
            ctx.fillRect(pt.x - pw * 0.5, pillY - 6, pw, 13);
            ctx.strokeStyle = gColor; ctx.lineWidth = 1.2;
            ctx.strokeRect(pt.x - pw * 0.5, pillY - 6, pw, 13);
            ctx.fillStyle = gColor;
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(lTxt, pt.x, pillY + 0.5);
          } else {
            // Hand-thrown tactical gadget (windup OR release): animated curved hand-throw wave + pill
            const isWindup = (tSt.mode === "windup");
            const fadeT = isWindup ? 1.0 : Math.max(0.15, 1 - ageT / 1150);
            ctx.globalAlpha = fadeT;
            const waveR = isWindup ? (r + 6 + 2.5 * Math.sin(tMs * 0.018)) : (r + 6 + (ageT / 1150) * 14);
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, waveR, rad - 0.72, rad + 0.72);
            ctx.strokeStyle = gColor;
            ctx.lineWidth = isWindup ? 2.4 : 2.0;
            if (isWindup) ctx.setLineDash([3, 2]);
            ctx.stroke();
            ctx.setLineDash([]);
            const gNm = gadgetLabelCn(g);
            const tTxt = isWindup ? I18N.t("cvCooking", gNm) : I18N.t("cvThrowing", gNm);
            ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
            const pw = ctx.measureText(tTxt).width + 10;
            ctx.fillStyle = "rgba(8, 13, 20, 0.9)";
            ctx.fillRect(pt.x - pw * 0.5, pillY - 6, pw, 13);
            ctx.strokeStyle = gColor; ctx.lineWidth = 1.15;
            ctx.strokeRect(pt.x - pw * 0.5, pillY - 6, pw, 13);
            ctx.fillStyle = gColor;
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(tTxt, pt.x, pillY + 0.5);
          }
          ctx.restore();
        }

        // CO-OP 被捕嫌犯/人质的已汇报 / 未汇报角标
        drawTocReportBadge(r);

        // 实时场景交互进度环 (工具钳撬锁 / 安放C2 / 放门楔 / 逮捕 / 拆弹与拆除陷阱)
        const act = (sameFloor && actionStates) ? actionStates.get(pl.id) : null;
        if (act) {
          const stInfo = actionStyleInfo(act.kind);
          const ringR = r + 8.0;
          const isActive = (act.status === "active" && tMs <= act.startMs + act.durMs + 350);
          const endAge = (act.endMs >= 0) ? (tMs - act.endMs) : -1;
          if (isActive) {
            const prog = Math.max(0.02, Math.min(1.0, (tMs - act.startMs) / Math.max(350, act.durMs)));
            ctx.save();
            // Connector line to target door/object
            const actTgtOff = (typeof act.tz === "number")
              ? (act.kind === "defuse" ? 16 : ((act.kind === "arrest" || act.kind === "heal") ? 72 : 80))
              : (pl.crouch ? 56 : 72);
            if (typeof act.tx === "number" && typeof act.ty === "number" &&
                getFloorIndexForZ(typeof act.tz === "number" ? act.tz : pl.z, act.tx, act.ty, actTgtOff) === flIdx) {
              const tp = worldToMapPx(act.tx, act.ty);
              if (Math.hypot(tp.x - pt.x, tp.y - pt.y) > 8) {
                ctx.setLineDash([3, 3]);
                ctx.strokeStyle = stInfo.color;
                ctx.globalAlpha = 0.65;
                ctx.lineWidth = 1.4;
                ctx.beginPath(); ctx.moveTo(pt.x, pt.y); ctx.lineTo(tp.x, tp.y); ctx.stroke();
                ctx.setLineDash([]);
                ctx.globalAlpha = 1.0;
              }
            }
            // Progress ring track + sweeping arc
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, ringR, 0, Math.PI * 2);
            ctx.strokeStyle = "rgba(10, 18, 28, 0.72)";
            ctx.lineWidth = 4.2;
            ctx.stroke();
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, ringR, -Math.PI * 0.5, -Math.PI * 0.5 + prog * Math.PI * 2);
            ctx.strokeStyle = stInfo.color;
            ctx.lineWidth = 3.0;
            ctx.stroke();
            // Action pill badge above unit
            const pct = Math.round(prog * 100);
            const pillTxt = `${stInfo.label} ${pct}%`;
            ctx.font = "bold 9.5px Consolas, Segoe UI, sans-serif";
            const pw = ctx.measureText(pillTxt).width + 10;
            const py = pt.y - ringR - 14;
            ctx.fillStyle = "rgba(8, 13, 20, 0.88)";
            ctx.fillRect(pt.x - pw * 0.5, py - 6, pw, 13);
            ctx.strokeStyle = stInfo.color;
            ctx.lineWidth = 1.1;
            ctx.strokeRect(pt.x - pw * 0.5, py - 6, pw, 13);
            ctx.fillStyle = stInfo.color;
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText(pillTxt, pt.x, py + 0.5);
            ctx.restore();
          } else if (act.status === "interrupted" && endAge >= 0 && endAge < 520) {
            const fa = 1 - endAge / 520;
            ctx.save();
            ctx.globalAlpha = fa;
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, ringR, 0, Math.PI * 2);
            ctx.strokeStyle = "#ff5a5f";
            ctx.lineWidth = 2.6;
            ctx.stroke();
            ctx.font = "bold 9px Segoe UI, sans-serif";
            ctx.fillStyle = "#ff7875";
            ctx.textAlign = "center";
            ctx.fillText(I18N.t("cvActionInterrupted", stInfo.label), pt.x, pt.y - ringR - 6);
            ctx.restore();
          } else if (act.status === "done" && endAge >= 0 && endAge < 420) {
            const fa = 1 - endAge / 420;
            ctx.save();
            ctx.globalAlpha = fa;
            ctx.beginPath();
            ctx.arc(pt.x, pt.y, ringR + (1 - fa) * 3, 0, Math.PI * 2);
            ctx.strokeStyle = "#3ddc84";
            ctx.lineWidth = 2.6;
            ctx.stroke();
            ctx.restore();
          }
        }
      }

      // CO-OP 警员喊话（玩家与AI警员：前向扩散声波弧 + 喊话提示牌）
      const shSt = (sameFloor && shoutRoeStates && shoutRoeStates.shouts && !isDead && !isIncap && !isArrested)
        ? shoutRoeStates.shouts.get(pl.id) : null;
      if (shSt) {
        const ageS = Math.max(0, tMs - shSt.startMs);
        const kS = Math.min(1, ageS / 1150);
        const fadeS = Math.max(0, 1 - kS);
        const isGunShout = (shSt.gadget === "comply_gun");
        const sCol = isGunShout ? "#67e8f9" : "#38bdf8";
        const baseR = (pl.role === "sniper") ? 9.5 : (isCrouch ? 8.5 : 10);
        const sAng = (typeof shSt.yaw === "number") ? ((shSt.yaw * Math.PI) / 180) : viewRad;
        ctx.save();
        // 3 expanding forward megaphone sound-wave arcs
        for (let wi = 0; wi < 3; wi++) {
          const prog = (kS * 1.45 - wi * 0.22);
          if (prog <= 0 || prog > 1) continue;
          const wr = baseR + 5 + prog * 24;
          ctx.globalAlpha = Math.max(0, (1 - prog) * 0.9);
          ctx.strokeStyle = sCol;
          ctx.lineWidth = 2.0 - wi * 0.35;
          ctx.lineCap = "round";
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, wr, sAng - 0.62, sAng + 0.62);
          ctx.stroke();
        }
        // Crisp shout badge beside the officer (auto-offset so it avoids throw/action pills)
        const sTxt = isGunShout ? I18N.t("cvShoutGun") : I18N.t("cvShout");
        const hasUpperPill = Boolean((throwStates && throwStates.has(pl.id)) || (actionStates && actionStates.has(pl.id)));
        const hasRoePill = Boolean(shoutRoeStates && shoutRoeStates.roes && shoutRoeStates.roes.has(pl.id));
        const pillX = hasUpperPill ? (hasRoePill ? (pt.x - baseR - 32) : (pt.x + baseR + 30)) : pt.x;
        const pillY = hasUpperPill ? (pt.y - 4) : (pt.y - baseR - 17);
        ctx.globalAlpha = Math.min(1, fadeS * 1.5);
        ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
        const sw = ctx.measureText(sTxt).width + 10;
        ctx.fillStyle = "rgba(8, 16, 28, 0.9)";
        ctx.fillRect(pillX - sw * 0.5, pillY - 6, sw, 13);
        ctx.strokeStyle = sCol;
        ctx.lineWidth = 1.15;
        ctx.strokeRect(pillX - sw * 0.5, pillY - 6, sw, 13);
        ctx.fillStyle = sCol;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(sTxt, pillX, pillY + 0.5);
        ctx.restore();
      }

      // 动态 ROE 违规提示（玩家/AI警员/狙击手：角色旁醒目“⚠ 违反ROE”闪烁提示 + 命中目标关联虚线）
      const roeSt = (sameFloor && shoutRoeStates && shoutRoeStates.roes) ? shoutRoeStates.roes.get(pl.id) : null;
      if (roeSt) {
        const ageR = Math.max(0, tMs - roeSt.startMs);
        const kR = Math.min(1, ageR / 2800);
        const fadeR = kR < 0.72 ? 1.0 : Math.max(0, (1 - kR) / 0.28);
        const pulseR = 0.5 + 0.5 * Math.sin(ageR * 0.022);
        const baseR = (pl.role === "sniper") ? 9.5 : ((isDead || isIncap) ? 8.8 : (isCrouch ? 8.5 : 10));
        ctx.save();
        // Brief dotted crimson-gold link to the victim on the same floor (first 1600ms)
        if (ageR < 1600 && typeof roeSt.tx === "number" && typeof roeSt.ty === "number") {
          const tgtFl = (typeof roeSt.tz === "number") ? getFloorIndexForZ(roeSt.tz, roeSt.tx, roeSt.ty, 72) : flIdx;
          if (tgtFl === flIdx) {
            const tp = worldToMapPx(roeSt.tx, roeSt.ty);
            const lf = Math.max(0, 1 - ageR / 1600);
            ctx.save();
            ctx.globalAlpha = lf * 0.85;
            ctx.setLineDash([4, 3]);
            ctx.strokeStyle = "#fbbf24";
            ctx.lineWidth = 1.8;
            ctx.beginPath(); ctx.moveTo(pt.x, pt.y); ctx.lineTo(tp.x, tp.y); ctx.stroke();
            ctx.setLineDash([]);
            ctx.strokeStyle = "#ff2a55";
            ctx.lineWidth = 2.0;
            ctx.beginPath(); ctx.arc(tp.x, tp.y, 7 + (1 - lf) * 5, 0, Math.PI * 2); ctx.stroke();
            ctx.restore();
          }
        }
        // Pulsing double crimson-gold warning ring around the offending officer
        ctx.globalAlpha = fadeR;
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 5.2 + pulseR * 2.4, 0, Math.PI * 2);
        ctx.strokeStyle = "#ff2a55";
        ctx.lineWidth = 2.4;
        ctx.stroke();
        ctx.setLineDash([3.5, 2.5]);
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 9.2 + pulseR * 2.0, 0, Math.PI * 2);
        ctx.strokeStyle = "#fbbf24";
        ctx.lineWidth = 1.5;
        ctx.stroke();
        ctx.setLineDash([]);

        // High-contrast floating callout right beside the violating officer
        const subTag = roeShortTagCn(roeSt.code);
        const meleeNote = roeSt.isMelee ? I18N.t("cvMeleeNote") : "";
        const rTxt = subTag ? `${I18N.t("cvRoePrefix")}·${subTag}${meleeNote}` : `${I18N.t("cvRoePrefix")}${meleeNote}`;
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const rw = ctx.measureText(rTxt).width + 12;
        const rx = pt.x + baseR + 10;
        const ry = pt.y - baseR - 4;
        // Pointer notch from officer to callout
        ctx.beginPath();
        ctx.moveTo(pt.x + baseR + 4, pt.y - 2);
        ctx.lineTo(rx, ry + 2);
        ctx.strokeStyle = "#fbbf24";
        ctx.lineWidth = 1.4;
        ctx.stroke();
        // Rounded-look crimson pill with gold border
        ctx.fillStyle = `rgba(175, 16, 48, ${0.93 * fadeR})`;
        ctx.fillRect(rx, ry - 7.5, rw, 15);
        ctx.strokeStyle = pulseR > 0.5 ? "#fde047" : "#ff8da1";
        ctx.lineWidth = 1.35;
        ctx.strokeRect(rx, ry - 7.5, rw, 15);
        ctx.fillStyle = "#fff8dc";
        ctx.textAlign = "left";
        ctx.textBaseline = "middle";
        ctx.fillText(rTxt, rx + 6, ry + 0.5);
        ctx.restore();
      }

      // 动态装备回收 / 队友转交提示（与 ROE 风格一致：“回收xx”、“给予xxx”、“收到xxx” + 交接虚线动效）
      const itemSt = (sameFloor && shoutRoeStates && shoutRoeStates.itemNotes) ? shoutRoeStates.itemNotes.get(pl.id) : null;
      if (itemSt) {
        const ageI = Math.max(0, tMs - itemSt.startMs);
        const kI = Math.min(1, ageI / 2600);
        const fadeI = kI < 0.72 ? 1.0 : Math.max(0, (1 - kI) / 0.28);
        const pulseI = 0.5 + 0.5 * Math.sin(ageI * 0.018);
        const baseR = (pl.role === "sniper") ? 9.5 : ((isDead || isIncap) ? 8.8 : (isCrouch ? 8.5 : 10));
        const isReclaim = itemSt.kind === "reclaim";
        const isGive = itemSt.kind === "give";
        const iTxt = isReclaim
          ? I18N.t("cvReclaim", itemSt.item)
          : (isGive ? I18N.t("cvGive", itemSt.item) : I18N.t("cvReceive", itemSt.item));

        // Resolve peer position on same floor (prefer live unit coordinates, fallback to event coords)
        let peerPx = null;
        if (!isReclaim) {
          const peerUnit = itemSt.peer ? players.find((u) => u.id === itemSt.peer) : null;
          if (peerUnit && getUnitFloorIdx(peerUnit) === flIdx) {
            peerPx = worldToMapPx(peerUnit.x, peerUnit.y);
          } else if (typeof itemSt.tx === "number" && typeof itemSt.ty === "number") {
            const peerFl = (typeof itemSt.tz === "number") ? getFloorIndexForZ(itemSt.tz, itemSt.tx, itemSt.ty, 72) : flIdx;
            if (peerFl === flIdx) peerPx = worldToMapPx(itemSt.tx, itemSt.ty);
          }
        }

        ctx.save();
        // Dashed cyan->emerald transfer link + animated traveling dot from giver to receiver (first 1600ms)
        if (isGive && peerPx && ageI < 1600) {
          const lf = Math.max(0, 1 - ageI / 1600);
          const travel = Math.min(1, ageI / 850);
          ctx.save();
          ctx.globalAlpha = lf * 0.88;
          ctx.setLineDash([4, 3]);
          ctx.strokeStyle = "#38bdf8";
          ctx.lineWidth = 1.8;
          ctx.beginPath(); ctx.moveTo(pt.x, pt.y); ctx.lineTo(peerPx.x, peerPx.y); ctx.stroke();
          ctx.setLineDash([]);
          const dx = pt.x + (peerPx.x - pt.x) * travel;
          const dy = pt.y + (peerPx.y - pt.y) * travel;
          ctx.fillStyle = travel > 0.65 ? "#34d399" : "#7dd3fc";
          ctx.beginPath(); ctx.arc(dx, dy, 3.0, 0, Math.PI * 2); ctx.fill();
          ctx.strokeStyle = "#082f49";
          ctx.lineWidth = 0.9;
          ctx.stroke();
          ctx.restore();
        }

        // Subtle colored halo ring around the unit
        const ringCol = isReclaim ? "#fbbf24" : (isGive ? "#38bdf8" : "#34d399");
        ctx.globalAlpha = fadeI * 0.9;
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 4.4 + pulseI * 1.8, 0, Math.PI * 2);
        ctx.strokeStyle = ringCol;
        ctx.lineWidth = 1.8;
        ctx.stroke();

        // Auto-place pill on the outer side away from peer (and avoid overlapping active ROE pill on right-top)
        let side = 1;
        if (peerPx) {
          side = (peerPx.x >= pt.x) ? -1 : 1;
        } else if (roeSt) {
          side = -1;
        }
        const yOff = (roeSt && side === 1) ? (baseR + 4) : (-baseR - 4);
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const iw = ctx.measureText(iTxt).width + 12;
        const ix = side > 0 ? (pt.x + baseR + 10) : (pt.x - baseR - 10 - iw);
        const iy = pt.y + yOff;
        // Pointer notch from unit to callout
        ctx.globalAlpha = fadeI;
        ctx.beginPath();
        ctx.moveTo(pt.x + side * (baseR + 4), pt.y + (yOff > 0 ? 2 : -2));
        ctx.lineTo(side > 0 ? ix : (ix + iw), iy + (yOff > 0 ? -2 : 2));
        ctx.strokeStyle = ringCol;
        ctx.lineWidth = 1.3;
        ctx.stroke();

        // High-contrast callout pill matching ROE style
        ctx.fillStyle = isReclaim
          ? `rgba(120, 62, 8, ${0.93 * fadeI})`
          : (isGive ? `rgba(12, 74, 110, ${0.93 * fadeI})` : `rgba(6, 78, 59, ${0.93 * fadeI})`);
        ctx.fillRect(ix, iy - 7.5, iw, 15);
        ctx.strokeStyle = isReclaim
          ? (pulseI > 0.5 ? "#fde047" : "#f59e0b")
          : (isGive ? (pulseI > 0.5 ? "#7dd3fc" : "#0ea5e9") : (pulseI > 0.5 ? "#6ee7b7" : "#10b981"));
        ctx.lineWidth = 1.3;
        ctx.strokeRect(ix, iy - 7.5, iw, 15);
        ctx.fillStyle = isReclaim ? "#fef3c7" : (isGive ? "#e0f2fe" : "#d1fae5");
        ctx.textAlign = "left";
        ctx.textBaseline = "middle";
        ctx.fillText(iTxt, ix + 6, iy + 0.5);
        ctx.restore();
      }

      // 回合内切换阵营/小队动态提示（紫底高亮胶囊 + 阵营色脉冲光环，与 ROE/装备交接风格一致）
      const tsSt = (sameFloor && shoutRoeStates && shoutRoeStates.teamSwitches) ? shoutRoeStates.teamSwitches.get(pl.id) : null;
      if (tsSt) {
        const ageT = Math.max(0, tMs - tsSt.startMs);
        const kT = Math.min(1, ageT / 3600);
        const fadeT = kT < 0.74 ? 1.0 : Math.max(0, (1 - kT) / 0.26);
        const pulseT = 0.5 + 0.5 * Math.sin(ageT * 0.017);
        const baseR = (pl.role === "sniper") ? 9.5 : ((isDead || isIncap) ? 8.8 : (isCrouch ? 8.5 : 10));
        const toCode = String(tsSt.to || "").toLowerCase();
        const tsTxt = toCode === "sus" ? I18N.t("cvSwitchToSus")
          : (toCode === "red" ? I18N.t("cvSwitchToRed")
          : (toCode === "blue" ? I18N.t("cvSwitchToBlue") : I18N.t("cvSwitchToSwat")));
        const accentCol = (toCode === "sus" || toCode === "red") ? "#fb7185" : "#60a5fa";

        ctx.save();
        // Dual halo ring: destination team color + violet team-switch pulse
        ctx.globalAlpha = fadeT * 0.92;
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 4.8 + pulseT * 2.2, 0, Math.PI * 2);
        ctx.strokeStyle = "#c084fc";
        ctx.lineWidth = 2.0;
        ctx.stroke();
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 2.4, 0, Math.PI * 2);
        ctx.strokeStyle = accentCol;
        ctx.lineWidth = 1.4;
        ctx.stroke();

        // Avoid overlapping active ROE or itemNotes pills
        const tsSide = (roeSt || itemSt) ? -1 : 1;
        const tsYOff = (itemSt && tsSide === -1) ? (baseR + 5) : (-baseR - 5);
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const tw = ctx.measureText(tsTxt).width + 12;
        const tx = tsSide > 0 ? (pt.x + baseR + 10) : (pt.x - baseR - 10 - tw);
        const ty = pt.y + tsYOff;

        ctx.globalAlpha = fadeT;
        ctx.beginPath();
        ctx.moveTo(pt.x + tsSide * (baseR + 4), pt.y + (tsYOff > 0 ? 2 : -2));
        ctx.lineTo(tsSide > 0 ? tx : (tx + tw), ty + (tsYOff > 0 ? -2 : 2));
        ctx.strokeStyle = "#c084fc";
        ctx.lineWidth = 1.4;
        ctx.stroke();

        ctx.fillStyle = `rgba(76, 29, 149, ${0.94 * fadeT})`;
        ctx.fillRect(tx, ty - 7.5, tw, 15);
        ctx.strokeStyle = pulseT > 0.5 ? "#e9d5ff" : accentCol;
        ctx.lineWidth = 1.35;
        ctx.strokeRect(tx, ty - 7.5, tw, 15);
        ctx.fillStyle = "#f5f3ff";
        ctx.textAlign = "left";
        ctx.textBaseline = "middle";
        ctx.fillText(tsTxt, tx + 6, ty + 0.5);
        ctx.restore();
      }

      // 嫌犯投降后起立反抗 / 假投降反击 / 拾枪反抗 高亮动态提示（猩红脉冲双环 + 3.8s 醒目警示牌）
      const rvSt = (sameFloor && shoutRoeStates && shoutRoeStates.revolts && !isDead && !isIncap && !isArrested)
        ? shoutRoeStates.revolts.get(pl.id) : null;
      if (rvSt) {
        const ageR = Math.max(0, tMs - rvSt.startMs);
        const kR = Math.min(1, ageR / 3800);
        const fadeR = kR < 0.76 ? 1.0 : Math.max(0, (1 - kR) / 0.24);
        const pulseR = 0.5 + 0.5 * Math.sin(ageR * 0.021);
        const baseR = isCrouch ? 8.5 : 10;
        const rvTxt = rvSt.kind === "ambush" ? I18N.t("cvRevoltAmbush")
          : (rvSt.kind === "rearm" ? I18N.t("cvRevoltRearm") : I18N.t("cvRevolt"));

        ctx.save();
        ctx.globalAlpha = fadeR * 0.94;
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 5.2 + pulseR * 2.8, 0, Math.PI * 2);
        ctx.strokeStyle = pulseR > 0.5 ? "#ff3b5c" : "#fb923c";
        ctx.lineWidth = 2.2;
        ctx.stroke();
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 2.6, 0, Math.PI * 2);
        ctx.strokeStyle = "#fde047";
        ctx.lineWidth = 1.3;
        ctx.stroke();

        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const rw = ctx.measureText(rvTxt).width + 12;
        const rx = pt.x + baseR + 10;
        const ry = pt.y - baseR - 5;
        ctx.globalAlpha = fadeR;
        ctx.beginPath();
        ctx.moveTo(pt.x + baseR + 4, pt.y - 2);
        ctx.lineTo(rx, ry + 2);
        ctx.strokeStyle = "#ff3b5c";
        ctx.lineWidth = 1.4;
        ctx.stroke();

        ctx.fillStyle = `rgba(127, 17, 36, ${0.95 * fadeR})`;
        ctx.fillRect(rx, ry - 7.5, rw, 15);
        ctx.strokeStyle = pulseR > 0.5 ? "#fde047" : "#ff4d6d";
        ctx.lineWidth = 1.4;
        ctx.strokeRect(rx, ry - 7.5, rw, 15);
        ctx.fillStyle = "#fff5f5";
        ctx.textAlign = "left";
        ctx.textBaseline = "middle";
        ctx.fillText(rvTxt, rx + 6, ry + 0.5);
        ctx.restore();
      } else {
        // 嫌犯跪地投降瞬间短暂提示（2.2s 柔和琥珀提示牌）
        const srSt = (sameFloor && shoutRoeStates && shoutRoeStates.surrenders && !isDead && !isIncap && !isArrested && pl.compliant)
          ? shoutRoeStates.surrenders.get(pl.id) : null;
        if (srSt) {
          const ageS = Math.max(0, tMs - srSt.startMs);
          const kS = Math.min(1, ageS / 2200);
          const fadeS = kS < 0.68 ? 1.0 : Math.max(0, (1 - kS) / 0.32);
          const baseR = isCrouch ? 8.5 : 10;
          const sTxt = I18N.t("cvSurrenderPill");
          ctx.save();
          ctx.globalAlpha = fadeS * 0.92;
          ctx.font = "bold 9px Microsoft YaHei, Segoe UI, sans-serif";
          const sw = ctx.measureText(sTxt).width + 10;
          const sx = pt.x - sw * 0.5;
          const sy = pt.y - baseR - 17;
          ctx.fillStyle = `rgba(113, 63, 18, ${0.90 * fadeS})`;
          ctx.fillRect(sx, sy - 7, sw, 14);
          ctx.strokeStyle = "#facc15";
          ctx.lineWidth = 1.15;
          ctx.strokeRect(sx, sy - 7, sw, 14);
          ctx.fillStyle = "#fef9c3";
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText(sTxt, pt.x, sy + 0.5);
          ctx.restore();
        }
      }

      // 中途加入服务器瞬态提示（青绿光环 + 2.8s 加入提示牌）
      const jnSt = (sameFloor && shoutRoeStates && shoutRoeStates.joinNotes) ? shoutRoeStates.joinNotes.get(pl.id) : null;
      if (jnSt && !tsSt) {
        const ageJ = Math.max(0, tMs - jnSt.startMs);
        const kJ = Math.min(1, ageJ / 2800);
        const fadeJ = kJ < 0.72 ? 1.0 : Math.max(0, (1 - kJ) / 0.28);
        const pulseJ = 0.5 + 0.5 * Math.sin(ageJ * 0.016);
        const baseR = (pl.role === "sniper") ? 9.5 : ((isDead || isIncap) ? 8.8 : (isCrouch ? 8.5 : 10));
        const jTxt = I18N.t("cvPlayerJoin");
        ctx.save();
        ctx.globalAlpha = fadeJ * 0.9;
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, baseR + 4.4 + pulseJ * 2.0, 0, Math.PI * 2);
        ctx.strokeStyle = "#2dd4bf";
        ctx.lineWidth = 1.9;
        ctx.stroke();
        ctx.font = "bold 9.5px Microsoft YaHei, Segoe UI, sans-serif";
        const jw = ctx.measureText(jTxt).width + 12;
        const jx = pt.x - jw * 0.5;
        const jy = pt.y - baseR - 17;
        ctx.globalAlpha = fadeJ;
        ctx.fillStyle = `rgba(17, 94, 89, ${0.93 * fadeJ})`;
        ctx.fillRect(jx, jy - 7.5, jw, 15);
        ctx.strokeStyle = "#5eead4";
        ctx.lineWidth = 1.25;
        ctx.strokeRect(jx, jy - 7.5, jw, 15);
        ctx.fillStyle = "#ccfbf1";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(jTxt, pt.x, jy + 0.5);
        ctx.restore();
      }

      // 单位名字与跨层提示角标
      if (state.showLabels) {
        const flArrow = sameFloor ? "" : (plFlIdx > flIdx ? " ▲" : " ▼");
        const tag = `${I18N.localizeGameText(pl.name)}${flArrow}`;
        ctx.font = "600 10.5px Segoe UI, sans-serif";
        ctx.textAlign = "center";
        ctx.fillStyle = "rgba(8,13,20,0.75)";
        const tw = ctx.measureText(tag).width + 8;
        ctx.fillRect(pt.x - tw * 0.5, pt.y + 13, tw, 14);
        ctx.fillStyle = isDead ? "#8ba0b8" : "#e7f1fc";
        ctx.fillText(tag, pt.x, pt.y + 20);
      }

      // 非致命弹药/喷雾受控动态提示牌（豆袋/橡胶弹/胡椒子弹/胡椒喷雾 — 单人、多人PVE、PVP 通用）
      if (sameFloor && !isDead && !isIncap && (pl.stunMask & (256 | 512 | 1024 | 4))) {
        let nlTxt = "", nlCol = "#facc15";
        if (pl.stunMask & 256) { nlTxt = I18N.t("cvNlBeanbag"); nlCol = "#facc15"; }
        else if (pl.stunMask & 512) { nlTxt = I18N.t("cvNlBaton"); nlCol = "#d8b4fe"; }
        else if (pl.stunMask & 1024) { nlTxt = I18N.t("cvNlPepperBall"); nlCol = "#ff9100"; }
        else if (pl.stunMask & 4) { nlTxt = I18N.t("cvNlPepperSpray"); nlCol = "#ffa726"; }
        if (nlTxt) {
          ctx.save();
          ctx.font = "bold 8.8px Microsoft YaHei, Segoe UI, sans-serif";
          const nw = ctx.measureText(nlTxt).width + 10;
          const ny = state.showLabels ? (pt.y + 34) : (pt.y + 18);
          ctx.fillStyle = "rgba(10, 14, 22, 0.90)";
          ctx.fillRect(pt.x - nw * 0.5, ny - 6, nw, 12.5);
          ctx.strokeStyle = nlCol;
          ctx.lineWidth = 1.15;
          ctx.strokeRect(pt.x - nw * 0.5, ny - 6, nw, 12.5);
          ctx.fillStyle = nlCol;
          ctx.textAlign = "center";
          ctx.textBaseline = "middle";
          ctx.fillText(nlTxt, pt.x, ny + 0.4);
          ctx.restore();
        }
      }
      ctx.restore();
    }

    ctx.restore();
  }

  function stunLabelCn(mask) { return I18N.stunLabel(mask); }

  function matchItemToProjKind(itemName) {
    const s = String(itemName || "").toLowerCase();
    if (s.includes("flash") || s.includes("m84")) return "flash";
    if (s.includes("gas") || s.includes("cs ") || s.includes("tear")) return "gas";
    if (s.includes("sting")) return "sting";
    if (s.includes("lightstick") || s.includes("chemlight")) return "lightstick";
    return "";
  }

  function updateSidebar(players, shoutRoeStates) {
    if (!state.replay) return;
    state.lastRoeCounts = (shoutRoeStates && shoutRoeStates.roeCounts) ? shoutRoeStates.roeCounts : new Map();
    state.lastSwitchedOut = (shoutRoeStates && shoutRoeStates.switchedOutUnits) ? shoutRoeStates.switchedOutUnits : new Map();
    const supersededMap = (shoutRoeStates && shoutRoeStates.supersededUnits) ? shoutRoeStates.supersededUnits : new Map();
    const absentSet = (shoutRoeStates && shoutRoeStates.absentPlayerUnits) ? shoutRoeStates.absentPlayerUnits : new Set();
    state.lastAbsentPlayers = absentSet;
    // Seamlessly transfer camera tracking & inspector selection across PVP team switches (both forward playback & backward scrubbing)
    const resolveActiveChainPeer = (uid) => {
      if (!uid) return null;
      let cur = uid;
      let hops = 0;
      while (supersededMap.has(cur) && hops < 8) {
        cur = supersededMap.get(cur);
        hops++;
      }
      if (cur && cur !== uid && !absentSet.has(cur)) return cur;
      if (absentSet.has(uid) && (!shoutRoeStates || (!shoutRoeStates.leftUnits.has(uid) && !shoutRoeStates.spectatingUnits.has(uid)))) {
        const ch = state.replay.playerChainMap ? state.replay.playerChainMap.get(uid) : null;
        if (ch) {
          for (const peer of ch) {
            if (peer !== uid && !absentSet.has(peer)) return peer;
          }
        }
      }
      return null;
    };
    if (state.trackingPlayerId && absentSet.has(state.trackingPlayerId)) {
      const nextId = resolveActiveChainPeer(state.trackingPlayerId);
      setTrackingPlayer(nextId || null);
    }
    if (state.selectedPlayerId && absentSet.has(state.selectedPlayerId)) {
      const nextId = resolveActiveChainPeer(state.selectedPlayerId);
      if (nextId) selectPlayer(nextId);
      else hideUnitInspector();
    }
    const visibleGroupCounts = new Map();
    const liveGroupCards = new Map(); // groupStr -> [{ card, leader, roleRank, baseIdx }]
    const liveGroupOf = (u) => {
      if (u.role === "sniper") return "2";
      if (u.role === "ai_ally") return "3";
      if (u.team === "swat" && (u.role === "player" || u.role === "ai_officer")) return u.squad === "red" ? "1" : "0";
      if (u.team === "sus" && u.role === "player") return "4";
      if (u.role === "ai_suspect") return "5";
      if (u.role === "hostage") return "6";
      return "7";
    };
    const recordVisibleCard = (card, grpKey, isLeader) => {
      visibleGroupCounts.set(grpKey, (visibleGroupCounts.get(grpKey) || 0) + 1);
      if (card.dataset.group !== grpKey) {
        card.dataset.group = grpKey;
      }
      if (!liveGroupCards.has(grpKey)) liveGroupCards.set(grpKey, []);
      liveGroupCards.get(grpKey).push({
        card,
        leader: isLeader ? 1 : 0,
        roleRank: Number(card.dataset.roleRank || 0),
        baseIdx: Number(card.dataset.baseIdx || 0),
      });
    };
    const totalRoe = (shoutRoeStates && typeof shoutRoeStates.totalRoe === "number") ? shoutRoeStates.totalRoe : 0;
    let swatAlive = 0, blueAlive = 0, redAlive = 0, susAlive = 0, hostTotal = 0, hostSecured = 0;
    let repTotal = 0, repDone = 0;

    // Pre-count thrown projectiles per unit (used ONLY as graceful fallback for legacy replays without inv telemetry)
    let legacyThrown = null;
    const getLegacyThrown = (uid, kind) => {
      if (!legacyThrown) {
        legacyThrown = new Map();
        for (const pr of state.replay.projectiles || []) {
          if (pr.start_ms <= state.playTimeMs && pr.thrower && pr.kind) {
            const k = `${pr.thrower}:${pr.kind}`;
            legacyThrown.set(k, (legacyThrown.get(k) || 0) + 1);
          }
        }
      }
      return legacyThrown.get(`${uid}:${kind}`) || 0;
    };

    for (const pl of players) {
      const dead = !pl.alive;
      const incap = pl.incap;
      const arrested = pl.arrested;
      const isSwitchedOut = Boolean(state.lastSwitchedOut && state.lastSwitchedOut.has(pl.id));
      if (pl.role === "sniper" || pl.role === "ai_ally") {
        // Snipers & allied NPCs (SwatPolice / LabGuard / LabMember) are excluded from Entry Team alive counters
      } else if (pl.team === "hostage") {
        hostTotal++;
        if (arrested) hostSecured++;
      } else if (!dead && !incap && !arrested && !isSwitchedOut) {
        if (pl.team === "swat") {
          swatAlive++;
          if (pl.squad === "red") redAlive++; else blueAlive++;
        } else {
          susAlive++;
        }
      }
      if (isUnitCoopReportable(pl, dead, incap, arrested)) {
        repTotal++;
        if (pl.reported) repDone++;
      }
      const flIdx = getUnitFloorIdx(pl);
      const multiFloor = Boolean(state.meta && state.meta.floors && state.meta.floors.length > 1);
      const flLabel = state.meta && state.meta.floors[flIdx] ? state.meta.floors[flIdx].label : `#${flIdx + 1}`;
      const card = $id(`pcard-${pl.id}`);
      const flEl = $id(`pfloor-${pl.id}`);
      const hpValEl = $id(`phpval-${pl.id}`);
      const eqEl = $id(`peq-${pl.id}`);
      const ammoEl = $id(`pammo-${pl.id}`);
      const stEl = $id(`pst-${pl.id}`);
      const hpEl = $id(`php-${pl.id}`);
      if (!card) continue;
      card.style.display = "";
      const grpKey = liveGroupOf(pl);
      recordVisibleCard(card, grpKey, Boolean(pl.leader));
      card.classList.toggle("inactive", dead || incap || arrested || isSwitchedOut);
      card.classList.toggle("switched-out", isSwitchedOut);
      if (pl.team === "swat") {
        card.classList.toggle("swat-red", pl.squad === "red");
      }
      const bEl = $id(`pbadges-${pl.id}`);
      const rc = state.lastRoeCounts ? (state.lastRoeCounts.get(pl.id) || 0) : 0;
      const bKey = `${pl.squad}|${pl.leader ? 1 : 0}|${pl.vip ? 1 : 0}|${pl.hasItem ? 1 : 0}|${rc}|${isSwitchedOut ? 1 : 0}`;
      if (bEl && bEl.dataset.bkey !== bKey) {
        bEl.dataset.bkey = bKey;
        bEl.innerHTML = unitRoleBadgeHtml(pl);
      }
      if (flEl) {
        flEl.style.display = multiFloor ? "" : "none";
        flEl.textContent = flLabel;
      }
      if (hpValEl) {
        const hm = formatUnitHpMeta(pl);
        if (hpValEl.textContent !== hm.text) hpValEl.textContent = hm.text;
        hpValEl.className = "p-hp-val" + (hm.cls ? " " + hm.cls : "");
      }
      updateWeaponRowDom(eqEl, ammoEl, pl);

      // Live Primary/Secondary ammo + live remaining tactical gadget counts
      updateLoadoutDom($id(`ploadout-${pl.id}`), pl, getLegacyThrown);

      if (stEl) {
        const stHtml = formatUnitStatusHtml(pl);
        if (stEl.dataset.skey !== stHtml) {
          stEl.dataset.skey = stHtml;
          stEl.innerHTML = stHtml;
        }
      }
      const maxHp = Math.max(1, pl.maxHp || 100);
      const hpFrac = (!pl.alive || pl.hp <= 0) ? 0 : Math.max(0, Math.min(1, pl.hp / maxHp));
      hpEl.style.width = `${(hpFrac * 100).toFixed(1)}%`;
      hpEl.className = "hp-fill" + (hpFrac <= 0.30 ? " low" : (hpFrac <= 0.65 ? " mid" : ""));
    }
    const activeIds = new Set(players.map(p => p.id));
    for (const pm of state.replay.players) {
      if (activeIds.has(pm.id)) continue;
      const card = $id(`pcard-${pm.id}`);
      if (!card) continue;
      // Dynamically remove players from the side roster before they enter the server or after they leave (alive or dead)
      if (absentSet.has(pm.id)) {
        card.style.display = "none";
        continue;
      }
      card.style.display = "";
      const grpKey = liveGroupOf(pm);
      recordVisibleCard(card, grpKey, Boolean(pm.leader));
      const isSwOut = Boolean(state.lastSwitchedOut && state.lastSwitchedOut.has(pm.id));
      card.classList.add("inactive");
      card.classList.toggle("switched-out", isSwOut);
      const bEl = $id(`pbadges-${pm.id}`);
      const bKey = `${pm.squad}|${pm.leader ? 1 : 0}|${pm.vip ? 1 : 0}|0|0|${isSwOut ? 1 : 0}`;
      if (bEl && bEl.dataset.bkey !== bKey) {
        bEl.dataset.bkey = bKey;
        bEl.innerHTML = unitRoleBadgeHtml(pm);
      }
      const hpValEl = $id(`phpval-${pm.id}`);
      const eqEl = $id(`peq-${pm.id}`);
      const ammoEl = $id(`pammo-${pm.id}`);
      const stEl = $id(`pst-${pm.id}`);
      const hpEl = $id(`php-${pm.id}`);
      if (hpValEl) { hpValEl.textContent = "-"; hpValEl.className = "p-hp-val"; }
      updateWeaponRowDom(eqEl, ammoEl, null);
      if (stEl) {
        const nsHtml = `<span class="p-badge posture">${escAttr(I18N.t("notSpawned"))}</span>`;
        if (stEl.dataset.skey !== nsHtml) { stEl.dataset.skey = nsHtml; stEl.innerHTML = nsHtml; }
      }
      if (hpEl) { hpEl.style.width = "100%"; hpEl.className = "hp-fill"; }
      const loBox = $id(`ploadout-${pm.id}`);
      if (loBox) {
        for (const ch of loBox.querySelectorAll(".lo-chip")) {
          ch.classList.remove("depleted");
          const am = ch.querySelector(".lo-ammo");
          if (am) am.textContent = "";
          const cn = ch.querySelector(".lo-cnt");
          if (cn) {
            const initN = Number(ch.dataset.init || 1);
            cn.textContent = initN > 1 ? `×${initN}` : "";
          }
        }
      }
    }

    // Dynamically move cards across Blue/Red (CO-OP) or team groups, keep current squad leader on top,
    // and sync group headers & live counts with currently present players in the server
    const rosterBox = $id("roster");
    if (rosterBox) {
      for (const [grpKey, entries] of liveGroupCards.entries()) {
        const body = $id(`rg-body-${grpKey}`);
        if (!body) continue;
        entries.sort((a, b) => (b.leader - a.leader) || (b.roleRank - a.roleRank) || (a.baseIdx - b.baseIdx));
        const orderKey = entries.map(e => e.card.id).join(",");
        if (body.dataset.okey !== orderKey || entries.some(e => e.card.parentElement !== body)) {
          body.dataset.okey = orderKey;
          for (const e of entries) body.appendChild(e.card);
        }
      }
      const redPresentNow = (visibleGroupCounts.get("1") || 0) > 0;
      const blueTitleEl = $id("rg-title-0");
      if (blueTitleEl) {
        const wantBlueTitle = I18N.t("groupBlue", Boolean(state.replay.hasRedSquad || redPresentNow));
        if (blueTitleEl.textContent !== wantBlueTitle) blueTitleEl.textContent = wantBlueTitle;
      }
      const hdrs = rosterBox.querySelectorAll(".roster-group-hdr[data-group]");
      for (let i = 0; i < hdrs.length; i++) {
        const h = hdrs[i];
        const g = h.dataset.group;
        const cnt = visibleGroupCounts.get(g) || 0;
        h.style.display = cnt > 0 ? "" : "none";
        const b = $id(`rg-body-${g}`);
        if (b) b.style.display = cnt > 0 ? "" : "none";
        const cEl = $id(`rg-cnt-${g}`);
        if (cEl) cEl.textContent = I18N.t("unitCount", cnt);
      }
      // Dynamically sync bottom Spectators group (live-server style: clean name + Spectator badge, no gear/HP)
      const specWrap = $id("rosterSpecWrap");
      const specList = $id("rosterSpecList");
      if (specWrap && specList) {
        const activeSpecs = (shoutRoeStates && shoutRoeStates.activeSpectators) ? shoutRoeStates.activeSpectators : null;
        const specArr = activeSpecs ? Array.from(activeSpecs.values()) : [];
        const langKey = I18N.getLang();
        const sKey = `${langKey}|${specArr.map(s => `${s.id}:${s.name}`).join("|")}`;
        if (specWrap.dataset.skey !== sKey) {
          specWrap.dataset.skey = sKey;
          if (!specArr.length) {
            specWrap.style.display = "none";
            specList.innerHTML = "";
          } else {
            specWrap.style.display = "";
            const tEl = $id("rg-title-spec");
            const cEl = $id("rg-cnt-spec");
            if (tEl) tEl.textContent = I18N.t("groupSpectator");
            if (cEl) cEl.textContent = I18N.t("unitCount", specArr.length);
            specList.innerHTML = specArr.map(sp => `
              <div class="p-card spectator" data-spec-id="${escAttr(sp.id)}">
                <div class="p-row">
                  <span class="p-name">
                    <span class="spec-eye">👁</span>
                    <span>${escAttr(I18N.localizeGameText(sp.name))}</span>
                    <span class="p-badge spec">${escAttr(I18N.t("badgeSpectator"))}</span>
                  </span>
                </div>
              </div>
            `).join("");
          }
        }
      }
    }

    updateUnitInspector(players, getLegacyThrown);

    const coopBar = $id("coopStatusBar");
    if (coopBar) {
      const evList = Array.isArray(state.replay.evidence) ? state.replay.evidence : [];
      let evSpawned = 0, evSecured = 0, evDestroyed = 0;
      for (const ev of evList) {
        if (state.playTimeMs < ev.spawn_ms) continue;
        if (ev.reclaim_ms >= 0 && state.playTimeMs >= ev.reclaim_ms) continue;
        evSpawned++;
        if (ev.destroy_ms >= 0 && state.playTimeMs >= ev.destroy_ms) evDestroyed++;
        else if (ev.secure_ms >= 0 && state.playTimeMs >= ev.secure_ms) evSecured++;
      }
      const repPending = Math.max(0, repTotal - repDone);
      if (state.replay.is_coop && (evSpawned > 0 || repTotal > 0 || totalRoe > 0)) {
        const parts = [];
        if (evSpawned > 0) {
          parts.push(`<span class="coop-stat-pill ev">${I18N.t("coopEvidence", evSecured, evSpawned, evDestroyed)}</span>`);
        }
        if (repTotal > 0) {
          if (repPending > 0) {
            parts.push(`<span class="coop-stat-pill rep-warn">${I18N.t("coopRepWarn", repPending, repDone, repTotal)}</span>`);
          } else {
            parts.push(`<span class="coop-stat-pill rep-ok">${I18N.t("coopRepOk", repDone, repTotal)}</span>`);
          }
        }
        if (totalRoe > 0) {
          parts.push(`<span class="coop-stat-pill roe">${I18N.t("coopRoe", totalRoe)}</span>`);
        }
        const barKey = parts.join("");
        if (coopBar.dataset.ckey !== barKey) {
          coopBar.dataset.ckey = barKey;
          coopBar.innerHTML = barKey;
        }
        coopBar.classList.add("show");
      } else {
        coopBar.classList.remove("show");
        if (coopBar.dataset.ckey) {
          coopBar.dataset.ckey = "";
          coopBar.innerHTML = "";
        }
      }
    }

    const showDual = Boolean(state.replay.hasRedSquad) || redAlive > 0;
    const summaryText = showDual
      ? (hostTotal > 0
          ? I18N.t("summaryCoopSq", blueAlive, redAlive, susAlive, hostSecured, hostTotal)
          : I18N.t("summaryPvpSq", blueAlive, redAlive, susAlive))
      : (hostTotal > 0
          ? I18N.t("summaryCoop", swatAlive, susAlive, hostSecured, hostTotal)
          : I18N.t("summaryPvp", swatAlive, susAlive));
    $id("aliveSummary").textContent = summaryText;
    const mobUnitsBadge = $id("mobUnitsBadge");
    if (mobUnitsBadge) mobUnitsBadge.textContent = `${swatAlive}/${susAlive}`;

    const evNodes = $id("feedList").children;
    let latestIdx = -1;
    for (let i = 0; i < evNodes.length; i++) {
      const t = Number(evNodes[i].dataset.time || 0);
      const isFuture = t > state.playTimeMs;
      evNodes[i].classList.toggle("future", isFuture);
      if (!isFuture) latestIdx = i;
    }
    if (latestIdx !== feedLastLatestIdx) {
      if (feedLastLatestIdx >= 0 && feedLastLatestIdx < evNodes.length) {
        evNodes[feedLastLatestIdx].classList.remove("current");
      }
      if (latestIdx >= 0 && latestIdx < evNodes.length) {
        evNodes[latestIdx].classList.add("current");
      }
      feedLastLatestIdx = latestIdx;
    } else if (latestIdx >= 0 && latestIdx < evNodes.length && !evNodes[latestIdx].classList.contains("current")) {
      evNodes[latestIdx].classList.add("current");
    }
    if (state.playing && !feedAutoPausedByUser) {
      scrollFeedToLatest(false);
    }
    updateFeedAutoBadge();
  }

  function renderFrame(rafTs) {
    if (destroyed) return;
    if (!state.lastRafTs) state.lastRafTs = rafTs;
    const dt = Math.min(100, rafTs - state.lastRafTs);
    state.lastRafTs = rafTs;

    if (state.replay && state.playing) {
      state.playTimeMs += dt * state.speed;
      if (state.playTimeMs >= state.replay.duration_ms) {
        state.playTimeMs = state.replay.duration_ms;
        state.playing = false;
        updatePlayButton();
      }
    }

    const viewRect = ensureCanvasSize();
    ctx.clearRect(0, 0, viewRect.width + 2, viewRect.height + 2);

    if (state.meta) {
      // Smooth one-shot camera focus animation (auto-cancels immediately on user drag/wheel or tracking lock)
      if (state.camAnim && state.trackingPlayerId == null) {
        const u = Math.min(1, (rafTs - state.camAnim.startTs) / Math.max(1, state.camAnim.durMs));
        const e = 1 - Math.pow(1 - u, 3);
        state.zoom = state.camAnim.fromZoom + (state.camAnim.toZoom - state.camAnim.fromZoom) * e;
        state.panX = state.camAnim.fromPanX + (state.camAnim.toPanX - state.camAnim.fromPanX) * e;
        state.panY = state.camAnim.fromPanY + (state.camAnim.toPanY - state.camAnim.fromPanY) * e;
        if (u >= 1) state.camAnim = null;
      }

      const shoutRoeStates = getShoutAndRoeStatesAt(state.playTimeMs);
      const players = interpolatePlayers(state.playTimeMs, shoutRoeStates);
      state.lastRenderedPlayers = players;
      const doorStates = getDoorStatesAt(state.playTimeMs);
      const moverStates = interpolateMovers(state.playTimeMs);
      const trapZoneStates = getTrapAndZoneStatesAt(state.playTimeMs);
      const actionStates = getActiveActionsAt(state.playTimeMs);
      const briefcaseState = getBriefcaseStateAt(state.playTimeMs, players);
      const throwStates = getThrowAndLaunchStatesAt(state.playTimeMs);

      // 锁定追踪模式下：每帧强制居中锁定选中玩家并自动切换楼层（允许缩放，禁止平移）
      if (state.trackingPlayerId != null) {
        applyTrackingCenter(players, viewRect);
      }

      ctx.save();
      ctx.translate(state.panX, state.panY);
      ctx.scale(state.zoom, state.zoom);

      if (state.splitMode) {
        const stride = state.meta.canvas.width + 32;
        for (let i = 0; i < state.meta.floors.length; i++) {
          drawSceneForFloor(i, i * stride, players, doorStates, trapZoneStates, actionStates, briefcaseState, throwStates, shoutRoeStates, state.playTimeMs, moverStates);
        }
      } else {
        drawSceneForFloor(state.activeFloorIdx, 0, players, doorStates, trapZoneStates, actionStates, briefcaseState, throwStates, shoutRoeStates, state.playTimeMs, moverStates);
      }

      ctx.restore();
      updateSidebar(players, shoutRoeStates);
      updateObjectivesHud(state.playTimeMs);
    } else {
      // Idle state before user selects a match or imports a local file (auto-wrapped for narrow mobile screens!)
      const drawerOpen = Boolean(hubDrawer && hubDrawer.classList.contains("open"));
      const drawerOffset = (drawerOpen && viewRect.width > 560) ? Math.min(170, Math.round(hubDrawer.offsetWidth * 0.5)) : 0;
      const cx = viewRect.width * 0.5 + drawerOffset;
      const maxTextW = Math.max(160, viewRect.width - (drawerOffset ? drawerOffset * 2 + 40 : 32));
      const wrapCanvasText = (text, maxW) => {
        const lines = [];
        let cur = "";
        for (let i = 0; i < text.length; i++) {
          const ch = text[i];
          const test = cur + ch;
          if (cur && ctx.measureText(test).width > maxW) {
            // Prefer breaking on spaces for English words
            const lastSp = cur.lastIndexOf(" ");
            if (lastSp > 4 && /[A-Za-z0-9]/.test(ch)) {
              lines.push(cur.slice(0, lastSp).trim());
              cur = cur.slice(lastSp + 1) + ch;
            } else {
              lines.push(cur.trim());
              cur = ch.trimStart();
            }
          } else {
            cur = test;
          }
        }
        if (cur.trim()) lines.push(cur.trim());
        return lines;
      };
      const isCompact = viewRect.width < 520;
      ctx.save();
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.font = `600 ${isCompact ? 14 : 16}px 'Segoe UI', 'Microsoft YaHei', sans-serif`;
      const titleLines = wrapCanvasText(I18N.t("idleSelectTitle"), maxTextW);
      ctx.font = `${isCompact ? 11.5 : 12.5}px 'Segoe UI', 'Microsoft YaHei', sans-serif`;
      const subLines = wrapCanvasText(I18N.t("idleSelectSub"), maxTextW);
      const tLH = isCompact ? 20 : 23;
      const sLH = isCompact ? 17 : 19;
      const totalH = titleLines.length * tLH + 8 + subLines.length * sLH;
      let y = viewRect.height * 0.46 - totalH * 0.5 + tLH * 0.5;
      ctx.fillStyle = "#d8e7f8";
      ctx.font = `600 ${isCompact ? 14 : 16}px 'Segoe UI', 'Microsoft YaHei', sans-serif`;
      for (const ln of titleLines) {
        ctx.fillText(ln, cx, y);
        y += tLH;
      }
      y += 6;
      ctx.fillStyle = "#7c96b4";
      ctx.font = `${isCompact ? 11.5 : 12.5}px 'Segoe UI', 'Microsoft YaHei', sans-serif`;
      for (const ln of subLines) {
        ctx.fillText(ln, cx, y);
        y += sLH;
      }
      ctx.restore();
    }

    if (state.replay) {
      const dur = Math.max(1, state.replay.duration_ms);
      $id("timelineProgress").style.width = `${(state.playTimeMs / dur) * 100}%`;
      $id("timeReadout").textContent = `${fmtTime(state.playTimeMs)} / ${fmtTime(dur)}`;
    } else if (state.meta) {
      $id("timelineProgress").style.width = "0%";
      $id("timeReadout").textContent = I18N.t("blueprintViewerMode");
    } else {
      $id("timelineProgress").style.width = "0%";
      $id("timeReadout").textContent = "00:00.0 / 00:00.0";
    }

    rafId = requestAnimationFrame(renderFrame);
  }

  function updatePlayButton() {
    const b = $id("btnPlay");
    b.textContent = state.playing ? I18N.t("pause") : I18N.t("play");
    b.classList.toggle("active", state.playing);
    syncPlaybackAutoFollow(false);
  }

  // ---- Controls & Interactions ----
  $id("btnPlay").onclick = () => {
    if (!state.replay) return;
    if (!state.playing && state.playTimeMs >= state.replay.duration_ms) state.playTimeMs = 0;
    state.playing = !state.playing;
    updatePlayButton();
  };
  $id("btnStepBack5").onclick = () => {
    if (!state.replay) return;
    state.playTimeMs = Math.max(0, state.playTimeMs - 5000);
  };
  $id("btnStepBack").onclick = () => {
    if (!state.replay) return;
    state.playTimeMs = Math.max(0, state.playTimeMs - 1000);
  };
  $id("btnStepFwd").onclick = () => {
    if (!state.replay) return;
    state.playTimeMs = Math.min(state.replay.duration_ms, state.playTimeMs + 1000);
  };
  $id("btnStepFwd5").onclick = () => {
    if (!state.replay) return;
    state.playTimeMs = Math.min(state.replay.duration_ms, state.playTimeMs + 5000);
  };
  $id("speedGroup").addEventListener("click", (e) => {
    const btn = e.target.closest(".speed-btn");
    if (!btn) return;
    state.speed = Number(btn.dataset.speed || 1);
    rootEl.querySelectorAll(".speed-btn").forEach(x => x.classList.toggle("active", x === btn));
  });

  const timelineTrack = $id("timelineTrack");
  const timelineRow = timelineTrack ? timelineTrack.parentElement : null;
  function seekFromPointer(clientX) {
    if (!state.replay) return;
    const r = timelineTrack.getBoundingClientRect();
    if (!r.width) return;
    const frac = Math.max(0, Math.min(1, (clientX - r.left) / r.width));
    state.playTimeMs = frac * state.replay.duration_ms;
  }
  let seeking = false;
  (timelineRow || timelineTrack).addEventListener("pointerdown", (e) => { seeking = true; seekFromPointer(e.clientX); });
  onWin("pointermove", (e) => { if (seeking) seekFromPointer(e.clientX); });
  onWin("pointerup", () => { seeking = false; });

  $id("btnTrails").onclick = (e) => {
    state.showTrails = !state.showTrails;
    e.currentTarget.classList.toggle("active", state.showTrails);
  };
  $id("btnFov").onclick = (e) => {
    state.showFov = !state.showFov;
    e.currentTarget.classList.toggle("active", state.showFov);
  };
  $id("btnLabels").onclick = (e) => {
    state.showLabels = !state.showLabels;
    e.currentTarget.classList.toggle("active", state.showLabels);
  };
  $id("btnSplit").onclick = (e) => {
    state.splitMode = !state.splitMode;
    e.currentTarget.classList.toggle("active", state.splitMode);
    rebuildFloorBar();
    if (state.trackingPlayerId != null) {
      applyTrackingCenter(state.lastRenderedPlayers, stageWrap.getBoundingClientRect());
    } else {
      fitView();
    }
  };
  $id("btnResetView").onclick = () => {
    if (state.trackingPlayerId != null) {
      state.zoom = 1.5;
      applyTrackingCenter(state.lastRenderedPlayers, stageWrap.getBoundingClientRect());
    } else {
      fitView();
    }
  };
  $id("trackLockCancelBtn").onclick = (e) => {
    e.stopPropagation();
    setTrackingPlayer(null);
  };
  const trackLockBannerEl = $id("trackLockBanner");
  if (trackLockBannerEl) {
    trackLockBannerEl.addEventListener("mouseenter", () => {
      trackLockBannerHovered = true;
      if (trackLockBannerTimer) { clearTimeout(trackLockBannerTimer); trackLockBannerTimer = 0; }
    });
    trackLockBannerEl.addEventListener("mouseleave", () => {
      trackLockBannerHovered = false;
      if (trackLockBannerEl.classList.contains("show")) {
        trackLockBannerTimer = setTimeout(() => {
          trackLockBannerTimer = 0;
          if (!trackLockBannerHovered) trackLockBannerEl.classList.remove("show");
        }, 1400);
      }
    });
  }

  onWin("keydown", (e) => {
    if (e.target && (e.target.tagName === "INPUT" || e.target.tagName === "SELECT" || e.target.tagName === "TEXTAREA")) return;
    if (e.code === "Space" && state.replay) {
      e.preventDefault();
      $id("btnPlay").click();
    } else if (state.trackingPlayerId != null && (e.code === "ArrowLeft" || e.code === "ArrowRight" || e.code === "ArrowUp" || e.code === "ArrowDown")) {
      showTrackLockBanner();
    }
  });

  // Collapsible panels: Mission Objectives, Legend, Player List, Event Feed
  const objHudBox = $id("objHud");
  const objHeaderEl = $id("objHeader");
  const objToggleEl = $id("objToggle");
  function syncObjHudToggle() {
    if (!objHudBox || !objToggleEl) return;
    const col = objHudBox.classList.contains("collapsed");
    objToggleEl.textContent = col ? I18N.t("objExpand") : I18N.t("objCollapse");
    if (objHeaderEl) objHeaderEl.setAttribute("aria-expanded", col ? "false" : "true");
  }
  if (objHeaderEl && objHudBox) {
    const toggleObjHud = () => {
      objHudBox.classList.toggle("collapsed");
      syncObjHudToggle();
    };
    objHeaderEl.onclick = toggleObjHud;
    objHeaderEl.onkeydown = (e) => {
      if (e.key === "Enter" || e.key === " ") {
        e.preventDefault();
        e.stopPropagation();
        toggleObjHud();
      }
    };
  }

  const legendBox = $id("legendBox");
  const legendToggle = $id("legendToggle");
  $id("legendHeader").onclick = () => {
    const col = legendBox.classList.toggle("collapsed");
    legendToggle.textContent = col ? I18N.t("legendExpand") : I18N.t("legendCollapse");
  };

  const sidebarEl = $id("sidebar");
  const rosterSection = $id("rosterSection");
  const feedSection = $id("feedSection");
  const sideSplitter = $id("sideSplitter");
  const rosterArrow = $id("rosterArrow");
  const feedArrow = $id("feedArrow");
  const mobTabUnitsBtn = $id("mobTabUnits");
  const mobTabFeedBtn = $id("mobTabFeed");
  const mobSideToggleBtn = $id("mobSideToggle");

  const ROSTER_SPLIT_KEY = "swat4_replay_roster_pct";
  function applyRosterSplitPct(pct, persist) {
    const clamped = Math.max(20, Math.min(80, Number(pct) || 50));
    sidebarEl.style.setProperty("--s4r-roster-pct", `${clamped.toFixed(1)}%`);
    if (persist) {
      try { if (window.localStorage) window.localStorage.setItem(ROSTER_SPLIT_KEY, clamped.toFixed(1)); } catch (_) {}
    }
  }
  try {
    const savedPct = window.localStorage && parseFloat(window.localStorage.getItem(ROSTER_SPLIT_KEY));
    if (Number.isFinite(savedPct) && savedPct >= 20 && savedPct <= 80) applyRosterSplitPct(savedPct, false);
    else applyRosterSplitPct(50, false);
  } catch (_) {
    applyRosterSplitPct(50, false);
  }

  function syncSidebarCollapseLayout() {
    const rCol = rosterSection.classList.contains("collapsed");
    const fCol = feedSection.classList.contains("collapsed");
    rosterArrow.textContent = rCol ? "▸" : "▾";
    feedArrow.textContent = fCol ? "▸" : "▾";
    rosterSection.classList.toggle("expanded-full", !rCol && fCol);
    sidebarEl.classList.toggle("all-collapsed", rCol && fCol);
    if (sideSplitter) sideSplitter.classList.toggle("hidden", rCol || fCol);
    ensureCanvasSize();
    requestAnimationFrame(() => {
      ensureCanvasSize();
      if (!fCol && state.playing && !feedAutoPausedByUser) scrollFeedToLatest(true);
    });
  }
  $id("rosterHeader").onclick = () => {
    rosterSection.classList.toggle("collapsed");
    syncSidebarCollapseLayout();
  };
  $id("feedHeader").onclick = () => {
    feedSection.classList.toggle("collapsed");
    syncSidebarCollapseLayout();
  };

  // Desktop draggable vertical splitter between Units & Event Feed
  if (sideSplitter) {
    let splitDragging = false;
    const onSplitMove = (clientY) => {
      const rect = sidebarEl.getBoundingClientRect();
      if (!rect.height) return;
      const pct = ((clientY - rect.top) / rect.height) * 100;
      applyRosterSplitPct(pct, false);
    };
    sideSplitter.addEventListener("pointerdown", (e) => {
      if (window.innerWidth <= 768) return;
      e.preventDefault();
      splitDragging = true;
      sideSplitter.classList.add("dragging");
      if (sideSplitter.setPointerCapture) { try { sideSplitter.setPointerCapture(e.pointerId); } catch (_) {} }
      onSplitMove(e.clientY);
    });
    onWin("pointermove", (e) => {
      if (splitDragging) onSplitMove(e.clientY);
    });
    onWin("pointerup", () => {
      if (!splitDragging) return;
      splitDragging = false;
      sideSplitter.classList.remove("dragging");
      const cur = parseFloat(sidebarEl.style.getPropertyValue("--s4r-roster-pct")) || 50;
      applyRosterSplitPct(cur, true);
    });
    sideSplitter.addEventListener("dblclick", () => applyRosterSplitPct(50, true));
  }

  // Mobile segmented tab switcher (Units | Tactical Event Feed) & drawer collapse toggle
  function setMobileSidebarTab(tab, expandIfCollapsed) {
    const next = (tab === "feed") ? "feed" : "units";
    sidebarEl.dataset.mobTab = next;
    if (expandIfCollapsed) sidebarEl.classList.remove("mob-collapsed");
    if (mobTabUnitsBtn) {
      const isU = (next === "units");
      mobTabUnitsBtn.classList.toggle("active", isU);
      mobTabUnitsBtn.setAttribute("aria-selected", isU ? "true" : "false");
    }
    if (mobTabFeedBtn) {
      const isF = (next === "feed");
      mobTabFeedBtn.classList.toggle("active", isF);
      mobTabFeedBtn.setAttribute("aria-selected", isF ? "true" : "false");
    }
    syncMobileCollapseBtn();
    ensureCanvasSize();
    requestAnimationFrame(() => {
      ensureCanvasSize();
      if (next === "feed" && !sidebarEl.classList.contains("mob-collapsed") && state.playing && !feedAutoPausedByUser) {
        scrollFeedToLatest(true);
      }
    });
  }
  function syncMobileCollapseBtn() {
    if (!mobSideToggleBtn) return;
    const isCol = sidebarEl.classList.contains("mob-collapsed");
    mobSideToggleBtn.textContent = isCol ? "▴" : "▾";
    mobSideToggleBtn.title = isCol ? I18N.t("mobSideExpand") : I18N.t("mobSideCollapse");
    mobSideToggleBtn.setAttribute("aria-expanded", isCol ? "false" : "true");
  }
  if (mobTabUnitsBtn) mobTabUnitsBtn.addEventListener("click", () => setMobileSidebarTab("units", true));
  if (mobTabFeedBtn) mobTabFeedBtn.addEventListener("click", () => setMobileSidebarTab("feed", true));
  if (mobSideToggleBtn) {
    mobSideToggleBtn.addEventListener("click", () => {
      sidebarEl.classList.toggle("mob-collapsed");
      syncMobileCollapseBtn();
      ensureCanvasSize();
      requestAnimationFrame(() => {
        ensureCanvasSize();
        if (!sidebarEl.classList.contains("mob-collapsed") && sidebarEl.dataset.mobTab === "feed" && state.playing && !feedAutoPausedByUser) {
          scrollFeedToLatest(true);
        }
      });
    });
  }
  syncMobileCollapseBtn();

  // Tactical Event Feed manual-scroll detection & resume pill listeners
  const feedListEl = $id("feedList");
  if (feedListEl) {
    feedListEl.addEventListener("scroll", () => {
      const curTop = feedListEl.scrollTop;
      const now = performance.now();
      if (now < feedProgScrollUntil && Math.abs(curTop - feedProgTargetTop) <= 2) {
        feedLastScrollTop = curTop;
        return;
      }
      if (Math.abs(curTop - feedLastScrollTop) < 1) return;
      feedLastScrollTop = curTop;
      onFeedUserScrollAction();
    }, { passive: true });
    feedListEl.addEventListener("wheel", () => {
      if (state.playing) onFeedUserScrollAction();
    }, { passive: true });
    feedListEl.addEventListener("touchstart", () => {
      feedUserInteracting = true;
    }, { passive: true });
    feedListEl.addEventListener("touchmove", () => {
      if (state.playing) onFeedUserScrollAction();
    }, { passive: true });
    feedListEl.addEventListener("pointerdown", () => {
      feedUserInteracting = true;
    });
    onWin("pointerup", () => {
      if (feedUserInteracting) {
        feedUserInteracting = false;
        if (state.playing && feedAutoPausedByUser) scheduleFeedAutoResume();
      }
    });
    onWin("touchend", () => {
      if (feedUserInteracting) {
        feedUserInteracting = false;
        if (state.playing && feedAutoPausedByUser) scheduleFeedAutoResume();
      }
    }, { passive: true });
    onWin("touchcancel", () => {
      if (feedUserInteracting) {
        feedUserInteracting = false;
        if (state.playing && feedAutoPausedByUser) scheduleFeedAutoResume();
      }
    }, { passive: true });
  }
  const feedAutoBadgeBtn = $id("feedAutoBadge");
  if (feedAutoBadgeBtn) {
    feedAutoBadgeBtn.addEventListener("click", (e) => {
      e.stopPropagation();
      resumeFeedAutoFollowNow();
    });
  }
  const feedMobAutoBadgeBtn = $id("feedMobAutoBadge");
  if (feedMobAutoBadgeBtn) {
    feedMobAutoBadgeBtn.addEventListener("click", (e) => {
      e.stopPropagation();
      resumeFeedAutoFollowNow();
    });
  }

  function hitTestUnitAtScreen(clientX, clientY) {
    if (!state.meta || !state.replay || !state.lastRenderedPlayers.length) return null;
    const r = canvas.getBoundingClientRect();
    const sx = clientX - r.left;
    const sy = clientY - r.top;
    if (sx < 0 || sy < 0 || sx > r.width || sy > r.height) return null;
    const stride = state.meta.canvas.width + 32;
    const circleHitR = Math.max(24, 13.5 * state.zoom + 8);
    let bestSame = null, bestSameDist = Infinity;
    let bestOther = null, bestOtherDist = Infinity;
    for (const pl of state.lastRenderedPlayers) {
      const flIdx = getUnitFloorIdx(pl);
      const sameFloor = state.splitMode || (flIdx === state.activeFloorIdx);
      const mp = pl._drawPt || worldToMapPx(pl.x, pl.y);
      const mapX = mp.x + (state.splitMode ? flIdx * stride : 0);
      const mapY = mp.y;
      const ux = mapX * state.zoom + state.panX;
      const uy = mapY * state.zoom + state.panY;
      let hitScore = Infinity;
      const dCircle = Math.hypot(sx - ux, sy - uy);
      if (dCircle <= circleHitR) {
        hitScore = dCircle;
      } else if (state.showLabels) {
        const nmLen = String(pl.name || "").length;
        const halfW = Math.max(28, (nmLen * 4.2 + 12) * state.zoom);
        const topY = uy + 9 * state.zoom;
        const botY = uy + Math.max(26, 30 * state.zoom);
        if (Math.abs(sx - ux) <= halfW && sy >= topY && sy <= botY) {
          hitScore = Math.hypot((sx - ux) * 0.4, sy - (topY + botY) * 0.5) + 4;
        }
      }
      if (!Number.isFinite(hitScore)) continue;
      if (sameFloor) {
        if (hitScore < bestSameDist) { bestSameDist = hitScore; bestSame = pl; }
      } else {
        if (hitScore < bestOtherDist) { bestOtherDist = hitScore; bestOther = pl; }
      }
    }
    return bestSame || bestOther;
  }

  // Pan, Zoom & Click-Unit-to-Select on canvas
  canvas.addEventListener("mousedown", (e) => {
    if (e.button !== 0) return;
    state.camAnim = null;
    state.dragging = true;
    state.mouseDownOnCanvas = true;
    state.dragMoved = false;
    state.dragLockNotified = false;
    state.dragStartX = e.clientX;
    state.dragStartY = e.clientY;
    state.panStartX = state.panX;
    state.panStartY = state.panY;
  });
  onWin("mousemove", (e) => {
    if (state.dragging) {
      const dx = e.clientX - state.dragStartX;
      const dy = e.clientY - state.dragStartY;
      if (Math.hypot(dx, dy) > 7) state.dragMoved = true;
      // 追踪锁定模式下禁止拖拽平移，拖动时在地图上方弹出锁定提示与解锁按钮
      if (state.trackingPlayerId == null) {
        state.panX = state.panStartX + dx;
        state.panY = state.panStartY + dy;
      } else if (state.dragMoved && !state.dragLockNotified) {
        state.dragLockNotified = true;
        showTrackLockBanner();
      }
    }
    if (state.meta) {
      const r = canvas.getBoundingClientRect();
      const mx = (e.clientX - r.left - state.panX) / state.zoom;
      const my = (e.clientY - r.top - state.panY) / state.zoom;
      const w = mapPxToWorld(mx, my);
      const hint = state.trackingPlayerId != null
        ? I18N.t("coordHintLocked")
        : I18N.t("coordHintDefault");
      $id("coordChip").textContent =
        `World: X=${Math.round(w.x)}, Y=${Math.round(w.y)} | Zoom ${(state.zoom * 100).toFixed(0)}% | ${hint}`;
      if (!state.dragging) {
        const hovered = hitTestUnitAtScreen(e.clientX, e.clientY);
        canvas.style.cursor = hovered ? "pointer" : (state.trackingPlayerId != null ? "default" : "grab");
      }
    }
  });
  onWin("mouseup", (e) => {
    if (state.mouseDownOnCanvas && !state.dragMoved) {
      if (hubDrawer && hubDrawer.classList.contains("open")) {
        hubDrawer.classList.remove("open");
        if (btnMatches) btnMatches.classList.remove("active");
      } else if (!state.meta && apiBase && hubDrawer) {
        hubDrawer.classList.add("open");
        if (btnMatches) btnMatches.classList.add("active");
        if (!hubItems.length) fetchHubMatches(false);
      } else {
        const hit = hitTestUnitAtScreen(e.clientX, e.clientY);
        if (hit) {
          if (!state.splitMode) {
            const hitFl = getUnitFloorIdx(hit);
            if (hitFl !== state.activeFloorIdx) {
              state.activeFloorIdx = hitFl;
              rebuildFloorBar();
            }
          }
          if (state.selectedPlayerId === hit.id) {
            hideUnitInspector();
          } else {
            selectPlayer(hit.id);
          }
        } else if (state.selectedPlayerId) {
          hideUnitInspector();
        }
      }
    }
    state.dragging = false;
    state.mouseDownOnCanvas = false;
  });

  // Mobile Touch Gestures on Canvas: 1-finger pan / tap-select / double-tap reset + 2-finger pinch-to-zoom
  let touchMode = "none"; // "pan" | "pinch"
  let tStartX = 0, tStartY = 0, tPanStartX = 0, tPanStartY = 0;
  let tMoved = false, tLockNotified = false, tLastTapTs = 0;
  let pinchStartDist = 0, pinchStartZoom = 1, pinchStartMidX = 0, pinchStartMidY = 0, pinchStartPanX = 0, pinchStartPanY = 0;

  canvas.addEventListener("touchstart", (e) => {
    if (!e.touches.length) return;
    state.camAnim = null;
    if (e.touches.length === 1) {
      const t = e.touches[0];
      touchMode = "pan";
      tStartX = t.clientX;
      tStartY = t.clientY;
      tPanStartX = state.panX;
      tPanStartY = state.panY;
      tMoved = false;
      tLockNotified = false;
    } else if (e.touches.length >= 2) {
      e.preventDefault();
      const t0 = e.touches[0], t1 = e.touches[1];
      const r = canvas.getBoundingClientRect();
      touchMode = "pinch";
      tMoved = true;
      pinchStartDist = Math.max(1, Math.hypot(t1.clientX - t0.clientX, t1.clientY - t0.clientY));
      pinchStartZoom = state.zoom;
      pinchStartMidX = (t0.clientX + t1.clientX) * 0.5 - r.left;
      pinchStartMidY = (t0.clientY + t1.clientY) * 0.5 - r.top;
      pinchStartPanX = state.panX;
      pinchStartPanY = state.panY;
    }
  }, { passive: false });

  canvas.addEventListener("touchmove", (e) => {
    if (touchMode === "pan" && e.touches.length === 1) {
      e.preventDefault();
      const t = e.touches[0];
      const dx = t.clientX - tStartX;
      const dy = t.clientY - tStartY;
      if (Math.hypot(dx, dy) > 7) tMoved = true;
      if (state.trackingPlayerId == null) {
        state.panX = tPanStartX + dx;
        state.panY = tPanStartY + dy;
      } else if (tMoved && !tLockNotified) {
        tLockNotified = true;
        showTrackLockBanner();
      }
    } else if (touchMode === "pinch" && e.touches.length >= 2) {
      e.preventDefault();
      const t0 = e.touches[0], t1 = e.touches[1];
      const r = canvas.getBoundingClientRect();
      const dist = Math.max(1, Math.hypot(t1.clientX - t0.clientX, t1.clientY - t0.clientY));
      const curMidX = (t0.clientX + t1.clientX) * 0.5 - r.left;
      const curMidY = (t0.clientY + t1.clientY) * 0.5 - r.top;
      const nextZoom = Math.max(0.02, Math.min(12.0, pinchStartZoom * (dist / pinchStartDist)));
      if (state.trackingPlayerId != null) {
        state.zoom = nextZoom;
        applyTrackingCenter(state.lastRenderedPlayers, { width: r.width, height: r.height });
      } else {
        const ratio = nextZoom / pinchStartZoom;
        state.panX = curMidX - (pinchStartMidX - pinchStartPanX) * ratio;
        state.panY = curMidY - (pinchStartMidY - pinchStartPanY) * ratio;
        state.zoom = nextZoom;
      }
    }
  }, { passive: false });

  canvas.addEventListener("touchend", (e) => {
    if (touchMode === "pan" && !tMoved && e.changedTouches.length) {
      e.preventDefault();
      const t = e.changedTouches[0];
      const now = performance.now();
      if (hubDrawer && hubDrawer.classList.contains("open")) {
        hubDrawer.classList.remove("open");
        if (btnMatches) btnMatches.classList.remove("active");
      } else if (!state.meta && apiBase && hubDrawer) {
        hubDrawer.classList.add("open");
        if (btnMatches) btnMatches.classList.add("active");
        if (!hubItems.length) fetchHubMatches(false);
      } else if (now - tLastTapTs < 300) {
        tLastTapTs = 0;
        if (state.trackingPlayerId != null) {
          state.zoom = 1.5;
          applyTrackingCenter(state.lastRenderedPlayers, stageWrap.getBoundingClientRect());
        } else {
          fitView();
        }
      } else {
        tLastTapTs = now;
        const hit = hitTestUnitAtScreen(t.clientX, t.clientY);
        if (hit) {
          if (!state.splitMode) {
            const hitFl = getUnitFloorIdx(hit);
            if (hitFl !== state.activeFloorIdx) {
              state.activeFloorIdx = hitFl;
              rebuildFloorBar();
            }
          }
          if (state.selectedPlayerId === hit.id) {
            hideUnitInspector();
          } else {
            selectPlayer(hit.id);
          }
        } else if (state.selectedPlayerId) {
          hideUnitInspector();
        }
      }
    }
    if (e.touches.length === 0) {
      touchMode = "none";
    } else if (e.touches.length === 1) {
      const t = e.touches[0];
      touchMode = "pan";
      tStartX = t.clientX;
      tStartY = t.clientY;
      tPanStartX = state.panX;
      tPanStartY = state.panY;
      tMoved = true;
    }
  }, { passive: false });

  canvas.addEventListener("touchcancel", () => { touchMode = "none"; });
  canvas.addEventListener("dblclick", () => {
    state.camAnim = null;
    if (state.trackingPlayerId != null) {
      state.zoom = 1.5;
      applyTrackingCenter(state.lastRenderedPlayers, stageWrap.getBoundingClientRect());
    } else {
      fitView();
    }
  });
  canvas.addEventListener("wheel", (e) => {
    e.preventDefault();
    state.camAnim = null;
    if (state.trackingPlayerId != null && Math.abs(e.deltaX) > Math.abs(e.deltaY) && Math.abs(e.deltaX) > 4) {
      showTrackLockBanner();
      return;
    }
    const r = canvas.getBoundingClientRect();
    const px = e.clientX - r.left;
    const py = e.clientY - r.top;
    const factor = e.deltaY < 0 ? 1.14 : 1 / 1.14;
    const nextZoom = Math.max(0.02, Math.min(12.0, state.zoom * factor));
    if (state.trackingPlayerId != null) {
      state.zoom = nextZoom;
      applyTrackingCenter(state.lastRenderedPlayers, { width: r.width, height: r.height });
    } else {
      const ratio = nextZoom / state.zoom;
      state.panX = px - (px - state.panX) * ratio;
      state.panY = py - (py - state.panY) * ratio;
      state.zoom = nextZoom;
    }
  }, { passive: false });

  // Local file import & drag-drop (*.replay.json(.gz) / *.s4rep / *.scan.json(.gz) / meta.json + floor_*.svg)
  async function loadReplaySmart(rawReplay) {
    const rMap = rawReplay.map || "";
    // 1. Reuse currently loaded real blueprint if map matches
    if (state.meta && !state.meta.isGridFallback && mapsMatch(state.meta.map, rMap)) {
      state.replay = normalizeReplay(rawReplay);
      state.selectedPlayerId = null;
      state.trackingPlayerId = null;
      state.camAnim = null;
      syncTrackingLockUi();
      hideUnitInspector(true);
      state.playTimeMs = 0;
      state.playing = true;
      $id("mapBadge").textContent =
        `${state.meta.map} · ${I18N.t("floorsCount", state.meta.floors.length, Boolean(state.meta.isGridFallback))} · ${state.replay.mode || I18N.t("replayModeDefault")}`;
      rebuildTimelineMarkers();
      rebuildFeed();
      rebuildRoster();
      lastObjHudKey = "__reset__";
      updateObjectivesHud(0);
      updatePlayButton();
      syncPlaybackAutoFollow(true);
      showImportBanner(I18N.t("msgLoadedReuse", rMap || state.meta.map), "ok", 4200);
      return;
    }

    // 2. Try session map cache or website map library (./maps/ + SP/MP alias matching)
    const resolved = await tryAutoResolveBlueprint(rMap);
    if (resolved && resolved.meta) {
      await loadScene(resolved.meta, resolved.svgs, rawReplay);
      const srcTxt = resolved.source;
      showImportBanner(I18N.t("msgLoadedAuto", srcTxt, resolved.meta.map), "ok", 4500);
      return;
    }

    // 3. Seamless fallback: pure tactical coordinate grid mode (playable immediately; drop *.scan.json anytime to upgrade!)
    const prevMap = (state.meta && !state.meta.isGridFallback) ? state.meta.map : "";
    const grid = buildGridFallbackBlueprint(rawReplay);
    await loadScene(grid.meta, grid.svgs, rawReplay);
    if (prevMap && rMap && !mapsMatch(prevMap, rMap)) {
      showImportBanner(I18N.t("msgMapMismatch", rMap, prevMap), "warn");
    } else {
      showImportBanner(I18N.t("msgNoBlueprint", rMap), "warn");
    }
  }

  async function handleImportedFiles(fileList) {
    const files = Array.from(fileList || []);
    if (!files.length) return;
    let rawScan = null;
    let meta = null;
    let replay = null;
    const svgs = {};
    const errors = [];
    let hadEngineDem = false;

    for (const f of files) {
      const lower = f.name.toLowerCase();
      if (lower.endsWith(".dem")) {
        hadEngineDem = true;
        continue;
      }
      try {
        const buf = await f.arrayBuffer();
        const txt = await decodeBytesAuto(buf, f.name);
        if (lower.endsWith(".svg") || lower.endsWith(".svg.gz") || txt.trimStart().startsWith("<svg")) {
          const cleanName = f.name.replace(/\.gz$/i, "");
          svgs[cleanName] = txt;
        } else {
          const obj = JSON.parse(txt);
          if (obj && obj.format === "swat4-lidar-scan-v1") rawScan = obj;
          else if (obj && obj.format === "swat4-blueprint-v1") meta = obj;
          else if (obj && (obj.format === "swat4-replay-2d-v1" || obj.format === "swat4-replay-v2")) replay = obj;
          else errors.push(`${f.name}: ${I18N.t("errUnknownJson")}`);
        }
      } catch (err) {
        errors.push(`${f.name}: ${err && err.message ? err.message : I18N.t("errParseFail")}`);
      }
    }

    if (rawScan) {
      const compiled = compileRawScanToBlueprint(rawScan);
      if (replay) {
        if (compiled.meta.map && replay.map && !mapsMatch(compiled.meta.map, replay.map)) {
          showImportBanner(I18N.t("msgBpMismatch", compiled.meta.map, replay.map), "warn");
        } else {
          showImportBanner(I18N.t("msgLoadedBpReplay", compiled.meta.map), "ok", 4000);
        }
        await loadScene(compiled.meta, compiled.svgs, replay);
      } else if (state.replay && mapsMatch(compiled.meta.map, state.replay.map)) {
        // Live upgrade from grid mode -> real blueprint while preserving playback progress!
        await loadScene(compiled.meta, compiled.svgs, state.replay, {
          preserveTimeMs: state.playTimeMs,
          preservePlaying: state.playing,
        });
        showImportBanner(I18N.t("msgOverlayBp", compiled.meta.map), "ok", 4500);
      } else {
        await loadScene(compiled.meta, compiled.svgs, null);
        showImportBanner(I18N.t("msgLoadedBpOnly", compiled.meta.map), "ok", 4200);
      }
      return;
    }

    if (meta) {
      const keepReplay = replay || (state.replay && mapsMatch(meta.map, state.replay.map) ? state.replay : null);
      const preserve = (!replay && keepReplay);
      await loadScene(meta, svgs, keepReplay, preserve ? { preserveTimeMs: state.playTimeMs, preservePlaying: state.playing } : {});
      showImportBanner(I18N.t("msgLoadedMeta", meta.map, keepReplay), "ok", 4000);
      return;
    }

    if (replay) {
      await loadReplaySmart(replay);
      return;
    }

    if (hadEngineDem) {
      showImportBanner(I18N.t("errDemUnsupported"), "err", 8000);
    } else if (errors.length) {
      showImportBanner(I18N.t("errImportFailed", errors[0]), "err", 7000);
    } else {
      showImportBanner(I18N.t("errUnrecognizedFormat"), "err", 6500);
    }
  }

  const fileInput = $id("fileInput");
  $id("btnLoadFiles").onclick = () => fileInput.click();
  fileInput.onchange = (e) => { handleImportedFiles(e.target.files); fileInput.value = ""; };

  // Full-window drag & drop so dropping anywhere on the page (stage, sidebar, topbar) works effortlessly
  const dropOverlay = $id("dropOverlay");
  let dragDepth = 0;
  onWin("dragenter", (e) => {
    if (!e.dataTransfer || !Array.from(e.dataTransfer.types || []).includes("Files")) return;
    e.preventDefault();
    dragDepth++;
    dropOverlay.classList.add("show");
  });
  onWin("dragover", (e) => {
    if (!e.dataTransfer || !Array.from(e.dataTransfer.types || []).includes("Files")) return;
    e.preventDefault();
    e.dataTransfer.dropEffect = "copy";
    dropOverlay.classList.add("show");
  });
  onWin("dragleave", (e) => {
    dragDepth = Math.max(0, dragDepth - 1);
    if (dragDepth === 0 || e.relatedTarget == null) {
      dragDepth = 0;
      dropOverlay.classList.remove("show");
    }
  });
  onWin("drop", (e) => {
    e.preventDefault();
    dragDepth = 0;
    dropOverlay.classList.remove("show");
    if (e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files.length) {
      handleImportedFiles(e.dataTransfer.files);
    }
  });

  // ============================================================================
  // Live i18n Sync, Fullscreen Theater Mode, Share Link & Replay Hub Browser
  // ============================================================================
  const btnFullscreen = $id("btnFullscreen");
  const btnMatches = $id("btnMatches");
  const btnShare = $id("btnShare");
  const hubDrawer = $id("s4rHubDrawer");
  const hubList = $id("s4rHubList");
  const hubServerSel = $id("s4rHubServer");
  const hubModeSel = $id("s4rHubMode");
  const hubSearchInput = $id("s4rHubSearch");
  const hubCountEl = $id("s4rHubCount");
  const apiBase = (opts.apiBase && typeof opts.apiBase === "string") ? opts.apiBase.replace(/\/+$/, "") : "";

  let hubItems = [];
  let hubTotal = 0;
  let hubServers = [];
  let hubModes = [];
  let hubOffset = 0;

  function applyStaticI18n() {
    const lang = I18N.getLang();
    rootEl.setAttribute("data-lang", lang);
    const setTxt = (id, txt) => { const el = $id(id); if (el) el.textContent = txt; };
    const setTitle = (id, txt) => { const el = $id(id); if (el) el.title = txt; };

    setTxt("s4rTitleText", I18N.t("appTitle"));
    setTxt("s4rBetaBadge", I18N.t("betaBadge"));
    setTxt("btnTrails", I18N.t("trails")); setTitle("btnTrails", I18N.t("trailsTitle"));
    setTxt("btnFov", I18N.t("fov")); setTitle("btnFov", I18N.t("fovTitle"));
    setTxt("btnLabels", I18N.t("labels")); setTitle("btnLabels", I18N.t("labelsTitle"));
    setTxt("btnSplit", I18N.t("splitFloors")); setTitle("btnSplit", I18N.t("splitFloorsTitle"));
    setTxt("btnResetView", I18N.t("resetView"));
    setTxt("btnMatches", I18N.t("matchListBtn")); setTitle("btnMatches", I18N.t("matchListTitle"));
    setTxt("btnShare", I18N.t("shareLink")); setTitle("btnShare", I18N.t("shareLinkTitle"));
    setTxt("btnLoadFiles", I18N.t("loadLocal")); setTitle("btnLoadFiles", I18N.t("loadLocalTitle"));
    const isFs = rootEl.classList.contains("s4r-fullscreen");
    setTxt("btnFullscreen", isFs ? I18N.t("theaterOff") : I18N.t("theaterOn"));
    setTitle("btnFullscreen", I18N.t("theaterTitle"));
    setTxt("trackLockCancelBtn", I18N.t("unlockTrack"));
    setTitle("importBannerClose", I18N.t("closeTitle"));
    setTxt("objHdrTitle", I18N.t("objectivesTitle"));
    setTitle("objHeader", I18N.t("objHeaderTitle"));
    syncObjHudToggle();
    setTxt("legendHdrTitle", I18N.t("legendTitle"));
    setTitle("legendHeader", I18N.t("legendHeaderTitle"));
    const legCol = $id("legendBox") && $id("legendBox").classList.contains("collapsed");
    setTxt("legendToggle", legCol ? I18N.t("legendExpand") : I18N.t("legendCollapse"));
    setTxt("dropTitleText", I18N.t("dropTitle"));
    setTxt("dropSubText", I18N.t("dropSub"));
    setTxt("rosterTitleText", I18N.t("rosterTitle")); setTitle("rosterHeader", I18N.t("rosterHeaderTitle"));
    setTxt("feedTitleText", I18N.t("feedTitle")); setTitle("feedHeader", I18N.t("feedHeaderTitle"));
    setTxt("mobTabUnitsLabel", I18N.t("mobTabUnits"));
    setTxt("mobTabFeedLabel", I18N.t("mobTabFeed"));
    setTitle("sideSplitter", I18N.t("splitterTitle"));
    syncMobileCollapseBtn();
    lastFeedBadgeKey = "";
    updateFeedAutoBadge();
    setTxt("btnPlay", state.playing ? I18N.t("pause") : I18N.t("play"));
    setTitle("btnStepBack5", I18N.t("stepBack5Title"));
    setTitle("btnStepBack", I18N.t("stepBackTitle"));
    setTitle("btnStepFwd", I18N.t("stepFwdTitle"));
    setTitle("btnStepFwd5", I18N.t("stepFwd5Title"));
    setTxt("s4rHubTitle", I18N.t("hubTitle"));
    setTxt("s4rHubRefresh", I18N.t("hubRefresh"));
    setTxt("s4rHubRetain", I18N.t("hubRetainNote"));
    setTxt("s4rHubDropCta", I18N.t("hubLocalDropCta"));
    if (hubSearchInput) hubSearchInput.placeholder = I18N.t("hubSearchPlaceholder");

    // Translate all 5 Legend category headers & all 64 Legend item labels
    const cats = rootEl.querySelectorAll(".legend-cat");
    for (let i = 0; i < cats.length && i < I18N.LEGEND_CATS.length; i++) {
      cats[i].textContent = lang === "en" ? I18N.LEGEND_CATS[i].en : I18N.LEGEND_CATS[i].zh;
    }
    const lbls = rootEl.querySelectorAll(".legend-lbl");
    const legArr = lang === "en" ? I18N.LEGEND_LABELS_EN : I18N.LEGEND_LABELS_ZH;
    for (let i = 0; i < lbls.length && i < legArr.length; i++) {
      lbls[i].textContent = legArr[i];
    }
    const legIcoEv = $id("legIcoEv");
    if (legIcoEv) {
      legIcoEv.textContent = I18N.t("cvEvIcon");
      legIcoEv.setAttribute("font-size", lang === "en" ? "6.2" : "7.5");
    }
    const legIcoEx = $id("legIcoExtract");
    if (legIcoEx) {
      legIcoEx.textContent = I18N.t("cvExtractIcon");
      legIcoEx.setAttribute("font-size", lang === "en" ? "6.2" : "7.2");
    }
    const legIcoSur = $id("legIcoSurrender");
    if (legIcoSur) {
      legIcoSur.textContent = I18N.t("cvSurrenderBadge");
      legIcoSur.setAttribute("font-size", lang === "en" ? "4.6" : "4.3");
    }

    // Active state on EN / 中文 toggle buttons
    rootEl.querySelectorAll(".s4r-lang-btn").forEach((b) => {
      b.classList.toggle("active", b.dataset.lang === lang);
    });

    // Update dynamic parts if a scene is loaded
    if (state.meta) {
      $id("mapBadge").textContent =
        `${state.meta.map} · ${I18N.t("floorsCount", state.meta.floors.length, Boolean(state.meta.isGridFallback))}${state.replay ? " · " + (state.replay.mode || I18N.t("replayModeDefault")) : " · " + I18N.t("blueprintViewerMode")}`;
      rebuildFloorBar();
    } else {
      setTxt("mapBadge", apiBase ? I18N.t("selectMatchBadge") : I18N.t("ready"));
    }
    if (state.replay) {
      rebuildRoster();
      rebuildFeed();
      rebuildTimelineMarkers();
      syncTrackingLockUi();
      const uiEl = $id("unitInspector");
      if (uiEl && state.selectedPlayerId) uiEl.dataset.uid = "";
      const srsL = getShoutAndRoeStatesAt(state.playTimeMs);
      updateSidebar(interpolatePlayers(state.playTimeMs, srsL), srsL);
    }
    $id("coordChip").textContent = `World: X=0, Y=0 | ${state.trackingPlayerId ? I18N.t("coordHintLocked") : I18N.t("coordHintDefault")}`;
    renderHubFilters();
    renderHubList();
  }

  function switchLanguage(lang) {
    I18N.setLang(lang, true);
    applyStaticI18n();
    if (typeof opts.onLangChange === "function") {
      try { opts.onLangChange(I18N.getLang()); } catch (_) {}
    }
  }

  rootEl.querySelectorAll(".s4r-lang-btn").forEach((btn) => {
    btn.addEventListener("click", () => switchLanguage(btn.dataset.lang));
  });

  const fsPlaceholder = document.createComment("s4r-fs-placeholder");
  function toggleFullscreen(force) {
    const next = (typeof force === "boolean") ? force : !rootEl.classList.contains("s4r-fullscreen");
    if (next) {
      // Portal rootEl directly under document.body so it escapes any site <main> z-index stacking context
      // (preventing site topbar/footer/back-top from covering the timeline bar in theater fullscreen!)
      if (rootEl.parentNode && rootEl.parentNode !== document.body) {
        rootEl.parentNode.insertBefore(fsPlaceholder, rootEl);
        document.body.appendChild(rootEl);
      }
      document.body.classList.add("s4r-theater-active");
    }
    rootEl.classList.toggle("s4r-fullscreen", next);
    if (!next) {
      document.body.classList.remove("s4r-theater-active");
      if (fsPlaceholder.parentNode) {
        fsPlaceholder.parentNode.insertBefore(rootEl, fsPlaceholder);
        fsPlaceholder.remove();
      }
    }
    btnFullscreen.classList.toggle("active", next);
    btnFullscreen.textContent = next ? I18N.t("theaterOff") : I18N.t("theaterOn");
    requestAnimationFrame(() => { ensureCanvasSize(); if (state.meta && state.trackingPlayerId == null) fitView(); });
  }
  btnFullscreen.addEventListener("click", () => toggleFullscreen());
  onWin("keydown", (e) => {
    if (e.target && (e.target.tagName === "INPUT" || e.target.tagName === "SELECT" || e.target.tagName === "TEXTAREA")) return;
    if (e.code === "KeyF" && !e.ctrlKey && !e.metaKey && !e.altKey) {
      e.preventDefault();
      toggleFullscreen();
    } else if (e.code === "Escape" && rootEl.classList.contains("s4r-fullscreen")) {
      toggleFullscreen(false);
    }
  });

  if (btnShare) {
    btnShare.addEventListener("click", () => {
      if (!currentMatchId) {
        showImportBanner(I18N.t("shareNoMatch"), "warn", 3500);
        return;
      }
      const u = new URL(location.href);
      u.searchParams.set("id", currentMatchId);
      u.searchParams.set("t", String(Math.round(state.playTimeMs || 0)));
      u.searchParams.set("lang", I18N.getLang());
      const urlStr = u.toString();
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(urlStr).then(
          () => showImportBanner(I18N.t("shareCopied"), "ok", 2800),
          () => showImportBanner(urlStr, "ok", 5000)
        );
      } else {
        showImportBanner(urlStr, "ok", 5000);
      }
    });
  }

  // Match Browser (only shown when apiBase is configured)
  function fmtIsoShort(iso) {
    if (!iso) return "";
    try {
      const d = new Date(iso);
      if (isNaN(d.getTime())) return iso.slice(0, 16);
      const mm = String(d.getMonth() + 1).padStart(2, "0");
      const dd = String(d.getDate()).padStart(2, "0");
      const hh = String(d.getHours()).padStart(2, "0");
      const mi = String(d.getMinutes()).padStart(2, "0");
      return `${mm}-${dd} ${hh}:${mi}`;
    } catch (_) { return ""; }
  }

  function renderHubFilters() {
    if (!hubServerSel || !hubModeSel) return;
    const prevS = hubServerSel.value;
    const prevM = hubModeSel.value;
    hubServerSel.innerHTML = `<option value="">${escAttr(I18N.t("hubAllServers"))}</option>` +
      hubServers.map((s) => `<option value="${escAttr(s)}">${escAttr(s)}</option>`).join("");
    hubModeSel.innerHTML = `<option value="">${escAttr(I18N.t("hubAllModes"))}</option>` +
      hubModes.map((m) => `<option value="${escAttr(m)}">${escAttr(m)}</option>`).join("");
    if (hubServers.includes(prevS)) hubServerSel.value = prevS;
    if (hubModes.includes(prevM)) hubModeSel.value = prevM;
  }

  function renderHubList(statusMsg) {
    if (!hubList) return;
    if (hubCountEl) hubCountEl.textContent = I18N.t("hubCount", hubItems.length, hubTotal);
    if (statusMsg) {
      hubList.innerHTML = `<div class="s4r-hub-empty">${escAttr(statusMsg)}</div>`;
      return;
    }
    if (!hubItems.length) {
      hubList.innerHTML = `<div class="s4r-hub-empty">${escAttr(I18N.t("hubEmpty"))}</div>`;
      return;
    }
    hubList.innerHTML = "";
    for (const item of hubItems) {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "s4r-match-card" + (item.id === currentMatchId ? " active" : "");
      const durTxt = fmtTime(item.duration_ms || 0);
      const activeTag = (item.id === currentMatchId) ? ` · ${I18N.t("hubNowPlaying")}` : "";
      btn.innerHTML =
        `<div class="s4r-mc-top"><span class="s4r-mc-map">${escAttr(item.map || "Unknown")}</span><span class="s4r-mc-mode">${escAttr(item.mode || "Replay")}</span></div>` +
        `<div class="s4r-mc-sub"><span>${durTxt} · ${escAttr(I18N.t("hubPlayers", item.unit_count || 0))}${escAttr(activeTag)}</span><span>${escAttr(fmtIsoShort(item.started_utc))}</span></div>` +
        (item.server_tag ? `<div class="s4r-mc-srv">${escAttr(item.server_tag)}</div>` : "");
      btn.addEventListener("click", () => {
        loadReplayById(item.id, 0);
        if (window.innerWidth < 1280) {
          hubDrawer.classList.remove("open");
          if (btnMatches) btnMatches.classList.remove("active");
        }
      });
      hubList.appendChild(btn);
    }
    if (hubItems.length < hubTotal) {
      const more = document.createElement("button");
      more.type = "button";
      more.className = "btn";
      more.style.justifyContent = "center";
      more.textContent = I18N.t("hubLoadMore");
      more.addEventListener("click", () => fetchHubMatches(true));
      hubList.appendChild(more);
    }
  }

  async function fetchHubMatches(append) {
    if (!apiBase) return;
    if (!append) {
      hubOffset = 0;
      renderHubList(I18N.t("hubLoading"));
    }
    const qs = new URLSearchParams();
    qs.set("limit", "30");
    qs.set("offset", String(hubOffset));
    if (hubServerSel && hubServerSel.value) qs.set("server", hubServerSel.value);
    if (hubModeSel && hubModeSel.value) qs.set("mode", hubModeSel.value);
    if (hubSearchInput && hubSearchInput.value.trim()) qs.set("q", hubSearchInput.value.trim());
    try {
      const resp = await fetch(`${apiBase}/list?${qs.toString()}`, { cache: "no-store" });
      if (!resp.ok) throw new Error("HTTP " + resp.status);
      const data = await resp.json();
      const rows = Array.isArray(data.items) ? data.items : [];
      hubTotal = Number(data.total || rows.length);
      if (Array.isArray(data.servers)) hubServers = data.servers;
      if (Array.isArray(data.modes)) hubModes = data.modes;
      hubItems = append ? hubItems.concat(rows) : rows;
      hubOffset = hubItems.length;
      renderHubFilters();
      renderHubList();
    } catch (_) {
      if (!append) renderHubList(I18N.t("hubOffline"));
    }
  }

  async function loadReplayById(matchId, seekMs) {
    if (!apiBase || !matchId) return false;
    try {
      const txt = await fetchTextAuto(`${apiBase}/data/${encodeURIComponent(matchId)}`);
      if (!txt) throw new Error("Not found");
      const rawReplay = JSON.parse(txt);
      currentMatchId = matchId;
      await loadReplaySmart(rawReplay);
      if (typeof seekMs === "number" && seekMs > 0 && state.replay) {
        state.playTimeMs = Math.min(state.replay.duration_ms || seekMs, seekMs);
      }
      if (btnShare) btnShare.style.display = "";
      renderHubList();
      return true;
    } catch (err) {
      showImportBanner(I18N.t("msgRemoteFail", err && err.message ? err.message : ""), "err", 7000);
      return false;
    }
  }

  if (apiBase) {
    if (btnMatches) {
      btnMatches.style.display = "";
      btnMatches.addEventListener("click", () => {
        const opening = !hubDrawer.classList.contains("open");
        hubDrawer.classList.toggle("open", opening);
        btnMatches.classList.toggle("active", opening);
        if (opening && !hubItems.length) fetchHubMatches(false);
      });
    }
    if ($id("s4rHubClose")) $id("s4rHubClose").addEventListener("click", () => {
      hubDrawer.classList.remove("open");
      if (btnMatches) btnMatches.classList.remove("active");
    });
    if ($id("s4rHubRefresh")) $id("s4rHubRefresh").addEventListener("click", () => fetchHubMatches(false));
    if (hubServerSel) hubServerSel.addEventListener("change", () => fetchHubMatches(false));
    if (hubModeSel) hubModeSel.addEventListener("change", () => fetchHubMatches(false));
    let searchTimer = 0;
    if (hubSearchInput) {
      hubSearchInput.addEventListener("input", () => {
        clearTimeout(searchTimer);
        searchTimer = setTimeout(() => fetchHubMatches(false), 260);
      });
    }
  }

  // Boot: ?id=<matchId>(&t=<ms>) | ?replay=<url>(&map=<url>) | online match list | bundled demo
  async function bootPlayer() {
    // Auto-collapse Legend & Mission Objectives on compact/mobile viewports so HUD cards never bury the map
    if (window.innerWidth <= 820) {
      if (legendBox && !legendBox.classList.contains("collapsed")) {
        legendBox.classList.add("collapsed");
      }
      if (objHudBox && !objHudBox.classList.contains("collapsed")) {
        objHudBox.classList.add("collapsed");
      }
    }
    applyStaticI18n();
    const params = new URLSearchParams(location.search);
    const matchId = params.get("id");
    const seekMs = Number(params.get("t") || 0) || 0;
    const replayUrl = params.get("replay");
    const mapUrl = params.get("map");

    if (apiBase && matchId) {
      fetchHubMatches(false);
      const ok = await loadReplayById(matchId, seekMs);
      if (ok) return;
    }

    if (replayUrl || mapUrl) {
      try {
        let loadedBp = null;
        if (mapUrl) loadedBp = await fetchBlueprintFromEntry(mapUrl, getMapsBaseUrl());
        let rawReplay = null;
        if (replayUrl) {
          const rTxt = await fetchTextAuto(replayUrl);
          if (rTxt) rawReplay = JSON.parse(rTxt);
        }
        if (loadedBp && loadedBp.meta) {
          await loadScene(loadedBp.meta, loadedBp.svgs, rawReplay);
          if (seekMs > 0 && state.replay) state.playTimeMs = Math.min(state.replay.duration_ms || seekMs, seekMs);
          showImportBanner(I18N.t("msgRemoteLoaded", Boolean(rawReplay), loadedBp.meta.map), "ok", 4000);
          return;
        }
        if (rawReplay) {
          await loadReplaySmart(rawReplay);
          if (seekMs > 0 && state.replay) state.playTimeMs = Math.min(state.replay.duration_ms || seekMs, seekMs);
          return;
        }
      } catch (err) {
        showImportBanner(I18N.t("msgRemoteFail", err && err.message ? err.message : ""), "err", 7000);
      }
    }

    if (apiBase) {
      // Do NOT auto-load or auto-play any match on page open; show the match archive and wait for user selection
      const aliveEl = $id("aliveSummary");
      if (aliveEl) aliveEl.textContent = "—";
      const badgeEl = $id("mapBadge");
      if (badgeEl) badgeEl.textContent = I18N.t("selectMatchBadge");
      updatePlayButton();
      // Auto-open Match Archive drawer on desktop (> 768px); on mobile keep canvas visible and let user tap Matches or canvas
      if (window.innerWidth > 768) {
        hubDrawer.classList.add("open");
        if (btnMatches) btnMatches.classList.add("active");
      }
      await fetchHubMatches(false);
      return;
    }

    if (window.SWAT4_DEMO_BUNDLE) {
      const b = window.SWAT4_DEMO_BUNDLE;
      await loadScene(b.meta, b.svgs, b.replay);
    }
  }

  bootPlayer();
  rafId = requestAnimationFrame(renderFrame);

  return {
    destroy() {
      destroyed = true;
      if (rafId) { cancelAnimationFrame(rafId); rafId = 0; }
      if (stageRO) { try { stageRO.disconnect(); } catch (_) {} stageRO = null; }
      if (importBannerTimer) { clearTimeout(importBannerTimer); importBannerTimer = 0; }
      if (trackLockBannerTimer) { clearTimeout(trackLockBannerTimer); trackLockBannerTimer = 0; }
      cancelFeedResumeTimer();
      for (const [type, fn, opt] of winListeners) {
        window.removeEventListener(type, fn, opt);
      }
      winListeners.length = 0;
      rootEl.classList.remove("s4r-fullscreen");
      document.body.classList.remove("s4r-theater-active");
      if (fsPlaceholder.parentNode) fsPlaceholder.remove();
      if (rootEl.parentNode === document.body) rootEl.remove();
    },
    setLang: switchLanguage,
    getLang: () => I18N.getLang(),
    loadReplayById,
    loadLocalFiles: (files) => handleImportedFiles(files),
    openMatches: () => { if (hubDrawer) { hubDrawer.classList.add("open"); if (btnMatches) btnMatches.classList.add("active"); } },
    toggleFullscreen,
  };

  }

  global.SWAT4ReplayPlayer = {
    mount,
    compileScanJson: compileRawScanToBlueprint,
    setLang(lang) { return global.SWAT4ReplayI18N ? global.SWAT4ReplayI18N.setLang(lang, true) : lang; },
    getLang() { return global.SWAT4ReplayI18N ? global.SWAT4ReplayI18N.getLang() : "en"; },
  };
})(typeof window !== "undefined" ? window : globalThis);
