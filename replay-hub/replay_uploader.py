#!/usr/bin/env python3
r"""
SWAT4 2D Tactical Replay — Standalone Game-Host Uploader Daemon (replay_uploader.py)
Zero external dependencies (Python 3.9+ standard library only).

Watches one or more msimg32.dll output directories (Replays\<InstanceKey>\*.replay.json)
and recorder health files (health.json), compresses finished rounds with Gzip, signs each
request with HMAC-SHA256, and uploads them to replay_hub.py.

License: MIT (https://github.com/Jaylin-P/SWAT-4-Web-based-2D-Replay)
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import hmac
import json
import logging
import os
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

LOG = logging.getLogger("replay_uploader")

DEFAULT_CONFIG: Dict[str, Any] = {
    "hub_url": "https://example.com",
    "ingest_secret": "CHANGE_ME_TO_A_LONG_RANDOM_SECRET",
    "host_label": "game-host-1",
    "watch_dirs": [],
    "server_name_map": {},
    "state_file": "./uploader_state.json",
    "poll_interval_sec": 5,
    "settle_sec": 2.5,
    "health_interval_sec": 60,
    "max_initial_age_days": 30,
    "request_timeout_sec": 20,
}


def sign_payload(secret: str, body: bytes) -> Tuple[str, str]:
    ts = str(int(time.time()))
    mac = hmac.new(secret.encode("utf-8"), f"{ts}.".encode("ascii") + body, hashlib.sha256).hexdigest()
    return ts, mac


def http_post_signed(url: str, secret: str, body: bytes, extra_headers: Optional[Dict[str, str]] = None,
                     timeout_sec: int = 20) -> Tuple[int, str]:
    ts, sig = sign_payload(secret, body)
    headers = {
        "Content-Type": "application/octet-stream",
        "X-Replay-Timestamp": ts,
        "X-Replay-Signature": sig,
        "User-Agent": "SWAT4-Replay-Uploader/1.0",
    }
    if extra_headers:
        headers.update(extra_headers)
    req = urllib.request.Request(url, data=body, headers=headers, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=timeout_sec) as resp:
            return resp.status, resp.read().decode("utf-8", errors="replace")
    except urllib.error.HTTPError as err:
        return err.code, err.read().decode("utf-8", errors="replace")


class ReplayUploader:
    def __init__(self, cfg: Dict[str, Any]) -> None:
        self.cfg = cfg
        self.hub_base = str(cfg["hub_url"]).rstrip("/")
        self.secret = str(cfg["ingest_secret"])
        self.host_label = str(cfg.get("host_label") or "")
        self.state_path = Path(cfg.get("state_file") or "./uploader_state.json").resolve()
        self.settle_sec = float(2.5 if cfg.get("settle_sec") is None else cfg.get("settle_sec"))
        self.health_interval = float(60.0 if cfg.get("health_interval_sec") is None else cfg.get("health_interval_sec"))
        self.timeout = int(cfg.get("request_timeout_sec") or 20)
        self.max_age_sec = int(cfg.get("max_initial_age_days") or 30) * 86400
        self.server_map: Dict[str, str] = dict(cfg.get("server_name_map") or {})
        self.uploaded: Dict[str, Dict[str, Any]] = {}
        self.pending_size: Dict[str, Tuple[int, float, float]] = {}  # path -> (size, mtime, first_stable_ts)
        self.health_sent: Dict[str, Tuple[float, float]] = {}        # path -> (mtime, last_sent_ts)
        self.retry_after: Dict[str, Tuple[int, float]] = {}          # path -> (attempts, next_try_ts)
        self._load_state()

    def _load_state(self) -> None:
        if not self.state_path.is_file():
            return
        try:
            data = json.loads(self.state_path.read_text(encoding="utf-8"))
            if isinstance(data, dict) and isinstance(data.get("uploaded"), dict):
                self.uploaded = data["uploaded"]
        except Exception as exc:
            LOG.warning("Could not load state file %s: %s", self.state_path, exc)

    def _save_state(self) -> None:
        # Prune only missing/expired files (prevents infinite re-upload thrashing on 12-server 30-day hosts)
        if len(self.uploaded) > 4000:
            now_ts = time.time()
            cutoff = now_ts - (self.max_age_sec + 86400)
            self.uploaded = {
                k: v for k, v in self.uploaded.items()
                if (v.get("ts", 0) >= cutoff) and os.path.exists(k)
            }
            if len(self.uploaded) > 50000:
                items = sorted(self.uploaded.items(), key=lambda kv: kv[1].get("ts", 0), reverse=True)[:45000]
                self.uploaded = dict(items)
        tmp = self.state_path.with_suffix(".tmp")
        tmp.parent.mkdir(parents=True, exist_ok=True)
        tmp.write_text(json.dumps({"uploaded": self.uploaded}, ensure_ascii=False, indent=1), encoding="utf-8")
        os.replace(str(tmp), str(self.state_path))

    def _iter_watch_entries(self) -> List[Tuple[Path, str]]:
        out: List[Tuple[Path, str]] = []
        for entry in (self.cfg.get("watch_dirs") or []):
            if isinstance(entry, str):
                out.append((Path(entry), ""))
            elif isinstance(entry, dict) and entry.get("path"):
                out.append((Path(entry["path"]), str(entry.get("server_tag") or "")))
        return out

    def _resolve_server_tag(self, fp: Path, explicit_tag: str) -> str:
        if explicit_tag:
            return explicit_tag
        parent_name = fp.parent.name
        if parent_name in self.server_map:
            return self.server_map[parent_name]
        # Return empty when no explicit mapping exists so replay_hub uses the real in-game server_name inside JSON
        return ""

    def scan_once(self) -> Tuple[int, int]:
        """Run one scan cycle. Returns (replays_uploaded, healths_uploaded)."""
        now = time.time()
        replays_ok = 0
        health_ok = 0
        state_dirty = False

        for root, explicit_tag in self._iter_watch_entries():
            if not root.is_dir():
                LOG.debug("Watch dir missing (skipping): %s", root)
                continue

            for dp, _, fnames in os.walk(str(root)):
                for fn in fnames:
                    fp = Path(dp) / fn
                    low = fn.lower()
                    if low == "health.json" or low.endswith("_health.json"):
                        if self._maybe_push_health(fp, now):
                            health_ok += 1
                        continue
                    if not (low.endswith(".replay.json") or low.endswith(".replay.json.gz")):
                        continue
                    res = self._maybe_push_replay(fp, explicit_tag, now)
                    if res:
                        replays_ok += 1
                        state_dirty = True

        if state_dirty:
            self._save_state()
        return replays_ok, health_ok

    def _maybe_push_health(self, fp: Path, now: float) -> bool:
        try:
            st = fp.stat()
        except OSError:
            return False
        key = str(fp)
        prev = self.health_sent.get(key)
        file_age = now - st.st_mtime
        # Live msimg32.dll refreshes *_health.json every 20s; stop re-sending untouched stale/orphaned files (>180s)
        # so dead/renamed health files neither mask crashed servers nor resurrect obsolete legacy instance keys.
        if prev is None and file_age > 180.0:
            return False
        if prev and prev[0] == st.st_mtime:
            if file_age > 180.0 or (now - prev[1]) < self.health_interval:
                return False
        try:
            raw = fp.read_bytes()
            doc = json.loads(raw.decode("utf-8"))
            if isinstance(doc, dict) and doc.get("breaker") not in (None, "closed"):
                LOG.warning("LOCAL RECORDER ALERT (%s): status=%s breaker=%s faults=%s",
                            fp, doc.get("status"), doc.get("breaker"), doc.get("faults_total"))
        except Exception:
            return False

        url = f"{self.hub_base}/api/replay/health-ingest"
        try:
            code, resp_txt = http_post_signed(
                url, self.secret, raw,
                extra_headers={"X-Replay-Host": self.host_label},
                timeout_sec=self.timeout,
            )
            if code == 200:
                first_push = prev is None
                self.health_sent[key] = (st.st_mtime, now)
                if first_push:
                    LOG.info("Pushed health %s -> 200 (status=%s breaker=%s)",
                             fp.name, doc.get("status"), doc.get("breaker"))
                else:
                    LOG.debug("Pushed health %s -> 200", fp)
                return True
            LOG.warning("Health push %s failed HTTP %d: %s", fp, code, resp_txt[:200])
        except Exception as exc:
            LOG.warning("Health push %s network error: %s", fp, exc)
        return False

    def _maybe_push_replay(self, fp: Path, explicit_tag: str, now: float) -> bool:
        try:
            st = fp.stat()
        except OSError:
            return False
        if st.st_size < 128:
            return False
        if self.max_age_sec > 0 and (now - st.st_mtime) > self.max_age_sec:
            return False

        key = str(fp)
        done = self.uploaded.get(key)
        if done and done.get("size") == st.st_size and abs(float(done.get("mtime", 0)) - st.st_mtime) < 0.01:
            return False

        # Exponential backoff if a previous upload attempt failed
        retry = self.retry_after.get(key)
        if retry and now < retry[1]:
            return False

        # Ensure msimg32.dll writer thread has finished flushing (size+mtime stable for settle_sec)
        prev = self.pending_size.get(key)
        if not prev or prev[0] != st.st_size or prev[1] != st.st_mtime:
            self.pending_size[key] = (st.st_size, st.st_mtime, now)
            return False
        if (now - prev[2]) < self.settle_sec:
            return False

        try:
            raw = fp.read_bytes()
        except OSError as exc:
            LOG.warning("Read failed %s: %s", fp, exc)
            return False

        is_gz = len(raw) >= 2 and raw[0] == 0x1F and raw[1] == 0x8B
        body = raw if is_gz else gzip.compress(raw, compresslevel=6)
        srv_tag = self._resolve_server_tag(fp, explicit_tag)
        url = f"{self.hub_base}/api/replay/ingest"
        hdrs: Dict[str, str] = {"Content-Encoding": "gzip"}
        if srv_tag:
            from urllib.parse import quote
            hdrs["X-Replay-Server"] = quote(srv_tag, safe=" -_.[]()")
        try:
            code, resp_txt = http_post_signed(
                url, self.secret, body,
                extra_headers=hdrs,
                timeout_sec=self.timeout,
            )
        except Exception as exc:
            self._schedule_retry(key, now, f"network error: {exc}")
            return False

        if code == 200:
            self.uploaded[key] = {"size": st.st_size, "mtime": st.st_mtime, "ts": int(now)}
            self.pending_size.pop(key, None)
            self.retry_after.pop(key, None)
            LOG.info("Uploaded %s (%dB -> %dB gz) server=%s resp=%s",
                     fp.name, len(raw), len(body), srv_tag, resp_txt[:160])
            return True

        if code in (400, 413):
            # Permanent schema/size error — record so we don't infinite-loop on corrupt files
            LOG.error("Rejected %s HTTP %d (skipping permanently): %s", fp.name, code, resp_txt[:200])
            self.uploaded[key] = {"size": st.st_size, "mtime": st.st_mtime, "ts": int(now), "rejected": code}
            self.pending_size.pop(key, None)
            self.retry_after.pop(key, None)
            return True

        self._schedule_retry(key, now, f"HTTP {code}: {resp_txt[:180]}")
        return False

    def _schedule_retry(self, key: str, now: float, reason: str) -> None:
        attempts = (self.retry_after.get(key, (0, 0.0))[0]) + 1
        delay = min(600.0, 5.0 * (2 ** min(attempts - 1, 7)))
        self.retry_after[key] = (attempts, now + delay)
        LOG.warning("Upload retry #%d in %.0fs for %s (%s)", attempts, delay, Path(key).name, reason)


def _app_dir() -> Path:
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent


def _resolve_uploader_config(raw_path: str) -> Optional[Path]:
    p = Path(raw_path)
    if p.is_absolute():
        return p if p.is_file() else None
    app = _app_dir()
    if getattr(sys, "frozen", False):
        cand = app / p
        if cand.is_file():
            return cand
    if p.is_file():
        return p.resolve()
    cand2 = app / p
    if cand2.is_file():
        return cand2
    # Friendly fallback for double-click: if only one config.uploader.*.json sits next to the EXE, use it
    if raw_path == "config.uploader.json":
        cands = sorted(app.glob("config.uploader.*.json"))
        if len(cands) == 1:
            return cands[0]
    return None


def _set_console_title(title: str) -> None:
    if os.name == "nt":
        try:
            import ctypes
            ctypes.windll.kernel32.SetConsoleTitleW(title)
        except Exception:
            pass


def _pause_if_interactive_frozen() -> None:
    if getattr(sys, "frozen", False) and sys.stdin and sys.stdin.isatty():
        try:
            input("\n按回车键关闭窗口 (Press Enter to exit)...")
        except EOFError:
            pass


def main(argv: Optional[List[str]] = None) -> int:
    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8", errors="replace")
            sys.stderr.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass

    parser = argparse.ArgumentParser(description="SWAT4 2D Replay Game-Host Uploader Daemon")
    parser.add_argument("--config", default="config.uploader.json", help="Path to uploader config JSON")
    parser.add_argument("--once", action="store_true", help="Run a single scan pass and exit")
    parser.add_argument("--verbose", action="store_true", help="Enable debug logging")
    args = parser.parse_args(argv)

    logging.basicConfig(
        level=logging.DEBUG if args.verbose else logging.INFO,
        format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
    )
    try:
        cfg_path = _resolve_uploader_config(args.config)
        if not cfg_path:
            LOG.error("未找到配置文件 (Config file not found): %s（请将 config.uploader.json 放在程序同目录）",
                      _app_dir() / args.config)
            _pause_if_interactive_frozen()
            return 2

        cfg = dict(DEFAULT_CONFIG)
        with open(cfg_path, "r", encoding="utf-8-sig") as f:
            cfg.update(json.load(f))

        # Anchor relative state_file next to the config file so Task Scheduler / NSSM CWD never breaks it
        st_path = Path(str(cfg.get("state_file") or "./uploader_state.json"))
        if not st_path.is_absolute():
            cfg["state_file"] = str((cfg_path.parent / st_path).resolve())

        host_lbl = str(cfg.get("host_label") or "host")
        _set_console_title(f"SWAT4 2D Replay Uploader ({host_lbl} -> {cfg.get('hub_url', '')})")

        watch_dirs = cfg.get("watch_dirs") or []
        valid_dirs = 0
        for wd in watch_dirs:
            wp = Path(wd["path"] if isinstance(wd, dict) else str(wd))
            if wp.is_dir():
                valid_dirs += 1
            else:
                LOG.warning("监听目录暂不存在 (Watch dir not found yet): %s", wp)
        if not watch_dirs or valid_dirs == 0:
            LOG.warning("当前尚无存在的 watch_dirs 目录！请编辑 %s 填写游戏服真实的 Replays 路径（首次开服录下第一局后也会自动创建）。", cfg_path)

        uploader = ReplayUploader(cfg)
        if args.once:
            # In --once mode, allow immediate upload by setting settle_sec=0
            uploader.settle_sec = 0.0
            uploader.scan_once()
            rep, hlt = uploader.scan_once()
            LOG.info("One-shot scan complete: replays=%d health=%d", rep, hlt)
            return 0

        poll = max(2.0, float(cfg.get("poll_interval_sec") or 5.0))
        LOG.info("SWAT4 Replay Uploader started (config=%s, host=%s, hub=%s, dirs=%d, poll=%.1fs)",
                 cfg_path, host_lbl, uploader.hub_base, len(watch_dirs), poll)
        try:
            while True:
                uploader.scan_once()
                time.sleep(poll)
        except KeyboardInterrupt:
            LOG.info("Uploader stopped.")
        return 0
    except Exception as exc:
        LOG.exception("Fatal uploader error: %s", exc)
        _pause_if_interactive_frozen()
        return 1


if __name__ == "__main__":
    sys.exit(main())
