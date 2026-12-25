/* Standalone boot for web-player/index.html (zero inline scripts — CSP script-src 'self' clean) */
(function () {
  "use strict";
  function boot() {
    var root = document.getElementById("s4rMount");
    if (!root || !window.SWAT4ReplayPlayer) return;
    window.SWAT4ReplayPlayer.mount(root, {
      embedded: false,
      apiBase: (typeof window.SWAT4_REPLAY_API_BASE === "string") ? window.SWAT4_REPLAY_API_BASE : "",
      mapsBaseUrl: (typeof window.SWAT4_MAPS_BASE_URL === "string") ? window.SWAT4_MAPS_BASE_URL : "./maps",
      onLangChange: function (lang) {
        document.documentElement.lang = (lang === "zh") ? "zh-CN" : "en";
        document.title = (lang === "zh")
          ? "SWAT4 2D 战术回放与蓝图检视器"
          : "SWAT4 2D Tactical Replay & Blueprint Viewer";
      },
    });
    var lang = window.SWAT4ReplayPlayer.getLang();
    document.documentElement.lang = (lang === "zh") ? "zh-CN" : "en";
    document.title = (lang === "zh")
      ? "SWAT4 2D 战术回放与蓝图检视器"
      : "SWAT4 2D Tactical Replay & Blueprint Viewer";
  }
  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", boot);
  } else {
    boot();
  }
})();
