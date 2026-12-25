#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Generates a realistic 2-floor CQB building *.scan.json (same schema as scanner-dll/winmm.dll)
plus a matching 4v4 2D tactical replay *.replay.json for offline end-to-end testing without SWAT 4.
"""

import argparse
import json
import math
import os


def point_in_rect(x, y, r):
    return r[0] <= x <= r[2] and r[1] <= y <= r[3]


def dist_point_to_seg(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    c1 = vx * wx + vy * wy
    if c1 <= 0.0:
        return math.hypot(px - ax, py - ay)
    c2 = vx * vx + vy * vy
    if c2 <= c1:
        return math.hypot(px - bx, py - by)
    t = c1 / c2
    return math.hypot(px - (ax + t * vx), py - (ay + t * vy))


def ray_seg_intersect(ax, ay, bx, by, cx, cy, dx, dy):
    """Return intersection (t, ix, iy, nx, ny) between ray A->B and segment C->D, or None."""
    rx, ry = bx - ax, by - ay
    sx, sy = dx - cx, dy - cy
    denom = rx * sy - ry * sx
    if abs(denom) < 1e-6:
        return None
    qpx, qpy = cx - ax, cy - ay
    t = (qpx * sy - qpy * sx) / denom
    u = (qpx * ry - qpy * rx) / denom
    if 0.0 <= t <= 1.0 and 0.0 <= u <= 1.0:
        slen = math.hypot(sx, sy)
        nx, ny = -sy / slen, sx / slen
        if nx * rx + ny * ry > 0.0:
            nx, ny = -nx, -ny
        return (t, ax + t * rx, ay + t * ry, nx, ny)
    return None


def generate_mock_scan(out_scan_path):
    """Build synthetic scan data for a 2-floor CQB house (1F lobby/dining/yard/stairs + 2F offices/bomb room)."""
    step = 16.0

    # 1F (Z = 0) walkable area, solid walls, and low cover
    # Bounds roughly X: [-640, 640], Y: [-480, 480]
    f1_walls = [
        # Outer walls (includes bottom-left 45-deg diagonal wall to test diagonal vector fitting)
        (-600, -440, 600, -440),
        (600, -440, 600, 440),
        (600, 440, -340, 440),
        (-340, 440, -600, 180),   # 45-deg diagonal outer wall
        (-600, 180, -600, -440),
        # Front building facade (Y = -200, with two doorway openings)
        (-600, -200, -140, -200),
        (-60, -200, 260, -200),
        (340, -200, 600, -200),
        # 1F interior partitions: Lobby | Dining | Storage | Stairwell
        (-180, -200, -180, 100),
        (-180, 180, -180, 440),
        (200, -200, 200, 40),
        (200, 120, 200, 440),
        (-180, 140, 20, 140),
        (100, 140, 200, 140),
        # Stairwell walls (X=380..600, Y=120..440, doorway at Y=180..260)
        (380, 120, 380, 180),
        (380, 260, 380, 440),
        (380, 120, 600, 120),
    ]
    # 1F low cover (reception desk, SWAT van, dining booths, storage shelves)
    f1_covers = [
        # Outdoor SWAT van outline
        (-420, -360, -240, -360), (-240, -360, -240, -290),
        (-240, -290, -420, -290), (-420, -290, -420, -360),
        # Lobby L-shaped reception counter
        (-60, -60, 110, -60), (110, -60, 110, 30),
        # Dining room booth cover
        (-460, -60, -320, -60), (-320, -60, -320, 10),
        (-460, 10, -320, 10), (-460, 10, -460, -60),
        # Storage room racks
        (320, -90, 500, -90), (320, -20, 500, -20),
    ]

    # 2F (Z = 180) offices + corridor + bomb room + stairwell landing
    f2_walls = [
        (-560, -200, 600, -200),
        (600, -200, 600, 440),
        (600, 440, -340, 440),
        (-340, 440, -560, 220),
        (-560, 220, -560, -200),
        # 2F central corridor north & south walls
        (-560, 40, -260, 40),
        (-180, 40, 160, 40),
        (240, 40, 380, 40),
        (-120, -200, -120, 40),
        (200, -200, 200, -100),
        (200, -20, 200, 40),
        # 2F south finance / bomb room
        (-160, 160, -160, 440),
        (-160, 160, -40, 160),
        (40, 160, 260, 160),
        (260, 160, 260, 440),
        # 2F stairwell partition (opens west)
        (380, 120, 600, 120),
        (380, 120, 380, 200),
        (380, 320, 380, 440),
    ]
    f2_covers = [
        # Bomb room conference table
        (-40, 270, 140, 270), (140, 270, 140, 340),
        (140, 340, -40, 340), (-40, 340, -40, 270),
        # North office desks
        (-440, -120, -280, -120), (-280, -120, -280, -70),
        (-280, -70, -440, -70), (-440, -70, -440, -120),
        # Corridor sandbags / cover
        (30, 80, 110, 80),
    ]

    cover_boxes_1f = [
        (-420, -360, -240, -290),
        (-460, -60, -320, 10),
    ]
    cover_boxes_2f = [
        (-40, 270, 140, 340),
        (-440, -120, -280, -70),
    ]

    cells = []
    wall_hits = []

    def in_f1(x, y):
        if x < -600 or x > 600 or y < -440 or y > 440:
            return False
        # Chamfered bottom-left corner: line from (-600,180) to (-340,440) => y - x <= 780
        if (y - x) > 780:
            return False
        for b in cover_boxes_1f:
            if point_in_rect(x, y, b):
                return False
        return True

    def in_f2(x, y):
        if x < -560 or x > 600 or y < -200 or y > 440:
            return False
        if (y - x) > 780:
            return False
        for b in cover_boxes_2f:
            if point_in_rect(x, y, b):
                return False
        return True

    def scan_floor(z_base, in_fn, walls, covers, stair_rect):
        gx_min, gx_max = int(-620 // step), int(620 // step)
        gy_min, gy_max = int(-460 // step), int(460 // step)
        dirs = [(1, 0), (-1, 0), (0, 1), (0, -1)]
        for gx in range(gx_min, gx_max + 1):
            for gy in range(gy_min, gy_max + 1):
                cx = (gx + 0.5) * step
                cy = (gy + 0.5) * step
                if not in_fn(cx, cy):
                    continue
                z = z_base
                if stair_rect and point_in_rect(cx, cy, stair_rect):
                    # Simulated stair slope elevation
                    t = max(0.0, min(1.0, (cy - stair_rect[1]) / (stair_rect[3] - stair_rect[1])))
                    z = z_base + (t * 70.0 if z_base == 0.0 else -(1.0 - t) * 70.0)

                wmask = 0
                cmask = 0
                for d_idx, (dx, dy) in enumerate(dirs):
                    nx = cx + dx * step
                    ny = cy + dy * step
                    best_w = None
                    for s in walls:
                        hit = ray_seg_intersect(cx, cy, nx, ny, s[0], s[1], s[2], s[3])
                        if hit and (best_w is None or hit[0] < best_w[0]):
                            best_w = hit
                    if best_w:
                        wmask |= (1 << d_idx)
                        wall_hits.append([round(best_w[1], 1), round(best_w[2], 1), int(round(z)), round(best_w[3], 3), round(best_w[4], 3), 0])
                        continue
                    best_c = None
                    for s in covers:
                        hit = ray_seg_intersect(cx, cy, nx, ny, s[0], s[1], s[2], s[3])
                        if hit and (best_c is None or hit[0] < best_c[0]):
                            best_c = hit
                    if best_c:
                        cmask |= (1 << d_idx)
                        wall_hits.append([round(best_c[1], 1), round(best_c[2], 1), int(round(z)), round(best_c[3], 3), round(best_c[4], 3), 1])
                cells.append([gx, gy, int(round(z)), wmask, cmask])

    scan_floor(0.0, in_f1, f1_walls, f1_covers, (410, 140, 580, 420))
    scan_floor(180.0, in_f2, f2_walls, f2_covers, (410, 140, 580, 420))

    doors = [
        {"id": 1, "x": -100.0, "y": -200.0, "z": 0.0, "yaw": 0, "w": 80.0, "dbl": 1, "name": "FrontMainDoor", "cls": "SwatDoubleDoor"},
        {"id": 2, "x": 300.0, "y": -200.0, "z": 0.0, "yaw": 0, "w": 72.0, "dbl": 0, "name": "EastSideDoor", "cls": "SwatDoor"},
        {"id": 3, "x": -180.0, "y": 140.0, "z": 0.0, "yaw": 16384, "w": 72.0, "dbl": 0, "name": "CafeBackDoor", "cls": "SwatDoor"},
        {"id": 4, "x": 60.0, "y": 140.0, "z": 0.0, "yaw": 0, "w": 72.0, "dbl": 0, "name": "LobbySouthDoor", "cls": "SwatDoor"},
        {"id": 5, "x": 200.0, "y": 80.0, "z": 0.0, "yaw": 16384, "w": 72.0, "dbl": 0, "name": "StorageDoor", "cls": "SwatDoor"},
        {"id": 6, "x": 380.0, "y": 220.0, "z": 0.0, "yaw": 16384, "w": 76.0, "dbl": 0, "name": "StairDoor1F", "cls": "SwatDoor"},
        {"id": 7, "x": 380.0, "y": 260.0, "z": 180.0, "yaw": 16384, "w": 76.0, "dbl": 0, "name": "StairDoor2F", "cls": "SwatDoor"},
        {"id": 8, "x": -220.0, "y": 40.0, "z": 180.0, "yaw": 0, "w": 72.0, "dbl": 0, "name": "OfficeWestDoor", "cls": "SwatDoor"},
        {"id": 9, "x": 200.0, "y": -60.0, "z": 180.0, "yaw": 16384, "w": 72.0, "dbl": 0, "name": "ServerRoomDoor", "cls": "SwatDoor"},
        {"id": 10, "x": 0.0, "y": 160.0, "z": 180.0, "yaw": 0, "w": 76.0, "dbl": 0, "name": "BombRoomDoor", "cls": "SwatDoor"},
    ]

    pois = [
        {"kind": "spawn", "x": -480.0, "y": -340.0, "z": 0.0, "yaw": 16384, "label": "SWATStart_A"},
        {"kind": "spawn", "x": 280.0, "y": -340.0, "z": 0.0, "yaw": 16384, "label": "SWATStart_B"},
        {"kind": "spawn", "x": 40.0, "y": 320.0, "z": 0.0, "yaw": 49152, "label": "SuspectStart_1F"},
        {"kind": "spawn", "x": -340.0, "y": -100.0, "z": 180.0, "yaw": 16384, "label": "SuspectStart_2F"},
        {"kind": "bomb", "x": 50.0, "y": 380.0, "z": 180.0, "yaw": 0, "label": "BombSite_A"},
        {"kind": "vip_goal", "x": -520.0, "y": -390.0, "z": 0.0, "yaw": 0, "label": "Extraction"},
    ]

    scan = {
        "format": "swat4-lidar-scan-v1",
        "map": "Mock-CQB-House",
        "title": "Mock 2-Floor CQB Tactical House",
        "grid_step": step,
        "floor_layer_bin": 72.0,
        "low_ray_height": 22.0,
        "high_ray_height": 56.0,
        "trace_flags": 132,
        "doors": doors,
        "pois": pois,
        "nav_z": [0, 0, 0, 180, 180],
        "cells": cells,
        "wall_hits": wall_hits,
    }

    os.makedirs(os.path.dirname(os.path.abspath(out_scan_path)), exist_ok=True)
    with open(out_scan_path, "w", encoding="utf-8") as f:
        json.dump(scan, f, ensure_ascii=False, separators=(",", ":"))
    return scan


def lerp(a, b, t):
    return a + (b - a) * t


def sample_path(waypoints, t_sec):
    """waypoints: [(t, x, y, z, yaw_deg, hp, flags, eq), ...]"""
    if t_sec <= waypoints[0][0]:
        return waypoints[0][1:]
    for i in range(len(waypoints) - 1):
        w0, w1 = waypoints[i], waypoints[i + 1]
        if w0[0] <= t_sec <= w1[0]:
            span = max(w1[0] - w0[0], 1e-4)
            a = (t_sec - w0[0]) / span
            x = lerp(w0[1], w1[1], a)
            y = lerp(w0[2], w1[2], a)
            z = lerp(w0[3], w1[3], a)
            # Shortest-angle interpolation
            dyaw = ((w1[4] - w0[4] + 540.0) % 360.0) - 180.0
            yaw = (w0[4] + dyaw * a) % 360.0
            hp = w0[5] if a < 0.99 else w1[5]
            flags = w0[6] if a < 0.99 else w1[6]
            eq = w0[7] if a < 0.99 else w1[7]
            return (x, y, z, yaw, hp, flags, eq)
    return waypoints[-1][1:]


def generate_mock_replay(out_replay_path):
    """Generate a 45s 4Hz (180-frame) 4v4 2-floor mock CQB replay (breach, flash, firefight, arrest, bomb defusal)."""
    # flags bitmask: bit0=crouch, bit1=dead, bit2=incap, bit3=arrested, bit4=flashed, bit5=gassed
    players = [
        {"id": 1, "name": "Alpha-1", "team": 0, "callsign": "A1"},
        {"id": 2, "name": "Alpha-2", "team": 0, "callsign": "A2"},
        {"id": 3, "name": "Bravo-1", "team": 0, "callsign": "B1"},
        {"id": 4, "name": "Bravo-2", "team": 0, "callsign": "B2"},
        {"id": 5, "name": "Viper", "team": 1, "callsign": "S1"},
        {"id": 6, "name": "Kobra", "team": 1, "callsign": "S2"},
        {"id": 7, "name": "Ghost", "team": 1, "callsign": "S3"},
        {"id": 8, "name": "Rook", "team": 1, "callsign": "S4"},
    ]

    tracks = {
        # Alpha-1: Breach front door -> flashbang -> neutralize Viper in lobby -> climb stairs -> defuse 2F bomb
        1: [
            (0.0, -340, -330, 0, 45, 100, 0, "M4A1"),
            (4.0, -110, -240, 0, 88, 100, 1, "C2 Charge"),
            (6.5, -100, -230, 0, 90, 100, 0, "Flashbang"),
            (9.0, -100, -120, 0, 75, 100, 0, "M4A1"),
            (13.0, -30, 40, 0, 35, 82, 0, "M4A1"),
            (18.0, 160, 80, 0, 10, 82, 0, "M4A1"),
            (23.0, 340, 210, 0, 0, 82, 0, "M4A1"),
            (27.0, 480, 200, 50, 90, 82, 0, "M4A1"),
            (31.0, 480, 350, 150, 175, 82, 0, "M4A1"),
            (35.0, 280, 120, 180, 180, 82, 0, "M4A1"),
            (39.0, 10, 125, 180, 90, 68, 1, "M4A1"),
            (42.0, 45, 360, 180, 90, 68, 1, "Toolkit"),
            (45.0, 45, 360, 180, 90, 68, 1, "Toolkit"),
        ],
        # Alpha-2: Enter west dining room -> tase & arrest Kobra -> hold 1F
        2: [
            (0.0, -430, -320, 0, 60, 100, 0, "MP5"),
            (5.5, -140, -235, 0, 100, 100, 1, "MP5"),
            (9.5, -140, -110, 0, 140, 100, 0, "MP5"),
            (14.0, -230, 80, 0, 170, 100, 0, "Taser"),
            (18.0, -360, 120, 0, 130, 100, 0, "Handcuffs"),
            (21.0, -390, 180, 0, 120, 100, 1, "Handcuffs"),
            (26.0, -260, 150, 0, 30, 100, 0, "MP5"),
            (34.0, 100, 100, 0, 5, 100, 0, "MP5"),
            (45.0, 220, 200, 0, 15, 100, 0, "MP5"),
        ],
        # Bravo-1: Enter east storage -> CS gas -> push stairs -> neutralize Ghost on 2F
        3: [
            (0.0, 290, -340, 0, 90, 100, 0, "UMP45"),
            (5.0, 300, -230, 0, 90, 100, 1, "UMP45"),
            (8.5, 300, -130, 0, 95, 100, 0, "CS Gas"),
            (13.0, 270, 30, 0, 110, 100, 0, "UMP45"),
            (19.0, 330, 210, 0, 10, 100, 0, "UMP45"),
            (24.0, 490, 210, 60, 90, 100, 0, "UMP45"),
            (28.0, 490, 360, 165, 180, 100, 0, "UMP45"),
            (32.0, 310, 100, 180, 185, 100, 0, "UMP45"),
            (35.5, 140, 100, 180, 175, 54, 0, "UMP45"),
            (39.0, -10, 115, 180, 95, 54, 0, "UMP45"),
            (45.0, -40, 210, 180, 60, 54, 1, "UMP45"),
        ],
        # Bravo-2: Cover east entry -> trades with Rook at 2F stairwell and goes down
        4: [
            (0.0, 350, -330, 0, 95, 100, 0, "Benelli M4"),
            (6.0, 330, -230, 0, 105, 100, 0, "Benelli M4"),
            (12.0, 350, -60, 0, 120, 100, 0, "Benelli M4"),
            (20.0, 350, 180, 0, 30, 100, 0, "Benelli M4"),
            (26.0, 500, 250, 100, 90, 100, 0, "Benelli M4"),
            (30.5, 430, 270, 180, 195, 100, 0, "Benelli M4"),
            (33.5, 340, 230, 180, 200, 0, 2, "Benelli M4"),
            (45.0, 340, 230, 180, 200, 0, 2, "Benelli M4"),
        ],
        # Suspect 1 (Viper): Holds 1F reception -> flashed -> eliminated by Alpha-1
        5: [
            (0.0, 40, 30, 0, 260, 100, 1, "AK-47"),
            (7.5, 35, 35, 0, 255, 100, 1, "AK-47"),
            (8.2, 35, 35, 0, 230, 100, 16, "AK-47"),   # flashed
            (11.5, 65, 60, 0, 225, 100, 0, "AK-47"),
            (12.8, 70, 65, 0, 220, 0, 2, "AK-47"),     # dead
            (45.0, 70, 65, 0, 220, 0, 2, "AK-47"),
        ],
        # Suspect 2 (Kobra): Holds west dining -> tased & arrested by Alpha-2
        6: [
            (0.0, -340, 160, 0, 350, 100, 0, "TEC-9"),
            (11.0, -370, 190, 0, 340, 100, 1, "TEC-9"),
            (16.5, -400, 195, 0, 320, 75, 0, "TEC-9"),
            (18.5, -400, 195, 0, 310, 75, 8, "None"),  # arrested
            (45.0, -400, 195, 0, 310, 75, 8, "None"),
        ],
        # Suspect 3 (Ghost): Holds 2F north office -> pushes corridor -> incapacitated by Bravo-1
        7: [
            (0.0, -240, -60, 180, 90, 100, 0, "M4A1"),
            (22.0, -210, 20, 180, 40, 100, 0, "M4A1"),
            (30.0, -140, 95, 180, 5, 100, 1, "M4A1"),
            (35.0, -90, 95, 180, 0, 100, 1, "M4A1"),
            (36.0, -90, 95, 180, 0, 0, 4, "M4A1"),     # incapacitated
            (45.0, -90, 95, 180, 0, 0, 4, "M4A1"),
        ],
        # Suspect 4 (Rook): Holds 2F bomb room -> ambushes Bravo-2 -> eliminated by Alpha-1
        8: [
            (0.0, 80, 310, 180, 270, 100, 1, "Shotgun"),
            (25.0, 200, 140, 180, 30, 100, 0, "Shotgun"),
            (31.5, 290, 180, 180, 20, 100, 1, "Shotgun"),
            (34.5, 180, 175, 180, 180, 100, 0, "Shotgun"),
            (37.5, 60, 230, 180, 270, 100, 1, "Shotgun"),
            (39.8, 55, 240, 180, 265, 0, 2, "Shotgun"),
            (45.0, 55, 240, 180, 265, 0, 2, "Shotgun"),
        ],
    }

    hz = 4
    duration_sec = 45.0
    frames = []
    steps = int(duration_sec * hz) + 1
    for i in range(steps):
        t_ms = int(round(i * (1000.0 / hz)))
        t_sec = t_ms / 1000.0
        row = []
        for p in players:
            pid = p["id"]
            x, y, z, yaw, hp, flags, eq = sample_path(tracks[pid], t_sec)
            row.append([pid, round(x, 1), round(y, 1), round(z, 1), int(round(yaw)), int(hp), int(flags), eq])
        frames.append([t_ms, row])

    events = [
        [5200, "door", 1, "breached", 1, -100, -200, 0],
        [7200, "nade_throw", "flash", 1, -100, -210, 0, 15, 10, 0],
        [8200, "nade_boom", "flash", 1, 15, 10, 0, 240],
        [9800, "door", 2, "open", 3, 300, -200, 0],
        [10200, "nade_throw", "gas", 3, 295, -120, 0, 260, 40, 0],
        [11400, "nade_boom", "gas", 3, 260, 40, 0, 190],
        [12100, "fire", 5, 65, 60, 0, -45, 25, 0],
        [12400, "fire", 1, -40, 20, 0, 68, 62, 0],
        [12800, "kill", 1, 5, 70, 65, 0, "M4A1"],
        [15200, "door", 3, "open", 2, -180, 140, 0],
        [16800, "fire", 2, -320, 105, 0, -400, 195, 0],
        [18500, "arrest", 2, 6, -400, 195, 0, "Handcuffs"],
        [21800, "door", 6, "open", 3, 380, 220, 0],
        [29200, "door", 7, "open", 3, 380, 260, 180],
        [33000, "fire", 8, 290, 180, 180, 345, 232, 180],
        [33500, "kill", 8, 4, 340, 230, 180, "Shotgun"],
        [35200, "fire", 7, -90, 95, 180, 145, 100, 180],
        [35600, "fire", 3, 140, 100, 180, -90, 95, 180],
        [36000, "incap", 3, 7, -90, 95, 180, "UMP45"],
        [38400, "door", 10, "breached", 1, 0, 160, 180],
        [39200, "fire", 8, 55, 240, 180, 10, 125, 180],
        [39500, "fire", 1, 10, 125, 180, 55, 240, 180],
        [39800, "kill", 1, 8, 55, 240, 180, "M4A1"],
        [44200, "bomb_defused", 1, 50, 380, 180],
    ]

    replay = {
        "format": "swat4-replay-2d-v1",
        "map": "Mock-CQB-House",
        "mode": "Rapid Deployment (Mock)",
        "hz": hz,
        "duration_ms": int(duration_sec * 1000),
        "players": players,
        "frames": frames,
        "events": events,
    }

    os.makedirs(os.path.dirname(os.path.abspath(out_replay_path)), exist_ok=True)
    with open(out_replay_path, "w", encoding="utf-8") as f:
        json.dump(replay, f, ensure_ascii=False, separators=(",", ":"))
    return replay


def main():
    parser = argparse.ArgumentParser(description="Generate mock SWAT4 LiDAR scan & 2D replay for end-to-end testing")
    parser.add_argument("--scan-out", required=True, help="Output path for mock *.scan.json")
    parser.add_argument("--replay-out", required=True, help="Output path for mock *.replay.json")
    args = parser.parse_args()

    scan = generate_mock_scan(args.scan_out)
    rep = generate_mock_replay(args.replay_out)
    print(f"[OK] Mock scan: {args.scan_out} ({len(scan['cells'])} cells, {len(scan['wall_hits'])} wall_hits, {len(scan['doors'])} doors)")
    print(f"[OK] Mock replay: {args.replay_out} ({len(rep['frames'])} frames, {len(rep['events'])} events)")


if __name__ == "__main__":
    main()
