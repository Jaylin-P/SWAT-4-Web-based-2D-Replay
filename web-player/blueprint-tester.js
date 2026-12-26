/* ============================================================================
 * SWAT4 Blueprint Tester & Batch QA Tool (Zero external dependencies, file:// & CSP clean)
 * Uses SWAT4ReplayPlayer.compileScanJson() + 1:1 replay-player.js door/floor rendering parity.
 * ============================================================================ */
(function () {
  "use strict";

  const $ = (id) => document.getElementById(id);
  const canvas = $("btCanvas");
  const ctx = canvas.getContext("2d");
  const stageEl = $("btStage");
  const floorBarEl = $("btFloorBar");
  const coordChipEl = $("btCoordChip");
  const tooltipEl = $("btTooltip");
  const welcomeEl = $("btWelcome");
  const mapBadgeEl = $("btMapBadge");
  const listEl = $("btMapList");
  const listCountEl = $("btListCount");
  const searchEl = $("btSearch");
  const diagListEl = $("btDiagList");
  const infoKvEl = $("btInfoKv");
  const floorTableEl = $("btFloorTable");
  const qaBadgeEl = $("btQaBadge");
  const dropOverlayEl = $("btDrop");
  const toastEl = $("btToast");

  // Detect initial language (syncs with SWAT4ReplayI18N if loaded)
  function detectInitialLang() {
    if (window.SWAT4ReplayI18N && typeof window.SWAT4ReplayI18N.detectInitialLang === "function") {
      return window.SWAT4ReplayI18N.detectInitialLang();
    }
    try {
      const saved = localStorage.getItem("swat4_replay_lang");
      if (saved === "zh" || saved === "en") return saved;
    } catch (_) {}
    return /^zh/i.test(navigator.language || "") ? "zh" : "en";
  }

  const STRINGS = {
    zh: {
      pageTitle: "SWAT4 地图底板测试与质检工具 · Blueprint Tester",
      title: "SWAT4 地图底板测试与质检工具",
      waitingDrop: "等待拖入底板文件...",
      btnDoors: "动态门 (D)",
      btnDoorIds: "门编号 (L)",
      btnPois: "POI点位 (P)",
      btnGrid: "坐标网格 (G)",
      btnSplit: "全层并排 (S)",
      btnReset: "重置视图 (R)",
      btnPickFiles: "导入文件",
      btnPickFolder: "导入文件夹",
      btnOpenReplay: "打开回放器",
      btnClearList: "清空",
      searchPh: "筛选地图名...",
      ftabAll: "全部",
      ftabWarn: "告警",
      ftabPass: "通过",
      ftabFail: "重扫",
      copyRescan: "复制【需重扫】清单 (batch_maps.txt)",
      welcomeTitle: "拖拽地图底板文件到此处立即预览",
      welcomeDesc: "与正式版 2D 战术回放使用<b>完全相同的墙体矢量化与动态门渲染引擎</b>，专门用于快速批量检验扫描结果。<br />支持一次拖入 1 个或几十个底板文件，使用键盘 <b>↑ / ↓</b> 键快速逐张过图：",
      welcomeFolderTag: "整个 MapScans 文件夹",
      btnWelcomeFiles: "选择底板文件",
      btnWelcomeFolder: "选择整个 MapScans 文件夹",
      secQa: "人工质检标记",
      btnMarkPass: "✓ 标记通过 (Y)",
      btnMarkFail: "✗ 标记重扫 (N)",
      secDiag: "自动体检报告",
      diagIdle: "导入底板后将自动检测格子数、墙体、楼层分割与门数据",
      secInfo: "地图基础信息",
      secFloor: "楼层划分明细",
      thFloor: "层",
      thPeak: "Z 峰值",
      thDoors: "门数",
      thCells: "格子/状态",
      secLegend: "图例与快捷导出",
      legSolidWall: "实墙",
      legCover: "低矮/透视掩体",
      legStairs: "楼梯/斜坡",
      legDoorClosed: "关闭门板",
      legDoorOpen: "开启门板",
      legDoorLocked: "上锁门",
      legDoorBroken: "破损门",
      legDoorEmpty: "无门扇门框",
      btnDlMeta: "下载 meta.json",
      btnDlSvg: "下载当前层 SVG",
      dropTitle: "松开鼠标立即加载地图底板",
      dropSub: "支持批量拖入 *.scan.json / *.scan.json.gz / meta.json + floor_*.svg 或整个 MapScans 文件夹",
      emptyList: '暂未导入任何底板<br />可将 <b>MapScans</b> 中的多个<br /><code>*.scan.json(.gz)</code> 一次性拖入窗口',
      emptyFilter: "当前筛选条件下无匹配底板",
      queueLabel: "待检底板",
      statPass: "通过: ",
      statFail: "需重扫: ",
      statWarn: "告警: ",
      badgePass: "✓ 通过",
      badgeFail: "✗ 重扫",
      badgeErr: "! 异常",
      qaNone: "未标记",
      qaPass: "✓ 已标记通过",
      qaFail: "✗ 已标记需重扫",
      diagPass: "✓ 自动体检通过：格子密度、墙体、楼层与门数据均正常",
      coordHint: "滚轮缩放 · 左键拖拽平移 · Shift+拖拽或右键测距 · ↑/↓切图",
      kvMap: "地图名称",
      kvSrc: "来源格式",
      kvMode: "分层模式",
      kvStep: "网格步长",
      kvSize: "地图尺寸",
      kvRes: "底板分辨率",
      kvCells: "可行走格子",
      kvWalls: "墙体命中点",
      kvDoors: "可交互门 / 总门",
      kvPois: "POI 点位",
      kvTime: "编译耗时",
      relGround: "#1 (地面/1F)",
      relGroundShort: "#1 地面/1F",
      relLabel: "相对",
      modeRel: (n, t) => "地形相对分层 (" + n + "层 · " + t + "宏格)",
      modeGlobal: (n) => "全局 Z 切片 (" + n + "层)",
      srcScanGz: "scan.json.gz (实时编译)",
      srcScan: "scan.json (实时编译)",
      srcMeta: "meta.json + SVG (预编译)",
      precompiledSvg: "预编译 SVG",
      truncatedTag: " (截断!)",
      floorsUnit: "层",
      interDoorsUnit: "交互门",
      doorsUnit: "门",
      cellsUnit: "格",
      missingSvg: "缺失",
      missingFloorImg: "缺少楼层底图: ",
      doorSingle: "单开门",
      doorDouble: "双开门",
      stEmpty: "无门扇/不可交互",
      stDetached: "门板已损毁脱离",
      stBrokenFixed: "破损 (不可互动)",
      stBrokenOpen: "破损·开启",
      stBrokenClosed: "破损·关闭",
      stOpen: (deg, dir) => "开启 (" + Math.round(deg) + "°, dir=" + dir + ")",
      stLocked: "关闭·上锁",
      stClosed: "关闭",
      ttState: "状态: ",
      ttWidth: "宽=",
      ttCoord: "坐标: ",
      ttClass: "类: ",
      poiBomb: "炸弹目标",
      poiVip: "VIP / 撤离点",
      poiSpawnSwat: "SWAT 出生区",
      poiSpawnSus: "嫌犯出生区",
      poiSpawnMp: "多人出生区",
      poiGeneric: "战术点位",
      poiCount: (n) => "包含 " + n + " 个点位",
      toastLoaded: (n, errNote) => "已载入 " + n + " 张地图底板" + errNote,
      toastLoadedErrNote: (n, first) => "（另有 " + n + " 个失败：" + first + "）",
      toastParsing: (i, tot, fn) => "正在解析/编译 (" + i + "/" + tot + "): " + fn,
      toastEngineMissing: "核心底板编译引擎尚未加载（请检查 replay-player.js）",
      toastImportFail: (m) => "导入失败：" + m,
      toastNoBp: "未识别到底板文件（请拖入 *.scan.json(.gz) 或 meta.json + floor_*.svg）",
      toastFolderFileUrl: "本地 file:// 路径受浏览器安全限制无法直接拖入文件夹，请点击右上角【导入文件夹】按钮（或直接拖入 .scan.json / .scan.json.gz 文件）",
      toastMarkPass: (m) => "已标记 [" + m + "] 通过 ✓",
      toastMarkFail: (m) => "已标记 [" + m + "] 需重扫 ✗",
      toastNoRescan: "当前没有标记为【需重扫】的地图",
      toastCopiedRescan: (n) => "已复制 " + n + " 张待重扫地图到剪贴板（可直接粘贴进 batch_maps.txt）",
      toastNoSvgExport: "当前楼层没有可导出的 SVG",
      errNoGzip: (l) => "当前浏览器不支持 gzip 解压，无法读取 " + l,
      wMissingSvg: (s) => "缺少楼层 SVG 文件: " + s,
      wNoFloors: "未检测到任何楼层（floors 为空）",
      wTooManyFloors: (n) => "楼层数量偏多 (" + n + " 层)，请核查是否存在过多错层误切",
      wCellsErr: (n) => "可行走格子过少 (" + n + ")，可能未完整扫描到可游玩区域",
      wCellsWarn: (n) => "可行走格子较少 (" + n + ")，请确认地图是否完整（或小图正常）",
      wTruncated: (c) => "扫描触及上限 (" + c + " 格) 被截断！超大地图边缘可能未扫全，建议调大 MaxCells 或 GridStep",
      wLegacyCap: "可行走格子已接近/触及旧版 240,000 扫描上限，超大地图边缘可能被截断，建议用新版扫描器重扫",
      wFewWalls: (n) => "墙体命中点极少 (" + n + ")，请确认墙体线是否完整",
      wNoDoors: "未扫描到任何门数据 (doors = 0)",
      wSmallBounds: (x, y) => "地图边界范围异常偏小 (" + x + " × " + y + " UE)",
      wTinyFloor: (lbl, n) => "楼层 " + lbl + " 仅 " + n + " 个格子，可能是边缘噪点层",
      wOobFiltered: (n) => "已自动忽略 " + n + " 个位于可游玩楼层范围之外的天空盒/越界门",
    },
    en: {
      pageTitle: "SWAT4 Blueprint Tester & Batch QA",
      title: "SWAT4 Blueprint Tester & QA",
      waitingDrop: "Drop blueprint files to inspect...",
      btnDoors: "Doors (D)",
      btnDoorIds: "Door IDs (L)",
      btnPois: "POIs (P)",
      btnGrid: "Grid (G)",
      btnSplit: "Split Floors (S)",
      btnReset: "Reset View (R)",
      btnPickFiles: "Import Files",
      btnPickFolder: "Import Folder",
      btnOpenReplay: "Open Replay Player",
      btnClearList: "Clear",
      searchPh: "Filter map name...",
      ftabAll: "All",
      ftabWarn: "Warn",
      ftabPass: "Pass",
      ftabFail: "Rescan",
      copyRescan: "Copy [Rescan] List (batch_maps.txt)",
      welcomeTitle: "Drag & Drop Map Blueprint Files Here",
      welcomeDesc: "Uses the <b>exact same wall vectorization &amp; dynamic door engine</b> as the 2D Tactical Replay Player for fast batch QA.<br />Drop 1 or dozens of blueprints at once and step through them with <b>↑ / ↓</b>:",
      welcomeFolderTag: "Entire MapScans Folder",
      btnWelcomeFiles: "Select Blueprint Files",
      btnWelcomeFolder: "Select MapScans Folder",
      secQa: "Manual QA Verdict",
      btnMarkPass: "✓ Pass (Y)",
      btnMarkFail: "✗ Rescan (N)",
      secDiag: "Auto Diagnostics",
      diagIdle: "Import a blueprint to inspect cell density, walls, floor layers, and doors.",
      secInfo: "Blueprint Metadata",
      secFloor: "Floor Breakdown",
      thFloor: "Floor",
      thPeak: "Z Peak",
      thDoors: "Doors",
      thCells: "Cells/Status",
      secLegend: "Legend & Quick Export",
      legSolidWall: "Solid Wall",
      legCover: "Low / Partial Cover",
      legStairs: "Stairs / Ramp",
      legDoorClosed: "Closed Door",
      legDoorOpen: "Open Door",
      legDoorLocked: "Locked Door",
      legDoorBroken: "Breached Door",
      legDoorEmpty: "Empty Doorframe",
      btnDlMeta: "Download meta.json",
      btnDlSvg: "Download Floor SVG",
      dropTitle: "Release to Load Map Blueprints",
      dropSub: "Supports *.scan.json / *.scan.json.gz / meta.json + floor_*.svg or an entire MapScans folder",
      emptyList: 'No blueprints loaded yet<br />Drag &amp; drop multiple <code>*.scan.json(.gz)</code><br />files from <b>MapScans</b> directly here',
      emptyFilter: "No matching blueprints for current filter",
      queueLabel: "Blueprints",
      statPass: "Pass: ",
      statFail: "Rescan: ",
      statWarn: "Warn: ",
      badgePass: "✓ Pass",
      badgeFail: "✗ Rescan",
      badgeErr: "! Error",
      qaNone: "Unmarked",
      qaPass: "✓ Marked Pass",
      qaFail: "✗ Marked Rescan",
      diagPass: "✓ Auto QA passed: cells, walls, floor layers, and doors look healthy",
      coordHint: "Scroll to zoom · Left-drag to pan · Shift+drag or Right-drag to measure · ↑/↓ switch map",
      kvMap: "Map Name",
      kvSrc: "Source",
      kvMode: "Layering",
      kvStep: "Grid Step",
      kvSize: "Map Bounds",
      kvRes: "Resolution",
      kvCells: "Walkable Cells",
      kvWalls: "Wall Hits",
      kvDoors: "Interactive / Total",
      kvPois: "POIs",
      kvTime: "Compile Time",
      relGround: "#1 (Ground/1F)",
      relGroundShort: "#1 Ground/1F",
      relLabel: "Rel",
      modeRel: (n, t) => "Terrain-Relative (" + n + "F · " + t + " tiles)",
      modeGlobal: (n) => "Global Z-Slice (" + n + "F)",
      srcScanGz: "scan.json.gz (live compiled)",
      srcScan: "scan.json (live compiled)",
      srcMeta: "meta.json + SVG (precompiled)",
      precompiledSvg: "Precompiled SVG",
      truncatedTag: " (Truncated!)",
      floorsUnit: "F",
      interDoorsUnit: " doors",
      doorsUnit: " doors",
      cellsUnit: " cells",
      missingSvg: "Missing",
      missingFloorImg: "Missing floor SVG: ",
      doorSingle: "Single Door",
      doorDouble: "Double Door",
      stEmpty: "Empty / Non-Interactive",
      stDetached: "Detached / Blown Off",
      stBrokenFixed: "Breached (Jammed)",
      stBrokenOpen: "Breached · Open",
      stBrokenClosed: "Breached · Closed",
      stOpen: (deg, dir) => "Open (" + Math.round(deg) + "°, dir=" + dir + ")",
      stLocked: "Closed · Locked",
      stClosed: "Closed",
      ttState: "State: ",
      ttWidth: "W=",
      ttCoord: "Pos: ",
      ttClass: "Class: ",
      poiBomb: "Bomb Site",
      poiVip: "VIP / Extraction",
      poiSpawnSwat: "SWAT Spawn Zone",
      poiSpawnSus: "Suspect Spawn Zone",
      poiSpawnMp: "MP Spawn Zone",
      poiGeneric: "Tactical POI",
      poiCount: (n) => n + " points clustered",
      toastLoaded: (n, errNote) => "Loaded " + n + " blueprint(s)" + errNote,
      toastLoadedErrNote: (n, first) => " (" + n + " failed: " + first + ")",
      toastParsing: (i, tot, fn) => "Compiling (" + i + "/" + tot + "): " + fn,
      toastEngineMissing: "Core compiler not loaded (check replay-player.js)",
      toastImportFail: (m) => "Import failed: " + m,
      toastNoBp: "No valid blueprint files found (drop *.scan.json(.gz) or meta.json + floor_*.svg)",
      toastFolderFileUrl: "Browser file:// security blocks folder drag-and-drop here. Click [Import Folder] above or drag .scan.json(.gz) files directly.",
      toastMarkPass: (m) => "Marked [" + m + "] Pass ✓",
      toastMarkFail: (m) => "Marked [" + m + "] Rescan ✗",
      toastNoRescan: "No maps marked for [Rescan]",
      toastCopiedRescan: (n) => "Copied " + n + " map name(s) to clipboard (paste into batch_maps.txt)",
      toastNoSvgExport: "No SVG available for current floor",
      errNoGzip: (l) => "Browser lacks DecompressionStream for gzip: " + l,
      wMissingSvg: (s) => "Missing floor SVG file(s): " + s,
      wNoFloors: "No floor layers detected (floors is empty)",
      wTooManyFloors: (n) => "Many floor layers (" + n + "); verify no split-level over-slicing",
      wCellsErr: (n) => "Very few walkable cells (" + n + "); playable area may be incomplete",
      wCellsWarn: (n) => "Low walkable cell count (" + n + "); verify map completeness",
      wTruncated: (c) => "Scan hit MaxCells cap (" + c + ") and truncated! Increase MaxCells or GridStep",
      wLegacyCap: "Cell count hit legacy 240,000 cap; outer areas may be truncated — rescan recommended",
      wFewWalls: (n) => "Very few wall hits (" + n + "); verify wall contours",
      wNoDoors: "No doors captured (doors = 0)",
      wSmallBounds: (x, y) => "Abnormally small map bounds (" + x + " × " + y + " UE)",
      wTinyFloor: (lbl, n) => "Floor " + lbl + " has only " + n + " cells (possible edge noise)",
      wOobFiltered: (n) => "Filtered " + n + " out-of-bounds / skybox door(s) outside playable floor Z range",
    },
  };

  const state = {
    lang: detectInitialLang(),
    entries: [],       // { id, key, map, sourceKind, fileName, meta, svgs, rawSvgs, images, poiClustersByFloor, stats, warnings, qaStatus }
    activeId: null,
    filter: "all",     // all | warn | pass | fail
    search: "",
    activeFloor: 0,
    splitAll: false,
    showDoors: true,
    showDoorIds: false,
    showPois: false,   // OFF by default for crisp blueprint clarity (toggleable with P)
    showGrid: false,
    cam: { x: 0, y: 0, zoom: 1 },
    panning: false,
    panStart: null,
    measuring: false,
    measureStart: null, // { wx, wy, floorIdx }
    measureEnd: null,
    hoverDoor: null,
    hoverPoi: null,
    cursorWorld: null,
    nextId: 1,
    toastTimer: 0,
  };

  function T() {
    return STRINGS[state.lang] || STRINGS.zh;
  }

  function escHtml(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  function showToast(msg, kind, ms) {
    toastEl.textContent = msg;
    toastEl.className = "bt-toast show " + (kind || "ok");
    if (state.toastTimer) clearTimeout(state.toastTimer);
    state.toastTimer = setTimeout(() => {
      toastEl.classList.remove("show");
    }, ms || 3200);
  }

  function applyStaticLang() {
    const t = T();
    document.documentElement.lang = state.lang === "zh" ? "zh-CN" : "en";
    document.title = t.pageTitle;
    const setTxt = (id, v) => { const el = $(id); if (el) el.textContent = v; };
    const setHtml = (id, v) => { const el = $(id); if (el) el.innerHTML = v; };
    setTxt("btTitleText", t.title);
    setTxt("btnDoors", t.btnDoors);
    setTxt("btnDoorIds", t.btnDoorIds);
    setTxt("btnPois", t.btnPois);
    setTxt("btnGrid", t.btnGrid);
    setTxt("btnSplit", t.btnSplit);
    setTxt("btnReset", t.btnReset);
    setTxt("btnPickFiles", t.btnPickFiles);
    setTxt("btnPickFolder", t.btnPickFolder);
    setTxt("btnOpenReplay", t.btnOpenReplay);
    setTxt("btnClearList", t.btnClearList);
    searchEl.placeholder = t.searchPh;
    setTxt("ftabAll", t.ftabAll);
    setTxt("ftabWarn", t.ftabWarn);
    setTxt("ftabPass", t.ftabPass);
    setTxt("ftabFail", t.ftabFail);
    setTxt("btnCopyRescan", t.copyRescan);
    setTxt("btWelcomeTitle", t.welcomeTitle);
    setHtml("btWelcomeDesc", t.welcomeDesc);
    setTxt("btWelcomeCodeFolder", t.welcomeFolderTag);
    setTxt("btnWelcomeFiles", t.btnWelcomeFiles);
    setTxt("btnWelcomeFolder", t.btnWelcomeFolder);
    setTxt("btSecQaTitle", t.secQa);
    setTxt("btnMarkPass", t.btnMarkPass);
    setTxt("btnMarkFail", t.btnMarkFail);
    setTxt("btSecDiagTitle", t.secDiag);
    setTxt("btSecInfoTitle", t.secInfo);
    setTxt("btSecFloorTitle", t.secFloor);
    setTxt("thFloor", t.thFloor);
    setTxt("thPeak", t.thPeak);
    setTxt("thDoors", t.thDoors);
    setTxt("thCells", t.thCells);
    setTxt("btSecLegendTitle", t.secLegend);
    setTxt("legSolidWall", t.legSolidWall);
    setTxt("legCover", t.legCover);
    setTxt("legStairs", t.legStairs);
    setTxt("legDoorClosed", t.legDoorClosed);
    setTxt("legDoorOpen", t.legDoorOpen);
    setTxt("legDoorLocked", t.legDoorLocked);
    setTxt("legDoorBroken", t.legDoorBroken);
    setTxt("legDoorEmpty", t.legDoorEmpty);
    setTxt("btnDlMeta", t.btnDlMeta);
    setTxt("btnDlSvg", t.btnDlSvg);
    setTxt("btDropTitle", t.dropTitle);
    setTxt("btDropSub", t.dropSub);
    document.querySelectorAll("#btLangSwitch .bt-lang-btn").forEach((b) => {
      b.classList.toggle("active", b.dataset.lang === state.lang);
    });
    rebuildFloorBar();
    renderMapList();
    renderDiagnosticsPanel();
    updateCoordChip();
    renderCanvas();
  }

  async function decodeBytesAuto(buf, label) {
    const bytes = new Uint8Array(buf);
    if (bytes.length >= 2 && bytes[0] === 0x1f && bytes[1] === 0x8b) {
      if (typeof DecompressionStream === "undefined") {
        throw new Error(T().errNoGzip(label));
      }
      const ds = new DecompressionStream("gzip");
      const stream = new Blob([bytes]).stream().pipeThrough(ds);
      return await new Response(stream).text();
    }
    return new TextDecoder("utf-8").decode(bytes);
  }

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

  // Matches replay-player.js normalizeFloorLabelsAscending()
  function normalizeFloorLabelsAscending(meta) {
    if (!meta || !Array.isArray(meta.floors)) return;
    if (meta.floor_mode !== "relative") {
      meta.floors.sort((a, b) => (Number(a.z_peak || 0) - Number(b.z_peak || 0)));
    }
    meta.floors.forEach((fl, idx) => {
      fl.label = "#" + (idx + 1);
    });
  }

  // Matches replay-player.js isZOnPlayableMap()
  function isZOnPlayableMap(meta, z) {
    if (typeof z !== "number" || !Number.isFinite(z)) return true;
    if (!meta || !Array.isArray(meta.floors) || !meta.floors.length) return true;
    const floors = meta.floors;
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

  // Matches replay-player.js isDoorDrawable() — broken doors ARE still interactive/drawable!
  function isInteractiveDoor(d) {
    if (String(d.cls || "").toLowerCase().includes("withoutdoor")) return false;
    if (typeof d.interactive !== "undefined") return Boolean(d.interactive);
    if (d.empty || d.no_door) return false;
    if (typeof d.has_model !== "undefined" && !d.has_model) return false;
    return true;
  }

  const stackSplitCache = new WeakMap();
  function getStackSplitMap(meta) {
    if (!meta || meta.floor_mode !== "relative" || !meta.stack_splits || !Array.isArray(meta.stack_splits.tiles)) {
      return null;
    }
    if (stackSplitCache.has(meta)) return stackSplitCache.get(meta);
    const mp = new Map();
    for (let i = 0; i < meta.stack_splits.tiles.length; i++) {
      const row = meta.stack_splits.tiles[i];
      if (!Array.isArray(row) || row.length < 3) continue;
      const k = (Number(row[0]) + 524288) * 1048576 + (Number(row[1]) + 524288);
      mp.set(k, row.slice(2).map(Number));
    }
    stackSplitCache.set(meta, mp);
    return mp;
  }

  function relativeFloorIdx(meta, x, y, z, zOff) {
    const floors = meta.floors || [];
    const mp = getStackSplitMap(meta);
    if (!mp || typeof x !== "number" || typeof y !== "number" || !Number.isFinite(x) || !Number.isFinite(y)) return 0;
    const st = Number((meta.stack_splits && meta.stack_splits.step) || 48) || 48;
    const tx = Math.floor(x / st);
    const ty = Math.floor(y / st);
    const sp = mp.get((tx + 524288) * 1048576 + (ty + 524288));
    if (!sp || !sp.length) return 0;
    const ez = z - zOff;
    let fl = 0;
    for (let i = 0; i < sp.length; i++) {
      if (ez >= sp[i]) fl++;
      else break;
    }
    return fl < floors.length ? fl : Math.max(0, floors.length - 1);
  }

  function floorDisplayText(meta, fl, i) {
    if (meta && (meta.floor_mode === "relative" || fl.is_relative)) {
      return i === 0 ? T().relGround : ("#" + (i + 1) + " (" + (i + 1) + "F)");
    }
    return fl.label + " (Z≈" + Math.round(fl.z_peak || 0) + ")";
  }

  // Exact parity with replay-player.js getFloorIndexForZ(z, x, y, zOff)
  function getFloorIndexForZ(meta, z, x, y, zOff) {
    const floors = meta.floors || [];
    if (!floors.length) return 0;
    if (floors.length === 1) return 0;
    const off = (typeof zOff === "number") ? zOff : 64;
    const ez = Number(z || 0) - off;
    const hasXY = (typeof x === "number" && typeof y === "number" && Number.isFinite(x) && Number.isFinite(y));
    let baseFl = floors.length - 1;
    if (meta && meta.floor_mode === "relative" && meta.stack_splits && hasXY) {
      baseFl = relativeFloorIdx(meta, Number(x), Number(y), Number(z || 0), off);
    } else {
      for (let i = 0; i < floors.length - 1; i++) {
        const splitZ = (typeof floors[i].z_max === "number")
          ? floors[i].z_max
          : ((floors[i].z_peak + floors[i + 1].z_peak) * 0.5);
        if (ez < splitZ) { baseFl = i; break; }
      }
    }
    if (meta && meta._floorCellGrid instanceof Map && hasXY) {
      const ts = Number(meta._floorCellTileSize) || 24;
      const ttx = Math.floor(x / ts);
      const tty = Math.floor(y / ts);
      let baseHasFloor = false;
      let bestFl = -1;
      let bestDist = Infinity;
      for (let dx = -1; dx <= 1; dx++) {
        for (let dy = -1; dy <= 1; dy++) {
          const arr = meta._floorCellGrid.get((ttx + dx + 524288) * 1048576 + (tty + dy + 524288));
          if (!arr) continue;
          for (let k = 0; k < arr.length; k += 3) {
            const fi = arr[k], zlo = arr[k + 1], zhi = arr[k + 2];
            const dist = ez < zlo ? (zlo - ez) : (ez > zhi ? (ez - zhi) : 0);
            if (fi === baseFl && dist <= 36) { baseHasFloor = true; break; }
            const pen = dist + ((dx !== 0 || dy !== 0) ? 2 : 0);
            if (pen < bestDist) { bestDist = pen; bestFl = fi; }
          }
          if (baseHasFloor) break;
        }
        if (baseHasFloor) break;
      }
      if (!baseHasFloor && bestFl >= 0 && bestDist <= 60) return bestFl;
    }
    return baseFl;
  }

  function doorFloorIdx(meta, d) {
    return getFloorIndexForZ(meta, d.z, d.x, d.y, 80);
  }

  function poiFloorIdx(meta, p) {
    return getFloorIndexForZ(meta, p.z, p.x, p.y, 80);
  }

  function inferSpawnSide(p) {
    if (p.side === "swat" || p.side === "sus" || p.side === "mp") return p.side;
    const lbl = String(p.label || "").toLowerCase();
    if (/suspect|terrorist|enemy|badguy|villain/.test(lbl)) return "sus";
    if (/officer|playerstart|swatplayer|entry/.test(lbl)) return "swat";
    return "mp";
  }

  // Clusters dense spawn points per floor (matching build_blueprint.py cluster_spawns) so raw SwatMPStartPoint* never smears across the blueprint!
  function buildPoiClustersByFloor(meta) {
    const floors = meta.floors || [];
    const byFloor = Array.from({ length: Math.max(1, floors.length) }, () => []);
    const pois = (meta.pois || []).filter((p) => typeof p.z !== "number" || isZOnPlayableMap(meta, p.z));
    const spawnsByFloor = Array.from({ length: Math.max(1, floors.length) }, () => []);

    for (const p of pois) {
      const fi = poiFloorIdx(meta, p);
      if (fi < 0 || fi >= byFloor.length) continue;
      const kind = String(p.kind || "poi").toLowerCase();
      if (kind === "spawn") {
        spawnsByFloor[fi].push({
          x: Number(p.x || 0),
          y: Number(p.y || 0),
          z: Number(p.z || 0),
          side: inferSpawnSide(p),
          label: String(p.label || ""),
        });
      } else {
        byFloor[fi].push({
          kind,
          side: p.side || "",
          x: Number(p.x || 0),
          y: Number(p.y || 0),
          z: Number(p.z || 0),
          count: 1,
          label: String(p.label || kind),
          samples: [String(p.label || kind)],
        });
      }
    }

    const clusterRadius = 220;
    for (let fi = 0; fi < spawnsByFloor.length; fi++) {
      const pts = spawnsByFloor[fi];
      const clusters = [];
      for (const sp of pts) {
        let joined = null;
        for (const c of clusters) {
          if (c.side !== sp.side) continue;
          if (Math.hypot(sp.x - c.x, sp.y - c.y) <= clusterRadius) {
            joined = c;
            break;
          }
        }
        if (joined) {
          const n = joined.count + 1;
          joined.x = (joined.x * joined.count + sp.x) / n;
          joined.y = (joined.y * joined.count + sp.y) / n;
          joined.z = (joined.z * joined.count + sp.z) / n;
          joined.count = n;
          if (joined.samples.length < 4 && sp.label) joined.samples.push(sp.label);
        } else {
          clusters.push({
            kind: "spawn",
            side: sp.side,
            x: sp.x,
            y: sp.y,
            z: sp.z,
            count: 1,
            label: sp.label,
            samples: sp.label ? [sp.label] : [],
          });
        }
      }
      for (const c of clusters) byFloor[fi].push(c);
    }
    return byFloor;
  }

  function prepareDoors(meta) {
    const raw = Array.isArray(meta.doors) ? meta.doors : [];
    const playable = [];
    let oobCount = 0;
    let seq = 1;
    for (const d of raw) {
      if (typeof d.z === "number" && !isZOnPlayableMap(meta, d.z)) {
        oobCount++;
        continue;
      }
      const copy = Object.assign({}, d);
      if (!copy.id) {
        copy._displayId = "D" + seq;
      } else {
        copy._displayId = String(copy.id);
      }
      seq++;
      playable.push(copy);
    }
    return { playable, oobCount };
  }

  // Strip baked static <g id="doors"> and <g id="pois"> from precompiled build_blueprint.py SVGs so live Canvas toggles never double-draw
  function prepareSvgForCanvas(svgText, floorIdx) {
    let out = String(svgText || "");
    out = out.replace(/·\s*(?:B\d+|\d+F)\s*(\(Z≈|·)/g, "· #" + (floorIdx + 1) + " $1");
    out = out.replace(/<g\s+id=["']doors["'][^>]*>[\s\S]*?<\/g>/gi, "");
    out = out.replace(/<g\s+id=["']pois["'][^>]*>[\s\S]*?<\/g>/gi, "");
    return out;
  }

  function runDiagnostics(meta, playableDoors, oobDoorsCount, rawScan, missingSvgs) {
    const t = T();
    const warnings = [];
    const floors = meta.floors || [];
    const interDoors = playableDoors.filter(isInteractiveDoor);
    const cellsCount = rawScan ? (rawScan.cells || []).length : null;
    const wallCount = rawScan ? (rawScan.wall_hits || []).length : null;
    const maxCellsMeta = (rawScan && typeof rawScan.max_cells === "number") ? rawScan.max_cells : null;
    const truncatedFlag = (rawScan && typeof rawScan.truncated === "boolean") ? rawScan.truncated : null;

    if (missingSvgs && missingSvgs.length) {
      warnings.push({ level: "err", key: "missingSvg", arg: missingSvgs.join(", "), msg: t.wMissingSvg(missingSvgs.join(", ")) });
    }
    if (!floors.length) {
      warnings.push({ level: "err", key: "noFloors", msg: t.wNoFloors });
    } else if (floors.length > 8) {
      warnings.push({ level: "warn", key: "tooManyFloors", arg: floors.length, msg: t.wTooManyFloors(floors.length) });
    }
    if (cellsCount !== null) {
      if (cellsCount < 150) {
        warnings.push({ level: "err", key: "cellsErr", arg: cellsCount, msg: t.wCellsErr(cellsCount) });
      } else if (cellsCount < 600) {
        warnings.push({ level: "warn", key: "cellsWarn", arg: cellsCount, msg: t.wCellsWarn(cellsCount) });
      }
      if (truncatedFlag === true) {
        const capStr = maxCellsMeta ? maxCellsMeta.toLocaleString() : cellsCount.toLocaleString();
        warnings.push({ level: "err", key: "truncated", arg: capStr, msg: t.wTruncated(capStr) });
      } else if (truncatedFlag === null && cellsCount >= 239000) {
        warnings.push({ level: "warn", key: "legacyCap", msg: t.wLegacyCap });
      }
    }
    if (wallCount !== null && wallCount < 40) {
      warnings.push({ level: "warn", key: "fewWalls", arg: wallCount, msg: t.wFewWalls(wallCount) });
    }
    if (playableDoors.length === 0) {
      warnings.push({ level: "warn", key: "noDoors", msg: t.wNoDoors });
    }
    if (oobDoorsCount > 0) {
      warnings.push({ level: "warn", key: "oobFiltered", arg: oobDoorsCount, msg: t.wOobFiltered(oobDoorsCount) });
    }
    const b = meta.bounds || {};
    const spanX = Math.round((b.max_x || 0) - (b.min_x || 0));
    const spanY = Math.round((b.max_y || 0) - (b.min_y || 0));
    if (spanX < 100 || spanY < 100) {
      warnings.push({ level: "err", key: "smallBounds", arg: [spanX, spanY], msg: t.wSmallBounds(spanX, spanY) });
    }
    const perFloorCells = new Array(floors.length).fill(null);
    const hasCompiledCounts = floors.length > 0 && floors.every((fl) => fl.stats && typeof fl.stats.cells === "number");
    if (hasCompiledCounts) {
      for (let i = 0; i < floors.length; i++) perFloorCells[i] = floors[i].stats.cells;
    } else if (rawScan && Array.isArray(rawScan.cells) && meta.floor_mode !== "relative") {
      perFloorCells.fill(0);
      for (const c of rawScan.cells) {
        const z = c[2];
        for (let i = 0; i < floors.length; i++) {
          if (z >= floors[i].z_min && z < floors[i].z_max) { perFloorCells[i]++; break; }
        }
      }
    }
    for (let i = 0; i < floors.length; i++) {
      if (perFloorCells[i] !== null && perFloorCells[i] < 20) {
        warnings.push({ level: "warn", key: "tinyFloor", arg: [floors[i].label, perFloorCells[i]], msg: t.wTinyFloor(floors[i].label, perFloorCells[i]) });
      }
    }
    const perFloorDoors = new Array(floors.length).fill(0);
    for (const d of playableDoors) {
      const fi = doorFloorIdx(meta, d);
      if (fi >= 0 && fi < perFloorDoors.length) perFloorDoors[fi]++;
    }

    return {
      warnings,
      stats: {
        cellsCount,
        wallCount,
        maxCellsMeta,
        truncatedFlag,
        totalDoors: playableDoors.length,
        interDoors: interDoors.length,
        poisCount: (meta.pois || []).filter((p) => typeof p.z !== "number" || isZOnPlayableMap(meta, p.z)).length,
        spanX,
        spanY,
        perFloorCells,
        perFloorDoors,
      },
    };
  }

  function formatWarningMsg(w) {
    const t = T();
    switch (w.key) {
      case "missingSvg": return t.wMissingSvg(w.arg);
      case "noFloors": return t.wNoFloors;
      case "tooManyFloors": return t.wTooManyFloors(w.arg);
      case "cellsErr": return t.wCellsErr(w.arg);
      case "cellsWarn": return t.wCellsWarn(w.arg);
      case "truncated": return t.wTruncated(w.arg);
      case "legacyCap": return t.wLegacyCap;
      case "fewWalls": return t.wFewWalls(w.arg);
      case "noDoors": return t.wNoDoors;
      case "smallBounds": return t.wSmallBounds(w.arg[0], w.arg[1]);
      case "tinyFloor": return t.wTinyFloor(w.arg[0], w.arg[1]);
      case "oobFiltered": return t.wOobFiltered(w.arg);
      default: return w.msg || "";
    }
  }

  async function buildEntryFromScan(rawScan, fileName, compileMs) {
    const t0 = performance.now();
    const compiled = window.SWAT4ReplayPlayer.compileScanJson(rawScan);
    normalizeFloorLabelsAscending(compiled.meta);
    const { playable, oobCount } = prepareDoors(compiled.meta);
    compiled.meta.doors = playable;
    const elapsedMs = Math.round((compileMs || 0) + (performance.now() - t0));
    const images = {};
    const floors = compiled.meta.floors || [];
    for (let i = 0; i < floors.length; i++) {
      const fl = floors[i];
      const txt = compiled.svgs[fl.svg_file];
      if (txt) {
        images[fl.svg_file] = await svgTextToImage(txt);
      }
    }
    const diag = runDiagnostics(compiled.meta, playable, oobCount, rawScan, []);
    diag.stats.compileMs = elapsedMs;
    const mapName = compiled.meta.map || fileName.replace(/\.scan\.json(\.gz)?$/i, "");
    return {
      id: state.nextId++,
      key: mapName.toLowerCase(),
      map: mapName,
      sourceType: fileName.toLowerCase().endsWith(".gz") ? "scanGz" : "scan",
      fileName,
      meta: compiled.meta,
      svgs: compiled.svgs,
      images,
      poiClustersByFloor: buildPoiClustersByFloor(compiled.meta),
      stats: diag.stats,
      warnings: diag.warnings,
      qaStatus: "none",
    };
  }

  async function buildEntryFromMeta(meta, svgsMap, labelName) {
    const t0 = performance.now();
    normalizeFloorLabelsAscending(meta);
    const { playable, oobCount } = prepareDoors(meta);
    meta.doors = playable;
    const images = {};
    const missingSvgs = [];
    const floors = meta.floors || [];
    for (let i = 0; i < floors.length; i++) {
      const fl = floors[i];
      const txt = svgsMap[fl.svg_file] || svgsMap[fl.svg_file.toLowerCase()];
      if (txt) {
        images[fl.svg_file] = await svgTextToImage(prepareSvgForCanvas(txt, i));
      } else {
        missingSvgs.push(fl.svg_file);
      }
    }
    const diag = runDiagnostics(meta, playable, oobCount, null, missingSvgs);
    diag.stats.compileMs = Math.round(performance.now() - t0);
    const mapName = meta.map || labelName || "Blueprint";
    return {
      id: state.nextId++,
      key: mapName.toLowerCase(),
      map: mapName,
      sourceType: "meta",
      fileName: labelName || "meta.json",
      meta,
      svgs: svgsMap,
      images,
      poiClustersByFloor: buildPoiClustersByFloor(meta),
      stats: diag.stats,
      warnings: diag.warnings,
      qaStatus: "none",
    };
  }

  function upsertEntry(entry) {
    const idx = state.entries.findIndex((e) => e.key === entry.key && e.fileName === entry.fileName);
    if (idx >= 0) {
      entry.qaStatus = state.entries[idx].qaStatus;
      state.entries[idx] = entry;
      return entry.id;
    }
    state.entries.push(entry);
    state.entries.sort((a, b) => a.map.localeCompare(b.map, undefined, { numeric: true, sensitivity: "base" }));
    return entry.id;
  }

  function getActiveEntry() {
    return state.entries.find((e) => e.id === state.activeId) || null;
  }

  function selectEntry(id) {
    const ent = state.entries.find((e) => e.id === id);
    if (!ent) return;
    state.activeId = ent.id;
    state.activeFloor = 0;
    state.measureStart = null;
    state.measureEnd = null;
    state.hoverDoor = null;
    state.hoverPoi = null;
    tooltipEl.style.display = "none";
    welcomeEl.classList.add("hidden");
    rebuildFloorBar();
    renderDiagnosticsPanel();
    renderMapList();
    fitView();
    updateCoordChip();
    renderCanvas();
    const card = listEl.querySelector('.bt-card[data-id="' + ent.id + '"]');
    if (card) card.scrollIntoView({ block: "nearest" });
  }

  function getFilteredEntries() {
    const q = state.search.trim().toLowerCase();
    return state.entries.filter((e) => {
      if (q && !e.map.toLowerCase().includes(q) && !e.fileName.toLowerCase().includes(q)) return false;
      if (state.filter === "warn" && e.warnings.length === 0) return false;
      if (state.filter === "pass" && e.qaStatus !== "pass") return false;
      if (state.filter === "fail" && e.qaStatus !== "fail") return false;
      return true;
    });
  }

  function renderMapList() {
    const t = T();
    const list = getFilteredEntries();
    const total = state.entries.length;
    const nPass = state.entries.filter((e) => e.qaStatus === "pass").length;
    const nFail = state.entries.filter((e) => e.qaStatus === "fail").length;
    const nWarn = state.entries.filter((e) => e.warnings.length > 0).length;

    listCountEl.textContent = t.queueLabel + " (" + list.length + (list.length !== total ? "/" + total : "") + ")";
    $("btStatPass").textContent = t.statPass + nPass;
    $("btStatFail").textContent = t.statFail + nFail;
    $("btStatWarn").textContent = t.statWarn + nWarn;

    if (!list.length) {
      listEl.innerHTML = total === 0
        ? '<div class="bt-empty-list">' + t.emptyList + "</div>"
        : '<div class="bt-empty-list">' + escHtml(t.emptyFilter) + "</div>";
      return;
    }

    listEl.innerHTML = "";
    for (const ent of list) {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "bt-card" + (ent.id === state.activeId ? " active" : "");
      btn.dataset.id = String(ent.id);

      let badgeHtml = "";
      if (ent.qaStatus === "pass") {
        badgeHtml = '<span class="bt-badge pass">' + escHtml(t.badgePass) + "</span>";
      } else if (ent.qaStatus === "fail") {
        badgeHtml = '<span class="bt-badge fail">' + escHtml(t.badgeFail) + "</span>";
      } else if (ent.warnings.some((w) => w.level === "err")) {
        badgeHtml = '<span class="bt-badge err">' + escHtml(t.badgeErr) + "</span>";
      } else if (ent.warnings.length > 0) {
        badgeHtml = '<span class="bt-badge warn">⚠ ' + ent.warnings.length + "</span>";
      }

      const flCnt = (ent.meta.floors || []).length;
      const cellStr = ent.stats.cellsCount != null ? (ent.stats.cellsCount.toLocaleString() + t.cellsUnit) : "SVG";
      btn.innerHTML =
        '<div class="bt-card-top"><span class="bt-card-name" title="' + escHtml(ent.fileName) + '">' + escHtml(ent.map) + "</span>" + badgeHtml + "</div>" +
        '<div class="bt-card-meta"><span>' + flCnt + t.floorsUnit + " · " + ent.stats.interDoors + "/" + ent.stats.totalDoors + t.doorsUnit + "</span><span>" + escHtml(cellStr) + "</span></div>";

      btn.addEventListener("click", () => selectEntry(ent.id));
      listEl.appendChild(btn);
    }
  }

  function rebuildFloorBar() {
    const t = T();
    const ent = getActiveEntry();
    floorBarEl.innerHTML = "";
    if (!ent) {
      mapBadgeEl.textContent = t.waitingDrop;
      return;
    }
    const floors = ent.meta.floors || [];
    mapBadgeEl.textContent = ent.map + " · " + floors.length + t.floorsUnit + " · " + ent.stats.interDoors + t.interDoorsUnit;
    floors.forEach((fl, i) => {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "bt-floor-btn" + (!state.splitAll && i === state.activeFloor ? " active" : "");
      const isRel = (ent.meta.floor_mode === "relative" || fl.is_relative);
      btn.textContent = floorDisplayText(ent.meta, fl, i);
      btn.title = isRel
        ? ("#" + (i + 1) + " · " + (i === 0 ? t.relGround : ("#" + (i + 1) + " (" + (i + 1) + "F)")))
        : ("Z [" + Math.round(fl.z_min) + ", " + Math.round(fl.z_max) + "]");
      btn.addEventListener("click", () => {
        state.splitAll = false;
        $("btnSplit").classList.remove("active");
        state.activeFloor = i;
        rebuildFloorBar();
        fitView();
        renderCanvas();
      });
      floorBarEl.appendChild(btn);
    });
  }

  function renderDiagnosticsPanel() {
    const t = T();
    const ent = getActiveEntry();
    const hasEnt = Boolean(ent);
    $("btnMarkPass").disabled = !hasEnt;
    $("btnMarkFail").disabled = !hasEnt;
    $("btnDlMeta").disabled = !hasEnt;
    $("btnDlSvg").disabled = !hasEnt;

    if (!ent) {
      qaBadgeEl.textContent = t.qaNone;
      qaBadgeEl.style.color = "#839ab5";
      diagListEl.innerHTML = '<div class="bt-warn-item ok">' + escHtml(t.diagIdle) + "</div>";
      infoKvEl.innerHTML =
        '<span class="k">' + escHtml(t.kvMap) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvSrc) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvStep) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvSize) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvCells) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvWalls) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvDoors) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvPois) + '</span><span class="v">-</span>' +
        '<span class="k">' + escHtml(t.kvTime) + '</span><span class="v">-</span>';
      floorTableEl.innerHTML = '<tr><td colspan="4" style="color:#6d84a0;text-align:center">-</td></tr>';
      return;
    }

    if (ent.qaStatus === "pass") {
      qaBadgeEl.textContent = t.qaPass;
      qaBadgeEl.style.color = "#6ee7b7";
    } else if (ent.qaStatus === "fail") {
      qaBadgeEl.textContent = t.qaFail;
      qaBadgeEl.style.color = "#fca5a5";
    } else {
      qaBadgeEl.textContent = t.qaNone;
      qaBadgeEl.style.color = "#839ab5";
    }

    if (!ent.warnings.length) {
      diagListEl.innerHTML = '<div class="bt-warn-item ok">' + escHtml(t.diagPass) + "</div>";
    } else {
      diagListEl.innerHTML = ent.warnings.map((w) =>
        '<div class="bt-warn-item ' + w.level + '">' + (w.level === "err" ? "✗ " : "⚠ ") + escHtml(formatWarningMsg(w)) + "</div>"
      ).join("");
    }

    const s = ent.stats;
    const spanMeters = (s.spanX / 48).toFixed(0) + "m × " + (s.spanY / 48).toFixed(0) + "m";
    const cvW = Math.round(ent.meta.canvas ? ent.meta.canvas.width : 0);
    const cvH = Math.round(ent.meta.canvas ? ent.meta.canvas.height : 0);
    const cvSc = ent.meta.canvas ? Number(ent.meta.canvas.scale || 0) : 0;
    const cellFmt = s.cellsCount != null
      ? (s.cellsCount.toLocaleString() + (s.maxCellsMeta ? (" / " + s.maxCellsMeta.toLocaleString()) : "") + (s.truncatedFlag ? t.truncatedTag : ""))
      : t.precompiledSvg;
    const isRelMode = ent.meta.floor_mode === "relative";
    const splitTileCnt = (isRelMode && ent.meta.stack_splits && Array.isArray(ent.meta.stack_splits.tiles))
      ? ent.meta.stack_splits.tiles.length : 0;
    const modeLabel = isRelMode
      ? t.modeRel((ent.meta.floors || []).length, splitTileCnt)
      : t.modeGlobal((ent.meta.floors || []).length);
    const srcLabel = ent.sourceType === "scanGz" ? t.srcScanGz : (ent.sourceType === "scan" ? t.srcScan : t.srcMeta);
    infoKvEl.innerHTML =
      '<span class="k">' + escHtml(t.kvMap) + '</span><span class="v">' + escHtml(ent.map) + "</span>" +
      '<span class="k">' + escHtml(t.kvSrc) + '</span><span class="v">' + escHtml(srcLabel) + "</span>" +
      '<span class="k">' + escHtml(t.kvMode) + '</span><span class="v">' + escHtml(modeLabel) + "</span>" +
      '<span class="k">' + escHtml(t.kvStep) + '</span><span class="v">' + escHtml(ent.meta.grid_step || "-") + " UE</span>" +
      '<span class="k">' + escHtml(t.kvSize) + '</span><span class="v">' + s.spanX + "×" + s.spanY + " (" + spanMeters + ")</span>" +
      '<span class="k">' + escHtml(t.kvRes) + '</span><span class="v">' + cvW + "×" + cvH + " (" + cvSc.toFixed(2) + "/UU)</span>" +
      '<span class="k">' + escHtml(t.kvCells) + '</span><span class="v">' + escHtml(cellFmt) + "</span>" +
      '<span class="k">' + escHtml(t.kvWalls) + '</span><span class="v">' + (s.wallCount != null ? s.wallCount.toLocaleString() : t.precompiledSvg) + "</span>" +
      '<span class="k">' + escHtml(t.kvDoors) + '</span><span class="v">' + s.interDoors + " / " + s.totalDoors + "</span>" +
      '<span class="k">' + escHtml(t.kvPois) + '</span><span class="v">' + s.poisCount + "</span>" +
      '<span class="k">' + escHtml(t.kvTime) + '</span><span class="v">' + (s.compileMs || 0) + " ms</span>";

    const floors = ent.meta.floors || [];
    floorTableEl.innerHTML = "";
    floors.forEach((fl, i) => {
      const tr = document.createElement("tr");
      tr.className = "clickable";
      const isRel = (ent.meta.floor_mode === "relative" || fl.is_relative);
      const lblCell = isRel ? (i === 0 ? t.relGroundShort : ("#" + (i + 1) + " " + (i + 1) + "F")) : fl.label;
      const zCell = isRel ? t.relLabel : String(Math.round(fl.z_peak || 0));
      const cStr = s.perFloorCells[i] != null ? (s.perFloorCells[i].toLocaleString() + t.cellsUnit) : (ent.images[fl.svg_file] ? "SVG OK" : t.missingSvg);
      tr.innerHTML =
        "<td>" + escHtml(lblCell) + "</td>" +
        "<td>" + escHtml(zCell) + "</td>" +
        "<td>" + (s.perFloorDoors[i] || 0) + "</td>" +
        "<td>" + escHtml(cStr) + "</td>";
      tr.addEventListener("click", () => {
        state.splitAll = false;
        $("btnSplit").classList.remove("active");
        state.activeFloor = i;
        rebuildFloorBar();
        fitView();
        renderCanvas();
      });
      floorTableEl.appendChild(tr);
    });
  }

  // ==========================================================================
  // Canvas Coordinate Math & High-DPI Rendering (1:1 Parity with replay-player.js)
  // ==========================================================================
  function ensureCanvasSize() {
    const dpr = window.devicePixelRatio || 1;
    const rect = stageEl.getBoundingClientRect();
    const w = Math.max(1, Math.round(rect.width));
    const h = Math.max(1, Math.round(rect.height));
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
    }
    return { w, h, dpr };
  }

  function getSceneLayout(meta) {
    const cw = meta.canvas.width;
    const ch = meta.canvas.height;
    const floors = meta.floors || [];
    const n = Math.max(1, floors.length);
    if (!state.splitAll || n === 1) {
      const fi = Math.min(state.activeFloor, n - 1);
      return {
        totalW: cw,
        totalH: ch,
        panels: [{ floorIdx: fi, ox: 0, oy: 0, w: cw, h: ch }],
      };
    }
    const cols = n <= 3 ? n : Math.ceil(Math.sqrt(n));
    const rows = Math.ceil(n / cols);
    const gap = 34;
    const panels = [];
    for (let i = 0; i < n; i++) {
      const c = i % cols;
      const r = Math.floor(i / cols);
      panels.push({ floorIdx: i, ox: c * (cw + gap), oy: r * (ch + gap), w: cw, h: ch });
    }
    return {
      totalW: cols * cw + (cols - 1) * gap,
      totalH: rows * ch + (rows - 1) * gap,
      panels,
    };
  }

  function worldToPanelPx(meta, wx, wy) {
    const pad = meta.canvas.padding;
    const sc = meta.canvas.scale;
    return {
      x: pad + (wx - meta.bounds.min_x) * sc,
      y: pad + (wy - meta.bounds.min_y) * sc,
    };
  }

  function screenToScene(sx, sy) {
    return {
      x: (sx - state.cam.x) / state.cam.zoom,
      y: (sy - state.cam.y) / state.cam.zoom,
    };
  }

  function screenToWorld(sx, sy) {
    const ent = getActiveEntry();
    if (!ent) return null;
    const meta = ent.meta;
    const scPt = screenToScene(sx, sy);
    const layout = getSceneLayout(meta);
    let panel = layout.panels[0];
    for (const p of layout.panels) {
      if (scPt.x >= p.ox && scPt.x <= p.ox + p.w && scPt.y >= p.oy && scPt.y <= p.oy + p.h) {
        panel = p;
        break;
      }
    }
    const localX = scPt.x - panel.ox;
    const localY = scPt.y - panel.oy;
    const wx = meta.bounds.min_x + (localX - meta.canvas.padding) / meta.canvas.scale;
    const wy = meta.bounds.min_y + (localY - meta.canvas.padding) / meta.canvas.scale;
    return { wx, wy, floorIdx: panel.floorIdx, panel };
  }

  function fitView() {
    const ent = getActiveEntry();
    if (!ent) return;
    const { w, h } = ensureCanvasSize();
    const layout = getSceneLayout(ent.meta);
    const margin = 42;
    const zoom = Math.min((w - margin * 2) / layout.totalW, (h - margin * 2) / layout.totalH);
    state.cam.zoom = Math.max(0.02, Math.min(8, zoom));
    state.cam.x = (w - layout.totalW * state.cam.zoom) * 0.5;
    state.cam.y = (h - layout.totalH * state.cam.zoom) * 0.5;
  }

  // Exact geometry parity with replay-player.js computeDoorLeafGeomAt()
  function computeDoorGeom(d) {
    const rad = (Number(d.yaw || 0) / 65536) * Math.PI * 2;
    const models = Array.isArray(d.models) ? d.models : [];
    const isDbl = Boolean(d.dbl) || models.length >= 2;
    const rawW = Number(d.w || 0);
    const drawW = (rawW >= 40 && rawW <= 165) ? rawW : (isDbl ? 120 : 78);
    const hw = drawW * 0.5;
    const ux = Math.cos(rad), uy = Math.sin(rad);
    const x0W = d.x - ux * hw, y0W = d.y - uy * hw;
    const x1W = d.x + ux * hw, y1W = d.y + uy * hw;

    const isOpen = Boolean(d.open);
    const magDeg = isOpen
      ? ((typeof d.open_angle === "number" && d.open_angle > 1 && d.open_angle <= 130) ? Number(d.open_angle) : 84)
      : 0;
    const dirSign = (Number(d.open_dir || 1) === 2) ? 1 : -1;
    const signedDeg = isOpen ? (dirSign * magDeg) : 0;
    const signedRad = signedDeg * Math.PI / 180;

    const leaves = [];
    if (isDbl) {
      leaves.push({ useP1: false, closedAng: rad, sw: signedRad, lenW: hw });
      leaves.push({ useP1: true, closedAng: rad + Math.PI, sw: -signedRad, lenW: hw });
    } else {
      const m0 = models[0] || null;
      let useP1 = false;
      if (m0) {
        const dd0 = Math.hypot(m0.x - x0W, m0.y - y0W);
        const dd1 = Math.hypot(m0.x - x1W, m0.y - y1W);
        useP1 = Math.abs(dd0 - dd1) > 6 ? (dd1 < dd0) : (m0.side === "R");
      }
      const closedAng = useP1 ? (rad + Math.PI) : rad;
      const sw = useP1 ? -signedRad : signedRad;
      leaves.push({ useP1, closedAng, sw, lenW: drawW });
    }
    return { rad, ux, uy, drawW, hw, isDbl, magDeg, leaves };
  }

  // Exact architectural door rendering parity with replay-player.js drawSceneForFloor()
  function drawDoorOnPanel(meta, d, isHovered) {
    const sc = meta.canvas.scale || 0.35;
    const dScale = Math.max(0.3, Math.min(1.5, sc / 0.35));
    const inter = isInteractiveDoor(d);
    const geom = computeDoorGeom(d);
    const pCenter = worldToPanelPx(meta, d.x, d.y);
    const lenPx = geom.drawW * sc;
    const halfPx = lenPx * 0.5;
    const ux = geom.ux, uy = geom.uy;
    const x0 = pCenter.x - ux * halfPx, y0 = pCenter.y - uy * halfPx;
    const x1 = pCenter.x + ux * halfPx, y1 = pCenter.y + uy * halfPx;

    ctx.save();

    if (isHovered) {
      ctx.beginPath();
      ctx.arc(pCenter.x, pCenter.y, Math.max(10 * dScale, halfPx + 5 * dScale), 0, Math.PI * 2);
      ctx.fillStyle = "rgba(59, 158, 255, 0.22)";
      ctx.fill();
      ctx.strokeStyle = "#60a5fa";
      ctx.lineWidth = 1.6 / Math.sqrt(Math.max(0.2, state.cam.zoom));
      ctx.stroke();
    }

    if (!inter) {
      // Subtle empty doorframe (Generic_DoorwayWithoutDoor)
      ctx.strokeStyle = isHovered ? "#cbd5e1" : "rgba(100, 116, 139, 0.45)";
      ctx.lineWidth = 1.4 * dScale;
      ctx.setLineDash([3.2 * dScale, 2.6 * dScale]);
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
      ctx.setLineDash([]);
      ctx.fillStyle = isHovered ? "#cbd5e1" : "rgba(100, 116, 139, 0.65)";
      ctx.beginPath();
      ctx.arc(x0, y0, 1.5 * dScale, 0, Math.PI * 2);
      ctx.arc(x1, y1, 1.5 * dScale, 0, Math.PI * 2);
      ctx.fill();
    } else {
      // 1) Carve clean inner doorway opening between jambs so no wall/SVG residual shows across open/detached doors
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

      const isBroken = Boolean(d.broken);
      const isBrokenFixed = Boolean(d.broken && d.broken_fixed);
      const isDetached = Boolean(d.detached);
      const leafColor = isHovered ? "#ffffff" : (isBrokenFixed ? "#e05a47" : (isBroken ? "#ff7b54" : "#f5b041"));
      const arcColor = isHovered ? "rgba(255, 255, 255, 0.72)" : (isBroken ? "rgba(255, 123, 84, 0.58)" : "rgba(245, 176, 65, 0.55)");
      const hingeColor = isBrokenFixed ? "#e05a47" : (isBroken ? "#ffb899" : "#ffe4ad");

      const drawLeaf = (hx, hy, lPx, closedAng, swRad, isLocked) => {
        if (Math.abs(swRad) < 0.03) {
          const fx = hx + Math.cos(closedAng) * lPx;
          const fy = hy + Math.sin(closedAng) * lPx;
          ctx.strokeStyle = leafColor;
          ctx.lineWidth = 3.2 * dScale;
          ctx.lineCap = "round";
          ctx.beginPath();
          ctx.moveTo(hx, hy);
          ctx.lineTo(fx, fy);
          ctx.stroke();
          if (isLocked) {
            const mx = (hx + fx) * 0.5, my = (hy + fy) * 0.5;
            const ldx = Math.cos(closedAng) * Math.min(lPx * 0.22, 6 * dScale);
            const ldy = Math.sin(closedAng) * Math.min(lPx * 0.22, 6 * dScale);
            ctx.strokeStyle = "#ff5a5f";
            ctx.lineWidth = 3.6 * dScale;
            ctx.beginPath();
            ctx.moveTo(mx - ldx, my - ldy);
            ctx.lineTo(mx + ldx, my + ldy);
            ctx.stroke();
          }
          ctx.fillStyle = hingeColor;
          ctx.beginPath();
          ctx.arc(hx, hy, 2.2 * dScale, 0, Math.PI * 2);
          ctx.fill();
          return;
        }
        const openAng = closedAng + swRad;
        if (!isBrokenFixed) {
          ctx.save();
          ctx.setLineDash([3 * dScale, 2.5 * dScale]);
          ctx.strokeStyle = arcColor;
          ctx.lineWidth = 1.3 * dScale;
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
          ctx.lineWidth = 0.8 * dScale;
          ctx.beginPath();
          ctx.arc(hx, hy, 3.0 * dScale, 0, Math.PI * 2);
          ctx.fill();
          ctx.stroke();
          ctx.strokeStyle = "#fde2e2";
          ctx.lineWidth = 1.3 * dScale;
          ctx.lineCap = "round";
          ctx.beginPath();
          ctx.moveTo(hx - 1.7 * dScale, hy - 1.7 * dScale);
          ctx.lineTo(hx + 1.7 * dScale, hy + 1.7 * dScale);
          ctx.moveTo(hx + 1.7 * dScale, hy - 1.7 * dScale);
          ctx.lineTo(hx - 1.7 * dScale, hy + 1.7 * dScale);
          ctx.stroke();
          ctx.restore();
        } else {
          ctx.fillStyle = hingeColor;
          ctx.beginPath();
          ctx.arc(hx, hy, 2.2 * dScale, 0, Math.PI * 2);
          ctx.fill();
        }
      };

      if (isDetached) {
        const nx = -uy, ny = ux;
        ctx.fillStyle = "#ff7b54";
        ctx.beginPath(); ctx.arc(x0, y0, 2.0 * dScale, 0, Math.PI * 2); ctx.fill();
        ctx.beginPath(); ctx.arc(x1, y1, 2.0 * dScale, 0, Math.PI * 2); ctx.fill();
        const seg = Math.min(7.5 * dScale, halfPx * 0.65);
        ctx.strokeStyle = "#ff5a5f";
        ctx.lineWidth = 2.2 * dScale;
        ctx.lineCap = "round";
        ctx.beginPath();
        ctx.moveTo(pCenter.x - ux * seg * 0.85 + nx * 3.8 * dScale, pCenter.y - uy * seg * 0.85 + ny * 3.8 * dScale);
        ctx.lineTo(pCenter.x - ux * seg * 0.15 - nx * 3.8 * dScale, pCenter.y - uy * seg * 0.15 - ny * 3.8 * dScale);
        ctx.stroke();
        ctx.setLineDash([2.8 * dScale, 2.0 * dScale]);
        ctx.beginPath();
        ctx.moveTo(pCenter.x + ux * seg * 0.20 + nx * 4.2 * dScale, pCenter.y + uy * seg * 0.20 + ny * 4.2 * dScale);
        ctx.lineTo(pCenter.x + ux * seg * 0.90 - nx * 3.6 * dScale, pCenter.y + uy * seg * 0.90 - ny * 3.6 * dScale);
        ctx.stroke();
        ctx.setLineDash([]);
      } else if (geom.isDbl) {
        const lp = Math.max(2, halfPx - 0.8 * dScale);
        drawLeaf(x0, y0, lp, geom.leaves[0].closedAng, geom.leaves[0].sw, Boolean(d.locked));
        drawLeaf(x1, y1, lp, geom.leaves[1].closedAng, geom.leaves[1].sw, Boolean(d.locked));
      } else {
        const lf0 = geom.leaves[0];
        const hx = lf0.useP1 ? x1 : x0;
        const hy = lf0.useP1 ? y1 : y0;
        drawLeaf(hx, hy, lenPx, lf0.closedAng, lf0.sw, Boolean(d.locked));
      }
    }

    const dispId = d._displayId || d.id;
    if (state.showDoorIds && dispId) {
      const fSize = Math.max(8, Math.min(13, 11 / Math.sqrt(Math.max(0.2, state.cam.zoom))));
      ctx.font = "700 " + fSize.toFixed(1) + "px Consolas, monospace";
      ctx.textAlign = "center";
      ctx.textBaseline = "bottom";
      const lbl = String(dispId);
      const tw = ctx.measureText(lbl).width + 5;
      ctx.fillStyle = "rgba(8, 13, 20, 0.88)";
      ctx.fillRect(pCenter.x - tw * 0.5, pCenter.y - fSize - 4, tw, fSize + 2);
      ctx.fillStyle = inter ? (d.open ? "#fde68a" : (d.locked ? "#fca5a5" : "#fbbf24")) : "#94a3b8";
      ctx.fillText(lbl, pCenter.x, pCenter.y - 3);
    }
    ctx.restore();
  }

  function drawPoiOnPanel(meta, poi, isHovered) {
    const pt = worldToPanelPx(meta, poi.x, poi.y);
    const invZ = 1 / Math.sqrt(Math.max(0.25, state.cam.zoom));
    ctx.save();

    if (poi.kind === "bomb") {
      const r = 9 * invZ;
      ctx.fillStyle = isHovered ? "rgba(239, 68, 68, 0.48)" : "rgba(217, 72, 72, 0.28)";
      ctx.strokeStyle = isHovered ? "#ffffff" : "#ff6b6b";
      ctx.lineWidth = 1.6 * invZ;
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, r, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      ctx.font = "700 " + (10 * invZ).toFixed(1) + "px Segoe UI, sans-serif";
      ctx.fillStyle = "#ffd2d2";
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText("B", pt.x, pt.y + 0.5 * invZ);
    } else if (poi.kind === "vip_goal" || poi.kind === "extraction") {
      const hs = 8 * invZ;
      ctx.fillStyle = isHovered ? "rgba(46, 204, 113, 0.45)" : "rgba(46, 204, 113, 0.25)";
      ctx.strokeStyle = isHovered ? "#ffffff" : "#58d68d";
      ctx.lineWidth = 1.5 * invZ;
      ctx.beginPath();
      ctx.rect(pt.x - hs, pt.y - hs, hs * 2, hs * 2);
      ctx.fill();
      ctx.stroke();
      ctx.font = "700 " + (10 * invZ).toFixed(1) + "px Segoe UI, sans-serif";
      ctx.fillStyle = "#c8f7dc";
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText("V", pt.x, pt.y + 0.5 * invZ);
    } else if (poi.kind === "spawn") {
      const col = poi.side === "sus" ? "#e74c3c" : (poi.side === "swat" ? "#3b9eff" : "#7f9bb8");
      const tag = poi.side === "sus" ? "S" : (poi.side === "swat" ? "P" : "MP");
      const r = (poi.count >= 4 ? 9.5 : 7.0) * invZ;
      ctx.fillStyle = isHovered ? "rgba(59, 158, 255, 0.36)" : (poi.side === "sus" ? "rgba(231, 76, 60, 0.18)" : (poi.side === "swat" ? "rgba(59, 158, 255, 0.18)" : "rgba(127, 155, 184, 0.18)"));
      ctx.strokeStyle = isHovered ? "#ffffff" : col;
      ctx.lineWidth = 1.35 * invZ;
      ctx.setLineDash([3 * invZ, 2 * invZ]);
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, r, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      ctx.setLineDash([]);
      ctx.font = "700 " + (8.5 * invZ).toFixed(1) + "px Consolas, Segoe UI, sans-serif";
      ctx.fillStyle = isHovered ? "#ffffff" : col;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(tag, pt.x, pt.y + 0.4 * invZ);
      if (poi.count > 1) {
        const badgeTxt = "×" + poi.count;
        const bfs = 7.5 * invZ;
        ctx.font = "700 " + bfs.toFixed(1) + "px Consolas, monospace";
        const bw = ctx.measureText(badgeTxt).width + 4 * invZ;
        const bh = 10 * invZ;
        ctx.fillStyle = "rgba(8, 13, 20, 0.9)";
        ctx.fillRect(pt.x + r * 0.45, pt.y - r - bh * 0.35, bw, bh);
        ctx.fillStyle = "#e2ecf8";
        ctx.textAlign = "left";
        ctx.textBaseline = "middle";
        ctx.fillText(badgeTxt, pt.x + r * 0.45 + 2 * invZ, pt.y - r - bh * 0.35 + bh * 0.5);
      }
    } else {
      const r = 4.5 * invZ;
      ctx.fillStyle = isHovered ? "#ffffff" : "rgba(56, 189, 248, 0.85)";
      ctx.strokeStyle = "#0b1119";
      ctx.lineWidth = 1.4 * invZ;
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, r, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
    }
    ctx.restore();
  }

  function drawGridOnPanel(meta) {
    const step = 256;
    const b = meta.bounds;
    const x0 = Math.floor(b.min_x / step) * step;
    const y0 = Math.floor(b.min_y / step) * step;
    ctx.save();
    ctx.strokeStyle = "rgba(72, 114, 158, 0.18)";
    ctx.lineWidth = 1 / state.cam.zoom;
    ctx.font = (10 / state.cam.zoom).toFixed(1) + "px Consolas, monospace";
    ctx.fillStyle = "rgba(122, 158, 196, 0.5)";
    for (let wx = x0; wx <= b.max_x; wx += step) {
      const px = worldToPanelPx(meta, wx, b.min_y).x;
      ctx.beginPath();
      ctx.moveTo(px, 0);
      ctx.lineTo(px, meta.canvas.height);
      ctx.stroke();
      ctx.fillText(String(wx), px + 2 / state.cam.zoom, 12 / state.cam.zoom);
    }
    for (let wy = y0; wy <= b.max_y; wy += step) {
      const py = worldToPanelPx(meta, b.min_x, wy).y;
      ctx.beginPath();
      ctx.moveTo(0, py);
      ctx.lineTo(meta.canvas.width, py);
      ctx.stroke();
      ctx.fillText(String(wy), 4 / state.cam.zoom, py - 2 / state.cam.zoom);
    }
    ctx.restore();
  }

  function renderCanvas() {
    const { w, h, dpr } = ensureCanvasSize();
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.fillStyle = "#070b11";
    ctx.fillRect(0, 0, w, h);

    const ent = getActiveEntry();
    if (!ent) return;

    const meta = ent.meta;
    const layout = getSceneLayout(meta);

    ctx.save();
    ctx.translate(state.cam.x, state.cam.y);
    ctx.scale(state.cam.zoom, state.cam.zoom);

    for (const panel of layout.panels) {
      const fl = meta.floors[panel.floorIdx];
      if (!fl) continue;
      ctx.save();
      ctx.translate(panel.ox, panel.oy);

      ctx.fillStyle = "#0b1119";
      ctx.fillRect(0, 0, panel.w, panel.h);
      const img = ent.images[fl.svg_file];
      if (img) {
        ctx.drawImage(img, 0, 0, panel.w, panel.h);
      } else {
        ctx.fillStyle = "#f87171";
        ctx.font = "700 18px Segoe UI, sans-serif";
        ctx.textAlign = "center";
        ctx.fillText(T().missingFloorImg + fl.svg_file, panel.w * 0.5, panel.h * 0.5);
      }

      if (state.showGrid) drawGridOnPanel(meta);

      // Clustered POIs (off by default, clean tactical badges when enabled)
      if (state.showPois && Array.isArray(ent.poiClustersByFloor)) {
        const list = ent.poiClustersByFloor[panel.floorIdx] || [];
        for (const poi of list) {
          drawPoiOnPanel(meta, poi, state.hoverPoi === poi);
        }
      }

      // Doors (1:1 replay-player.js architectural CAD rendering)
      if (state.showDoors && Array.isArray(meta.doors)) {
        for (const d of meta.doors) {
          if (doorFloorIdx(meta, d) !== panel.floorIdx) continue;
          drawDoorOnPanel(meta, d, state.hoverDoor === d);
        }
      }

      // Measurement ruler
      if (state.measureStart && state.measureEnd && state.measureStart.floorIdx === panel.floorIdx) {
        const p0 = worldToPanelPx(meta, state.measureStart.wx, state.measureStart.wy);
        const p1 = worldToPanelPx(meta, state.measureEnd.wx, state.measureEnd.wy);
        const distUe = Math.hypot(state.measureEnd.wx - state.measureStart.wx, state.measureEnd.wy - state.measureStart.wy);
        const distM = distUe / 48.0;
        ctx.save();
        ctx.strokeStyle = "#26e8c8";
        ctx.lineWidth = 2 / state.cam.zoom;
        ctx.setLineDash([6 / state.cam.zoom, 4 / state.cam.zoom]);
        ctx.beginPath();
        ctx.moveTo(p0.x, p0.y);
        ctx.lineTo(p1.x, p1.y);
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.fillStyle = "#26e8c8";
        const r = 3.5 / state.cam.zoom;
        ctx.beginPath(); ctx.arc(p0.x, p0.y, r, 0, Math.PI * 2); ctx.fill();
        ctx.beginPath(); ctx.arc(p1.x, p1.y, r, 0, Math.PI * 2); ctx.fill();
        const mx = (p0.x + p1.x) * 0.5, my = (p0.y + p1.y) * 0.5;
        const txt = Math.round(distUe) + " UE (≈ " + distM.toFixed(1) + " m)";
        const fs = 12 / state.cam.zoom;
        ctx.font = "700 " + fs.toFixed(1) + "px Consolas, monospace";
        const tw = ctx.measureText(txt).width + 10 / state.cam.zoom;
        const th = 18 / state.cam.zoom;
        ctx.fillStyle = "rgba(8, 14, 24, 0.92)";
        ctx.strokeStyle = "#26e8c8";
        ctx.lineWidth = 1 / state.cam.zoom;
        ctx.fillRect(mx - tw * 0.5, my - th - 4 / state.cam.zoom, tw, th);
        ctx.strokeRect(mx - tw * 0.5, my - th - 4 / state.cam.zoom, tw, th);
        ctx.fillStyle = "#e6fffb";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(txt, mx, my - th * 0.5 - 4 / state.cam.zoom);
        ctx.restore();
      }

      // Split-view panel header frame
      if (state.splitAll) {
        ctx.strokeStyle = "#2c4666";
        ctx.lineWidth = 2 / state.cam.zoom;
        ctx.strokeRect(0, 0, panel.w, panel.h);
        const hFs = Math.max(12, 14 / state.cam.zoom);
        ctx.font = "700 " + hFs.toFixed(1) + "px Segoe UI, sans-serif";
        const tag = floorDisplayText(meta, fl, panel.floorIdx);
        const tw = ctx.measureText(tag).width + 16 / state.cam.zoom;
        const th = 22 / state.cam.zoom;
        ctx.fillStyle = "rgba(11, 18, 28, 0.88)";
        ctx.fillRect(8 / state.cam.zoom, 8 / state.cam.zoom, tw, th);
        ctx.fillStyle = "#e2ecf8";
        ctx.textAlign = "left";
        ctx.textBaseline = "middle";
        ctx.fillText(tag, 16 / state.cam.zoom, 8 / state.cam.zoom + th * 0.5);
      }

      ctx.restore();
    }

    ctx.restore();
  }

  function updateCoordChip() {
    const zPct = Math.round(state.cam.zoom * 100);
    if (state.cursorWorld) {
      coordChipEl.textContent =
        "World: X=" + Math.round(state.cursorWorld.wx) + ", Y=" + Math.round(state.cursorWorld.wy) +
        " | Zoom " + zPct + "% | " + T().coordHint;
    } else {
      coordChipEl.textContent = "Zoom " + zPct + "% | " + T().coordHint;
    }
  }

  function findDoorNearWorld(meta, wx, wy, floorIdx) {
    if (!state.showDoors || !Array.isArray(meta.doors)) return null;
    const hitRad = Math.max(26, 16 / (meta.canvas.scale * state.cam.zoom));
    let best = null, bestD = hitRad;
    for (const d of meta.doors) {
      if (doorFloorIdx(meta, d) !== floorIdx) continue;
      const dd = Math.hypot(wx - d.x, wy - d.y);
      if (dd < bestD) { bestD = dd; best = d; }
    }
    return best;
  }

  function findPoiNearWorld(ent, wx, wy, floorIdx) {
    if (!state.showPois || !Array.isArray(ent.poiClustersByFloor)) return null;
    const list = ent.poiClustersByFloor[floorIdx] || [];
    const hitRad = Math.max(30, 14 / (ent.meta.canvas.scale * state.cam.zoom));
    let best = null, bestD = hitRad;
    for (const p of list) {
      const dd = Math.hypot(wx - p.x, wy - p.y);
      if (dd < bestD) { bestD = dd; best = p; }
    }
    return best;
  }

  // ==========================================================================
  // Mouse & Keyboard Interaction
  // ==========================================================================
  canvas.addEventListener("contextmenu", (e) => e.preventDefault());

  canvas.addEventListener("mousedown", (e) => {
    const ent = getActiveEntry();
    if (!ent) return;
    const rect = canvas.getBoundingClientRect();
    const sx = e.clientX - rect.left;
    const sy = e.clientY - rect.top;

    if (e.button === 2 || (e.button === 0 && e.shiftKey)) {
      const wpt = screenToWorld(sx, sy);
      if (wpt) {
        state.measuring = true;
        state.measureStart = wpt;
        state.measureEnd = wpt;
        canvas.classList.add("measuring");
        renderCanvas();
      }
      return;
    }
    if (e.button === 0) {
      state.panning = true;
      state.panStart = { sx: e.clientX, sy: e.clientY, cx: state.cam.x, cy: state.cam.y };
      canvas.classList.add("panning");
    }
  });

  window.addEventListener("mousemove", (e) => {
    const ent = getActiveEntry();
    if (!ent) return;
    const rect = canvas.getBoundingClientRect();
    const sx = e.clientX - rect.left;
    const sy = e.clientY - rect.top;

    if (state.panning && state.panStart) {
      state.cam.x = state.panStart.cx + (e.clientX - state.panStart.sx);
      state.cam.y = state.panStart.cy + (e.clientY - state.panStart.sy);
      renderCanvas();
      return;
    }

    const inside = sx >= 0 && sy >= 0 && sx <= rect.width && sy <= rect.height;
    if (!inside) {
      tooltipEl.style.display = "none";
      return;
    }
    const wpt = screenToWorld(sx, sy);
    state.cursorWorld = wpt;
    updateCoordChip();

    if (state.measuring && state.measureStart && wpt) {
      state.measureEnd = { wx: wpt.wx, wy: wpt.wy, floorIdx: state.measureStart.floorIdx };
      renderCanvas();
      return;
    }

    const hd = wpt ? findDoorNearWorld(ent.meta, wpt.wx, wpt.wy, wpt.floorIdx) : null;
    const hp = (!hd && wpt) ? findPoiNearWorld(ent, wpt.wx, wpt.wy, wpt.floorIdx) : null;
    if (hd !== state.hoverDoor || hp !== state.hoverPoi) {
      state.hoverDoor = hd;
      state.hoverPoi = hp;
      renderCanvas();
    }

    const t = T();
    if (hd) {
      const inter = isInteractiveDoor(hd);
      const geom = computeDoorGeom(hd);
      let stStr;
      if (!inter) stStr = t.stEmpty;
      else if (hd.detached) stStr = t.stDetached;
      else if (hd.broken && hd.broken_fixed) stStr = t.stBrokenFixed;
      else if (hd.broken) stStr = hd.open ? t.stBrokenOpen : t.stBrokenClosed;
      else if (hd.open) stStr = t.stOpen(geom.magDeg, hd.open_dir || 1);
      else if (hd.locked) stStr = t.stLocked;
      else stStr = t.stClosed;

      const titleId = hd._displayId || hd.id || "Door";
      const actorName = (hd.name && hd.name !== titleId) ? (" · " + hd.name) : "";
      tooltipEl.innerHTML =
        "<b>" + escHtml(titleId + actorName) + "</b> [" + escHtml(geom.isDbl ? t.doorDouble : t.doorSingle) + "]<br/>" +
        escHtml(t.ttState + stStr) + "<br/>" +
        escHtml(t.ttWidth) + Math.round(Number(hd.w || geom.drawW)) + " UE · Z=" + Math.round(Number(hd.z || 0)) + "<br/>" +
        escHtml(t.ttCoord) + "(" + Math.round(hd.x) + ", " + Math.round(hd.y) + ")" +
        (hd.cls ? "<br/>" + escHtml(t.ttClass + hd.cls) : "") +
        (Array.isArray(hd.models) && hd.models.length ? "<br/>DoorModels: " + hd.models.length : "");
      tooltipEl.style.display = "block";
      tooltipEl.style.left = Math.min(rect.width - 280, sx + 14) + "px";
      tooltipEl.style.top = Math.min(rect.height - 125, sy + 14) + "px";
    } else if (hp) {
      let head = t.poiGeneric;
      if (hp.kind === "bomb") head = t.poiBomb;
      else if (hp.kind === "vip_goal" || hp.kind === "extraction") head = t.poiVip;
      else if (hp.kind === "spawn") {
        head = hp.side === "sus" ? t.poiSpawnSus : (hp.side === "swat" ? t.poiSpawnSwat : t.poiSpawnMp);
      }
      tooltipEl.innerHTML =
        "<b>" + escHtml(head) + "</b>" +
        (hp.count > 1 ? (" · " + escHtml(t.poiCount(hp.count))) : (hp.label ? "<br/>" + escHtml(hp.label) : "")) +
        "<br/>" + escHtml(t.ttCoord) + "(" + Math.round(hp.x) + ", " + Math.round(hp.y) + ") · Z=" + Math.round(hp.z) +
        (hp.count > 1 && hp.samples && hp.samples.length ? "<br/><span style='color:#94a3b8'>" + escHtml(hp.samples.slice(0, 2).join(", ")) + (hp.count > 2 ? " ..." : "") + "</span>" : "");
      tooltipEl.style.display = "block";
      tooltipEl.style.left = Math.min(rect.width - 280, sx + 14) + "px";
      tooltipEl.style.top = Math.min(rect.height - 110, sy + 14) + "px";
    } else {
      tooltipEl.style.display = "none";
    }
  });

  window.addEventListener("mouseup", () => {
    if (state.panning) {
      state.panning = false;
      state.panStart = null;
      canvas.classList.remove("panning");
    }
    if (state.measuring) {
      state.measuring = false;
      canvas.classList.remove("measuring");
    }
  });

  canvas.addEventListener("wheel", (e) => {
    const ent = getActiveEntry();
    if (!ent) return;
    e.preventDefault();
    const rect = canvas.getBoundingClientRect();
    const sx = e.clientX - rect.left;
    const sy = e.clientY - rect.top;
    const factor = e.deltaY < 0 ? 1.15 : (1 / 1.15);
    const nextZoom = Math.max(0.02, Math.min(24, state.cam.zoom * factor));
    const ratio = nextZoom / state.cam.zoom;
    state.cam.x = sx - (sx - state.cam.x) * ratio;
    state.cam.y = sy - (sy - state.cam.y) * ratio;
    state.cam.zoom = nextZoom;
    updateCoordChip();
    renderCanvas();
  }, { passive: false });

  canvas.addEventListener("dblclick", () => {
    fitView();
    updateCoordChip();
    renderCanvas();
  });

  function stepMap(delta) {
    const list = getFilteredEntries();
    if (!list.length) return;
    const idx = list.findIndex((e) => e.id === state.activeId);
    const nextIdx = idx < 0 ? 0 : (idx + delta + list.length) % list.length;
    selectEntry(list[nextIdx].id);
  }

  function markActiveQa(status) {
    const ent = getActiveEntry();
    if (!ent) return;
    ent.qaStatus = (ent.qaStatus === status) ? "none" : status;
    renderDiagnosticsPanel();
    renderMapList();
    if (ent.qaStatus === "pass") showToast(T().toastMarkPass(ent.map), "ok", 1800);
    else if (ent.qaStatus === "fail") showToast(T().toastMarkFail(ent.map), "warn", 1800);
  }

  window.addEventListener("keydown", (e) => {
    if (e.target && (e.target.tagName === "INPUT" || e.target.tagName === "TEXTAREA")) return;
    if (e.code === "ArrowDown" || e.code === "KeyJ") { e.preventDefault(); stepMap(1); }
    else if (e.code === "ArrowUp" || e.code === "KeyK") { e.preventDefault(); stepMap(-1); }
    else if (e.code === "KeyD") { $("btnDoors").click(); }
    else if (e.code === "KeyL") { $("btnDoorIds").click(); }
    else if (e.code === "KeyP") { $("btnPois").click(); }
    else if (e.code === "KeyG") { $("btnGrid").click(); }
    else if (e.code === "KeyS") { $("btnSplit").click(); }
    else if (e.code === "KeyR") { $("btnReset").click(); }
    else if (e.code === "KeyY") { markActiveQa("pass"); }
    else if (e.code === "KeyN") { markActiveQa("fail"); }
    else if (e.code === "Escape") {
      state.measureStart = null; state.measureEnd = null; renderCanvas();
    } else if (/^Digit[1-9]$/.test(e.code)) {
      const idx = Number(e.code.slice(5)) - 1;
      const ent = getActiveEntry();
      if (ent && ent.meta.floors && idx < ent.meta.floors.length) {
        state.splitAll = false;
        $("btnSplit").classList.remove("active");
        state.activeFloor = idx;
        rebuildFloorBar();
        fitView();
        renderCanvas();
      }
    }
  });

  window.addEventListener("resize", () => {
    ensureCanvasSize();
    renderCanvas();
  });
  if (typeof ResizeObserver !== "undefined") {
    new ResizeObserver(() => {
      ensureCanvasSize();
      renderCanvas();
    }).observe(stageEl);
  }

  // ==========================================================================
  // Multi-File & Folder Recursive Import Engine (100% file:// & non-ASCII safe!)
  // ==========================================================================
  function readEntryRecursive(entry, prefix) {
    return new Promise((resolve) => {
      if (entry.isFile) {
        entry.file(
          (file) => resolve([{ file, relPath: (prefix ? prefix + "/" : "") + file.name }]),
          () => resolve([])
        );
      } else if (entry.isDirectory) {
        const reader = entry.createReader();
        const collected = [];
        const readBatch = () => {
          reader.readEntries(async (entries) => {
            if (!entries.length) {
              const nested = await Promise.all(
                collected.map((ch) => readEntryRecursive(ch, (prefix ? prefix + "/" : "") + entry.name))
              );
              resolve(nested.flat());
              return;
            }
            collected.push(...entries);
            readBatch();
          }, () => resolve([]));
        };
        readBatch();
      } else {
        resolve([]);
      }
    });
  }

  async function importFileItems(items) {
    if (!items.length) return;
    const t = T();
    if (!window.SWAT4ReplayPlayer || !window.SWAT4ReplayPlayer.compileScanJson) {
      showToast(t.toastEngineMissing, "err", 6000);
      return;
    }

    const dirGroups = new Map(); // dirKey -> { meta, metaName, svgs: {} }
    const errors = [];
    let skippedNonBp = 0;
    let firstAddedId = null;
    let addedCount = 0;

    for (let idx = 0; idx < items.length; idx++) {
      const it = items[idx];
      const f = it.file;
      if (!f) continue;
      const rel = it.relPath || f.webkitRelativePath || f.name;
      const lower = f.name.toLowerCase();
      if (!(lower.endsWith(".json") || lower.endsWith(".json.gz") || lower.endsWith(".svg") || lower.endsWith(".svg.gz"))) {
        skippedNonBp++;
        continue;
      }
      if (items.length > 1) {
        showToast(t.toastParsing(idx + 1, items.length, f.name), "ok", 10000);
        await new Promise((r) => setTimeout(r, 0));
      }
      const dirKey = rel.includes("/") ? rel.slice(0, rel.lastIndexOf("/")) : "__root__";
      try {
        const buf = await f.arrayBuffer();
        const txt = await decodeBytesAuto(buf, f.name);
        if (lower.endsWith(".svg") || lower.endsWith(".svg.gz") || txt.trimStart().startsWith("<svg")) {
          const cleanName = f.name.replace(/\.gz$/i, "");
          if (!dirGroups.has(dirKey)) dirGroups.set(dirKey, { meta: null, metaName: "", svgs: {} });
          const g = dirGroups.get(dirKey);
          g.svgs[cleanName] = txt;
          g.svgs[cleanName.toLowerCase()] = txt;
        } else {
          let obj = JSON.parse(txt);
          if (obj && obj.format === "swat4-lidar-scan-v1") {
            const ent = await buildEntryFromScan(obj, f.name, 0);
            obj = null;
            const id = upsertEntry(ent);
            if (firstAddedId === null) firstAddedId = id;
            addedCount++;
            renderMapList();
          } else if (obj && obj.format === "swat4-blueprint-v1") {
            if (!dirGroups.has(dirKey)) dirGroups.set(dirKey, { meta: null, metaName: "", svgs: {} });
            const g = dirGroups.get(dirKey);
            g.meta = obj;
            g.metaName = rel;
          } else {
            skippedNonBp++;
          }
        }
      } catch (err) {
        errors.push(f.name + ": " + (err && err.message ? err.message : "parse error"));
      }
    }

    for (const [dirKey, g] of dirGroups.entries()) {
      if (!g.meta) continue;
      try {
        const ent = await buildEntryFromMeta(g.meta, g.svgs, g.metaName || dirKey);
        const id = upsertEntry(ent);
        if (firstAddedId === null) firstAddedId = id;
        addedCount++;
      } catch (err) {
        errors.push((g.metaName || dirKey) + ": " + (err && err.message ? err.message : "load error"));
      }
    }

    renderMapList();
    if (addedCount > 0) {
      selectEntry(firstAddedId);
      const errNote = errors.length ? t.toastLoadedErrNote(errors.length, errors[0]) : "";
      showToast(t.toastLoaded(addedCount, errNote), errors.length ? "warn" : "ok", 4200);
    } else if (errors.length) {
      showToast(t.toastImportFail(errors[0]), "err", 6500);
    } else if (skippedNonBp > 0) {
      showToast(t.toastNoBp, "warn", 5000);
    }
  }

  function hasFilePayload(dt) {
    if (!dt) return false;
    if (dt.types && Array.from(dt.types).includes("Files")) return true;
    if (dt.items && Array.from(dt.items).some((it) => it && it.kind === "file")) return true;
    if (dt.files && dt.files.length > 0) return true;
    return false;
  }

  // Drag & Drop handlers:
  // CRITICAL: Snapshot dt.files SYNCHRONOUSLY before any await! On file:// with non-ASCII Windows paths,
  // Chromium's FileSystemFileEntry.file() throws EncodingError and clears dt.files across await boundaries.
  let dragDepth = 0;
  window.addEventListener("dragenter", (e) => {
    if (!hasFilePayload(e.dataTransfer)) return;
    e.preventDefault();
    dragDepth++;
    dropOverlayEl.classList.add("show");
  });
  window.addEventListener("dragover", (e) => {
    if (!hasFilePayload(e.dataTransfer)) return;
    e.preventDefault();
    e.dataTransfer.dropEffect = "copy";
    dropOverlayEl.classList.add("show");
  });
  window.addEventListener("dragleave", (e) => {
    dragDepth = Math.max(0, dragDepth - 1);
    if (dragDepth === 0 || e.relatedTarget == null) {
      dragDepth = 0;
      dropOverlayEl.classList.remove("show");
    }
  });
  window.addEventListener("drop", async (e) => {
    e.preventDefault();
    dragDepth = 0;
    dropOverlayEl.classList.remove("show");
    const dt = e.dataTransfer;
    if (!dt) return;

    // 1) Synchronously snapshot File objects BEFORE any async operation
    const syncFiles = dt.files ? Array.from(dt.files) : [];
    const dirEntries = [];
    const regularFileItems = [];

    if (dt.items && dt.items.length) {
      for (const item of Array.from(dt.items)) {
        if (!item || item.kind !== "file") continue;
        let entry = null;
        if (typeof item.webkitGetAsEntry === "function") {
          try { entry = item.webkitGetAsEntry(); } catch (_) { entry = null; }
        }
        if (entry && entry.isDirectory) {
          dirEntries.push(entry);
        } else if (typeof item.getAsFile === "function") {
          const f = item.getAsFile();
          if (f) regularFileItems.push({ file: f, relPath: f.webkitRelativePath || f.name });
        }
      }
    }

    // 2) Fast path for normal file drops (single or multi-file): bypass FileSystemFileEntry.file() completely!
    if (!dirEntries.length) {
      const items = regularFileItems.length
        ? regularFileItems
        : syncFiles.map((f) => ({ file: f, relPath: f.webkitRelativePath || f.name }));
      if (items.length) {
        await importFileItems(items);
      }
      return;
    }

    // 3) Mixed or folder drop: keep regular files + recursively read directories
    const nested = await Promise.all(dirEntries.map((en) => readEntryRecursive(en, "")));
    const merged = regularFileItems.concat(nested.flat());
    if (merged.length) {
      await importFileItems(merged);
      return;
    }

    // Fallback: if Chromium file:// blocked FileSystemDirectoryReader on a local folder
    const fallbackFiles = syncFiles.filter((f) => f && f.size > 0 && /\.(json|gz|svg)$/i.test(f.name));
    if (fallbackFiles.length) {
      await importFileItems(fallbackFiles.map((f) => ({ file: f, relPath: f.webkitRelativePath || f.name })));
    } else {
      showToast(T().toastFolderFileUrl, "warn", 7000);
    }
  });

  // ==========================================================================
  // Toolbar & Button Bindings
  // ==========================================================================
  function bindToggleBtn(btnId, propName) {
    const btn = $(btnId);
    btn.addEventListener("click", () => {
      state[propName] = !state[propName];
      btn.classList.toggle("active", state[propName]);
      if (propName === "splitAll") {
        rebuildFloorBar();
        fitView();
      }
      if (propName === "showPois" && !state.showPois) {
        state.hoverPoi = null;
      }
      renderCanvas();
    });
  }
  bindToggleBtn("btnDoors", "showDoors");
  bindToggleBtn("btnDoorIds", "showDoorIds");
  bindToggleBtn("btnPois", "showPois");
  bindToggleBtn("btnGrid", "showGrid");
  bindToggleBtn("btnSplit", "splitAll");

  $("btnReset").addEventListener("click", () => {
    state.measureStart = null;
    state.measureEnd = null;
    fitView();
    updateCoordChip();
    renderCanvas();
  });

  document.querySelectorAll("#btLangSwitch .bt-lang-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      const next = btn.dataset.lang === "en" ? "en" : "zh";
      state.lang = next;
      if (window.SWAT4ReplayI18N && typeof window.SWAT4ReplayI18N.setLang === "function") {
        window.SWAT4ReplayI18N.setLang(next, true);
      } else {
        try { localStorage.setItem("swat4_replay_lang", next); } catch (_) {}
      }
      applyStaticLang();
    });
  });

  const fileInput = $("fileInput");
  const folderInput = $("folderInput");
  $("btnPickFiles").addEventListener("click", () => fileInput.click());
  $("btnWelcomeFiles").addEventListener("click", () => fileInput.click());
  $("btnPickFolder").addEventListener("click", () => folderInput.click());
  $("btnWelcomeFolder").addEventListener("click", () => folderInput.click());

  fileInput.addEventListener("change", (e) => {
    const items = Array.from(e.target.files || []).map((f) => ({ file: f, relPath: f.name }));
    importFileItems(items);
    fileInput.value = "";
  });
  folderInput.addEventListener("change", (e) => {
    const items = Array.from(e.target.files || []).map((f) => ({ file: f, relPath: f.webkitRelativePath || f.name }));
    importFileItems(items);
    folderInput.value = "";
  });

  $("btnOpenReplay").addEventListener("click", () => {
    window.open("index.html", "_blank");
  });

  $("btnClearList").addEventListener("click", () => {
    state.entries = [];
    state.activeId = null;
    state.hoverDoor = null;
    state.hoverPoi = null;
    state.measureStart = null;
    state.measureEnd = null;
    tooltipEl.style.display = "none";
    welcomeEl.classList.remove("hidden");
    rebuildFloorBar();
    renderDiagnosticsPanel();
    renderMapList();
    renderCanvas();
  });

  searchEl.addEventListener("input", () => {
    state.search = searchEl.value;
    renderMapList();
  });

  document.querySelectorAll(".bt-ftab").forEach((tab) => {
    tab.addEventListener("click", () => {
      state.filter = tab.dataset.filter || "all";
      document.querySelectorAll(".bt-ftab").forEach((t) => t.classList.toggle("active", t === tab));
      renderMapList();
    });
  });

  $("btnMarkPass").addEventListener("click", () => markActiveQa("pass"));
  $("btnMarkFail").addEventListener("click", () => markActiveQa("fail"));

  $("btnCopyRescan").addEventListener("click", () => {
    const fails = state.entries.filter((e) => e.qaStatus === "fail").map((e) => e.map);
    if (!fails.length) {
      showToast(T().toastNoRescan, "warn", 2600);
      return;
    }
    const txt = fails.join("\n");
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(txt).then(
        () => showToast(T().toastCopiedRescan(fails.length), "ok", 3600),
        () => showToast(txt, "ok", 6000)
      );
    } else {
      showToast(txt, "ok", 6000);
    }
  });

  function downloadTextFile(filename, content, mime) {
    const blob = new Blob([content], { type: mime + ";charset=utf-8" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }

  $("btnDlMeta").addEventListener("click", () => {
    const ent = getActiveEntry();
    if (!ent) return;
    const cleanMeta = Object.assign({}, ent.meta, {
      doors: (ent.meta.doors || []).map((d) => {
        const c = Object.assign({}, d);
        delete c._displayId;
        return c;
      }),
    });
    downloadTextFile(ent.map + ".meta.json", JSON.stringify(cleanMeta, null, 2), "application/json");
  });

  $("btnDlSvg").addEventListener("click", () => {
    const ent = getActiveEntry();
    if (!ent) return;
    const fl = (ent.meta.floors || [])[state.activeFloor];
    if (!fl) return;
    const svg = ent.svgs[fl.svg_file] || ent.svgs[fl.svg_file.toLowerCase()];
    if (!svg) {
      showToast(T().toastNoSvgExport, "warn", 2500);
      return;
    }
    downloadTextFile(ent.map + "_" + fl.svg_file, svg, "image/svg+xml");
  });

  // Initial UI & canvas paint
  applyStaticLang();
  ensureCanvasSize();
  renderCanvas();
})();
