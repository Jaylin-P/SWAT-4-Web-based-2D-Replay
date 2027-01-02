/* ============================================================================
 * SWAT4 2D Tactical Replay — Full Bilingual i18n Engine (English / Simplified Chinese)
 * Zero dependencies, CSP script-src 'self' compliant.
 * Part of: https://github.com/Jaylin-P/SWAT-4-Web-based-2D-Replay (MIT License)
 * ============================================================================ */
(function (global) {
  "use strict";

  const STORAGE_KEY = "swat4_replay_lang";

  function detectInitialLang(preferred) {
    if (preferred === "en" || preferred === "zh") return preferred;
    try {
      const sp = new URLSearchParams(global.location ? global.location.search : "");
      const ql = (sp.get("lang") || "").trim().toLowerCase();
      if (ql === "en" || ql.startsWith("en-")) return "en";
      if (ql === "zh" || ql.startsWith("zh-")) return "zh";
    } catch (_) {}
    try {
      const saved = global.localStorage && global.localStorage.getItem(STORAGE_KEY);
      if (saved === "en" || saved === "zh") return saved;
    } catch (_) {}
    const nav = (typeof navigator !== "undefined" && (navigator.language || (navigator.languages && navigator.languages[0]))) || "";
    if (/^zh\b/i.test(nav)) return "zh";
    return "en";
  }

  let currentLang = detectInitialLang();

  function getLang() { return currentLang; }
  function isEn() { return currentLang === "en"; }

  function setLang(lang, persist) {
    const next = (lang === "zh") ? "zh" : "en";
    currentLang = next;
    if (persist !== false) {
      try { if (global.localStorage) global.localStorage.setItem(STORAGE_KEY, next); } catch (_) {}
    }
    return currentLang;
  }

  // ============================================================================
  // UI Strings Dictionary
  // ============================================================================
  const UI = {
    en: {
      appTitle: "SWAT4 2D Tactical Replay",
      betaBadge: "PUBLIC BETA",
      loading: "Loading...",
      ready: "Ready",
      selectMatchBadge: "Select a match",
      idleSelectTitle: "Select a match from the Match List to play",
      idleSelectSub: "Click \"Matches\" above to browse recorded server matches, or click \"Import Local\" / drop .replay.json(.gz) offline",
      trails: "Trails",
      trailsTitle: "Toggle unit movement trails",
      fov: "FOV Cones",
      fovTitle: "Toggle unit vision cones",
      labels: "Labels",
      labelsTitle: "Toggle unit name labels",
      splitFloors: "Split Floors",
      splitFloorsTitle: "View all floors side by side",
      resetView: "Reset View",
      theaterOn: "Fullscreen",
      theaterOff: "Exit Fullscreen",
      theaterTitle: "Toggle theater fullscreen mode (F)",
      shareLink: "Share",
      shareLinkTitle: "Copy direct link to current match & timestamp",
      shareCopied: "Replay link copied!",
      shareNoMatch: "Load an online match first to copy a shareable link",
      loadLocal: "Import Local",
      loadLocalTitle: "Open local *.replay.json(.gz) / *.scan.json(.gz) or meta.json + svg",
      matchListBtn: "Matches",
      matchListTitle: "Browse recorded server matches",
      coordHintDefault: "Click unit to inspect · Drag to pan · Scroll to zoom · Drop .replay.json(.gz) or .scan.json",
      coordHintLocked: "Camera locked (scroll to zoom · pan locked)",
      trackLockedPrefix: "🔒 Tracking",
      trackLockedDetail: (nm) => `🔒 Locked on ${nm} (panning disabled while locked)`,
      unlockTrack: "Unlock",
      untrack: "Untrack",
      track: "Track",
      trackTitle: "Lock camera centered on this unit (zoom allowed, pan locked)",
      closeTitle: "Close",
      objectivesTitle: "Mission Objectives",
      objCollapse: "▾ Hide",
      objExpand: "▸ Show",
      objHeaderTitle: "Click to collapse or expand mission objectives",
      legendTitle: "Legend",
      legendCollapse: "▾ Hide",
      legendExpand: "▸ Show",
      legendHeaderTitle: "Click to collapse or expand legend",
      dropTitle: "Drop replay or blueprint files to import",
      dropSub: "Supports *.replay.json / *.replay.json.gz / *.s4rep (100% client-side, never uploaded), plus *.scan.json or meta.json + floor_*.svg",
      rosterTitle: "Units & Status (Click to Select)",
      rosterHeaderTitle: "Click to collapse or expand unit list",
      feedTitle: "Tactical Event Feed (Click to Seek)",
      feedHeaderTitle: "Click to collapse or expand event feed",
      mobTabUnits: "Units",
      mobTabFeed: "Events",
      mobSideCollapse: "Collapse bottom panel",
      mobSideExpand: "Expand bottom panel",
      splitterTitle: "Drag to resize Units / Event Feed split (double-click to reset 50/50)",
      feedAutoManual: (sec) => `Manual · ${sec}s`,
      feedAutoManualTitle: "Auto-follow paused while browsing; resumes 10s after scrolling stops (click to jump live now)",
      play: "Play",
      pause: "Pause",
      stepBack5Title: "Rewind 5 seconds",
      stepBackTitle: "Rewind 1 second",
      stepFwdTitle: "Forward 1 second",
      stepFwd5Title: "Forward 5 seconds",
      blueprintViewerMode: "Blueprint Viewer Mode",
      replayModeDefault: "2D Replay",
      floorsCount: (n, isGrid) => `${n}F${isGrid ? " (Grid)" : ""}`,
      floorBtnTitle: (lbl, z) => `Sorted low to high: ${lbl} (Z≈${z})`,
      floorRelLabel: (idx) => idx === 0 ? "#1 (Ground/1F)" : `#${idx + 1} (${idx + 1}F)`,
      floorRelShort: (idx) => idx === 0 ? "#1 Ground/1F" : `#${idx + 1} · ${idx + 1}F`,
      floorRelBtnTitle: (lbl, idx) => idx === 0
        ? `${lbl}: Terrain-relative Ground & 1F (continuous outdoor terrain + all 1st floors)`
        : `${lbl}: Terrain-relative Floor ${idx + 1} (all buildings' ${idx + 1}F)`,
      holding: "Holding",
      civilian: "Civilian",
      notSpawned: "Not Spawned",
      catPrimary: "Primary",
      catSecondary: "Secondary",
      catArmor: "Armor",
      catTactical: "Tactical",
      givenChipTitle: "Reclaimed or passed by teammate mid-round",
      magFormat: (inMag, mag, mags, res) => `${inMag}/${mag} · ${mags}m(${res})`,
      magShort: (inMag, mag, mags) => `${inMag}/${mag}·${mags}m`,
      remFormat: (cur) => `×${cur}`,
      badgeSniper: "Sniper",
      badgeAlly: "Ally NPC",
      badgeRed: "Red",
      badgeBlue: "Blue",
      badgeLeader: "★Leader",
      badgeCase: "💼Case",
      badgeRoeTitle: "Total ROE violations this round",
      badgeBomber: "💣Vest",
      badgeGl: "💥GL",
      badgeAiSus: "AI Suspect",
      badgeHostage: "Hostage",
      badgeSus: "Suspect",
      badgeSwitchedOut: "Switched",
      badgeSwitchedOutTitle: "Player switched to the opposing team mid-round",
      badgeSpectator: "Spectator",
      stCompliant: "Compliant",
      stSurrendered: "Surrendered",
      stRescued: "Rescued",
      stArrested: "Arrested",
      stDead: "KIA",
      stIncap: "Incapacitated",
      stOverwatch: "Overwatch",
      stCrouch: "Crouch",
      stStand: "Stand",
      stRun: "Run",
      stWalk: "Walk",
      stIdle: "Idle",
      stLeanL: "Lean L",
      stLeanR: "Lean R",
      stTiltL: "Peek L",
      stTiltR: "Peek R",
      stLookL: (deg) => `Look←${deg}°`,
      stLookR: (deg) => `Look→${deg}°`,
      stFreelook: "Free Look",
      stEmtEvac: "EMT Evacuated",
      stReported: "Reported",
      stUnreported: "Unreported",
      groupBlue: (hasRed) => hasRed ? "SWAT · BLUE TEAM" : "SWAT · TEAM",
      groupRed: "SWAT · RED TEAM",
      groupSniper: "SNIPER · SIERRA",
      groupAlly: "ALLIED NPCs",
      groupSus: "SUSPECTS",
      groupAiSus: "AI SUSPECTS",
      groupHostage: "HOSTAGES",
      groupSpectator: "SPECTATORS",
      unitCount: (n) => `${n}`,
      coopEvidence: (sec, sp, dest) => `Evidence ${sec}/${sp}${dest > 0 ? ` · Lost ${dest}` : ""}`,
      coopRepWarn: (pend, done, tot) => `Unreported ${pend} (${done}/${tot})`,
      coopRepOk: (done, tot) => `✓ All Reported (${done}/${tot})`,
      coopRoe: (n) => `⚠ ROE ×${n}`,
      summaryCoopSq: (b, r, s, hs, ht) => `Blue ${b} · Red ${r} · Sus ${s} · Civ ${hs}/${ht}`,
      summaryPvpSq: (b, r, s) => `Blue ${b} · Red ${r} · Sus ${s}`,
      summaryCoop: (sw, s, hs, ht) => `SWAT ${sw} · Sus ${s} · Civ ${hs}/${ht}`,
      summaryPvp: (sw, s) => `SWAT ${sw} : ${s} Sus`,
      // Canvas floating labels
      cvClaymoreZone: "⚡ Claymore Zone",
      cvTrapZone: "⚡ Trap Zone",
      cvZoneDisabled: "✓ Zone Disabled",
      cvLaserArmed: "Laser Armed",
      cvLaserSwitch: "Laser Switch",
      cvLaserDisarmed: "✓ Laser Disarmed",
      cvEvDestroyed: "Evidence Lost",
      cvEvReclaimed: "Weapon Reclaimed",
      cvEvSecured: "✓ Evidence Secured",
      cvEvIcon: "EV",
      cvExtractIcon: "EX",
      cvVipExtract: "VIP Extraction",
      cvCaseExtract: "Case Extraction",
      cvBriefcase: "Briefcase",
      cvSniperFallback: "Sniper",
      cvVestBlast: "Vest Detonated",
      cvVestTag: "VEST",
      cvRpgTag: "RPG",
      cvGlTag: "40mm",
      cvLaunchRpg: "Fired RPG",
      cvLaunchGl: "Fired GL",
      cvCooking: (g) => `Cooking ${g}`,
      cvThrowing: (g) => `Throwing ${g}`,
      cvActionInterrupted: (lbl) => `${lbl} Interrupted`,
      cvShoutGun: "📢 DROP WEAPON",
      cvShout: "📢 SHOUT",
      cvRoePrefix: "⚠ ROE",
      cvMeleeNote: "(Melee)",
      cvReclaim: (it) => `Reclaimed ${it}`,
      cvGive: (it) => `Gave ${it}`,
      cvReceive: (it) => `Received ${it}`,
      cvSwitchToSwat: "⇄ Switched to SWAT",
      cvSwitchToSus: "⇄ Switched to Suspects",
      cvSwitchToBlue: "⇄ Switched to Blue",
      cvSwitchToRed: "⇄ Switched to Red",
      cvPlayerJoin: "⇠ Joined Server",
      cvPlayerLeave: (nm) => nm ? `⇢ ${nm} Left Server` : "⇢ Left Server",
      cvSpectatorEnter: (nm) => nm ? `👁 ${nm} Spectating` : "👁 Spectating",
      cvSurrenderBadge: "S",
      cvSurrenderPill: "Surrendered",
      cvRevolt: "⚠ Resisting!",
      cvRevoltAmbush: "⚠ Fake Surrender!",
      cvRevoltRearm: "⚠ Re-armed!",
      cvNlBeanbag: "Beanbag Stunned",
      cvNlBaton: "Baton Stunned",
      cvNlPepperBall: "Pepper-Ball",
      cvNlPepperSpray: "Pepper Sprayed",
      // Grid SVG footer
      gridSvgHint: (map) => `${map} · Coordinate Grid Mode (Drop *.scan.json to overlay real walls)`,
      // Import / Remote banners
      errNoCells: "Scan file has no walkable cells (empty cells array)",
      errNoGzip: (lbl) => `Browser lacks native DecompressionStream for gzip (${lbl}). Please update browser or decompress to .json first.`,
      msgLoadedReuse: (m) => `Loaded replay [${m}] (reusing active blueprint)`,
      msgLoadedAuto: (src, m) => `${src === "cache" ? "Matched cached" : "Auto-loaded"} [${m}] blueprint — playing`,
      msgMapMismatch: (rm, pm) => `Replay map [${rm}] differs from [${pm}]; switched to grid mode. Drop matching *.scan.json to overlay walls.`,
      msgNoBlueprint: (rm) => `No blueprint found for [${rm || "this map"}]; playing in grid mode. Drop matching *.scan.json anytime to overlay walls.`,
      errUnknownJson: "Unrecognized JSON format",
      errParseFail: "Parse failed",
      msgBpMismatch: (cm, rm) => `Notice: imported blueprint [${cm}] differs from replay map [${rm}].`,
      msgLoadedBpReplay: (m) => `Loaded [${m}] blueprint & replay`,
      msgOverlayBp: (m) => `Applied [${m}] blueprint overlay (playback position preserved)`,
      msgLoadedBpOnly: (m) => `Loaded [${m}] blueprint viewer (drop matching *.replay.json(.gz) to play)`,
      msgLoadedMeta: (m, keep) => `Loaded [${m}] blueprint${keep ? " & linked replay" : ""}`,
      errDemUnsupported: "Native SWAT4 binary .dem demos are not supported; please drop *.replay.json / *.replay.json.gz recorded by msimg32.dll.",
      errImportFailed: (e) => `Import failed: ${e}`,
      errUnrecognizedFormat: "Unrecognized file format: drop *.replay.json(.gz) / *.s4rep / *.scan.json(.gz) or meta.json + floor_*.svg",
      msgRemoteLoaded: (hasR, m) => `Loaded remote ${hasR ? "replay & blueprint" : "blueprint"} [${m}]`,
      msgRemoteFail: (e) => `Remote load failed: ${e || "Check URL"}`,
      // Match Browser (Replay Hub)
      hubTitle: "Server Match Archive",
      hubAllServers: "All Servers",
      hubAllModes: "All Modes",
      hubSearchPlaceholder: "Search map or player...",
      hubRefresh: "Refresh",
      hubLoading: "Loading recent matches...",
      hubEmpty: "No recorded matches yet. Drop a local .replay.json(.gz) file anywhere to play offline!",
      hubOffline: "Replay API offline — you can still drag & drop local .replay.json(.gz) files to play.",
      hubCount: (shown, total) => `${shown} / ${total} matches`,
      hubPlayers: (n) => `${n} units`,
      hubNowPlaying: "Playing",
      hubLocalDropCta: "Local Playback: Drag & drop .replay.json(.gz) anywhere (100% offline)",
      hubRetainNote: "Public Beta · 30-day archive",
      hubLoadMore: "Load More",
    },
    zh: {
      appTitle: "SWAT4 2D 战术回放与蓝图检视器",
      betaBadge: "公测版",
      loading: "加载中...",
      ready: "就绪",
      selectMatchBadge: "请选择战局",
      idleSelectTitle: "请从战局列表选择一场战局播放",
      idleSelectSub: "点击上方「战局列表」选择社区服录制战局，或点击「导入本地文件」/ 直接拖入 .replay.json(.gz) 离线复盘",
      trails: "轨迹尾迹",
      trailsTitle: "显示玩家移动轨迹尾迹",
      fov: "视线扇形",
      fovTitle: "显示玩家视线扇形光锥",
      labels: "单位标签",
      labelsTitle: "显示玩家名字与装备",
      splitFloors: "全层并排",
      splitFloorsTitle: "并排展示全部楼层",
      resetView: "重置视图",
      theaterOn: "全屏视图",
      theaterOff: "退出全屏",
      theaterTitle: "切换全屏剧场模式 (F)",
      shareLink: "分享链接",
      shareLinkTitle: "复制当前战局与时间点直链",
      shareCopied: "回放直链已复制！",
      shareNoMatch: "请先打开一场在线战局再复制分享链接",
      loadLocal: "导入本地文件",
      loadLocalTitle: "导入本地 *.replay.json(.gz) / *.scan.json(.gz) 或 meta.json + svg",
      matchListBtn: "战局列表",
      matchListTitle: "浏览服务器录制战局",
      coordHintDefault: "点击单位选中 · 拖拽平移 · 滚轮缩放 · 可直接拖入 .replay.json(.gz) 或 .scan.json",
      coordHintLocked: "已锁定追踪（滚轮可缩放 · 平移已锁定）",
      trackLockedPrefix: "🔒 已锁定追踪",
      trackLockedDetail: (nm) => `🔒 已锁定追踪：${nm}（视角已锁定，无法拖动平移）`,
      unlockTrack: "解除锁定",
      untrack: "取消追踪",
      track: "追踪",
      trackTitle: "锁定居中追踪（可缩放，禁止平移）",
      closeTitle: "取消选中",
      objectivesTitle: "任务目标",
      objCollapse: "▾ 收起",
      objExpand: "▸ 展开",
      objHeaderTitle: "点击折叠或展开任务目标清单",
      legendTitle: "图例说明",
      legendCollapse: "▾ 收起",
      legendExpand: "▸ 展开",
      legendHeaderTitle: "点击折叠或展开图例",
      dropTitle: "松开鼠标导入回放或蓝图文件",
      dropSub: "支持单拖 *.replay.json / *.replay.json.gz / *.s4rep（纯本地离线解析，不上传服务器），也可拖入 *.scan.json 或 meta.json + floor_*.svg",
      rosterTitle: "SWAT 与嫌犯状态（点击选中）",
      rosterHeaderTitle: "点击折叠或展开玩家列表",
      feedTitle: "战术事件流（点击跳转）",
      feedHeaderTitle: "点击折叠或展开战术事件流",
      mobTabUnits: "单位状态",
      mobTabFeed: "战术事件流",
      mobSideCollapse: "收起底栏",
      mobSideExpand: "展开底栏",
      splitterTitle: "拖拽调整单位栏与战术事件流高度比例（双击重置为 50/50）",
      feedAutoManual: (sec) => `手动浏览 · ${sec}s`,
      feedAutoManualTitle: "手动滚动已暂停自动跟随，停止滚动 10 秒后自动恢复；点击立即回到当前最新事件",
      play: "播放",
      pause: "暂停",
      stepBack5Title: "后退 5 秒",
      stepBackTitle: "后退 1 秒",
      stepFwdTitle: "前进 1 秒",
      stepFwd5Title: "前进 5 秒",
      blueprintViewerMode: "蓝图检视模式",
      replayModeDefault: "2D回放",
      floorsCount: (n, isGrid) => `${n}层${isGrid ? "(网格)" : ""}`,
      floorBtnTitle: (lbl, z) => `按高度从低到高排序：${lbl}（Z≈${z}）`,
      floorRelLabel: (idx) => idx === 0 ? "#1 (地面/1F)" : `#${idx + 1} (${idx + 1}F)`,
      floorRelShort: (idx) => idx === 0 ? "#1 地面/1F" : `#${idx + 1} · ${idx + 1}F`,
      floorRelBtnTitle: (lbl, idx) => idx === 0
        ? `${lbl}：地形相对分层 — 室外地面与全部建筑 1F`
        : `${lbl}：地形相对分层 — 全部建筑 ${idx + 1}F`,
      holding: "手持",
      civilian: "平民",
      notSpawned: "未入场",
      catPrimary: "主武器",
      catSecondary: "副武器",
      catArmor: "护甲",
      catTactical: "战术装备",
      givenChipTitle: "局内回收/队友转交装备",
      magFormat: (inMag, mag, mags, res) => `${inMag}/${mag} · ${mags}匣(${res})`,
      magShort: (inMag, mag, mags) => `${inMag}/${mag}·${mags}匣`,
      remFormat: (cur) => `余${cur}`,
      badgeSniper: "狙击手",
      badgeAlly: "友方NPC",
      badgeRed: "红队",
      badgeBlue: "蓝队",
      badgeLeader: "★队长",
      badgeCase: "💼持包",
      badgeRoeTitle: "本局累计违反ROE次数",
      badgeBomber: "💣自爆背心",
      badgeGl: "💥榴弹",
      badgeAiSus: "AI嫌犯",
      badgeHostage: "人质",
      badgeSus: "嫌犯",
      badgeSwitchedOut: "已换边",
      badgeSwitchedOutTitle: "该玩家已在回合内切换至另一阵营",
      badgeSpectator: "观察者",
      stCompliant: "顺从",
      stSurrendered: "投降",
      stRescued: "已解救",
      stArrested: "已被逮捕",
      stDead: "阵亡",
      stIncap: "重伤倒地",
      stOverwatch: "高点监视",
      stCrouch: "蹲伏",
      stStand: "站立",
      stRun: "跑步",
      stWalk: "行走",
      stIdle: "静止",
      stLeanL: "左侧身",
      stLeanR: "右侧身",
      stTiltL: "左侧头",
      stTiltR: "右侧头",
      stLookL: (deg) => `转头←${deg}°`,
      stLookR: (deg) => `转头→${deg}°`,
      stFreelook: "自由转头",
      stEmtEvac: "EMT已转运",
      stReported: "已汇报",
      stUnreported: "未汇报",
      groupBlue: (hasRed) => hasRed ? "SWAT 蓝队 · BLUE TEAM" : "SWAT 干员 · TEAM",
      groupRed: "SWAT 红队 · RED TEAM",
      groupSniper: "狙击支援 · SIERRA",
      groupAlly: "友方支援 · ALLIES",
      groupSus: "嫌犯 · SUSPECTS",
      groupAiSus: "AI 嫌犯",
      groupHostage: "人质 · HOSTAGES",
      groupSpectator: "观察者 · SPECTATORS",
      unitCount: (n) => `${n} 人`,
      coopEvidence: (sec, sp, dest) => `证物 ${sec}/${sp}${dest > 0 ? ` · 损毁${dest}` : ""}`,
      coopRepWarn: (pend, done, tot) => `未汇报 ${pend}（已汇报 ${done}/${tot}）`,
      coopRepOk: (done, tot) => `✓ 已全部汇报 (${done}/${tot})`,
      coopRoe: (n) => `⚠ 违反ROE ×${n}`,
      summaryCoopSq: (b, r, s, hs, ht) => `蓝${b} · 红${r} · 嫌犯${s} · 人质${hs}/${ht}`,
      summaryPvpSq: (b, r, s) => `蓝队 ${b} · 红队 ${r} · 嫌犯 ${s}`,
      summaryCoop: (sw, s, hs, ht) => `SWAT ${sw} · 嫌犯 ${s} · 人质 ${hs}/${ht}`,
      summaryPvp: (sw, s) => `SWAT ${sw} : ${s} 嫌犯`,
      // Canvas floating labels
      cvClaymoreZone: "⚡ 阔剑触发区",
      cvTrapZone: "⚡ 陷阱触发区",
      cvZoneDisabled: "✓ 触发区已失效",
      cvLaserArmed: "激光未解除",
      cvLaserSwitch: "激光开关",
      cvLaserDisarmed: "✓ 激光已解除",
      cvEvDestroyed: "证物被毁",
      cvEvReclaimed: "拾回武器",
      cvEvSecured: "✓ 已收证物",
      cvEvIcon: "证",
      cvExtractIcon: "撤",
      cvVipExtract: "VIP撤离点",
      cvCaseExtract: "抢劫撤离点",
      cvBriefcase: "公文包",
      cvSniperFallback: "狙击",
      cvVestBlast: "引爆自爆背心",
      cvVestTag: "自爆",
      cvRpgTag: "RPG",
      cvGlTag: "40mm",
      cvLaunchRpg: "发射RPG",
      cvLaunchGl: "发射榴弹",
      cvCooking: (g) => `准备投掷${g}`,
      cvThrowing: (g) => `投掷${g}`,
      cvActionInterrupted: (lbl) => `${lbl}中断`,
      cvShoutGun: "📢 缴械喊话",
      cvShout: "📢 喊话",
      cvRoePrefix: "⚠ 违反ROE",
      cvMeleeNote: "(近战)",
      cvReclaim: (it) => `回收${it}`,
      cvGive: (it) => `给予${it}`,
      cvReceive: (it) => `收到${it}`,
      cvSwitchToSwat: "⇄ 切换至SWAT",
      cvSwitchToSus: "⇄ 切换至嫌犯",
      cvSwitchToBlue: "⇄ 切换至蓝队",
      cvSwitchToRed: "⇄ 切换至红队",
      cvPlayerJoin: "⇠ 加入服务器",
      cvPlayerLeave: (nm) => nm ? `⇢ ${nm} 离开服务器` : "⇢ 离开服务器",
      cvSpectatorEnter: (nm) => nm ? `👁 ${nm} 进入观察者` : "👁 进入观察者",
      cvSurrenderBadge: "降",
      cvSurrenderPill: "已投降",
      cvRevolt: "⚠ 起立反抗",
      cvRevoltAmbush: "⚠ 假投降反击",
      cvRevoltRearm: "⚠ 拾枪反抗",
      cvNlBeanbag: "豆袋受控",
      cvNlBaton: "橡胶弹受控",
      cvNlPepperBall: "胡椒弹受控",
      cvNlPepperSpray: "胡椒喷雾受控",
      // Grid SVG footer
      gridSvgHint: (map) => `${map} · 坐标网格模式（拖入对应 *.scan.json 可随时叠加真实墙体）`,
      // Import / Remote banners
      errNoCells: "扫描文件没有可行走格子 (cells 为空)",
      errNoGzip: (lbl) => `当前浏览器不支持原生 gzip 解压，无法读取 ${lbl}（请升级浏览器或先解压为 .json）`,
      msgLoadedReuse: (m) => `已载入回放 [${m}]（复用当前蓝图底板）`,
      msgLoadedAuto: (src, m) => `${src === "cache" ? "已从缓存匹配" : "已自动从地图库加载"} [${m}] 蓝图底板并开始播放`,
      msgMapMismatch: (rm, pm) => `回放地图 [${rm}] 与当前底板 [${pm}] 不匹配，已切换至坐标网格模式；拖入对应 *.scan.json 可叠加真实墙体`,
      msgNoBlueprint: (rm) => `未找到 [${rm || "该地图"}] 蓝图底板，已启用坐标网格模式播放；拖入对应 *.scan.json 可随时叠加真实墙体`,
      errUnknownJson: "未识别的 JSON 格式",
      errParseFail: "解析失败",
      msgBpMismatch: (cm, rm) => `提示：导入的蓝图 [${cm}] 与回放 [${rm}] 地图名不一致，请确认是否同一张地图`,
      msgLoadedBpReplay: (m) => `已加载 [${m}] 蓝图与回放`,
      msgOverlayBp: (m) => `已为当前回放叠加 [${m}] 真实蓝图底板（播放进度已保留）`,
      msgLoadedBpOnly: (m) => `已加载 [${m}] 蓝图检视（拖入对应 *.replay.json(.gz) 即可回放）`,
      msgLoadedMeta: (m, keep) => `已加载 [${m}] 蓝图底板${keep ? "并关联回放" : ""}`,
      errDemUnsupported: "不支持 SWAT4 原生二进制 .dem 录像；请拖入本录播插件 (msimg32.dll) 输出的 *.replay.json / *.replay.json.gz 文件",
      errImportFailed: (e) => `导入失败：${e}`,
      errUnrecognizedFormat: "未能识别文件格式：请拖入 *.replay.json(.gz) / *.s4rep / *.scan.json(.gz) 或 meta.json + floor_*.svg",
      msgRemoteLoaded: (hasR, m) => `已加载远程${hasR ? "回放与蓝图" : "蓝图"} [${m}]`,
      msgRemoteFail: (e) => `远程加载失败：${e || "请检查文件地址"}`,
      // Match Browser (Replay Hub)
      hubTitle: "社区服战局回放库",
      hubAllServers: "全部服务器",
      hubAllModes: "全部模式",
      hubSearchPlaceholder: "搜索地图或玩家名...",
      hubRefresh: "刷新",
      hubLoading: "正在加载近期战局...",
      hubEmpty: "暂无在线录制战局，可直接将本地 .replay.json(.gz) 拖入播放！",
      hubOffline: "在线回放接口暂不可用，仍可直接拖入本地 .replay.json(.gz) 离线播放。",
      hubCount: (shown, total) => `共 ${shown} / ${total} 场`,
      hubPlayers: (n) => `${n} 单位`,
      hubNowPlaying: "播放中",
      hubLocalDropCta: "本地离线播放：直接拖入 .replay.json(.gz) 文件即可观看（不上传服务器）",
      hubRetainNote: "公测中 · 战局保留 30 天",
      hubLoadMore: "加载更多",
    },
  };

  function t(key) {
    const table = UI[currentLang] || UI.en;
    const val = (key in table) ? table[key] : UI.en[key];
    if (typeof val === "function") {
      return val.apply(null, Array.prototype.slice.call(arguments, 1));
    }
    return val !== undefined ? val : key;
  }

  // ============================================================================
  // 67-Item Bilingual Legend Catalog (Exact SVG icons preserved 1:1)
  // ============================================================================
  const LEGEND_CATS = [
    { key: "units", zh: "单位与状态", en: "Units & Status" },
    { key: "arch", zh: "建筑与门", en: "Walls & Doors" },
    { key: "devices", zh: "装置与目标", en: "Devices & Goals" },
    { key: "gadgets", zh: "道具与爆炸", en: "Gadgets & Blasts" },
    { key: "weapons", zh: "武器与近战", en: "Weapons & Melee" },
  ];

  // Labels paired strictly in the exact DOM order of the 71 SVG legend items
  const LEGEND_LABELS_EN = [
    // Units & Status (25)
    "SWAT (Blue)", "SWAT (Red)", "Sniper (Sierra)", "Allied NPC", "Squad Leader",
    "VIP", "Suspect", "High-Threat (Vest/RPG/GL)", "Hostage", "Suspect Surrendered", "Hostage Compliant", "Arrested/Rescued",
    "KIA", "Incapacitated", "Unreported (incl. Downed)", "Reported", "EMT Evacuated",
    "Lean (Blue) / Peek (Purple)", "Free Look", "Officer Shout", "ROE Violation", "Reclaim / Share Gear", "Team Switch", "Join / Leave Server", "Spectator",
    // Walls & Doors (11)
    "Solid Wall", "Low / Glass Cover", "Stairs / Steps", "Closed Door", "Locked Door",
    "Open / Partial Door", "Breached (Usable)", "Breached (Fixed)", "Door Detached",
    "Electric Door / Gate", "Moving Bridge / Lift",
    // Devices & Goals (15)
    "Door Wedge", "C2 Charge", "Door/Scene Trap", "Frame-Mounted Trap", "Disarmed / Secured",
    "Triggered / Lost", "Explosive Prop", "Unsecured Evidence", "Briefcase", "Extract Zone (VIP/S&G)",
    "Bomb Objective", "Laser Security & Switch", "Claymore Trigger Zone", "Interact Ring (Lock/C2/Wedge/Cuff)", "Heal / Disarm Ring",
    // Gadgets & Blasts (12)
    "Flash / 9-Bang", "CS Gas", "Smoke", "Stinger", "C2 Blast Cone",
    "Suicide Vest Blast", "RPG / Frag / Trap / Prop Blast", "Pepper Spray / Pepper-Ball Cloud",
    "Alarm Wave", "Beanbag / Baton Stun", "Pepper Stun", "Lightstick",
    // Weapons & Melee (8)
    "Gunfire Tracer", "Penetration Shot", "Ricochet", "Sniper Shot",
    "GL / Baton / RPG Arc", "Taser", "Melee Taser", "Melee Strike",
  ];

  const LEGEND_LABELS_ZH = [
    // 单位与状态 (25)
    "SWAT(蓝队)", "SWAT(红队)", "狙击手(Sierra)", "友方NPC", "小队队长",
    "VIP", "嫌犯", "高危嫌犯(自爆/RPG/榴弹)", "人质", "嫌犯投降", "人质顺从", "被捕/解救",
    "阵亡", "重伤倒地", "未汇报(含倒地队友)", "已汇报", "EMT转运",
    "侧身(蓝)/侧头(紫)探出", "自由转头", "警员喊话", "违反ROE", "回收/给予/收到装备", "切换阵营", "加入/离场", "观察者",
    // 建筑与门 (11)
    "实墙", "低矮/透视掩体", "楼梯/台阶", "关闭门", "上锁门",
    "打开/半开门(含开向与角度)", "破损门(可开关)", "破损门(不可互动)", "门板损毁",
    "电动门/卷闸门", "移动桥/升降台",
    // 装置与目标 (15)
    "门楔", "C2炸药", "门板/场景陷阱(爆/A警/F闪/C阔/N核)", "门框固定陷阱", "已拆陷阱/拆弹/已收证物",
    "已引爆/损毁(陷阱/易爆/证物)", "易爆物品", "未收证物", "公文包", "撤离点(VIP绿/抢劫金)",
    "炸弹目标", "激光安保(红未解/绿已解)与开关", "阔剑触发区", "交互进度环(撬锁/C2/门楔/逮捕)", "治疗/拆陷阱/拆弹进度环",
    // 道具与爆炸 (12)
    "闪光/九连闪", "催泪瓦斯", "烟雾弹", "震撼弹", "C2破门范围(致伤/震晕)",
    "自爆背心引爆", "RPG/破片/陷阱/易爆", "胡椒喷雾(扇)/胡椒球持续气雾",
    "警报触发波", "豆袋/橡胶弹受控", "胡椒喷雾/胡椒弹受控", "荧光棒",
    // 武器与近战 (8)
    "枪械弹道", "穿射弹道", "跳弹反弹", "狙击弹道",
    "榴弹/三联弹/RPG发射弹道", "电击枪", "近战电击", "近战攻击",
  ];

  // ============================================================================
  // CN -> EN Game Data Display Normalizer (makes CN-server replays readable in EN)
  // ============================================================================
  const CN_TO_EN_EXACT = {
    "蓝色一号警官": "Blue Officer 1",
    "蓝色二号警官": "Blue Officer 2",
    "蓝队一号警员": "Blue Officer 1",
    "蓝队二号警员": "Blue Officer 2",
    "红色一号警官": "Red Officer 1",
    "红色二号警官": "Red Officer 2",
    "红队一号警员": "Red Officer 1",
    "红队二号警员": "Red Officer 2",
    "低致命性霰弹枪": "Less Lethal Shotgun",
    "40 毫米榴弹发射器": "40mm Grenade Launcher",
    "40毫米榴弹发射器": "40mm Grenade Launcher",
    "眼镜蛇电击枪": "Cobra Stun Gun",
    "泰瑟电击枪": "Taser Stun Gun",
    "辣椒球枪": "Pepper-ball Gun",
    "辣椒球": "Pepper-ball",
    "胡椒球枪": "Pepper-ball Gun",
    "辣椒喷雾": "Pepper Spray",
    "胡椒喷雾": "Pepper Spray",
    "豆袋弹": "Beanbag",
    "三联橡胶弹": "Triple-Baton",
    "警棍弹": "Triple-Baton",
    "电击弹匣": "Taser Cartridge",
    "闪光弹": "Flashbang",
    "九连闪光弹": "9-Bang",
    "九连闪": "9-Bang",
    "催泪弹": "CS Gas",
    "催泪瓦斯": "CS Gas",
    "刺痛弹": "Stinger",
    "震撼弹": "Stinger",
    "震撼手雷": "Stinger",
    "震撼手雷包": "Stinger Pack",
    "烟雾弹": "Smoke Grenade",
    "破片手雷": "Frag Grenade",
    "门楔": "Door Wedge",
    "门楔包": "Door Wedge",
    "阻门器": "Door Wedge",
    "窥视镜": "Optiwand",
    "窥镜": "Optiwand",
    "荧光棒": "Lightstick",
    "止血带": "Tourniquet",
    "绷带": "Bandage",
    "医疗包": "Medkit",
    "弹药袋": "Ammo Pouch",
    "破门霰弹枪": "Breaching Shotgun",
    "9 毫米手枪": "9mm Handgun",
    "9毫米手枪": "9mm Handgun",
    "马克 19 半自动手枪": "Mark 19 Pistol",
    "马克19半自动手枪": "Mark 19 Pistol",
    "雷明顿 700 狙击步枪": "Remington 700 Sniper",
    "蝎式冲锋手枪": "Skorpion SMG",
    ".45 冲锋枪": ".45 SMG",
    "猎豹 N9": "Cobra N9",
  };

  const CN_TO_EN_FRAGMENTS = [
    ["重型护甲", "Heavy Armor"],
    ["轻型护甲", "Light Armor"],
    ["无护甲", "No Armor"],
    ["防弹衣", "Body Armor"],
    ["头盔", "Helmet"],
    ["防毒面具", "Gas Mask"],
    ["夜视仪", "NVG"],
    ["防闪护目镜", "Goggles"],
    ["重型(陶瓷板)", "Heavy (Ceramic)"],
    ["重型(凯夫拉)", "Heavy (Kevlar)"],
    ["重型", "Heavy"],
    ["轻型", "Light"],
    ["陶瓷板", "Ceramic"],
    ["凯夫拉", "Kevlar"],
    ["领队", "Leader"],
    ["蓝队", "Blue"],
    ["红队", "Red"],
    ["低致命性霰弹枪", "Less Lethal Shotgun"],
    ["40 毫米榴弹发射器", "40mm Grenade Launcher"],
    ["40毫米榴弹发射器", "40mm Grenade Launcher"],
    ["眼镜蛇电击枪", "Cobra Stun Gun"],
    ["泰瑟电击枪", "Taser"],
    ["辣椒球枪", "Pepper-ball Gun"],
    ["辣椒球", "Pepper-ball"],
    ["辣椒喷雾", "Pepper Spray"],
    ["胡椒喷雾", "Pepper Spray"],
    ["豆袋弹", "Beanbag"],
    ["三联橡胶弹", "Triple-Baton"],
    ["警棍弹", "Triple-Baton"],
    ["电击弹匣", "Taser Cartridge"],
    ["电击弹", "Taser Shell"],
    ["闪光弹", "Flashbang"],
    ["九连闪", "9-Bang"],
    ["催泪瓦斯", "CS Gas"],
    ["催泪弹", "CS Gas"],
    ["震撼手雷包", "Stinger Pack"],
    ["震撼手雷", "Stinger"],
    ["震撼弹", "Stinger"],
    ["刺痛弹", "Stinger"],
    ["烟雾弹", "Smoke"],
    ["破片手雷", "Frag"],
    ["门楔包", "Door Wedge"],
    ["门楔", "Door Wedge"],
    ["荧光棒", "Lightstick"],
    ["止血带", "Tourniquet"],
    ["弹药袋", "Ammo Pouch"],
    ["窥视镜", "Optiwand"],
    ["窥镜", "Optiwand"],
    ["医疗包", "Medkit"],
    ["绷带", "Bandage"],
    ["半自动手枪", "Pistol"],
    ["狙击步枪", "Sniper Rifle"],
    ["冲锋手枪", "Machine Pistol"],
    ["冲锋枪", "SMG"],
    ["霰弹枪", "Shotgun"],
    ["突击步枪", "Rifle"],
    ["手枪", "Handgun"],
    ["毫米", "mm"],
    ["蓝色一号警官", "Blue Officer 1"],
    ["蓝色二号警官", "Blue Officer 2"],
    ["蓝队一号警员", "Blue Officer 1"],
    ["蓝队二号警员", "Blue Officer 2"],
    ["红色一号警官", "Red Officer 1"],
    ["红色二号警官", "Red Officer 2"],
    ["红队一号警员", "Red Officer 1"],
    ["红队二号警员", "Red Officer 2"],
  ];

  function localizeGameText(raw) {
    if (!raw) return "";
    const s = String(raw).replace(/\u00a0/g, " ").trim();
    if (!isEn() || !/[\u4e00-\u9fff]/.test(s)) return s;
    if (CN_TO_EN_EXACT[s]) return CN_TO_EN_EXACT[s];
    let out = s;
    for (let i = 0; i < CN_TO_EN_FRAGMENTS.length; i++) {
      const [cn, en] = CN_TO_EN_FRAGMENTS[i];
      if (out.includes(cn)) out = out.split(cn).join(en);
    }
    return out.replace(/\s{2,}/g, " ").trim();
  }

  // ============================================================================
  // Domain Label Helpers (Gadgets, Transfers, ROE, Actions, Stun, Events)
  // ============================================================================
  const GADGET_MAP = {
    en: {
      flash: "Flashbang", ninebang: "9-Bang", gas: "CS Gas", smoke: "Smoke",
      frag: "Frag Grenade", gl_frag: "40mm HE", rpg: "RPG Rocket", suicide_vest: "Suicide Vest",
      sting: "Stinger", pepper_spray: "Pepper Spray", pepper_ball: "Pepper-Ball",
      taser: "Taser", melee: "Melee", melee_taser: "Melee Taser",
      sniper: "Sniper Rifle", c2: "C2 Charge", wedge: "Door Wedge",
      breach: "Breaching Shotgun", ram: "Battering Ram", gl: "Grenade Launcher", baton: "Triple-Baton",
      lightstick: "Lightstick", ied: "IED Trap", claymore: "Claymore Trap",
      nuke: "Nuke Trap", alarm: "Alarm Trap", bomb: "Bomb",
      explosive: "Explosive Trap", gascan: "Explosive Prop", barrel: "Explosive Prop",
      prop_explosive: "Explosive Prop", zone: "Claymore Zone", laser: "Laser Security",
    },
    zh: {
      flash: "闪光弹", ninebang: "九连闪光弹", gas: "催泪瓦斯", smoke: "烟雾弹",
      frag: "破片手雷", gl_frag: "40mm榴弹", rpg: "RPG火箭弹", suicide_vest: "自爆背心",
      sting: "震撼弹", pepper_spray: "胡椒喷雾", pepper_ball: "胡椒球",
      taser: "电击枪", melee: "近战攻击", melee_taser: "近战电击",
      sniper: "狙击步枪", c2: "C2 炸药", wedge: "门楔",
      breach: "破门霰弹", ram: "撞门锤", gl: "榴弹发射器", baton: "三联橡胶弹",
      lightstick: "荧光棒", ied: "IED 陷阱", claymore: "阔剑陷阱",
      nuke: "核弹陷阱", alarm: "警报陷阱", bomb: "炸弹",
      explosive: "爆炸陷阱", gascan: "易爆物品", barrel: "易爆物品",
      prop_explosive: "易爆物品", zone: "阔剑触发区", laser: "激光安保",
    },
  };

  function gadgetLabel(g) {
    const m = GADGET_MAP[currentLang] || GADGET_MAP.en;
    return m[g] || g || (isEn() ? "Gadget" : "道具");
  }

  function trapGadgetLabel(g) {
    if (g === "flash") return isEn() ? "Flash Trap" : "闪光陷阱";
    if (g === "frag") return isEn() ? "Frag Grenade Trap" : "破片手雷陷阱";
    return gadgetLabel(g);
  }

  function transferItemLabel(weapon, gadget) {
    const raw = String(weapon || "").replace(/\s*[\(\[].*$/, "").trim();
    const g = String(gadget || "").toLowerCase();
    const low = raw.toLowerCase();
    if (isEn()) {
      if (g === "wedge" || low.includes("wedge") || raw.includes("门楔")) return "Wedge";
      if (g === "c2" || low.includes("c2") || low.includes("breachcharge")) return "C2";
      if (g === "flash" || low.includes("flash") || low.includes("9bang") || low.includes("ninebang") || raw.includes("闪光")) {
        return (low.includes("9") || low.includes("nine") || raw.includes("九连")) ? "9-Bang" : "Flashbang";
      }
      if (g === "gas" || low.includes("gas") || low.includes("tear") || raw.includes("催泪") || raw.includes("瓦斯")) return "CS Gas";
      if (g === "sting" || low.includes("sting") || raw.includes("震撼") || raw.includes("刺痛")) return "Stinger";
      if (g === "pepper" || g === "pepper_spray" || low.includes("pepper") || raw.includes("喷雾")) return "Pepper Spray";
      if (g === "smoke" || low.includes("smoke") || raw.includes("烟雾")) return "Smoke";
      if (g === "frag" || low.includes("frag") || low.includes("m67") || raw.includes("破片")) return "Frag";
      if (g === "lightstick" || low.includes("lightstick") || low.includes("chemlight") || raw.includes("荧光棒")) return "Lightstick";
      if (g === "optiwand" || low.includes("optiwand") || raw.includes("窥")) return "Optiwand";
      if (g === "medkit" || low.includes("tourniquet") || low.includes("bandage") || low.includes("med") || raw.includes("止血") || raw.includes("绷带") || raw.includes("医疗")) {
        if (low.includes("tourniquet") || raw.includes("止血")) return "Tourniquet";
        if (low.includes("bandage") || low.includes("dress") || raw.includes("绷带")) return "Bandage";
        return "Medkit";
      }
      const loc = localizeGameText(raw);
      return loc || (g ? gadgetLabel(g) : "Gear");
    }
    if (/[\u4e00-\u9fff]/.test(raw)) return raw;
    if (g === "wedge" || low.includes("wedge")) return "门楔";
    if (g === "c2" || low.includes("c2") || low.includes("breachcharge")) return "C2";
    if (g === "flash" || low.includes("flash") || low.includes("9bang") || low.includes("ninebang")) {
      return (low.includes("9") || low.includes("nine")) ? "九连闪" : "闪光弹";
    }
    if (g === "gas" || low.includes("gas") || low.includes("tear")) return "催泪瓦斯";
    if (g === "sting" || low.includes("sting")) return "震撼弹";
    if (g === "pepper" || g === "pepper_spray" || low.includes("pepper")) return "胡椒喷雾";
    if (g === "smoke" || low.includes("smoke")) return "烟雾弹";
    if (g === "frag" || low.includes("frag") || low.includes("m67")) return "破片手雷";
    if (g === "lightstick" || low.includes("lightstick") || low.includes("chemlight")) return "荧光棒";
    if (g === "optiwand" || low.includes("optiwand")) return "窥视镜";
    if (g === "medkit" || low.includes("tourniquet") || low.includes("bandage") || low.includes("med") || low.includes("dress")) {
      if (low.includes("tourniquet")) return "止血带";
      if (low.includes("bandage") || low.includes("dress")) return "绷带";
      return "医疗包";
    }
    return raw || (g ? gadgetLabel(g) : "装备");
  }

  const ROE_REASON = {
    en: {
      udf: "Unauthorized Deadly Force", uof: "Unauthorized Use of Force",
      hk: "Civilian Killed", hi: "Civilian Incapacitated", hj: "Civilian Injured",
      oi: "Officer Down (FF)", oj: "Friendly Fire", ot: "Tased Teammate",
      ot_h: "Tased Civilian", fa: "Forced Arrest Violation",
    },
    zh: {
      udf: "非法使用致命武力", uof: "非法使用武力",
      hk: "杀害人质", hi: "重伤人质", hj: "伤害人质",
      oi: "击倒队友", oj: "误伤队友", ot: "电击队友",
      ot_h: "电击人质", fa: "强行逮捕违规",
    },
  };

  const ROE_SHORT = {
    en: {
      udf: "Deadly Force", uof: "Use of Force", hk: "Civ Killed", hi: "Civ Down",
      hj: "Civ Hit", oi: "Team Down", oj: "Friendly Fire", ot: "Team Tased",
      ot_h: "Civ Tased", fa: "Forced Arrest",
    },
    zh: {
      udf: "致命武力", uof: "非法武力", hk: "杀害人质", hi: "重伤人质",
      hj: "伤害人质", oi: "击倒队友", oj: "误伤队友", ot: "电击队友",
      ot_h: "电击人质", fa: "强行逮捕",
    },
  };

  function roeReason(code) {
    const m = ROE_REASON[currentLang] || ROE_REASON.en;
    return m[code] || (isEn() ? "ROE Violation" : "违反交战规则");
  }

  function roeShortTag(code) {
    const m = ROE_SHORT[currentLang] || ROE_SHORT.en;
    return m[code] || "";
  }

  function actionStyle(kind) {
    const enMap = {
      lockpick: { label: "Lockpick", color: "#38bdf8" },
      c2_plant: { label: "Plant C2", color: "#ff5a5f" },
      c2_disarm: { label: "Disarm C2", color: "#3ddc84" },
      wedge_place: { label: "Wedge", color: "#ffd43b" },
      wedge_remove: { label: "Unwedge", color: "#ffe066" },
      cuff: { label: "Restrain", color: "#60a5fa" },
      bomb_defuse: { label: "Defuse", color: "#3ddc84" },
      trap_disarm: { label: "Disarm", color: "#3ddc84" },
      toolkit: { label: "Toolkit", color: "#38bdf8" },
      heal_self: { label: "Heal Self", color: "#3ddc84" },
      heal_other: { label: "Heal Ally", color: "#2dd4bf" },
      heal: { label: "Heal", color: "#3ddc84" },
    };
    const zhMap = {
      lockpick: { label: "撬锁", color: "#38bdf8" },
      c2_plant: { label: "安放C2", color: "#ff5a5f" },
      c2_disarm: { label: "拆C2", color: "#3ddc84" },
      wedge_place: { label: "放门楔", color: "#ffd43b" },
      wedge_remove: { label: "拆门楔", color: "#ffe066" },
      cuff: { label: "逮捕", color: "#60a5fa" },
      bomb_defuse: { label: "拆弹", color: "#3ddc84" },
      trap_disarm: { label: "拆除陷阱", color: "#3ddc84" },
      toolkit: { label: "工具钳", color: "#38bdf8" },
      heal_self: { label: "治疗自己", color: "#3ddc84" },
      heal_other: { label: "治疗他人", color: "#2dd4bf" },
      heal: { label: "治疗", color: "#3ddc84" },
    };
    const m = isEn() ? enMap : zhMap;
    return m[kind] || { label: isEn() ? "Interact" : "交互", color: "#a5b4fc" };
  }

  function stunLabel(mask) {
    if (!mask) return "";
    const parts = [];
    if (isEn()) {
      if (mask & 128) parts.push("⚡Melee Tased");
      else if (mask & 16) parts.push("⚡Tased");
      if (mask & 64) parts.push("🥊Melee Hit");
      if (mask & 256) parts.push("🫘Beanbag");
      if (mask & 512) parts.push("🟣Baton");
      if (mask & 1024) parts.push("🟠Pepper-Ball");
      if (mask & 4) parts.push("🌶Peppered");
      if (mask & 1) parts.push("☀Flashed");
      if (mask & 8) parts.push("💥Stung");
      if (mask & 2) parts.push("☁Gassed");
      if (mask & 32) parts.push("C2 Stun");
    } else {
      if (mask & 128) parts.push("⚡近战电击");
      else if (mask & 16) parts.push("⚡电击");
      if (mask & 64) parts.push("🥊近战受击");
      if (mask & 256) parts.push("🫘豆袋受控");
      if (mask & 512) parts.push("🟣橡胶弹受控");
      if (mask & 1024) parts.push("🟠胡椒弹受控");
      if (mask & 4) parts.push("🌶胡椒喷雾");
      if (mask & 1) parts.push("☀致盲");
      if (mask & 8) parts.push("💥震撼");
      if (mask & 2) parts.push("☁催泪");
      if (mask & 32) parts.push("C2震晕");
    }
    return parts.slice(0, 2).join("·");
  }

  function describeEvent(ev, ctx) {
    const tType = ev.type;
    const a = localizeGameText(ctx.getPlayerName(ev.actor));
    const tgt = localizeGameText(ctx.getPlayerName(ev.target));
    const wep = localizeGameText(ev.weapon || "");
    const en = isEn();

    if (tType === "death") {
      return en
        ? { cls: "kill", tag: "KIA", color: "#ff5a5f", text: a ? `${a} eliminated ${tgt}${wep ? ` (${wep})` : ""}` : `${tgt} eliminated` }
        : { cls: "kill", tag: "击倒/阵亡", color: "#ff5a5f", text: a ? `${a} 击杀 ${tgt}${wep ? ` (${wep})` : ""}` : `${tgt} 阵亡` };
    }
    if (tType === "incap") {
      return en
        ? { cls: "kill", tag: "Incap", color: "#ff9966", text: a ? `${a} incapacitated ${tgt}${wep ? ` (${wep})` : ""}` : `${tgt} incapacitated` }
        : { cls: "kill", tag: "重伤", color: "#ff9966", text: a ? `${a} 击倒 ${tgt}${wep ? ` (${wep})` : ""}` : `${tgt} 重伤倒地` };
    }
    if (tType === "arrest") {
      return en
        ? { cls: "arrest", tag: "Arrest", color: "#f5b041", text: a ? `${a} restrained ${tgt}` : `${tgt} restrained / secured` }
        : { cls: "arrest", tag: "逮捕", color: "#f5b041", text: a ? `${a} 逮捕了 ${tgt}` : `${tgt} 已被控制/逮捕` };
    }
    if (tType === "surrender") {
      const isHost = (ev.gadget === "hostage");
      if (isHost) {
        return en
          ? { cls: "surrender", tag: "Compliant", color: "#34d399", noTimelineMark: true, text: `${a || "Hostage"} complied` }
          : { cls: "surrender", tag: "顺从", color: "#34d399", noTimelineMark: true, text: `${a || "人质"} 跪地顺从` };
      }
      return en
        ? { cls: "surrender", tag: "Surrender", color: "#facc15", noTimelineMark: true, text: `${a || "Suspect"} surrendered` }
        : { cls: "surrender", tag: "投降", color: "#facc15", noTimelineMark: true, text: `${a || "嫌犯"} 跪地投降` };
    }
    if (tType === "revolt") {
      if (ev.gadget === "ambush") {
        return en
          ? { cls: "revolt", tag: "Fake Surrender", color: "#ff3b5c", text: `${a || "Suspect"} faked surrender & drew ${wep || "backup weapon"}!` }
          : { cls: "revolt", tag: "假投降反击", color: "#ff3b5c", text: `${a || "嫌犯"} 假投降并拔出${wep ? ` ${wep}` : "副武器"}反击！` };
      }
      if (ev.gadget === "rearm") {
        return en
          ? { cls: "revolt", tag: "Re-armed", color: "#ff5a36", text: `${a || "Suspect"} stood up & reclaimed ${wep || "dropped weapon"}!` }
          : { cls: "revolt", tag: "拾枪反抗", color: "#ff5a36", text: `${a || "嫌犯"} 起立并拾回${wep ? ` ${wep}` : "掉落武器"}反抗！` };
      }
      return en
        ? { cls: "revolt", tag: "Resisting", color: "#ff5a36", text: `${a || "Suspect"} broke compliance & stood up!${wep ? ` (${wep})` : ""}` }
        : { cls: "revolt", tag: "起立反抗", color: "#ff5a36", text: `${a || "嫌犯"} 放弃投降并起立反抗！${wep ? ` (${wep})` : ""}` };
    }
    if (tType === "door_breach") {
      const det = (ev.text === "detached");
      const reblast = (ev.text === "c2_reblast");
      const fixed = (ev.text === "fixed");
      const lockOnly = (ev.text === "lock_only");
      if (en) {
        const fixedSuf = fixed ? " (permanently open)" : "";
        if (lockOnly) return { cls: "door", tag: "Lock Breach", color: "#ff7b54", text: `${a ? a + " " : ""}shot off lock on Door ${ev.door} (door shut)` };
        if (ev.gadget === "c2") return { cls: "door", tag: det ? "C2 Blown" : (reblast ? "C2 Blast" : "C2 Breach"), color: "#ff5a5f", text: `${a ? a + " " : ""}C2 ${det ? "blew off" : (reblast ? "detonated on" : "breached")} Door ${ev.door}${fixedSuf}` };
        if (ev.gadget === "ram") return { cls: "door", tag: "Ram Breach", color: "#ff7b54", text: `${a ? a + " " : ""}ram-breached Door ${ev.door}${fixedSuf}` };
        if (ev.gadget === "breach") return { cls: "door", tag: "SG Breach", color: "#ff7b54", text: `${a ? a + " " : ""}shotgun-breached Door ${ev.door}${fixedSuf}` };
        return { cls: "door", tag: det ? "Detached" : "Breach", color: "#ff6b6b", text: `${a ? a + " " : ""}${det ? "blew off" : "breached"} Door ${ev.door}${fixedSuf}` };
      }
      const fixedSuffix = fixed ? " (永久敞开)" : "";
      if (lockOnly) return { cls: "door", tag: "破锁", color: "#ff7b54", text: `${a ? a + " " : ""}轰断了门 ${ev.door} 门锁 (门未开启)` };
      if (ev.gadget === "c2") return { cls: "door", tag: det ? "C2炸飞" : (reblast ? "C2引爆" : "C2破门"), color: "#ff5a5f", text: `${a ? a + " " : ""}C2 ${det ? "炸飞了门板" : (reblast ? "在门上引爆" : "爆破了门")} ${ev.door}${fixedSuffix}` };
      if (ev.gadget === "ram") return { cls: "door", tag: "撞锤破门", color: "#ff7b54", text: `${a ? a + " " : ""}使用撞门锤破开了门 ${ev.door}${fixedSuffix}` };
      if (ev.gadget === "breach") return { cls: "door", tag: "霰弹破门", color: "#ff7b54", text: `${a ? a + " " : ""}破门霰弹轰开了门 ${ev.door}${fixedSuffix}` };
      return { cls: "door", tag: det ? "门板脱落" : "破门", color: "#ff6b6b", text: `${a ? a + " " : ""}${det ? "炸飞了门板" : "强行破开了门"} ${ev.door}${fixedSuffix}` };
    }
    if (tType === "emt_evac") {
      const evNm = String(ev.text || "");
      if (en) {
        let desc = "evacuated by EMT";
        if (evNm === "EMTRemovedOfficerDown") desc = "downed officer evacuated by EMT";
        else if (evNm === "EMTRemovedDOA") desc = "DOA removed by EMT";
        else if (evNm === "EMTRemovedSuspectInCustody") desc = "escorted into custody";
        else if (evNm === "EMTRemovedCivilianMedicalAid") desc = "injured civilian evacuated by EMT";
        else if (evNm === "EMTRemovedCivilianSecured") desc = "civilian safely evacuated";
        return { cls: "arrest", tag: "EMT Evac", color: "#38bdf8", text: `${tgt} ${desc}` };
      }
      let desc = "已由 EMT 转运撤离";
      if (evNm === "EMTRemovedOfficerDown") desc = "倒地警员已由 EMT 转运撤离";
      else if (evNm === "EMTRemovedDOA") desc = "已由 EMT 遗体转运撤离";
      else if (evNm === "EMTRemovedSuspectInCustody") desc = "已被押解转运撤离";
      else if (evNm === "EMTRemovedCivilianMedicalAid") desc = "受伤平民已由 EMT 医疗转运";
      else if (evNm === "EMTRemovedCivilianSecured") desc = "平民已安全转运撤离";
      return { cls: "arrest", tag: "EMT转运", color: "#38bdf8", text: `${tgt} ${desc}` };
    }
    if (tType === "door_detach") {
      return en
        ? { cls: "door", tag: "Detached", color: "#ff5a5f", text: `${a ? a + " " : ""}Door ${ev.door} detached from frame` }
        : { cls: "door", tag: "门板脱落", color: "#ff5a5f", text: `${a ? a + " " : ""}门 ${ev.door} 门板脱离门框` };
    }
    if (tType === "door_c2_plant") return en ? { cls: "door", tag: "Plant C2", color: "#ff8787", text: `${a ? a + " " : ""}planted C2 on Door ${ev.door}` } : { cls: "door", tag: "布设C2", color: "#ff8787", text: `${a ? a + " " : ""}在门 ${ev.door} 安放 C2` };
    if (tType === "door_c2_remove") return en ? { cls: "door", tag: "Disarm C2", color: "#3ddc84", text: `${a ? a + " " : ""}disarmed C2 on Door ${ev.door}` } : { cls: "door", tag: "拆C2", color: "#3ddc84", text: `${a ? a + " " : ""}拆除了门 ${ev.door} 上的 C2` };
    if (tType === "door_wedge") return en ? { cls: "door", tag: "Wedge", color: "#ffd43b", text: `${a ? a + " " : ""}wedged Door ${ev.door}` } : { cls: "door", tag: "门楔", color: "#ffd43b", text: `${a ? a + " " : ""}楔住了门 ${ev.door}` };
    if (tType === "door_unwedge") return en ? { cls: "door", tag: "Unwedge", color: "#ffe066", text: a ? `${a} removed wedge from Door ${ev.door}` : `Wedge removed from Door ${ev.door}` } : { cls: "door", tag: "拆楔", color: "#ffe066", text: a ? `${a} 拆除了门 ${ev.door} 的门楔` : `门 ${ev.door} 门楔被拆除` };
    if (tType === "door_open") {
      const isPartial = (ev.text === "partial") || (typeof ev.angle === "number" && ev.angle > 1 && ev.angle < 60);
      if (en) {
        if (isPartial) return { cls: "door", tag: "Peek Door", color: "#ffc078", text: `${a ? a + " " : ""}partially opened Door ${ev.door}` };
        if (ev.text === "full") return { cls: "door", tag: "Full Open", color: "#ffa94d", text: `${a ? a + " " : ""}fully opened Door ${ev.door}` };
        return { cls: "door", tag: "Open", color: "#ffa94d", text: `${a ? a + " " : ""}opened Door ${ev.door}` };
      }
      if (isPartial) return { cls: "door", tag: "半开", color: "#ffc078", text: `${a ? a + " " : ""}半开门 ${ev.door}` };
      if (ev.text === "full") return { cls: "door", tag: "全开", color: "#ffa94d", text: `${a ? a + " " : ""}完全打开门 ${ev.door}` };
      return { cls: "door", tag: "开门", color: "#ffa94d", text: `${a ? a + " " : ""}打开门 ${ev.door}` };
    }
    if (tType === "door_close") return en ? { cls: "door", tag: "Close", color: "#c9974c", text: `${a ? a + " " : ""}closed Door ${ev.door}` } : { cls: "door", tag: "关门", color: "#c9974c", text: `${a ? a + " " : ""}关闭门 ${ev.door}` };
    if (tType === "door_unlock") return en ? { cls: "door", tag: "Unlock", color: "#f5b041", text: a ? `${a} unlocked Door ${ev.door}` : `Door ${ev.door} unlocked` } : { cls: "door", tag: "开锁", color: "#f5b041", text: a ? `${a} 解锁了门 ${ev.door}` : `门 ${ev.door} 已解锁` };
    if (tType === "door_lock") return en ? { cls: "door", tag: "Lock", color: "#ff5a5f", text: a ? `${a} locked Door ${ev.door}` : `Door ${ev.door} locked` } : { cls: "door", tag: "上锁", color: "#ff5a5f", text: a ? `${a} 锁上了门 ${ev.door}` : `门 ${ev.door} 已上锁` };
    if (tType === "mover_open" || tType === "mover_close" || tType === "mover_move") {
      const mk = String(ev.gadget || "slide_door");
      const mid = ev.target || "";
      const kindEn = mk === "gate" ? "Rolling Gate" : (mk === "elevator" ? "Elevator" : (mk === "bridge" ? "Bridge" : (mk === "hatch" ? "Hatch" : "Electric Door")));
      const kindZh = mk === "gate" ? "卷闸门" : (mk === "elevator" ? "升降台" : (mk === "bridge" ? "移动桥" : (mk === "hatch" ? "活板门" : "电动门")));
      if (tType === "mover_open") {
        return en
          ? { cls: "mover", tag: "Mech Open", color: "#38bdf8", text: `${a ? a + " opened " : ""}${kindEn} ${mid}${!a ? " opened" : ""}`.trim() }
          : { cls: "mover", tag: mk === "gate" ? "闸门开" : (mk === "hatch" ? "活板开" : "电动门开"), color: "#38bdf8", text: a ? `${a} 开启了${kindZh} ${mid}` : `${kindZh} ${mid} 开启` };
      }
      if (tType === "mover_close") {
        return en
          ? { cls: "mover", tag: "Mech Close", color: "#0ea5e9", text: `${a ? a + " closed " : ""}${kindEn} ${mid}${!a ? " closed" : ""}`.trim() }
          : { cls: "mover", tag: mk === "gate" ? "闸门关" : (mk === "hatch" ? "活板关" : "电动门关"), color: "#0ea5e9", text: a ? `${a} 关闭了${kindZh} ${mid}` : `${kindZh} ${mid} 关闭` };
      }
      const dirEn = ev.text === "up" ? "moving up" : (ev.text === "down" ? "moving down" : (ev.text === "open" ? "deployed" : (ev.text === "close" ? "retracted" : "moved")));
      const dirZh = ev.text === "up" ? "上升" : (ev.text === "down" ? "下降" : (ev.text === "open" ? "展开" : (ev.text === "close" ? "收起" : "移动")));
      return en
        ? { cls: "mover", tag: kindEn, color: "#38bdf8", text: `${a ? a + " triggered " : ""}${kindEn} ${mid} (${dirEn})` }
        : { cls: "mover", tag: kindZh, color: "#38bdf8", text: a ? `${a} 触发${kindZh} ${mid}（${dirZh}）` : `${kindZh} ${mid} ${dirZh}` };
    }
    if (tType === "grenade_detonate") {
      if (ev.gadget === "suicide_vest") return en ? { cls: "kill", tag: "Vest Blast", color: "#ff1744", text: `${a ? a + " " : ""}detonated suicide vest!` } : { cls: "kill", tag: "自爆引爆", color: "#ff1744", text: `${a ? a + " " : ""}引爆自爆背心！` };
      if (ev.gadget === "rpg") return en ? { cls: "kill", tag: "RPG Impact", color: "#ff4500", text: `${a ? a + " " : ""}RPG rocket detonated` } : { cls: "kill", tag: "RPG命中", color: "#ff4500", text: `${a ? a + " " : ""}RPG 火箭弹引爆` };
      if (ev.gadget === "gl_frag") return en ? { cls: "kill", tag: "40mm HE", color: "#ff6b35", text: `${a ? a + " " : ""}40mm HE grenade detonated` } : { cls: "kill", tag: "40mm榴弹", color: "#ff6b35", text: `${a ? a + " " : ""}40mm榴弹引爆` };
      const col = ev.gadget === "gas" ? "#52e39a"
        : (ev.gadget === "sting" ? "#ff7043"
        : (ev.gadget === "frag" ? "#ff5a5f"
        : (ev.gadget === "smoke" ? "#cbd5e1" : "#a6f0ff")));
      const gl = gadgetLabel(ev.gadget);
      return en
        ? { cls: "nade", tag: gl, color: col, text: `${a ? a + " " : ""}${gl} detonated` }
        : { cls: "nade", tag: gl, color: col, text: `${a ? a + " " : ""}${gl}引爆` };
    }
    if (tType === "rpg_fire") return en ? { cls: "kill", tag: "RPG Fire", color: "#ff5722", text: `${a || "Suspect"} fired RPG rocket` } : { cls: "kill", tag: "RPG发射", color: "#ff5722", text: `${a || "嫌犯"} 发射 RPG 火箭弹` };
    if (tType === "suicide_trigger") return en ? { cls: "kill", tag: "Vest Arm", color: "#ff1744", text: `${a || "Bomber"} armed suicide vest!` } : { cls: "kill", tag: "自爆触发", color: "#ff1744", text: `${a || "自爆客"} 启动自爆背心！` };
    if (tType === "trap_trigger") {
      if (en) {
        const where = ev.door ? `Door ${ev.door} ` : "";
        if (ev.gadget === "alarm") return { cls: "door", tag: "Door Alarm", color: "#ffd43b", text: `${a ? a + " " : ""}triggered ${where}Alarm Trap` };
        if (ev.gadget === "flash") return { cls: "nade", tag: "Flash Trap", color: "#a6f0ff", text: `${a ? a + " " : ""}triggered ${where}Flash Trap` };
        if (ev.gadget === "zone") return { cls: "kill", tag: "Zone Trip", color: "#ff7030", text: `${a ? a + " " : ""}entered Claymore/trap zone ${ev.text || ev.target || ""}` };
        return { cls: "kill", tag: "Trap Blast", color: "#ff3b30", text: `${a ? a + " " : ""}triggered ${where}${trapGadgetLabel(ev.gadget)}!` };
      }
      const where = ev.door ? `门 ${ev.door} ` : "";
      if (ev.gadget === "alarm") return { cls: "door", tag: "门警报", color: "#ffd43b", text: `${a ? a + " " : ""}触发了${where}警报陷阱（惊动周边）` };
      if (ev.gadget === "flash") return { cls: "nade", tag: "闪光陷阱", color: "#a6f0ff", text: `${a ? a + " " : ""}触发了${where}闪光陷阱` };
      if (ev.gadget === "zone") return { cls: "kill", tag: "触发警戒", color: "#ff7030", text: `${a ? a + " " : ""}进入阔剑/陷阱触发区 ${ev.text || ev.target || ""}` };
      return { cls: "kill", tag: "陷阱引爆", color: "#ff3b30", text: `${a ? a + " " : ""}触发了${where}${trapGadgetLabel(ev.gadget)}！` };
    }
    if (tType === "trap_disarm") {
      const trapLbl = trapGadgetLabel(ev.gadget);
      return en
        ? { cls: "obj", tag: "Disarmed", color: "#3ddc84", text: `${a ? a + " " : ""}safely disarmed ${ev.door ? `Door ${ev.door} ` : ""}${trapLbl}` }
        : { cls: "obj", tag: "拆除陷阱", color: "#3ddc84", text: `${a ? a + " " : ""}安全拆除了${ev.door ? `门 ${ev.door} ` : ""}${trapLbl}` };
    }
    if (tType === "laser_disable") {
      return en
        ? { cls: "obj", tag: "Laser Off", color: "#3ddc84", text: `${a ? a + " " : ""}disabled laser switch (security disarmed)` }
        : { cls: "obj", tag: "解除激光", color: "#3ddc84", text: `${a ? a + " " : ""}关闭了激光开关（核弹安保已解除）` };
    }
    if (tType === "script_blast") {
      return en
        ? { cls: "kill", tag: "Chain Blast", color: "#ff1744", text: `Scripted explosion (${ev.text || gadgetLabel(ev.gadget)})` }
        : { cls: "kill", tag: "连锁引爆", color: "#ff1744", text: `地图机关引爆 (${ev.text || gadgetLabel(ev.gadget)})` };
    }
    if (tType === "prop_explode") {
      const lbl = gadgetLabel(ev.gadget || "prop_explosive");
      return en
        ? { cls: "kill", tag: "Prop Blast", color: "#ff5722", text: `${a ? a + " triggered " : ""}${lbl} explosion` }
        : { cls: "kill", tag: lbl + "爆炸", color: "#ff5722", text: `${a ? a + " 触发了" : ""}${lbl}爆炸` };
    }
    if (tType === "zone_disable") {
      return en
        ? { cls: "obj", tag: "Zone Off", color: "#3ddc84", text: "Claymore / trap zone deactivated" }
        : { cls: "obj", tag: "触发区失效", color: "#3ddc84", text: "阔剑/陷阱触发区已失效" };
    }
    if (tType === "objective_update") {
      if (ev.obj_state === 1) return en ? { cls: "obj", tag: "Obj Done", color: "#3ddc84", text: `Completed: ${ev.text || "Objective"}` } : { cls: "obj", tag: "目标完成", color: "#3ddc84", text: `完成：${ev.text || "任务目标"}` };
      if (ev.obj_state === 2) return en ? { cls: "kill", tag: "Obj Failed", color: "#ff5a5f", text: `Failed: ${ev.text || "Objective"}` } : { cls: "kill", tag: "目标失败", color: "#ff5a5f", text: `失败：${ev.text || "任务目标"}` };
      if (ev.obj_state === 3) return en ? { cls: "obj", tag: "New Obj", color: "#36d1dc", text: `Revealed: ${ev.text || "Objective"}` } : { cls: "obj", tag: "新目标", color: "#36d1dc", text: `解锁目标：${ev.text || "任务目标"}` };
      return null;
    }
    if (tType === "pepper_spray") return en ? { cls: "nade", tag: "Pepper Spray", color: "#ffa726", text: `${a} sprayed pepper spray` } : { cls: "nade", tag: "胡椒喷雾", color: "#ffa726", text: `${a} 使用胡椒喷雾` };
    if (tType === "pepper_ball") return en ? { cls: "nade", tag: "Pepper-Ball", color: "#ff9800", text: `${a} fired pepper-ball` } : { cls: "nade", tag: "胡椒球", color: "#ff9800", text: `${a} 射击胡椒球` };
    if (tType === "taser" || (tType === "fire" && ctx.isTaserWeaponName(ev.weapon))) {
      return en
        ? { cls: "nade", tag: "Taser", color: "#4df0ff", text: `${a} fired ${wep || "Taser"}` }
        : { cls: "nade", tag: "电击枪", color: "#4df0ff", text: `${a} 发射 ${wep || "电击枪"}` };
    }
    if (tType === "melee_hit") {
      return en
        ? { cls: "nade", tag: "Melee", color: "#fb7185", text: a ? `${a} melee-struck ${tgt || "target"}${wep ? ` (${wep})` : ""}` : `${tgt || "Unit"} struck by melee` }
        : { cls: "nade", tag: "近战攻击", color: "#fb7185", text: a ? `${a} 近战击中 ${tgt || "目标"}${wep ? ` (${wep})` : ""}` : `${tgt || "单位"} 受到近战攻击` };
    }
    if (tType === "melee_taser") {
      return en
        ? { cls: "nade", tag: "Melee Tase", color: "#38f9ff", text: a ? `${a} contact-tased ${tgt || "target"}${wep ? ` (${wep})` : ""}` : `${tgt || "Unit"} contact-tased` }
        : { cls: "nade", tag: "近战电击", color: "#38f9ff", text: a ? `${a} 近战电击 ${tgt || "目标"}${wep ? ` (${wep})` : ""}` : `${tgt || "单位"} 受到近战电击` };
    }
    if (tType === "nonlethal_hit") {
      const g = ev.gadget || "";
      if (en) {
        if (g === "beanbag") return { cls: "nade", tag: "Beanbag", color: "#facc15", text: a ? `${a} beanbag-hit ${tgt || "target"}${wep ? ` (${wep})` : ""}` : `${tgt || "Unit"} beanbag stunned` };
        if (g === "baton") return { cls: "nade", tag: "Baton Hit", color: "#d8b4fe", text: a ? `${a} baton/direct-hit ${tgt || "target"}${wep ? ` (${wep})` : ""}` : `${tgt || "Unit"} baton stunned` };
        if (g === "pepper_ball") return { cls: "nade", tag: "Pepper-Ball", color: "#ff9100", text: a ? `${a} pepper-ball hit ${tgt || "target"}` : `${tgt || "Unit"} affected by pepper-ball` };
        if (g === "pepper_spray") return { cls: "nade", tag: "Peppered", color: "#ffa726", text: a ? `${a} pepper-sprayed ${tgt || "target"}` : `${tgt || "Unit"} pepper-sprayed` };
        return { cls: "nade", tag: "Less-Lethal", color: "#facc15", text: a ? `${a} less-lethal hit ${tgt || "target"}` : `${tgt || "Unit"} less-lethal stunned` };
      }
      if (g === "beanbag") return { cls: "nade", tag: "豆袋命中", color: "#facc15", text: a ? `${a} 豆袋/非致命弹击中 ${tgt || "目标"}${wep ? ` (${wep})` : ""}` : `${tgt || "单位"} 受到豆袋/非致命弹受控` };
      if (g === "baton") return { cls: "nade", tag: "橡胶弹命中", color: "#d8b4fe", text: a ? `${a} 橡胶弹/直击命中 ${tgt || "目标"}${wep ? ` (${wep})` : ""}` : `${tgt || "单位"} 受到橡胶弹受控` };
      if (g === "pepper_ball") return { cls: "nade", tag: "胡椒弹命中", color: "#ff9100", text: a ? `${a} 胡椒子弹击中 ${tgt || "目标"}` : `${tgt || "单位"} 受到胡椒子弹受控` };
      if (g === "pepper_spray") return { cls: "nade", tag: "胡椒喷雾命中", color: "#ffa726", text: a ? `${a} 胡椒喷雾命中 ${tgt || "目标"}` : `${tgt || "单位"} 受到胡椒喷雾受控` };
      return { cls: "nade", tag: "非致命受控", color: "#facc15", text: a ? `${a} 非致命弹药击中 ${tgt || "目标"}` : `${tgt || "单位"} 受到非致命受控` };
    }
    const actorMeta = ctx.getPlayerMeta(ev.actor);
    if (tType === "fire" && (ev.gadget === "sniper" || ctx.isSniperWeaponName(ev.weapon) || (actorMeta && actorMeta.role === "sniper"))) {
      return en
        ? { cls: "kill", tag: "Sniper", color: "#34d399", text: `${a || "Sniper"} fired (${wep || "Sniper Rifle"})` }
        : { cls: "kill", tag: "狙击射击", color: "#34d399", text: `${a || "狙击手"} 狙击开火 (${wep || "狙击步枪"})` };
    }
    if (tType === "action_end" && ev.text !== "interrupted") {
      if (ev.gadget === "heal_self") return en ? { cls: "obj", tag: "Heal Self", color: "#3ddc84", text: `${a || "Officer"} finished self-healing` } : { cls: "obj", tag: "治疗自己", color: "#3ddc84", text: `${a || "干员"} 完成了自我治疗` };
      if (ev.gadget === "heal_other") return en ? { cls: "obj", tag: "Heal Ally", color: "#2dd4bf", text: `${a || "Officer"} healed ${tgt || "teammate"}` } : { cls: "obj", tag: "治疗他人", color: "#2dd4bf", text: `${a || "干员"} 治疗了 ${tgt || "队友"}` };
    }
    if (tType === "gl_fire") return en ? { cls: "nade", tag: "GL Fire", color: "#ffd43b", text: `${a} fired ${wep || "Grenade Launcher"}` } : { cls: "nade", tag: "榴弹发射", color: "#ffd43b", text: `${a} 发射 ${wep || "榴弹"}` };
    if (tType === "bomb_defused") return en ? { cls: "obj", tag: "Defused", color: "#3ddc84", text: `${a ? a + " " : ""}defused the bomb!` } : { cls: "obj", tag: "拆弹", color: "#3ddc84", text: `${a ? a + " " : ""}成功拆除炸弹！` };
    if (tType === "briefcase_pickup") return en ? { cls: "obj", tag: "Case Pickup", color: "#fbbf24", text: `${a || "Suspect"} picked up briefcase` } : { cls: "obj", tag: "拾取公文包", color: "#fbbf24", text: `${a || "嫌犯"} 拾取了公文包` };
    if (tType === "briefcase_drop") return en ? { cls: "door", tag: "Case Drop", color: "#f59e0b", text: `${a ? a + " dropped the " : ""}briefcase on the ground` } : { cls: "door", tag: "公文包掉落", color: "#f59e0b", text: `${a ? a + " 掉落了" : ""}公文包掉落在地面` };
    if (tType === "briefcase_goal") return en ? { cls: "obj", tag: "Case Extract", color: "#fbbf24", text: `${a ? a + " " : ""}extracted the briefcase!` } : { cls: "obj", tag: "公文包撤离", color: "#fbbf24", text: `${a ? a + " " : ""}携带公文包抵达撤离点！` };
    if (tType === "vip_extract") return en ? { cls: "obj", tag: "VIP Extract", color: "#34d399", text: `${a ? a + " " : "VIP "}reached extraction!` } : { cls: "obj", tag: "VIP撤离", color: "#34d399", text: `${a ? a + " " : "VIP "}成功抵达撤离点！` };
    if (tType === "evidence_secure") return en ? { cls: "obj", tag: "Evidence", color: "#c084fc", text: a ? `${a} secured evidence` : "Evidence secured" } : { cls: "obj", tag: "收集证物", color: "#c084fc", text: a ? `${a} 收集了证物` : "证物已收集" };
    if (tType === "evidence_destroy") return en ? { cls: "kill", tag: "Evid Lost", color: "#ff5a5f", text: "Evidence destroyed" } : { cls: "kill", tag: "证物损毁", color: "#ff5a5f", text: "证物被销毁" };
    if (tType === "roe_violation") {
      const reason = roeReason(ev.gadget);
      if (en) {
        const via = ev.text === "melee" ? " (Melee)" : (wep ? ` (${wep})` : "");
        return { cls: "roe", tag: "ROE", color: "#ff2a55", text: `${a || "Officer"} ROE: ${reason}${tgt ? ` → ${tgt}` : ""}${via}` };
      }
      const via = ev.text === "melee" ? "（近战）" : (wep ? ` (${wep})` : "");
      return { cls: "roe", tag: "违反ROE", color: "#ff2a55", text: `${a || "警员"} 违反ROE：${reason}${tgt ? ` → ${tgt}` : ""}${via}` };
    }
    if (tType === "shout") {
      if (en) {
        const verb = ev.gadget === "comply_gun" ? "yelled to drop weapon" : "yelled for compliance";
        return { cls: "shout", tag: "Shout", color: "#38bdf8", noTimelineMark: true, text: `${a || "Officer"}${tgt ? ` → ${tgt}` : ""} ${verb}` };
      }
      const verb = ev.gadget === "comply_gun" ? "喊话要求放下武器" : "喊话要求服从";
      return { cls: "shout", tag: "警员喊话", color: "#38bdf8", noTimelineMark: true, text: `${a || "警员"}${tgt ? ` 向 ${tgt}` : ""} ${verb}` };
    }
    if (tType === "report_toc") {
      const tgtMeta = ctx.getPlayerMeta(ev.target);
      const isHost = Boolean(tgtMeta && tgtMeta.team === "hostage");
      if (en) {
        const stLbl = ev.text === "dead" ? "KIA"
          : (ev.text === "incap" ? "Incap"
          : (ev.text === "arrested" ? (isHost ? "Rescued" : "Arrested") : "Status"));
        return { cls: "obj", tag: "TOC", color: "#3ddc84", text: a ? `${a} reported ${tgt} (${stLbl})` : `${tgt} reported (${stLbl})` };
      }
      const stLbl = ev.text === "dead" ? "阵亡"
        : (ev.text === "incap" ? "重伤倒地"
        : (ev.text === "arrested" ? (isHost ? "已解救" : "已逮捕") : "状态"));
      return { cls: "obj", tag: "汇报TOC", color: "#3ddc84", text: a ? `${a} 汇报了 ${tgt}（${stLbl}）` : `${tgt} 已汇报（${stLbl}）` };
    }
    if (tType === "item_reclaim") {
      const itNm = transferItemLabel(ev.weapon, ev.gadget || "wedge");
      return en
        ? { cls: "reclaim", tag: "Reclaim", color: "#fbbf24", text: `${a || "Officer"} reclaimed ${itNm}${ev.door ? ` from Door ${ev.door}` : ""}` }
        : { cls: "reclaim", tag: "回收装备", color: "#fbbf24", text: `${a || "警员"} 回收了${ev.door ? `门 ${ev.door} 的` : ""}${itNm}` };
    }
    if (tType === "item_give") {
      const itNm = transferItemLabel(ev.weapon, ev.gadget);
      return en
        ? { cls: "transfer", tag: "Share Gear", color: "#38bdf8", text: `${a || "Officer"} gave ${itNm} to ${tgt || "teammate"}` }
        : { cls: "transfer", tag: "给予装备", color: "#38bdf8", text: `${a || "警员"} 给予 ${tgt || "队友"} ${itNm}` };
    }
    if (tType === "team_switch") {
      const who = tgt || a || (en ? "Player" : "玩家");
      const to = String(ev.gadget || "").toLowerCase();
      const from = String(ev.text || "").toLowerCase();
      const sideName = (code) => {
        if (code === "swat") return "SWAT";
        if (code === "sus") return en ? "Suspects" : "嫌犯";
        if (code === "blue") return en ? "Blue Team" : "蓝队";
        if (code === "red") return en ? "Red Team" : "红队";
        return code || "";
      };
      const toLbl = sideName(to);
      const fromLbl = sideName(from);
      if (en) {
        const flow = (fromLbl && toLbl && fromLbl !== toLbl) ? ` (${fromLbl} → ${toLbl})` : "";
        return { cls: "teamswitch", tag: "Team Switch", color: "#c084fc", text: `${who} switched to ${toLbl || "other team"}${flow}` };
      }
      const flow = (fromLbl && toLbl && fromLbl !== toLbl) ? `（${fromLbl} → ${toLbl}）` : "";
      return { cls: "teamswitch", tag: "切换阵营", color: "#c084fc", text: `${who} 切换至${toLbl || "另一阵营"}${flow}` };
    }
    if (tType === "player_join") {
      const who = a || ev.text || (en ? "Player" : "玩家");
      const tm = String(ev.gadget || "").toLowerCase();
      const tmLbl = tm === "sus" ? (en ? "Suspects" : "嫌犯") : (tm === "swat" ? "SWAT" : "");
      return en
        ? { cls: "join", tag: "Join", color: "#2dd4bf", text: `${who} joined the server${tmLbl ? ` (${tmLbl})` : ""}` }
        : { cls: "join", tag: "加入", color: "#2dd4bf", text: `${who} 加入服务器${tmLbl ? `（${tmLbl}）` : ""}` };
    }
    if (tType === "player_leave") {
      const aMeta = (ctx.getPlayerMeta && ev.actor) ? ctx.getPlayerMeta(ev.actor) : null;
      const rawTxt = String(ev.text || "").trim();
      const txtIsName = rawTxt && rawTxt !== "alive" && rawTxt !== "dead" && rawTxt !== "spectator";
      const who = aMeta ? a : (txtIsName ? localizeGameText(rawTxt) : (a || (en ? "Player" : "玩家")));
      return en
        ? { cls: "leave", tag: "Left", color: "#94a3b8", text: `${who} left the server` }
        : { cls: "leave", tag: "离场", color: "#94a3b8", text: `${who} 离开服务器` };
    }
    if (tType === "spectator_enter") {
      // Pure observers already in spectator at round kickoff appear in the Spectators panel without spamming t=00:00 feed
      if (ev.gadget === "pure" && Number(ev.t || 0) < 1500) return null;
      const aMeta = (ctx.getPlayerMeta && ev.actor) ? ctx.getPlayerMeta(ev.actor) : null;
      const who = aMeta ? a : (ev.text ? localizeGameText(ev.text) : (a || (en ? "Player" : "玩家")));
      const isJoin = (ev.gadget === "join" || ev.gadget === "pure");
      return en
        ? { cls: "spec", tag: "Spectator", color: "#a78bfa", text: isJoin ? `${who} joined spectators` : `${who} entered spectator mode` }
        : { cls: "spec", tag: "观察者", color: "#a78bfa", text: isJoin ? `${who} 加入观察者` : `${who} 进入观察者模式` };
    }
    if (tType === "spectator_exit") {
      const tMeta = (ctx.getPlayerMeta && ev.target) ? ctx.getPlayerMeta(ev.target) : null;
      const aMeta = (ctx.getPlayerMeta && ev.actor) ? ctx.getPlayerMeta(ev.actor) : null;
      const who = tMeta ? tgt : (aMeta ? a : (ev.text ? localizeGameText(ev.text) : (en ? "Player" : "玩家")));
      const tm = String(ev.gadget || "").toLowerCase();
      const tmLbl = tm === "sus" ? (en ? "Suspects" : "嫌犯") : (tm === "swat" ? "SWAT" : "");
      return en
        ? { cls: "spec-exit", tag: "Rejoined", color: "#38bdf8", text: `${who} exited spectator${tmLbl ? ` (${tmLbl})` : ""}` }
        : { cls: "spec-exit", tag: "退出观战", color: "#38bdf8", text: `${who} 退出观察者${tmLbl ? `（加入${tmLbl}）` : ""}` };
    }
    return null;
  }

  global.SWAT4ReplayI18N = {
    detectInitialLang,
    getLang,
    isEn,
    setLang,
    t,
    LEGEND_CATS,
    LEGEND_LABELS_EN,
    LEGEND_LABELS_ZH,
    localizeGameText,
    gadgetLabel,
    transferItemLabel,
    roeReason,
    roeShortTag,
    actionStyle,
    stunLabel,
    describeEvent,
  };
})(typeof window !== "undefined" ? window : globalThis);
