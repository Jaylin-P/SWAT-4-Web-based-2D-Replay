#!/usr/bin/env python3
"""Automated end-to-end test suite for replay_hub.py + replay_uploader.py."""
from __future__ import annotations

import gzip
import json
import os
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import replay_hub
import replay_uploader


def http_get(url: str, headers=None):
    req = urllib.request.Request(url, headers=headers or {}, method="GET")
    try:
        with urllib.request.urlopen(req, timeout=10) as r:
            return r.status, dict(r.headers), r.read()
    except urllib.error.HTTPError as e:
        return e.code, dict(e.headers), e.read()


def run_all_tests() -> None:
    with tempfile.TemporaryDirectory(prefix="s4r_test_") as tmp:
        tmp_path = Path(tmp)
        hub_cfg = dict(replay_hub.DEFAULT_CONFIG)
        hub_cfg["data_dir"] = str(tmp_path / "hub_data")
        hub_cfg["ingest_secret"] = "test_secret_0123456789abcdef0123456789abcdef"
        hub_cfg["admin_token"] = "admin_tok_xyz"
        hub_cfg["retention_days"] = 30

        store = replay_hub.ReplayStore(hub_cfg)
        srv = ThreadingHTTPServer(("127.0.0.1", 0), replay_hub.make_handler(store, hub_cfg))
        port = srv.server_address[1]
        base_url = f"http://127.0.0.1:{port}"
        th = threading.Thread(target=srv.serve_forever, daemon=True)
        th.start()

        try:
            # 1. Reject bad HMAC signature
            code, _ = replay_uploader.http_post_signed(f"{base_url}/api/replay/ingest", "wrong_secret", b"{}")
            assert code == 401, f"Expected 401 on bad HMAC, got {code}"

            # 2. Prepare watch dir with sample replay + health.json
            watch_dir = tmp_path / "game_replays" / "FRTE_COOP"
            watch_dir.mkdir(parents=True)
            sample_replay = {
                "schema": "swat4-2d-replay/v1",
                "map": "SP-Foodwall",
                "mode": "CO-OP",
                "is_coop": True,
                "duration_ms": 124500,
                "started_utc": "2026-12-20T02:00:00Z",
                "players": [
                    {"id": "P1", "name": "ShuDong", "role": "player", "team": "swat"},
                    {"id": "E1", "name": "Suspect #1", "role": "ai_suspect", "team": "sus"},
                ],
                "frames": [[0, [["P1", 0, 0, 0, 0, 100, 1, 0, "M4A1"]]], [1000, [["P1", 10, 0, 0, 0, 100, 1, 0, "M4A1"]]]],
                "events": [],
                "projectiles": [],
            }
            rep_file = watch_dir / "20261220_020000_SP-Foodwall_r1.replay.json"
            rep_file.write_text(json.dumps(sample_replay), encoding="utf-8")

            health_file = watch_dir / "health.json"
            health_file.write_text(json.dumps({
                "instance": "FRTE_COOP",
                "server_tag": "FRTE CO-OP #1",
                "status": "stopped",
                "breaker": "open",
                "faults_total": 8,
                "consecutive_trips": 3,
                "map": "SP-Foodwall",
                "rounds_saved": 12,
                "updated_utc": "2026-12-20T02:05:00Z",
            }), encoding="utf-8")

            up = replay_uploader.ReplayUploader({
                "hub_url": base_url,
                "ingest_secret": hub_cfg["ingest_secret"],
                "host_label": "s1",
                "watch_dirs": [str(tmp_path / "game_replays")],
                "server_name_map": {"FRTE_COOP": "FRTE CO-OP #1"},
                "state_file": str(tmp_path / "state.json"),
                "settle_sec": 0.0,
                "health_interval_sec": 60,
                "max_initial_age_days": 30,
            })

            # First scan registers file stability; second scan uploads
            r1, h1 = up.scan_once()
            r2, h2 = up.scan_once()
            assert (r1 + r2) == 1, f"Expected 1 replay uploaded, got {r1 + r2}"
            assert (h1 + h2) == 1, f"Expected 1 health uploaded, got {h1 + h2}"

            # Third scan should upload nothing (state ledger deduplication)
            r3, h3 = up.scan_once()
            assert r3 == 0 and h3 == 0, f"Expected 0 on repeat scan, got {r3}, {h3}"

            # 3. Verify GET /api/replay/list + filters
            code, _, raw = http_get(f"{base_url}/api/replay/list?q=ShuDong")
            assert code == 200
            lst = json.loads(raw.decode("utf-8"))
            assert lst["total"] == 1 and lst["retention_days"] == 30
            item = lst["items"][0]
            assert item["map"] == "SP-Foodwall" and item["server_tag"] == "FRTE CO-OP #1"
            round_id = item["id"]

            # 4. Verify Gzip download + ETag 304 + transparent plain download
            code, hdrs, gz_raw = http_get(f"{base_url}/api/replay/data/{round_id}", {"Accept-Encoding": "gzip"})
            assert code == 200 and hdrs.get("Content-Encoding") == "gzip"
            decoded = json.loads(gzip.decompress(gz_raw).decode("utf-8"))
            assert decoded["map"] == "SP-Foodwall"
            etag = hdrs.get("ETag")
            assert etag
            code304, _, _ = http_get(f"{base_url}/api/replay/data/{round_id}", {"If-None-Match": etag})
            assert code304 == 304, f"Expected 304, got {code304}"

            code_plain, hdrs_plain, plain_raw = http_get(f"{base_url}/api/replay/data/{round_id}", {"Accept-Encoding": "identity"})
            assert code_plain == 200 and "Content-Encoding" not in hdrs_plain
            assert json.loads(plain_raw.decode("utf-8"))["map"] == "SP-Foodwall"

            # 5. Path traversal rejected
            code_bad, _, _ = http_get(f"{base_url}/api/replay/data/..%2Freplays.db")
            assert code_bad == 404

            # 6. Health endpoint auth + tripped breaker alert
            code_unauth, _, _ = http_get(f"{base_url}/api/replay/health")
            assert code_unauth == 403
            code_h, _, raw_h = http_get(f"{base_url}/api/replay/health", {"X-Admin-Token": "admin_tok_xyz"})
            assert code_h == 200
            hdoc = json.loads(raw_h.decode("utf-8"))
            assert hdoc["ok"] is False and hdoc["stored_replays"] == 1
            assert hdoc["recorders"][0]["breaker"] == "open"

            # 7. 30-day retention pruner removes expired replay & file
            with store._connect() as conn:
                conn.execute("UPDATE replays SET uploaded_ts = ? WHERE id = ?", (int(time.time()) - 31 * 86400, round_id))
            removed, freed = store.prune_expired()
            assert removed == 1 and freed > 0
            code_gone, _, _ = http_get(f"{base_url}/api/replay/data/{round_id}")
            assert code_gone == 404

            # 8. Multi-instance same-host & cross-host health isolation + stale file skip + legacy key cleanup
            logs_dir = tmp_path / "game_replays" / "_Logs"
            logs_dir.mkdir(parents=True, exist_ok=True)
            # Simulate legacy colliding key from before upgrade (received 120s ago)
            with store._connect() as conn:
                conn.execute(
                    """
                    INSERT INTO recorder_health (
                        instance_key, server_tag, host_label, status, breaker,
                        faults_total, consecutive_trips, map, rounds_saved,
                        updated_utc, received_ts, raw_json
                    ) VALUES (?, ?, ?, 'ok', 'closed', 0, 0, 'SP-DrugLab', 0, '2026-12-23T00:00:00Z', ?, '{}')
                    """,
                    ("ContentExpansion", "[CN]SWAT4X COOP Server", "s1", int(time.time()) - 120),
                )
            # Legacy untouched file (>180s old) must be skipped by uploader
            legacy_hf = logs_dir / "Swat4ReplayRec_ContentExpansion_health.json"
            legacy_hf.write_text(json.dumps({
                "instance": "ContentExpansion",
                "server_name": "[CN]SWAT4X COOP Server",
                "status": "ok", "breaker": "closed", "map": "SP-DrugLab",
            }), encoding="utf-8")
            old_ts = time.time() - 300
            os.utime(str(legacy_hf), (old_ts, old_ts))

            # Two distinct TSS instances on s1 (p10520 PVP & p10560 COOP)
            (logs_dir / "Swat4ReplayRec_ContentExpansion_p10520_health.json").write_text(json.dumps({
                "instance": "ContentExpansion_p10520",
                "server_name": "[CN]SWAT4X PVP Server",
                "status": "ok", "breaker": "closed", "map": "MP-ABomb",
            }), encoding="utf-8")
            (logs_dir / "Swat4ReplayRec_ContentExpansion_p10560_health.json").write_text(json.dumps({
                "instance": "ContentExpansion_p10560",
                "server_name": "[CN]SWAT4X COOP Server",
                "status": "ok", "breaker": "closed", "map": "SP-DrugLab",
            }), encoding="utf-8")
            _, h_s1 = up.scan_once()
            assert h_s1 == 2, f"Expected exactly 2 fresh health uploads (legacy skipped), got {h_s1}"

            # Same instance key on s2 must NOT overwrite s1
            s2_logs = tmp_path / "s2_replays" / "_Logs"
            s2_logs.mkdir(parents=True, exist_ok=True)
            (s2_logs / "Swat4ReplayRec_ContentExpansion_p10520_health.json").write_text(json.dumps({
                "instance": "ContentExpansion_p10520",
                "server_name": "[CN]S2 TSS Server",
                "status": "ok", "breaker": "closed", "map": "MP-Foodwall",
            }), encoding="utf-8")
            up2 = replay_uploader.ReplayUploader({
                "hub_url": base_url,
                "ingest_secret": hub_cfg["ingest_secret"],
                "host_label": "s2",
                "watch_dirs": [str(tmp_path / "s2_replays")],
                "state_file": str(tmp_path / "state_s2.json"),
                "settle_sec": 0.0,
                "health_interval_sec": 60,
            })
            _, h_s2 = up2.scan_once()
            assert h_s2 == 1, f"Expected 1 s2 health upload, got {h_s2}"

            code_h2, _, raw_h2 = http_get(f"{base_url}/api/replay/health", {"X-Admin-Token": "admin_tok_xyz"})
            assert code_h2 == 200
            hdoc2 = json.loads(raw_h2.decode("utf-8"))
            inst_set = {r["instance"] for r in hdoc2["recorders"]}
            assert "ContentExpansion" not in inst_set, f"Legacy superseded key was not pruned: {inst_set}"
            assert "s1/ContentExpansion_p10520" in inst_set
            assert "s1/ContentExpansion_p10560" in inst_set
            assert "s2/ContentExpansion_p10520" in inst_set

            print("ALL 8 END-TO-END REPLAY-HUB + UPLOADER TESTS: PASS")
        finally:
            srv.shutdown()
            srv.server_close()


if __name__ == "__main__":
    run_all_tests()
