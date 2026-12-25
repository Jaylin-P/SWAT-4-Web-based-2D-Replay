#!/usr/bin/env python3
"""
SWAT4 2D Tactical Replay — Local Health Inspector (`replay_health.py`)
Zero external dependencies (Python 3.9+ standard library only).

Run next to `config.hub.json` on your web server to inspect:
  - Replay Hub backend status (default 127.0.0.1:8895), archived match count & storage quota
  - All reporting game servers' recorder plugin status & VEH circuit-breaker alerts
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any, Dict, List, Optional


def _app_dir() -> Path:
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent


def _resolve_config(raw: str) -> Path:
    p = Path(raw)
    if p.is_absolute():
        return p
    if getattr(sys, "frozen", False):
        c = _app_dir() / p
        if c.is_file():
            return c
    if p.is_file():
        return p.resolve()
    return _app_dir() / p


def _fetch_json(url: str, headers: Optional[Dict[str, str]] = None, timeout: int = 5) -> Dict[str, Any]:
    req = urllib.request.Request(url, headers=headers or {}, method="GET")
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8", errors="replace"))


def main(argv: Optional[List[str]] = None) -> int:
    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8", errors="replace")
            sys.stderr.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass
    if os.name == "nt":
        try:
            import ctypes
            ctypes.windll.kernel32.SetConsoleTitleW("SWAT4 2D Replay Health Check")
        except Exception:
            pass

    parser = argparse.ArgumentParser(description="SWAT4 2D Replay Hub Health Inspector")
    parser.add_argument("--config", default="config.hub.json", help="Path to config.hub.json")
    parser.add_argument("--no-pause", action="store_true", help="Do not wait for Enter on exit")
    args = parser.parse_args(argv)

    exit_code = 0
    try:
        cfg_path = _resolve_config(args.config)
        if not cfg_path.is_file():
            print(f"[ERROR] Config file not found: {cfg_path}")
            print("        Place replay_health.py next to config.hub.json or pass --config <path>.")
            exit_code = 2
        else:
            with open(cfg_path, "r", encoding="utf-8-sig") as f:
                cfg = json.load(f)
            host = cfg.get("host") or "127.0.0.1"
            port = int(cfg.get("port") or 8895)
            token = str(cfg.get("admin_token") or "")
            base = f"http://{host}:{port}"

            print("=" * 72)
            print(f"  SWAT4 2D Replay Hub Health Check  |  {base}")
            print("=" * 72)

            lst = _fetch_json(f"{base}/api/replay/list?limit=1")
            hlt = _fetch_json(f"{base}/api/replay/health", headers={"X-Admin-Token": token})

            total_replays = hlt.get("stored_replays", lst.get("total", 0))
            stored_bytes = hlt.get("stored_bytes")
            storage_mb = (float(stored_bytes) / (1024.0 * 1024.0)) if stored_bytes is not None else float(hlt.get("storage_mb", 0.0))
            max_mb = int(cfg.get("max_storage_mb", 8192))
            ret_days = int(cfg.get("retention_days", 30))
            print("  [Status]  Online (HTTP 200)")
            print(f"  [Archive] {total_replays} matches | {storage_mb:.2f} MB / {max_mb} MB quota | {ret_days}-day retention")

            recorders = hlt.get("recorders") or hlt.get("instances") or []
            print("-" * 72)
            if not recorders:
                print("  [Recorders] No game-host heartbeats received yet (ensure msimg32.dll + replay_uploader.py are running).")
            else:
                print(f"  [Recorders] {len(recorders)} active instance(s):")
                alerts = 0
                for item in recorders:
                    host_l = item.get("host") or item.get("host_label") or "-"
                    srv = item.get("server_tag") or item.get("instance") or item.get("instance_key") or "-"
                    st = item.get("status") or "-"
                    brk = item.get("breaker") or "closed"
                    faults = item.get("faults_total", 0)
                    trips = item.get("consecutive_trips", item.get("breaker_trips", 0))
                    saved = item.get("rounds_saved", 0)
                    cur_map = item.get("map") or "-"
                    age_s = item.get("age_sec")
                    age_str = f"{age_s}s ago" if age_s is not None else (item.get("updated_utc") or "-")
                    flag = " [!! ALERT !!]" if (brk != "closed" or st in ("stopped", "stale", "error")) else ""
                    if flag:
                        alerts += 1
                    print(f"    - [{host_l}] {srv:22s} | {st:8s} | breaker={brk:6s} | faults={faults}(trips={trips}) | saved={saved} | map={cur_map} ({age_str}){flag}")
                if alerts:
                    print(f"\n  [WARN] {alerts} instance(s) reported faults or circuit-breaker trips — inspect ReplayLogs on the game host.")
                else:
                    print("\n  [OK] All reporting game-server recorder instances are healthy (0 breaker trips).")
            print("=" * 72)
    except urllib.error.URLError as exc:
        print(f"[OFFLINE] Unable to reach Replay Hub ({exc}) — ensure replay_hub.py is running.")
        exit_code = 1
    except Exception as exc:
        print(f"[ERROR] Health check failed: {exc}")
        exit_code = 1

    if not args.no_pause and sys.stdin and sys.stdin.isatty():
        try:
            input("\nPress Enter to exit...")
        except EOFError:
            pass
    return exit_code


if __name__ == "__main__":
    sys.exit(main())
