#!/usr/bin/env python3
"""
SWAT4 2D Tactical Replay — Standalone Replay Hub Backend (replay_hub.py)
Zero external dependencies (Python 3.9+ standard library only).

Features:
  - SQLite WAL index for fast filtering by server, mode, map, or player name
  - Immutable Gzip-compressed replay storage with ETag & HTTP 304 support
  - HMAC-SHA256 authenticated ingest for replays + msimg32.dll health.json
  - Automatic 30-day & disk-quota retention background sweeper
  - Designed to run behind Nginx/Caddy on loopback (default 127.0.0.1:8895)

License: MIT (https://github.com/Jaylin-P/SWAT-4-Web-based-2D-Replay)
"""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import gzip
import hashlib
import hmac
import json
import logging
import os
import re
import shutil
import sqlite3
import sys
import threading
import time
from datetime import datetime, timezone
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple
from urllib.parse import parse_qs, urlparse

LOG = logging.getLogger("replay_hub")
ID_RE = re.compile(r"^[A-Za-z0-9_-]{8,64}$")
SAFE_TAG_RE = re.compile(r"[^A-Za-z0-9._\-\u4e00-\u9fff ]+")

DEFAULT_CONFIG: Dict[str, Any] = {
    "host": "127.0.0.1",
    "port": 8895,
    "data_dir": "./data",
    "ingest_secret": "CHANGE_ME_TO_A_LONG_RANDOM_SECRET",
    "admin_token": "",
    "health_public": False,
    "allowed_origins": [],
    "retention_days": 30,
    "max_storage_mb": 8192,
    "max_upload_bytes": 6 * 1024 * 1024,
    "max_decompressed_bytes": 32 * 1024 * 1024,
    "hmac_skew_sec": 300,
    "prune_interval_sec": 1800,
}


def utc_now_iso() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def safe_str(val: Any, max_len: int = 128) -> str:
    if val is None:
        return ""
    s = str(val).strip()
    if len(s) > max_len:
        s = s[:max_len]
    return s


def decompress_limited(raw: bytes, max_bytes: int) -> Tuple[bytes, bytes]:
    """Return (plain_json_bytes, gzip_bytes). Enforces strict decompression bomb limit."""
    is_gz = len(raw) >= 2 and raw[0] == 0x1F and raw[1] == 0x8B
    if is_gz:
        out_chunks: List[bytes] = []
        total = 0
        with gzip.GzipFile(fileobj=_BytesView(raw), mode="rb") as gf:
            while True:
                chunk = gf.read(65536)
                if not chunk:
                    break
                total += len(chunk)
                if total > max_bytes:
                    raise ValueError("Decompressed payload exceeds max_decompressed_bytes")
                out_chunks.append(chunk)
        plain = b"".join(out_chunks)
        return plain, raw
    if len(raw) > max_bytes:
        raise ValueError("Payload exceeds max_decompressed_bytes")
    gz = gzip.compress(raw, compresslevel=6)
    return raw, gz


class _BytesView:
    """Minimal file-like bytes wrapper for gzip.GzipFile without extra copies."""
    def __init__(self, data: bytes) -> None:
        self._data = data
        self._pos = 0

    def read(self, size: int = -1) -> bytes:
        if size is None or size < 0:
            res = self._data[self._pos:]
            self._pos = len(self._data)
            return res
        res = self._data[self._pos:self._pos + size]
        self._pos += len(res)
        return res


class ReplayStore:
    def __init__(self, cfg: Dict[str, Any]) -> None:
        self.cfg = cfg
        self.data_dir = Path(cfg["data_dir"]).resolve()
        self.files_dir = self.data_dir / "files"
        self.files_dir.mkdir(parents=True, exist_ok=True)
        self.db_path = self.data_dir / "replays.db"
        self._lock = threading.RLock()
        self._init_db()

    @contextmanager
    def _connect(self):
        conn = sqlite3.connect(str(self.db_path), timeout=15.0)
        conn.row_factory = sqlite3.Row
        try:
            conn.execute("PRAGMA journal_mode=WAL")
            conn.execute("PRAGMA synchronous=NORMAL")
            yield conn
            conn.commit()
        except Exception:
            conn.rollback()
            raise
        finally:
            conn.close()

    def _init_db(self) -> None:
        with self._lock, self._connect() as conn:
            conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS replays (
                    id TEXT PRIMARY KEY,
                    server_tag TEXT NOT NULL DEFAULT '',
                    instance_key TEXT NOT NULL DEFAULT '',
                    map TEXT NOT NULL,
                    mode TEXT NOT NULL DEFAULT '',
                    is_coop INTEGER NOT NULL DEFAULT 0,
                    started_utc TEXT NOT NULL DEFAULT '',
                    uploaded_ts INTEGER NOT NULL,
                    duration_ms INTEGER NOT NULL DEFAULT 0,
                    unit_count INTEGER NOT NULL DEFAULT 0,
                    human_count INTEGER NOT NULL DEFAULT 0,
                    players_search TEXT NOT NULL DEFAULT '',
                    size_gz INTEGER NOT NULL DEFAULT 0,
                    sha256 TEXT NOT NULL UNIQUE,
                    rel_path TEXT NOT NULL
                );
                CREATE INDEX IF NOT EXISTS idx_replays_uploaded ON replays(uploaded_ts DESC);
                CREATE INDEX IF NOT EXISTS idx_replays_server ON replays(server_tag, uploaded_ts DESC);
                CREATE INDEX IF NOT EXISTS idx_replays_map ON replays(map, uploaded_ts DESC);
                CREATE INDEX IF NOT EXISTS idx_replays_mode ON replays(mode, uploaded_ts DESC);

                CREATE TABLE IF NOT EXISTS recorder_health (
                    instance_key TEXT PRIMARY KEY,
                    server_tag TEXT NOT NULL DEFAULT '',
                    host_label TEXT NOT NULL DEFAULT '',
                    status TEXT NOT NULL DEFAULT '',
                    breaker TEXT NOT NULL DEFAULT '',
                    faults_total INTEGER NOT NULL DEFAULT 0,
                    consecutive_trips INTEGER NOT NULL DEFAULT 0,
                    map TEXT NOT NULL DEFAULT '',
                    rounds_saved INTEGER NOT NULL DEFAULT 0,
                    updated_utc TEXT NOT NULL DEFAULT '',
                    received_ts INTEGER NOT NULL,
                    raw_json TEXT NOT NULL DEFAULT '{}'
                );
                """
            )

    def ingest_replay(self, raw_body: bytes, server_override: str = "") -> Dict[str, Any]:
        plain, gz_bytes = decompress_limited(raw_body, int(self.cfg["max_decompressed_bytes"]))
        try:
            def _reject_nonfinite(tok: str) -> Any:
                raise ValueError(f"Non-standard JSON constant: {tok}")
            doc = json.loads(plain.decode("utf-8"), parse_constant=_reject_nonfinite)
        except Exception as exc:
            raise ValueError(f"Invalid UTF-8 JSON: {exc}") from exc

        if not isinstance(doc, dict):
            raise ValueError("Replay root must be a JSON object")
        map_name = safe_str(doc.get("map"), 96)
        frames = doc.get("frames")
        players = doc.get("players")
        if not map_name or not isinstance(frames, list) or len(frames) < 2 or not isinstance(players, list):
            raise ValueError("Missing required replay fields (map, frames>=2, players)")

        sha256 = hashlib.sha256(plain).hexdigest()
        now_ts = int(time.time())

        with self._lock, self._connect() as conn:
            existing = conn.execute("SELECT id, rel_path, size_gz FROM replays WHERE sha256 = ?", (sha256,)).fetchone()
            if existing:
                return {"ok": True, "id": existing["id"], "duplicate": True, "size_gz": existing["size_gz"]}

            doc_srv_name = safe_str(doc.get("server_name"), 80)
            doc_srv = safe_str(doc.get("server") or doc.get("server_tag"), 80)
            doc_inst = safe_str(doc.get("instance") or doc.get("instance_key"), 80)
            # Prioritize real in-game server_name (full UTF-8 inside JSON body) over folder-based header
            if doc_srv_name:
                server_tag = doc_srv_name
            elif doc_srv and doc_srv != doc_inst:
                server_tag = doc_srv
            else:
                server_tag = safe_str(server_override or doc_srv or doc_inst, 80)
            instance_key = safe_str(doc_inst or server_tag, 80)
            mode = safe_str(doc.get("mode") or "Replay", 64)
            is_coop = 1 if doc.get("is_coop") else 0
            started_utc = safe_str(doc.get("started_utc") or doc.get("started_at") or utc_now_iso(), 40)
            duration_ms = max(0, int(doc.get("duration_ms") or 0))
            unit_count = len(players)
            human_names: List[str] = []
            all_names: List[str] = []
            for p in players:
                if not isinstance(p, dict):
                    continue
                nm = safe_str(p.get("name"), 64)
                if nm:
                    all_names.append(nm)
                    if p.get("role") == "player":
                        human_names.append(nm)
            human_count = len(human_names)
            players_search = " ".join(all_names)[:2048]

            stamp = datetime.now(timezone.utc).strftime("%Y%m%d_%H%M%S")
            round_id = f"{stamp}_{sha256[:8]}"
            month_dir = datetime.now(timezone.utc).strftime("%Y-%m")
            rel_path = f"{month_dir}/{round_id}.replay.json.gz"
            dst_path = self.files_dir / rel_path
            dst_path.parent.mkdir(parents=True, exist_ok=True)
            tmp_path = dst_path.with_suffix(".tmp")
            tmp_path.write_bytes(gz_bytes)
            os.replace(str(tmp_path), str(dst_path))

            conn.execute(
                """
                INSERT INTO replays (
                    id, server_tag, instance_key, map, mode, is_coop,
                    started_utc, uploaded_ts, duration_ms, unit_count, human_count,
                    players_search, size_gz, sha256, rel_path
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    round_id, server_tag, instance_key, map_name, mode, is_coop,
                    started_utc, now_ts, duration_ms, unit_count, human_count,
                    players_search, len(gz_bytes), sha256, rel_path,
                ),
            )

        LOG.info("Ingested replay id=%s map=%s server=%s dur=%.1fs gz=%dB",
                 round_id, map_name, server_tag, duration_ms * 0.001, len(gz_bytes))
        return {"ok": True, "id": round_id, "duplicate": False, "size_gz": len(gz_bytes)}

    def ingest_health(self, raw_body: bytes, host_label: str = "") -> Dict[str, Any]:
        plain, _ = decompress_limited(raw_body, 256 * 1024)
        doc = json.loads(plain.decode("utf-8"))
        if not isinstance(doc, dict):
            raise ValueError("Health payload must be a JSON object")
        inst = safe_str(doc.get("instance") or doc.get("server_tag") or "default", 96)
        srv = safe_str(doc.get("server_name") or doc.get("server_tag") or inst, 96)
        host_clean = safe_str(host_label, 64)
        # Scope primary key by host_label so two hosts with identical instance names never overwrite each other
        db_inst = safe_str(f"{host_clean}/{inst}" if (host_clean and "/" not in inst) else inst, 128)
        status = safe_str(doc.get("status") or "unknown", 32)
        breaker = safe_str(doc.get("breaker") or "closed", 32)
        faults_total = int(doc.get("faults_total") or 0)
        trips = int(doc.get("consecutive_trips") or 0)
        map_name = safe_str(doc.get("map") or "", 96)
        rounds_saved = int(doc.get("rounds_saved") or 0)
        updated_utc = safe_str(doc.get("updated_utc") or utc_now_iso(), 40)
        now_ts = int(time.time())

        with self._lock, self._connect() as conn:
            # Auto-clean legacy unprefixed key for the same host+instance when upgrading hub
            if host_clean and db_inst != inst:
                conn.execute(
                    "DELETE FROM recorder_health WHERE instance_key = ? AND host_label = ?",
                    (inst, host_clean),
                )
            # Auto-clean a stale superseded key for the exact same (host, server_tag) (e.g. old colliding ContentExpansion -> ContentExpansion_p10560)
            if host_clean and srv and srv != inst:
                conn.execute(
                    "DELETE FROM recorder_health WHERE host_label = ? AND server_tag = ? AND instance_key != ? AND received_ts < ?",
                    (host_clean, srv, db_inst, now_ts - 45),
                )
            conn.execute(
                """
                INSERT INTO recorder_health (
                    instance_key, server_tag, host_label, status, breaker,
                    faults_total, consecutive_trips, map, rounds_saved,
                    updated_utc, received_ts, raw_json
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                ON CONFLICT(instance_key) DO UPDATE SET
                    server_tag=excluded.server_tag,
                    host_label=excluded.host_label,
                    status=excluded.status,
                    breaker=excluded.breaker,
                    faults_total=excluded.faults_total,
                    consecutive_trips=excluded.consecutive_trips,
                    map=excluded.map,
                    rounds_saved=excluded.rounds_saved,
                    updated_utc=excluded.updated_utc,
                    received_ts=excluded.received_ts,
                    raw_json=excluded.raw_json
                """,
                (
                    db_inst, srv, host_clean, status, breaker,
                    faults_total, trips, map_name, rounds_saved,
                    updated_utc, now_ts, json.dumps(doc, ensure_ascii=False)[:4096],
                ),
            )
        if breaker != "closed" or status == "stopped":
            LOG.warning("Recorder alert inst=%s server=%s status=%s breaker=%s faults=%d trips=%d",
                        db_inst, srv, status, breaker, faults_total, trips)
        return {"ok": True, "instance": db_inst, "status": status, "breaker": breaker}

    def list_replays(self, server: str = "", mode: str = "", map_name: str = "",
                     query: str = "", limit: int = 30, offset: int = 0) -> Dict[str, Any]:
        limit = max(1, min(100, int(limit)))
        offset = max(0, min(10000, int(offset)))
        where: List[str] = []
        args: List[Any] = []
        if server:
            where.append("server_tag = ?")
            args.append(server)
        if mode:
            where.append("mode = ?")
            args.append(mode)
        if map_name:
            where.append("map = ?")
            args.append(map_name)
        if query:
            like = f"%{query}%"
            where.append("(map LIKE ? OR server_tag LIKE ? OR players_search LIKE ?)")
            args.extend([like, like, like])
        w_sql = ("WHERE " + " AND ".join(where)) if where else ""

        with self._connect() as conn:
            total = conn.execute(f"SELECT COUNT(*) FROM replays {w_sql}", args).fetchone()[0]
            rows = conn.execute(
                f"""
                SELECT id, server_tag, map, mode, is_coop, started_utc,
                       uploaded_ts, duration_ms, unit_count, human_count, size_gz
                FROM replays {w_sql}
                ORDER BY uploaded_ts DESC
                LIMIT ? OFFSET ?
                """,
                args + [limit, offset],
            ).fetchall()
            servers = [r[0] for r in conn.execute(
                "SELECT DISTINCT server_tag FROM replays WHERE server_tag != '' ORDER BY server_tag"
            ).fetchall()]
            modes = [r[0] for r in conn.execute(
                "SELECT DISTINCT mode FROM replays WHERE mode != '' ORDER BY mode"
            ).fetchall()]

        return {
            "total": int(total),
            "retention_days": int(self.cfg["retention_days"]),
            "servers": servers,
            "modes": modes,
            "items": [dict(r) for r in rows],
        }

    def get_replay_file(self, round_id: str) -> Optional[Tuple[Path, str, int]]:
        if not ID_RE.match(round_id):
            return None
        with self._connect() as conn:
            row = conn.execute(
                "SELECT rel_path, sha256, size_gz FROM replays WHERE id = ?", (round_id,)
            ).fetchone()
        if not row:
            return None
        fp = (self.files_dir / row["rel_path"]).resolve()
        if not str(fp).startswith(str(self.files_dir)) or not fp.is_file():
            return None
        return fp, row["sha256"], int(row["size_gz"])

    def get_health_summary(self) -> Dict[str, Any]:
        now_ts = int(time.time())
        with self._connect() as conn:
            stat = conn.execute("SELECT COUNT(*), COALESCE(SUM(size_gz), 0) FROM replays").fetchone()
            rows = conn.execute("SELECT * FROM recorder_health ORDER BY server_tag, instance_key").fetchall()
        recorders = []
        any_alert = False
        for r in rows:
            age_sec = max(0, now_ts - int(r["received_ts"]))
            stale = age_sec > 300
            alert = stale or (r["breaker"] != "closed") or (r["status"] == "stopped")
            if alert:
                any_alert = True
            recorders.append({
                "instance": r["instance_key"],
                "server_tag": r["server_tag"],
                "host": r["host_label"],
                "status": "stale" if stale else r["status"],
                "breaker": r["breaker"],
                "faults_total": r["faults_total"],
                "consecutive_trips": r["consecutive_trips"],
                "map": r["map"],
                "rounds_saved": r["rounds_saved"],
                "updated_utc": r["updated_utc"],
                "age_sec": age_sec,
            })
        return {
            "ok": not any_alert,
            "generated_utc": utc_now_iso(),
            "retention_days": int(self.cfg["retention_days"]),
            "stored_replays": int(stat[0]),
            "stored_bytes": int(stat[1]),
            "recorders": recorders,
        }

    def prune_expired(self) -> Tuple[int, int]:
        """Remove replays older than retention_days or exceeding max_storage_mb."""
        ret_days = int(self.cfg.get("retention_days") or 30)
        max_bytes = int(self.cfg.get("max_storage_mb") or 0) * 1024 * 1024
        cutoff = int(time.time()) - max(1, ret_days) * 86400
        removed = 0
        freed = 0

        with self._lock, self._connect() as conn:
            # 1. Age-based pruning (default 30 days)
            old_rows = conn.execute(
                "SELECT id, rel_path, size_gz FROM replays WHERE uploaded_ts < ?", (cutoff,)
            ).fetchall()
            for r in old_rows:
                self._delete_one(conn, r["id"], r["rel_path"])
                removed += 1
                freed += int(r["size_gz"] or 0)

            # 2. Disk-quota pruning (oldest first)
            if max_bytes > 0:
                total_sz = conn.execute("SELECT COALESCE(SUM(size_gz), 0) FROM replays").fetchone()[0]
                if total_sz > max_bytes:
                    excess_rows = conn.execute(
                        "SELECT id, rel_path, size_gz FROM replays ORDER BY uploaded_ts ASC"
                    ).fetchall()
                    for r in excess_rows:
                        if total_sz <= max_bytes:
                            break
                        self._delete_one(conn, r["id"], r["rel_path"])
                        sz = int(r["size_gz"] or 0)
                        total_sz -= sz
                        removed += 1
                        freed += sz

        if removed > 0:
            LOG.info("Pruned %d expired/excess replays (freed %.2f MB)", removed, freed / (1024 * 1024))
        return removed, freed

    def _delete_one(self, conn: sqlite3.Connection, round_id: str, rel_path: str) -> None:
        conn.execute("DELETE FROM replays WHERE id = ?", (round_id,))
        fp = (self.files_dir / rel_path).resolve()
        try:
            if str(fp).startswith(str(self.files_dir)) and fp.is_file():
                fp.unlink()
        except OSError:
            pass


def verify_hmac(secret: str, ts_header: str, sig_header: str, body: bytes, skew_sec: int) -> bool:
    if not secret or secret == "CHANGE_ME_TO_A_LONG_RANDOM_SECRET":
        return False
    try:
        ts_val = int(ts_header)
    except Exception:
        return False
    if abs(int(time.time()) - ts_val) > skew_sec:
        return False
    mac = hmac.new(secret.encode("utf-8"), f"{ts_val}.".encode("ascii") + body, hashlib.sha256).hexdigest()
    return hmac.compare_digest(mac.lower(), (sig_header or "").strip().lower())


def make_handler(store: ReplayStore, cfg: Dict[str, Any]):
    allowed_origins = set(cfg.get("allowed_origins") or [])
    secret = str(cfg.get("ingest_secret") or "")
    admin_token = str(cfg.get("admin_token") or "")
    health_public = bool(cfg.get("health_public", False))
    max_upload = int(cfg.get("max_upload_bytes") or 6 * 1024 * 1024)
    skew = int(cfg.get("hmac_skew_sec") or 300)

    class ReplayHTTPHandler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        timeout = 30.0

        def setup(self) -> None:
            super().setup()
            try:
                self.request.settimeout(30.0)
            except OSError:
                pass

        def log_message(self, fmt: str, *args: Any) -> None:
            LOG.debug("%s - " + fmt, self.address_string(), *args)

        def _cors_headers(self) -> List[Tuple[str, str]]:
            origin = self.headers.get("Origin", "")
            if origin and ("*" in allowed_origins or origin in allowed_origins):
                return [("Access-Control-Allow-Origin", origin), ("Vary", "Origin")]
            return []

        def _send_json(self, code: int, payload: Dict[str, Any], cache_ctrl: str = "no-store") -> None:
            raw = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", cache_ctrl)
            self.send_header("X-Content-Type-Options", "nosniff")
            for k, v in self._cors_headers():
                self.send_header(k, v)
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(raw)

        def do_OPTIONS(self) -> None:
            self.send_response(HTTPStatus.NO_CONTENT)
            for k, v in self._cors_headers():
                self.send_header(k, v)
            self.send_header("Access-Control-Allow-Methods", "GET, HEAD, POST, OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Content-Type, X-Replay-Timestamp, X-Replay-Signature, X-Replay-Server, X-Admin-Token")
            self.send_header("Content-Length", "0")
            self.end_headers()

        def do_HEAD(self) -> None:
            self.do_GET()

        def do_GET(self) -> None:
            parsed = urlparse(self.path)
            path = parsed.path

            if path == "/api/replay/list":
                qs = parse_qs(parsed.query, keep_blank_values=False)
                server = safe_str((qs.get("server") or [""])[0], 80)
                mode = safe_str((qs.get("mode") or [""])[0], 64)
                map_name = safe_str((qs.get("map") or [""])[0], 96)
                query = safe_str((qs.get("q") or [""])[0], 64)
                try:
                    limit = int((qs.get("limit") or ["30"])[0])
                    offset = int((qs.get("offset") or ["0"])[0])
                except ValueError:
                    self._send_json(400, {"error": "invalid_pagination"})
                    return
                data = store.list_replays(server=server, mode=mode, map_name=map_name,
                                          query=query, limit=limit, offset=offset)
                self._send_json(200, data, cache_ctrl="no-store")
                return

            if path.startswith("/api/replay/data/"):
                round_id = path[len("/api/replay/data/"):]
                info = store.get_replay_file(round_id)
                if not info:
                    self._send_json(404, {"error": "not_found"})
                    return
                fp, sha256, _ = info
                etag = f'"{sha256[:24]}"'
                if self.headers.get("If-None-Match", "").strip() == etag:
                    self.send_response(304)
                    self.send_header("ETag", etag)
                    self.send_header("Cache-Control", "public, max-age=2592000, immutable")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                gz_bytes = fp.read_bytes()
                accept_enc = self.headers.get("Accept-Encoding", "").lower()
                if "gzip" in accept_enc:
                    body = gz_bytes
                    send_gz = True
                else:
                    body = gzip.decompress(gz_bytes)
                    send_gz = False
                self.send_response(200)
                self.send_header("Content-Type", "application/json; charset=utf-8")
                if send_gz:
                    self.send_header("Content-Encoding", "gzip")
                self.send_header("Vary", "Accept-Encoding")
                self.send_header("ETag", etag)
                self.send_header("Cache-Control", "public, max-age=2592000, immutable")
                self.send_header("X-Content-Type-Options", "nosniff")
                for k, v in self._cors_headers():
                    self.send_header(k, v)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                if self.command != "HEAD":
                    self.wfile.write(body)
                return

            if path == "/api/replay/health":
                is_local = self.client_address[0] in ("127.0.0.1", "::1")
                tok = self.headers.get("X-Admin-Token", "").strip()
                authorized = health_public or (admin_token and hmac.compare_digest(tok, admin_token)) or (not admin_token and is_local)
                if not authorized:
                    self._send_json(403, {"error": "forbidden"})
                    return
                self._send_json(200, store.get_health_summary(), cache_ctrl="no-store")
                return

            self._send_json(404, {"error": "not_found"})

        def do_POST(self) -> None:
            parsed = urlparse(self.path)
            path = parsed.path
            if path not in ("/api/replay/ingest", "/api/replay/health-ingest"):
                self._send_json(404, {"error": "not_found"})
                return

            try:
                clen = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                self._send_json(400, {"error": "invalid_content_length"})
                return
            if clen <= 0 or clen > max_upload:
                self._send_json(413, {"error": "payload_too_large"})
                return

            body = self.rfile.read(clen)
            ts_hdr = self.headers.get("X-Replay-Timestamp", "")
            sig_hdr = self.headers.get("X-Replay-Signature", "")
            if not verify_hmac(secret, ts_hdr, sig_hdr, body, skew):
                self._send_json(401, {"error": "invalid_signature"})
                return

            try:
                if path == "/api/replay/ingest":
                    raw_srv_hdr = self.headers.get("X-Replay-Server", "")
                    if "%" in raw_srv_hdr:
                        try:
                            from urllib.parse import unquote
                            raw_srv_hdr = unquote(raw_srv_hdr)
                        except Exception:
                            pass
                    srv_ov = safe_str(raw_srv_hdr, 80)
                    res = store.ingest_replay(body, server_override=srv_ov)
                else:
                    host_lbl = safe_str(self.headers.get("X-Replay-Host", ""), 64)
                    res = store.ingest_health(body, host_label=host_lbl)
            except ValueError as exc:
                self._send_json(400, {"error": str(exc)})
                return
            except Exception as exc:
                LOG.exception("Ingest error on %s", path)
                self._send_json(500, {"error": "internal_error"})
                return

            self._send_json(200, res)

    return ReplayHTTPHandler


def _app_dir() -> Path:
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent


def _resolve_config_path(raw_path: str) -> Path:
    p = Path(raw_path)
    if p.is_absolute():
        return p
    if getattr(sys, "frozen", False):
        cand = _app_dir() / p
        if cand.is_file():
            return cand
    if p.is_file():
        return p.resolve()
    cand2 = _app_dir() / p
    if cand2.is_file():
        return cand2
    return (_app_dir() / p) if getattr(sys, "frozen", False) else p.resolve()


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


def load_config(path: Optional[str]) -> Dict[str, Any]:
    cfg = dict(DEFAULT_CONFIG)
    base_dir = _app_dir()
    if path:
        cp = _resolve_config_path(path)
        if cp.is_file():
            with open(cp, "r", encoding="utf-8-sig") as f:
                user_cfg = json.load(f)
            if isinstance(user_cfg, dict):
                cfg.update(user_cfg)
            base_dir = cp.parent
    data_dir = Path(str(cfg.get("data_dir") or "./data"))
    if not data_dir.is_absolute():
        cfg["data_dir"] = str((base_dir / data_dir).resolve())
    return cfg


def start_prune_thread(store: ReplayStore, interval_sec: int, stop_ev: threading.Event) -> threading.Thread:
    def _loop() -> None:
        while not stop_ev.is_set():
            try:
                store.prune_expired()
            except Exception:
                LOG.exception("Prune sweep error")
            stop_ev.wait(max(60, interval_sec))

    t = threading.Thread(target=_loop, name="replay-pruner", daemon=True)
    t.start()
    return t


def main(argv: Optional[List[str]] = None) -> int:
    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8", errors="replace")
            sys.stderr.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass

    parser = argparse.ArgumentParser(description="SWAT4 2D Tactical Replay Hub Server")
    parser.add_argument("--config", default="config.hub.json", help="Path to JSON config file")
    parser.add_argument("--host", default=None, help="Override bind host")
    parser.add_argument("--port", type=int, default=None, help="Override bind port")
    parser.add_argument("--verbose", action="store_true", help="Enable debug logging")
    args = parser.parse_args(argv)

    logging.basicConfig(
        level=logging.DEBUG if args.verbose else logging.INFO,
        format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
    )
    try:
        cfg_path = _resolve_config_path(args.config)
        if not cfg_path.is_file():
            LOG.warning("Config file not found at %s — using built-in defaults.", cfg_path)
        cfg = load_config(str(cfg_path))
        if args.host:
            cfg["host"] = args.host
        if args.port:
            cfg["port"] = args.port

        if cfg["ingest_secret"] == "CHANGE_ME_TO_A_LONG_RANDOM_SECRET":
            LOG.warning("ingest_secret is still the placeholder! Set a strong random secret in %s before production.", cfg_path)

        _set_console_title(f"SWAT4 2D Replay Hub ({cfg['host']}:{int(cfg['port'])})")
        store = ReplayStore(cfg)
        stop_ev = threading.Event()
        start_prune_thread(store, int(cfg.get("prune_interval_sec") or 1800), stop_ev)

        server = ThreadingHTTPServer((cfg["host"], int(cfg["port"])), make_handler(store, cfg))
        LOG.info("SWAT4 Replay Hub listening on http://%s:%d (config=%s, data=%s, retention=%dd)",
                 cfg["host"], int(cfg["port"]), cfg_path, store.data_dir, int(cfg["retention_days"]))
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            LOG.info("Shutting down Replay Hub...")
        finally:
            stop_ev.set()
            server.server_close()
        return 0
    except Exception as exc:
        LOG.exception("Fatal startup error: %s", exc)
        _pause_if_interactive_frozen()
        return 1


if __name__ == "__main__":
    sys.exit(main())
