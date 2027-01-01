#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
SWAT4 2D LiDAR 扫描数据 -> CS2 赛事风多层矢量战术蓝图生成器 (纯标准库，零第三方依赖)
================================================================================
输入:  由 scanner-dll/ddraw.dll 生成的 *.scan.json
输出:  <out_dir>/<map>/meta.json + floor_<id>.svg (每层独立矢量蓝图，坐标 1:1 严格对齐)

核心特性:
  1. 自动 Z 轴直方图峰值聚类识别多层高度区间 (#1 / #2 / #3... 按从低到高排序) 与切换分界线;
  2. 可行走网格水平游程合并 (Run-Length Merging) + 楼梯斜坡高亮标记;
  3. 基于射线命中点 + 墙体法线 (nx, ny) 的共线矢量拟合, 还原斜墙与锐利建筑轮廓;
  4. 自动区分实墙 (高亮白线) 与矮掩体/车/柜台/窗台 (细灰线), 叠绘门框与战术点位 (POI)。

用法:
  python build_blueprint.py input.scan.json -o output_dir
"""

import argparse
from collections import Counter, defaultdict
import json
import math
import os
import sys


def detect_hybrid_floors(cells, grid_step=12.0, layer_bin=72.0, doors=None):
    """
    智能混合分层 v2.2 (Hybrid Smart Floor Layering):
      - Pass 0 (单层短路):    无实质垂直叠层 (stacked_cols_100 < 80) 直接合并为连续单层，避免户外斜坡等高线切片。
      - Mode 1 (global_z):    堆叠感知全局 Z 切片 + 平层校验的碰撞驱动补峰 (解开居中通吃/大图遗漏的真实楼层)
                              + 一次性同步折叠 0 门非平层旋转楼梯间过渡噪声层。
      - Mode 2 (relative):    地形相对堆叠分层，增加非平层起伏度校验 (top4_share32 < 0.72)，仅用于大起伏山地
                              户外村庄图（防平层/阶梯建筑误入），并输出 48 UU 宏格 stack_splits 供运行时归层。
    返回: (floor_mode, floors, cell_floor_indices, stack_splits_meta, rel_tile_map)
    """
    if not cells:
        return (
            "global_z",
            [{"id": "L1", "label": "#1", "z_peak": 0.0, "z_min": -10000.0, "z_max": 10000.0}],
            [],
            None,
            None,
        )

    doors = doors or []
    by_xy = defaultdict(list)
    z32_hist = Counter()
    z_min_all = 1e9
    z_max_all = -1e9
    for idx, c in enumerate(cells):
        z = float(c[2])
        if z < z_min_all:
            z_min_all = z
        if z > z_max_all:
            z_max_all = z
        by_xy[(c[0], c[1])].append((z, idx))
        z32_hist[int(math.floor(z / 32.0))] += 1

    top4_share32 = sum(sorted(z32_hist.values(), reverse=True)[:4]) / max(1, len(cells))

    merge_dz = max(layer_bin * 0.72, 52.0)
    unique_xy = len(by_xy)
    cell_floor = [0] * len(cells)
    stacked_cols = []  # ((gx, gy), [avg_z0, avg_z1, ...])
    stacked_cols_100 = 0
    stack_level_counts = Counter()
    s_hist = Counter()
    s_zsum = Counter()
    g_hist = Counter()
    g_zsum = Counter()
    total_stacked_cells = 0

    for xy, raw in by_xy.items():
        if len(raw) == 1:
            z0 = raw[0][0]
            stack_level_counts[0] += 1
            b = int(math.floor(z0 / 16.0))
            g_hist[b] += 1
            g_zsum[b] += z0
            cell_floor[raw[0][1]] = 0
            continue

        raw.sort(key=lambda item: item[0])
        zs = []
        acc = raw[0][0]
        cnt = 1
        lvl = 0
        cell_floor[raw[0][1]] = 0
        for z, ci in raw[1:]:
            if z - (acc / cnt) < merge_dz:
                acc += z
                cnt += 1
                cell_floor[ci] = lvl
            else:
                zs.append(acc / cnt)
                lvl += 1
                acc = z
                cnt = 1
                cell_floor[ci] = lvl
        zs.append(acc / cnt)

        for l_idx, z in enumerate(zs):
            stack_level_counts[l_idx] += 1
            b = int(math.floor(z / 16.0))
            g_hist[b] += 1
            g_zsum[b] += z
        if len(zs) >= 2:
            stacked_cols.append((xy, zs))
            total_stacked_cells += len(zs)
            for z in zs:
                b = int(math.floor(z / 16.0))
                s_hist[b] += 1
                s_zsum[b] += z
            if zs[-1] - zs[0] >= 100.0:
                stacked_cols_100 += 1

    eff_max_stack = 1
    for lvl, cnt in sorted(stack_level_counts.items()):
        if lvl == 0 or cnt >= 150:
            eff_max_stack = max(eff_max_stack, lvl + 1)

    min_sep = max(layer_bin * 1.85, 135.0)
    stacked_ratio = len(stacked_cols) / max(1, unique_xy)
    z_span = z_max_all - z_min_all

    def _build_bounds(peaks):
        return [(peaks[i] + peaks[i + 1]) * 0.5 for i in range(len(peaks) - 1)]

    def _find_fl(z, bounds):
        for i, hi in enumerate(bounds):
            if z < hi:
                return i
        return len(bounds)

    # --- Pass 0: Zero/Tiny Vertical Stacking -> Single Continuous Floor ---
    if stacked_cols_100 < 80:
        g_tot = sum(g_hist.values())
        m1_peaks = [(sum(g_zsum.values()) / g_tot) if g_tot > 0 else ((z_min_all + z_max_all) * 0.5)]
        use_relative = False
    else:
        # --- Mode 1 Pass 1: Stacked-Aware Global Z-Slicing ---
        m1_peaks = []
        if total_stacked_cells > 0:
            min_s_share = max(180, int(total_stacked_cells * 0.015))
            for b in sorted(s_hist.keys(), key=lambda x: (-s_hist[x], x)):
                near = sum(s_hist[k] for k in range(b - 2, b + 3))
                if near < min_s_share:
                    continue
                pz = s_zsum[b] / s_hist[b]
                if all(abs(pk - pz) >= min_sep for pk in m1_peaks):
                    m1_peaks.append(pz)
        min_g_share = max(300, int(len(cells) * 0.06))
        for b in sorted(g_hist.keys(), key=lambda x: (-g_hist[x], x)):
            near = sum(g_hist[k] for k in range(b - 2, b + 3))
            if near < min_g_share:
                continue
            pz = g_zsum[b] / g_hist[b]
            if all(abs(pk - pz) >= min_sep for pk in m1_peaks):
                m1_peaks.append(pz)
        if not m1_peaks:
            m1_peaks = [(z_min_all + z_max_all) * 0.5]
        m1_peaks.sort()

        raw_bounds = _build_bounds(m1_peaks)
        m1_collide = 0
        for _, zs in stacked_cols:
            for i in range(len(zs) - 1):
                if _find_fl(zs[i], raw_bounds) == _find_fl(zs[i + 1], raw_bounds):
                    m1_collide += 1
                    break
        collide_ratio = (m1_collide / len(stacked_cols)) if stacked_cols else 0.0

        # Mode 2 (Terrain-Relative): strictly require genuinely hilly terrain (top4_share32 < 0.72)
        use_relative = (
            len(stacked_cols) >= 150
            and stacked_ratio < 0.08
            and z_span >= 600.0
            and top4_share32 < 0.72
            and (len(m1_peaks) > eff_max_stack or collide_ratio > 0.10)
        )

        # --- Mode 1 Pass 2: Flat-Floor-Verified Collision-Driven Story Rescue ---
        if not use_relative:
            for _ in range(5):
                bounds = _build_bounds(m1_peaks)
                fl_col_pairs = defaultdict(list)
                for _, zs in stacked_cols:
                    for i in range(len(zs) - 1):
                        if zs[i + 1] - zs[i] >= min_sep:
                            f1 = _find_fl(zs[i], bounds)
                            f2 = _find_fl(zs[i + 1], bounds)
                            if f1 == f2:
                                fl_col_pairs[f1].append((zs[i], zs[i + 1]))
                                break
                if not fl_col_pairs:
                    break
                _, pairs = max(fl_col_pairs.items(), key=lambda kv: (len(kv[1]), -kv[0]))
                if len(pairs) < 250:
                    break

                lo_hist = Counter()
                lo_zsum = defaultdict(float)
                hi_hist = Counter()
                hi_zsum = defaultdict(float)
                for zl, zh in pairs:
                    bl = int(math.floor(zl / 16.0))
                    bh = int(math.floor(zh / 16.0))
                    lo_hist[bl] += 1
                    lo_zsum[bl] += zl
                    hi_hist[bh] += 1
                    hi_zsum[bh] += zh
                best_bl = max(lo_hist.keys(), key=lambda b: (sum(lo_hist[b + k] for k in (-1, 0, 1)), -b))
                best_bh = max(hi_hist.keys(), key=lambda b: (sum(hi_hist[b + k] for k in (-1, 0, 1)), -b))
                cand_lo = lo_zsum[best_bl] / lo_hist[best_bl]
                cand_hi = hi_zsum[best_bh] / hi_hist[best_bh]

                best_cand = None
                best_gain = 0
                cur_total_coll = sum(len(v) for v in fl_col_pairs.values())
                for cand in (cand_lo, cand_hi):
                    if min(abs(cand - p) for p in m1_peaks) < 105.0:
                        continue
                    trial_peaks = sorted(m1_peaks + [cand])
                    trial_bounds = _build_bounds(trial_peaks)
                    new_fi = trial_peaks.index(cand)
                    new_coll = 0
                    for _, zs in stacked_cols:
                        for i in range(len(zs) - 1):
                            if zs[i + 1] - zs[i] >= min_sep:
                                if _find_fl(zs[i], trial_bounds) == _find_fl(zs[i + 1], trial_bounds):
                                    new_coll += 1
                                    break
                    gain = cur_total_coll - new_coll
                    if gain < 200:
                        continue

                    lo_b = -1e18 if new_fi == 0 else trial_bounds[new_fi - 1]
                    hi_b = 1e18 if new_fi == len(trial_peaks) - 1 else trial_bounds[new_fi]
                    new_cnt = 0
                    new_z8 = Counter()
                    for c in cells:
                        z = float(c[2])
                        if lo_b <= z < hi_b:
                            new_cnt += 1
                            new_z8[int(math.floor(z / 8.0))] += 1
                    new_doors = sum(1 for d in doors if lo_b <= (float(d.get("z", 0.0)) - 88.0) < hi_b)
                    new_flat = (sum(sorted(new_z8.values(), reverse=True)[:2]) / new_cnt) if new_cnt > 0 else 0.0
                    is_interior = (0 < new_fi < len(trial_peaks) - 1)
                    if is_interior and new_doors == 0 and new_cnt < 2000 and (new_cnt / len(cells)) < 0.025 and new_flat <= 0.80:
                        continue
                    if new_doors == 0 and new_cnt < 600 and new_flat < 0.78:
                        continue
                    if gain > best_gain:
                        best_gain = gain
                        best_cand = cand

                if best_cand is not None:
                    m1_peaks = sorted(m1_peaks + [best_cand])
                else:
                    break

            # --- Mode 1 Pass 3: Simultaneous 1-Pass Interior Stairwell-Landing Collapse ---
            if len(m1_peaks) >= 3:
                bounds = _build_bounds(m1_peaks)
                n_fl = len(m1_peaks)
                fl_cnt = [0] * n_fl
                fl_z8 = [Counter() for _ in range(n_fl)]
                for c in cells:
                    z = float(c[2])
                    fi = _find_fl(z, bounds)
                    fl_cnt[fi] += 1
                    fl_z8[fi][int(math.floor(z / 8.0))] += 1
                fl_doors = [0] * n_fl
                for d in doors:
                    ez = float(d.get("z", 0.0)) - 88.0
                    fl_doors[_find_fl(ez, bounds)] += 1

                keep_peaks = []
                for fi, pk in enumerate(m1_peaks):
                    if fi == 0 or fi == n_fl - 1:
                        keep_peaks.append(pk)
                        continue
                    cnt = fl_cnt[fi]
                    if cnt == 0:
                        continue
                    share = cnt / len(cells)
                    top2_flat = sum(sorted(fl_z8[fi].values(), reverse=True)[:2]) / cnt
                    if fl_doors[fi] == 0 and cnt < 2000 and share < 0.025 and top2_flat <= 0.80:
                        continue
                    keep_peaks.append(pk)
                if keep_peaks:
                    m1_peaks = keep_peaks

    if not use_relative:
        # Pass 4: Stairwell Mid-Landing Plateau-Avoiding Split Refinement (exact parity with replay-player.js)
        m1_splits = [round((m1_peaks[i] + m1_peaks[i + 1]) * 0.5, 1) for i in range(len(m1_peaks) - 1)]
        if m1_splits:
            z_hist1 = Counter(int(round(float(c[2]))) for c in cells)

            def _count_stacked_coll(bnds):
                cc = 0
                for _, zs in stacked_cols:
                    for j in range(len(zs) - 1):
                        if _find_fl(zs[j], bnds) == _find_fl(zs[j + 1], bnds):
                            cc += 1
                            break
                return cc

            def _pick_valley(lo_z, hi_z, def_z):
                best_z, best_sc = def_z, 1e18
                for z in range(lo_z, hi_z + 1):
                    sc = z_hist1.get(z, 0) + 0.25 * (z_hist1.get(z - 1, 0) + z_hist1.get(z + 1, 0))
                    if sc < best_sc or (sc == best_sc and abs(z - def_z) < abs(best_z - def_z)):
                        best_sc = sc
                        best_z = z
                return round(best_z + 0.5, 1)

            for i in range(len(m1_splits)):
                p_lo, p_hi = m1_peaks[i], m1_peaks[i + 1]
                mid = m1_splits[i]
                span = p_hi - p_lo
                if span < 160.0:
                    continue
                max_shift = min(38.0, span * 0.20)
                z_lo_s, z_hi_s = int(math.floor(mid - 14.0)), int(math.floor(mid + 14.0))
                best_z0, best_w = None, 0
                for zc in range(z_lo_s, z_hi_s + 1):
                    w = sum(z_hist1.get(zc + dz, 0) for dz in range(-4, 5))
                    if w > best_w:
                        best_w = w
                        best_z0 = zc
                if best_z0 is None or best_w < 100:
                    continue
                win_vals = sorted((z_hist1.get(best_z0 + dz, 0) for dz in range(-4, 5)), reverse=True)
                if sum(win_vals[:3]) < best_w * 0.60:
                    continue
                p_min = p_max = best_z0
                while True:
                    ext_min = next((z for z in range(p_min - 4, p_min) if z_hist1.get(z, 0) >= 12), None)
                    if ext_min is not None and (p_max - ext_min) <= 18:
                        p_min = ext_min
                    else:
                        break
                while True:
                    ext_max = next((z for z in range(p_max + 4, p_max, -1) if z_hist1.get(z, 0) >= 12), None)
                    if ext_max is not None and (ext_max - p_min) <= 18:
                        p_max = ext_max
                    else:
                        break
                if not (p_min - 4.0 <= mid <= p_max + 4.0):
                    continue
                cand_above = _pick_valley(p_max + 2, p_max + 10, p_max + 6)
                cand_below = _pick_valley(p_min - 10, p_min - 2, p_min - 6)
                ok_above = (abs(cand_above - mid) <= max_shift) and ((p_hi - cand_above) >= 48.0)
                ok_below = (abs(cand_below - mid) <= max_shift) and ((cand_below - p_lo) >= 48.0)
                cur_coll = _count_stacked_coll(m1_splits)
                cands = []
                if ok_above:
                    trial = list(m1_splits); trial[i] = cand_above
                    nc = _count_stacked_coll(trial)
                    if nc <= cur_coll:
                        cands.append((nc, cand_above, 0))
                if ok_below:
                    trial = list(m1_splits); trial[i] = cand_below
                    nc = _count_stacked_coll(trial)
                    if nc <= cur_coll:
                        cands.append((nc, cand_below, 1))
                if not cands:
                    continue
                lo_cnt = sum(z_hist1.get(z, 0) for z in range(p_min, p_max + 1) if z < mid)
                hi_cnt = sum(z_hist1.get(z, 0) for z in range(p_min, p_max + 1) if z >= mid)
                pref = 0 if lo_cnt >= hi_cnt else 1
                cands.sort(key=lambda x: (x[0], 0 if x[2] == pref else 1, abs(x[1] - mid)))
                if abs(cands[0][1] - mid) >= 1.5:
                    m1_splits[i] = cands[0][1]

        m1_floors = []
        for i, pz in enumerate(m1_peaks):
            ord_idx = i + 1
            zlo = round(z_min_all - 200.0, 1) if i == 0 else m1_splits[i - 1]
            zhi = round(z_max_all + 200.0, 1) if i == len(m1_peaks) - 1 else m1_splits[i]
            m1_floors.append({
                "id": f"L{ord_idx}",
                "label": f"#{ord_idx}",
                "z_peak": round(pz, 1),
                "z_min": zlo,
                "z_max": zhi,
            })
        final_bounds = [fl["z_max"] for fl in m1_floors[:-1]]
        for i, c in enumerate(cells):
            cell_floor[i] = _find_fl(float(c[2]), final_bounds)
        return "global_z", m1_floors, cell_floor, None, None

    # --- Mode 2: Terrain-Relative Stack Layering + 48 UU stack_splits ---
    fl_cnt = [0] * eff_max_stack
    fl_zsum = [0.0] * eff_max_stack
    fl_zmin = [1e9] * eff_max_stack
    fl_zmax = [-1e9] * eff_max_stack
    for i, c in enumerate(cells):
        f = cell_floor[i]
        if f >= eff_max_stack:
            f = eff_max_stack - 1
            cell_floor[i] = f
        z = float(c[2])
        fl_cnt[f] += 1
        fl_zsum[f] += z
        if z < fl_zmin[f]:
            fl_zmin[f] = z
        if z > fl_zmax[f]:
            fl_zmax[f] = z

    rel_floors = []
    for k in range(eff_max_stack):
        zp = (fl_zsum[k] / fl_cnt[k]) if fl_cnt[k] > 0 else ((z_min_all + z_max_all) * 0.5)
        zlo = (z_min_all - 200.0) if k == 0 else ((fl_zmin[k] - 120.0) if fl_zmin[k] < 1e8 else (z_min_all - 200.0))
        zhi = (z_max_all + 200.0) if k == eff_max_stack - 1 else ((fl_zmax[k] + 120.0) if fl_zmax[k] > -1e8 else (z_max_all + 200.0))
        rel_floors.append({
            "id": f"L{k + 1}",
            "label": f"#{k + 1}",
            "is_relative": True,
            "z_peak": round(zp, 1),
            "z_min": round(zlo, 1),
            "z_max": round(zhi, 1),
        })

    tile_step = 48.0
    max_split_k = eff_max_stack - 1
    tile_acc = defaultdict(lambda: [[0.0, 0] for _ in range(max_split_k)])
    for (gx, gy), zs in stacked_cols:
        tx = int(math.floor(((gx + 0.5) * grid_step) / tile_step))
        ty = int(math.floor(((gy + 0.5) * grid_step) / tile_step))
        lim = min(len(zs) - 1, max_split_k)
        acc = tile_acc[(tx, ty)]
        for k in range(lim):
            acc[k][0] += (zs[k] + zs[k + 1]) * 0.5
            acc[k][1] += 1

    core_map = {}
    for txy, acc in tile_acc.items():
        sp = []
        for k in range(max_split_k):
            if acc[k][1] > 0:
                sp.append(round(acc[k][0] / acc[k][1], 1))
            else:
                break
        if sp:
            core_map[txy] = sp

    rel_tile_map = dict(core_map)
    halo_acc = defaultdict(lambda: [[0.0, 0] for _ in range(max_split_k)])
    for (tx, ty), sp in core_map.items():
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                nb = (tx + dx, ty + dy)
                if nb in core_map:
                    continue
                ha = halo_acc[nb]
                for k, v in enumerate(sp):
                    ha[k][0] += v
                    ha[k][1] += 1
    for nb, ha in halo_acc.items():
        sp = []
        for k in range(max_split_k):
            if ha[k][1] > 0:
                sp.append(round(ha[k][0] / ha[k][1], 1))
            else:
                break
        if sp:
            rel_tile_map[nb] = sp

    stack_splits_meta = {
        "step": tile_step,
        "tiles": [[tx, ty, *sp] for (tx, ty), sp in sorted(rel_tile_map.items())],
    }
    return "relative", rel_floors, cell_floor, stack_splits_meta, rel_tile_map


def lookup_relative_floor(wx, wy, wz, z_off, tile_step, rel_tile_map, n_floors):
    tx = int(math.floor(wx / tile_step))
    ty = int(math.floor(wy / tile_step))
    sp = rel_tile_map.get((tx, ty))
    if not sp:
        return 0
    ez = wz - z_off
    fl = 0
    for s in sp:
        if ez >= s:
            fl += 1
        else:
            break
    return min(fl, n_floors - 1)


def detect_floors(cells, layer_bin=72.0):
    """兼容旧调用入口：返回楼层列表。"""
    _, floors, _, _, _ = detect_hybrid_floors(cells, grid_step=12.0, layer_bin=layer_bin)
    return floors


def merge_walkable_rects(floor_cells, grid_step, z_peak, is_relative=False, is_relative_ground=False):
    """
    将行走格子按行游程合并为矩形, 区分四类战术地貌:
      1. flat_rects:  主平地 (接近本层 z_peak)
      2. high_rects:  错层高地台/垫高办公区 (平地, z > z_peak + 22)
      3. low_rects:   错层低地台/下沉广场 (平地, z < z_peak - 22)
      4. stair_rects: 真实楼梯/斜坡踏步 (通过双向单调坡度识别: 同时兼容陡楼梯与缓斜坡,
                      并从原理上 100% 排除单级人行道路缘石与墙脚踢脚线!)
    """
    by_xy = defaultdict(list)
    for gx, gy, z, _, _ in floor_cells:
        by_xy[(gx, gy)].append(z)
    xy_z = {k: (sum(vs) / len(vs)) for k, vs in by_xy.items()}

    # 1. 核心单调斜坡/楼梯格检测:
    # 若沿任一轴 (X / Y / 两对角) 两侧邻居存在同向单调爬升 (dz1 * dz2 > 0, 且任一侧 >= 0.8 UU,
    # 两步总落差 >= 2.2 UU, 单步 <= 28 UU), 则是真正的连续坡道/楼梯中段;
    # 单级路缘石一侧是 0 一侧是 16 (dz1 * dz2 == 0), 天然被 100% 过滤!
    axes = ((1, 0), (0, 1), (1, 1), (1, -1))
    min_step_d = 3.2 if is_relative_ground else 0.8
    min_two_d = 7.0 if is_relative_ground else 2.2
    max_stair_comp = 1200 if is_relative_ground else 1000000
    mono_cands = set()
    for (gx, gy), z in xy_z.items():
        is_mono = False
        for dx, dy in axes:
            z_pos = xy_z.get((gx + dx, gy + dy))
            z_neg = xy_z.get((gx - dx, gy - dy))
            if z_pos is None or z_neg is None:
                continue
            d1 = z - z_neg
            d2 = z_pos - z
            if abs(d1) > 28.0 or abs(d2) > 28.0:
                continue
            # 同向单调变化 (或 2 格宽平踏步过渡: 一侧变化 >= 5.0 UU, 另一侧检查更远 1 格同向继续爬升)
            if (d1 * d2 > 0.0) and (abs(d1) >= min_step_d and abs(d2) >= min_step_d) and (abs(d1 + d2) >= min_two_d):
                is_mono = True
                break
            # 宽踏步楼梯 (如每级 24 UU 宽 = 2 格, 一侧踏步平 dz=0, 另一侧立面 dz=8..24)
            if abs(d1) >= 5.0 and abs(d2) < 0.8:
                z_p2 = xy_z.get((gx + dx * 2, gy + dy * 2))
                if z_p2 is not None and ((z_p2 - z) * d1 > 0.0) and 4.0 <= abs(z_p2 - z) <= 28.0:
                    is_mono = True
                    break
            if abs(d2) >= 5.0 and abs(d1) < 0.8:
                z_n2 = xy_z.get((gx - dx * 2, gy - dy * 2))
                if z_n2 is not None and ((z - z_n2) * d2 > 0.0) and 4.0 <= abs(z - z_n2) <= 28.0:
                    is_mono = True
                    break
        if is_mono:
            mono_cands.add((gx, gy))

    # 2. 连通聚类单调核心格, 过滤极小噪点块, 保留真正爬升 >= 18 UU 的楼梯/斜坡
    stair_cells = set()
    visited = set()
    for start in mono_cands:
        if start in visited:
            continue
        comp = []
        queue = [start]
        visited.add(start)
        min_z = max_z = xy_z[start]
        while queue:
            cx, cy = queue.pop()
            cz = xy_z[(cx, cy)]
            comp.append((cx, cy))
            if cz < min_z:
                min_z = cz
            if cz > max_z:
                max_z = cz
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if dx == 0 and dy == 0:
                        continue
                    nb = (cx + dx, cy + dy)
                    if nb in mono_cands and nb not in visited:
                        if abs(xy_z[nb] - cz) <= 28.0:
                            visited.add(nb)
                            queue.append(nb)
        # 扩展 1 格紧贴核心斜坡且处于高差变化上的首尾踏步边界 (不外溢到平地!)
        comp_span = max_z - min_z
        # 把边界紧邻的 1 格有高差邻居也纳入跨度评估 (针对只有 2 级台阶的窄楼梯: 273->289->305 核心都在 289)
        ext_min, ext_max = min_z, max_z
        for cx, cy in comp:
            cz = xy_z[(cx, cy)]
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nz = xy_z.get((cx + dx, cy + dy))
                if nz is not None and 1.2 <= abs(nz - cz) <= 28.0:
                    if nz < ext_min:
                        ext_min = nz
                    if nz > ext_max:
                        ext_max = nz
        if (ext_max - ext_min) >= 20.0 and 3 <= len(comp) <= max_stair_comp:
            for cell in comp:
                stair_cells.add(cell)

    rows_flat = defaultdict(list)
    rows_high = defaultdict(list)
    rows_low = defaultdict(list)
    rows_stair = defaultdict(list)

    for (gx, gy), z in xy_z.items():
        if (gx, gy) in stair_cells:
            rows_stair[gy].append(gx)
        elif is_relative:
            rows_flat[gy].append(gx)
        elif (z - z_peak) > 22.0:
            rows_high[gy].append(gx)
        elif (z_peak - z) > 22.0:
            rows_low[gy].append(gx)
        else:
            rows_flat[gy].append(gx)

    def compress_rows(row_map):
        # 第一步: 水平游程合并
        h_runs = []
        for gy in sorted(row_map.keys()):
            xs = sorted(set(row_map[gy]))
            if not xs:
                continue
            start = prev = xs[0]
            for x in xs[1:]:
                if x == prev + 1:
                    prev = x
                else:
                    h_runs.append((start, prev + 1, gy, gy + 1))
                    start = prev = x
            h_runs.append((start, prev + 1, gy, gy + 1))

        # 第二步: 相同水平跨度 [x0, x1] 垂直合并
        by_span = defaultdict(list)
        for x0, x1, y0, y1 in h_runs:
            by_span[(x0, x1)].append((y0, y1))

        rects = []
        for (x0, x1), ys in by_span.items():
            ys.sort()
            cy0, cy1 = ys[0]
            for y0, y1 in ys[1:]:
                if y0 == cy1:
                    cy1 = y1
                else:
                    rects.append((x0 * grid_step, cy0 * grid_step, (x1 - x0) * grid_step, (cy1 - cy0) * grid_step))
                    cy0, cy1 = y0, y1
            rects.append((x0 * grid_step, cy0 * grid_step, (x1 - x0) * grid_step, (cy1 - cy0) * grid_step))
        return rects

    return (
        compress_rows(rows_flat),
        compress_rows(rows_high),
        compress_rows(rows_low),
        compress_rows(rows_stair),
    )


def vectorize_wall_hits(hits, grid_step, is_solid_wall=True, walkable_xy=None, floor_doors_all=None):
    """
    利用射线精确命中点 (x, y) 与墙体法线 (nx, ny) 聚类拟合笔直矢量墙线段。
    对实墙启用「拓扑感知共线合墙」：若同一直墙上的缺口 <= 12*step (~144 UU)，
    且缺口线上无任何可行走格子穿过、也无任何门/空门洞，则无缝缝合被冰箱/抽油烟机遮挡的实墙断口，
    同时 100% 保证绝不误封任何门洞、空门框或走廊通道！
    """
    if not hits:
        return []

    ang_step_deg = 6.0
    dist_bin = max(grid_step * 0.55, 6.0)
    direct_gap = grid_step * (2.5 if is_solid_wall else 2.2)
    stitch_max_gap = grid_step * 12.5 if (is_solid_wall and walkable_xy is not None) else direct_gap
    doors_check = floor_doors_all or []

    # 裁剪地图外的远景装饰墙与飘浮飞点: 真墙(含深灶台/衣柜背后)距最近可行走格 <= 108 UU (~1.5m),
    # 超过该距离的实墙点均属于穿透窗/栅栏射到地图外部的背景墙
    if is_solid_wall and walkable_xy is not None:
        max_prox = max(108.0, grid_step * 9.0)
        max_r = int(math.ceil(max_prox / grid_step))
        inv_s = 1.0 / grid_step
        prox_cache = {}

        def near_walkable_dist(wx, wy):
            gx = int(math.floor(wx * inv_s))
            gy = int(math.floor(wy * inv_s))
            key = (gx, gy)
            if key in prox_cache:
                return prox_cache[key]
            for r in range(0, max_r + 1):
                best = 1e9
                for dx in range(-r, r + 1):
                    ys = (-r, r) if abs(dx) < r else range(-r, r + 1)
                    for dy in ys:
                        if (gx + dx, gy + dy) in walkable_xy:
                            dd = math.hypot((gx + dx + 0.5) * grid_step - wx, (gy + dy + 0.5) * grid_step - wy)
                            if dd < best:
                                best = dd
                if best < 1e8:
                    prox_cache[key] = best
                    return best
            prox_cache[key] = 9999.0
            return 9999.0

        hits = [h for h in hits if near_walkable_dist(h[0], h[1]) <= max_prox]
        if not hits:
            return []

    def can_bridge_solid_gap(d_val, t_a, t_b, anx, any_, tdx, tdy):
        gap = t_b - t_a
        if gap <= direct_gap:
            return True
        if gap > stitch_max_gap or walkable_xy is None:
            return False
        inv_step = 1.0 / grid_step
        n_samples = max(2, int(math.ceil(gap / (grid_step * 0.5))))
        for k in range(1, n_samples):
            tk = t_a + gap * (k / n_samples)
            wx = d_val * anx + tk * tdx
            wy = d_val * any_ + tk * tdy
            # 1) 不得跨越任何门或空门洞 (含 Generic_DoorwayWithoutDoor)
            for dr in doors_check:
                dw = float(dr.get("w", 72.0))
                if not (40.0 <= dw <= 160.0):
                    dw = 120.0 if dr.get("dbl") else 76.0
                if math.hypot(wx - dr["x"], wy - dr["y"]) <= (dw * 0.68):
                    return False
            # 2) 不得跨越任何可行走格 (人能走过去的地方绝不是实墙!)
            gx = int(math.floor(wx * inv_step))
            gy = int(math.floor(wy * inv_step))
            if (gx, gy) in walkable_xy:
                return False
            # 同时也防墙面线恰好贴在两列可行走格之间穿过走廊
            s_pos = (int(math.floor((wx + anx * grid_step * 0.45) * inv_step)),
                     int(math.floor((wy + any_ * grid_step * 0.45) * inv_step)))
            s_neg = (int(math.floor((wx - anx * grid_step * 0.45) * inv_step)),
                     int(math.floor((wy - any_ * grid_step * 0.45) * inv_step)))
            if s_pos in walkable_xy and s_neg in walkable_xy:
                return False
        return True

    # 按法线角(无向, 合并正反面) + 直线有符号距离分桶
    buckets = defaultdict(list)
    for x, y, nx, ny in hits:
        nlen = math.hypot(nx, ny)
        if nlen < 0.2:
            continue
        nx /= nlen
        ny /= nlen
        ang = math.atan2(ny, nx)
        if ang < 0.0:
            ang += math.pi
            nx, ny = -nx, -ny
        if ang >= math.pi - 1e-4:
            ang = 0.0
            nx, ny = 1.0, 0.0
        a_deg = math.degrees(ang)
        a_bucket = int(round(a_deg / ang_step_deg)) % int(round(180.0 / ang_step_deg))
        qa = math.radians(a_bucket * ang_step_deg)
        qnx, qny = math.cos(qa), math.sin(qa)
        d = x * qnx + y * qny
        d_bucket = int(round(d / dist_bin))
        buckets[(a_bucket, d_bucket)].append((x, y, nx, ny))

    segments = []
    solo_pts = []  # 收集孤立单点, 用于检测并修复 UE2 擦边法线造成的“梳状短杠”毛刺
    half_single = grid_step * 0.45
    for (a_bucket, _), pts in buckets.items():
        avg_nx = sum(p[2] for p in pts) / len(pts)
        avg_ny = sum(p[3] for p in pts) / len(pts)
        nlen = math.hypot(avg_nx, avg_ny)
        if nlen < 0.2:
            qa = math.radians(a_bucket * ang_step_deg)
            avg_nx, avg_ny = math.cos(qa), math.sin(qa)
        else:
            avg_nx /= nlen
            avg_ny /= nlen
        tx, ty = -avg_ny, avg_nx

        proj = []
        for x, y, _, _ in pts:
            t = x * tx + y * ty
            d = x * avg_nx + y * avg_ny
            proj.append((t, d, x, y))
        proj.sort(key=lambda item: item[0])

        def emit_run(run):
            t0, t1 = run[0][0], run[-1][0]
            d_mean = sum(p[1] for p in run) / len(run)
            if len(run) == 1:
                if is_solid_wall:
                    solo_pts.append((run[0][2], run[0][3], avg_nx, avg_ny))
                    return
                t_mid = (t0 + t1) * 0.5
                t0, t1 = t_mid - half_single, t_mid + half_single
            elif (t1 - t0) < half_single:
                t_mid = (t0 + t1) * 0.5
                t0, t1 = t_mid - half_single, t_mid + half_single
            else:
                t0 -= grid_step * 0.35
                t1 += grid_step * 0.35
            x0 = d_mean * avg_nx + t0 * tx
            y0 = d_mean * avg_ny + t0 * ty
            x1 = d_mean * avg_nx + t1 * tx
            y1 = d_mean * avg_ny + t1 * ty
            segments.append((x0, y0, x1, y1))

        seg_pts = [proj[0]]
        for item in proj[1:]:
            prev = seg_pts[-1]
            d_mid = (prev[1] + item[1]) * 0.5
            if can_bridge_solid_gap(d_mid, prev[0], item[0], avg_nx, avg_ny, tx, ty):
                seg_pts.append(item)
            else:
                emit_run(seg_pts)
                seg_pts = [item]
        emit_run(seg_pts)

    # 修复擦边法线梳状毛刺: 若 >= 3 个孤立单点沿其错误法线垂直方向等距共线排列,
    # 自动将法线旋转 90° 重拟合为一条笔直连续实墙; 其余真孤立细柱按原规则保留
    if is_solid_wall and solo_pts:
        n_ang_bins = int(round(180.0 / ang_step_deg))
        rot_buckets = defaultdict(list)
        for idx, (x, y, nx, ny) in enumerate(solo_pts):
            rnx, rny = -ny, nx
            ang = math.atan2(rny, rnx)
            if ang < 0.0:
                ang += math.pi
                rnx, rny = -rnx, -rny
            if ang >= math.pi - 1e-4:
                ang = 0.0
                rnx, rny = 1.0, 0.0
            a_bin = int(round(math.degrees(ang) / ang_step_deg)) % n_ang_bins
            qa = math.radians(a_bin * ang_step_deg)
            qnx, qny = math.cos(qa), math.sin(qa)
            d_bin = int(round((x * qnx + y * qny) / dist_bin))
            rot_buckets[(a_bin, d_bin)].append((idx, x, y, rnx, rny))

        consumed = set()
        for (a_bin, _), rpts in rot_buckets.items():
            if len(rpts) < 3:
                continue
            rnx = sum(p[3] for p in rpts) / len(rpts)
            rny = sum(p[4] for p in rpts) / len(rpts)
            rlen = math.hypot(rnx, rny)
            if rlen < 0.2:
                qa = math.radians(a_bin * ang_step_deg)
                rnx, rny = math.cos(qa), math.sin(qa)
            else:
                rnx /= rlen
                rny /= rlen
            rtx, rty = -rny, rnx
            rproj = sorted(((p[1] * rtx + p[2] * rty, p[1] * rnx + p[2] * rny, p[0]) for p in rpts), key=lambda it: it[0])

            def flush_comb(crun):
                if len(crun) >= 3 and (crun[-1][0] - crun[0][0]) >= grid_step * 1.8:
                    d_m = sum(p[1] for p in crun) / len(crun)
                    t0 = crun[0][0] - grid_step * 0.35
                    t1 = crun[-1][0] + grid_step * 0.35
                    segments.append((d_m * rnx + t0 * rtx, d_m * rny + t0 * rty,
                                     d_m * rnx + t1 * rtx, d_m * rny + t1 * rty))
                    for p in crun:
                        consumed.add(p[2])

            crun = [rproj[0]]
            for it in rproj[1:]:
                if (it[0] - crun[-1][0]) <= direct_gap:
                    crun.append(it)
                else:
                    flush_comb(crun)
                    crun = [it]
            flush_comb(crun)

        for idx, (x, y, nx, ny) in enumerate(solo_pts):
            if idx in consumed:
                continue
            if walkable_xy is not None and near_walkable_dist(x, y) > (grid_step * 3.5):
                continue
            tx, ty = -ny, nx
            segments.append((x - half_single * tx, y - half_single * ty,
                             x + half_single * tx, y + half_single * ty))

    if is_solid_wall and walkable_xy is not None and len(segments) >= 2:
        segments = snap_wall_corners(segments, grid_step, walkable_xy, doors_check)

    return segments


def snap_wall_corners(segments, grid_step, walkable_xy, doors_check):
    """
    拓扑安全墙角闭合 (L-Corner & T-Junction Closure):
    处理 L 形转角灶台/柜子遮挡导致的内墙直角差最后一截未交汇问题。
    仅当延长线段全程不穿过任何可行走格 (walkable_xy) 且不碰任何门/空门洞时才闭合到精确交点。
    """
    max_ext = grid_step * 7.5  # ~90 UU (~1.26m)
    inv_step = 1.0 / grid_step

    def path_is_solid_safe(ax, ay, bx, by):
        dist = math.hypot(bx - ax, by - ay)
        if dist < 1.0:
            return True
        if dist > max_ext:
            return False
        dx, dy = (bx - ax) / dist, (by - ay) / dist
        nx, ny = -dy, dx
        n_samp = max(2, int(math.ceil(dist / (grid_step * 0.5))))
        for k in range(1, n_samp + 1):
            frac = k / n_samp
            wx = ax + (bx - ax) * frac
            wy = ay + (by - ay) * frac
            for dr in doors_check:
                dw = float(dr.get("w", 72.0))
                if not (40.0 <= dw <= 160.0):
                    dw = 120.0 if dr.get("dbl") else 76.0
                if math.hypot(wx - dr["x"], wy - dr["y"]) <= (dw * 0.68):
                    return False
            gx = int(math.floor(wx * inv_step))
            gy = int(math.floor(wy * inv_step))
            if (gx, gy) in walkable_xy:
                return False
            s_pos = (int(math.floor((wx + nx * grid_step * 0.45) * inv_step)),
                     int(math.floor((wy + ny * grid_step * 0.45) * inv_step)))
            s_neg = (int(math.floor((wx - nx * grid_step * 0.45) * inv_step)),
                     int(math.floor((wy - ny * grid_step * 0.45) * inv_step)))
            if s_pos in walkable_xy and s_neg in walkable_xy:
                return False
        return True

    segs = [[s[0], s[1], s[2], s[3]] for s in segments]
    n = len(segs)

    for i in range(n):
        x0, y0, x1, y1 = segs[i]
        li = math.hypot(x1 - x0, y1 - y0)
        if li < grid_step * 1.5:
            continue
        ux, uy = (x1 - x0) / li, (y1 - y0) / li

        # 检查线段 i 的两个端点: end_idx=0 向 (-u) 延伸, end_idx=1 向 (+u) 延伸
        for end_idx in (0, 1):
            ex, ey = (x0, y0) if end_idx == 0 else (x1, y1)
            dx, dy = (-ux, -uy) if end_idx == 0 else (ux, uy)
            best = None  # (t_ext, ix, iy, j, j_end_to_snap)

            for j in range(n):
                if j == i:
                    continue
                ax, ay, bx, by = segs[j]
                lj = math.hypot(bx - ax, by - ay)
                if lj < grid_step * 1.5:
                    continue
                vx, vy = (bx - ax) / lj, (by - ay) / lj
                denom = dx * vy - dy * vx
                if abs(denom) < 0.42:  # 跳过平行或极小夹角线段
                    continue
                qpx, qpy = ax - ex, ay - ey
                t = (qpx * vy - qpy * vx) / denom
                u = (qpx * dy - qpy * dx) / denom
                # t: 沿线段 i 端点外延距离; u: 交点在线段 j 上的坐标 (0..lj 为本体, 两侧 <= max_ext 为 L 型交汇)
                if not (2.0 <= t <= max_ext):
                    continue
                j_snap = -1
                if -2.0 <= u <= lj + 2.0:
                    j_snap = -1  # T-junction onto segment j body
                elif -max_ext <= u < -2.0:
                    j_snap = 0   # L-corner meeting segment j start
                elif lj + 2.0 < u <= lj + max_ext:
                    j_snap = 1   # L-corner meeting segment j end
                else:
                    continue

                ix, iy = ex + dx * t, ey + dy * t
                if best is not None and t >= best[0]:
                    continue
                if not path_is_solid_safe(ex, ey, ix, iy):
                    continue
                if j_snap == 0 and not path_is_solid_safe(ax, ay, ix, iy):
                    continue
                if j_snap == 1 and not path_is_solid_safe(bx, by, ix, iy):
                    continue
                best = (t, ix, iy, j, j_snap)

            if best is not None:
                _, ix, iy, j, j_snap = best
                if end_idx == 0:
                    segs[i][0], segs[i][1] = ix, iy
                    x0, y0 = ix, iy
                else:
                    segs[i][2], segs[i][3] = ix, iy
                    x1, y1 = ix, iy
                if j_snap == 0:
                    segs[j][0], segs[j][1] = ix, iy
                elif j_snap == 1:
                    segs[j][2], segs[j][3] = ix, iy

    return [(s[0], s[1], s[2], s[3]) for s in segs]


def fallback_grid_edges(floor_cells, grid_step, use_cover=False):
    """将网格掩码边界合并为正交线段 (当没有 wall_hits 时的兜底)。"""
    v_edges = defaultdict(list)  # x_coord -> [gy...]
    h_edges = defaultdict(list)  # y_coord -> [gx...]
    for gx, gy, _, wmask, cmask in floor_cells:
        mask = cmask if use_cover else wmask
        if mask & 1:  # +X
            v_edges[gx + 1].append(gy)
        if mask & 2:  # -X
            v_edges[gx].append(gy)
        if mask & 4:  # +Y
            h_edges[gy + 1].append(gx)
        if mask & 8:  # -Y
            h_edges[gy].append(gx)

    segs = []
    for gx, ys in v_edges.items():
        ys = sorted(set(ys))
        s = p = ys[0]
        for y in ys[1:]:
            if y == p + 1:
                p = y
            else:
                segs.append((gx * grid_step, s * grid_step, gx * grid_step, (p + 1) * grid_step))
                s = p = y
        segs.append((gx * grid_step, s * grid_step, gx * grid_step, (p + 1) * grid_step))

    for gy, xs in h_edges.items():
        xs = sorted(set(xs))
        s = p = xs[0]
        for x in xs[1:]:
            if x == p + 1:
                p = x
            else:
                segs.append((s * grid_step, gy * grid_step, (p + 1) * grid_step, gy * grid_step))
                s = p = x
        segs.append((s * grid_step, gy * grid_step, (p + 1) * grid_step, gy * grid_step))

    return segs


def xml_escape(s):
    return (
        str(s)
        .replace("&", "&amp;")
        .replace("<", "&lt;")
        .replace(">", "&gt;")
        .replace('"', "&quot;")
    )


def is_interactive_door(d):
    """仅保留真正具备可互动实体门板的门，过滤空门框/无门板/已破坏的空门洞。"""
    if "withoutdoor" in d.get("cls", "").lower():
        return False
    if "interactive" in d:
        return bool(d["interactive"])
    if d.get("empty") or d.get("broken") or d.get("no_door"):
        return False
    if "has_model" in d and not d["has_model"]:
        return False
    return True


def cluster_spawns(pois, radius=320.0):
    """将密集的多人出生点按半径聚合成清爽的区域标记，保留全部非 spawn 的 POI (拆弹点/VIP点)。"""
    non_spawns = [p for p in pois if p.get("kind") != "spawn"]
    spawns = [p for p in pois if p.get("kind") == "spawn"]
    clusters = []
    for sp in spawns:
        lbl = sp.get("label", "").lower()
        side = "sus" if ("suspect" in lbl or "red" in lbl) else ("swat" if ("swat" in lbl or "blue" in lbl or "officer" in lbl) else "mp")
        placed = False
        for cl in clusters:
            if cl["side"] == side and math.hypot(sp["x"] - cl["x"], sp["y"] - cl["y"]) <= radius:
                n = cl["count"]
                cl["x"] = (cl["x"] * n + sp["x"]) / (n + 1)
                cl["y"] = (cl["y"] * n + sp["y"]) / (n + 1)
                cl["z"] = (cl["z"] * n + sp["z"]) / (n + 1)
                cl["count"] = n + 1
                placed = True
                break
        if not placed:
            clusters.append({
                "kind": "spawn",
                "side": side,
                "x": sp["x"],
                "y": sp["y"],
                "z": sp["z"],
                "yaw": sp.get("yaw", 0),
                "count": 1,
                "label": sp.get("label", "Spawn"),
            })
    return non_spawns + clusters


def wrap_pi(a):
    while a > math.pi:
        a -= 2.0 * math.pi
    while a < -math.pi:
        a += 2.0 * math.pi
    return a


def resolve_door_swing_rad(door, model, door_rad, default_sign):
    """优先使用 DoorModel 实测实时 Yaw 计算真实开门角度，否则按 open_dir 回退到 +-84°。"""
    if model and "yaw" in model:
        m_rad = (model["yaw"] / 65536.0) * (2.0 * math.pi)
        d0 = wrap_pi(m_rad - door_rad)
        d1 = wrap_pi(m_rad - (door_rad + math.pi))
        best = d0 if abs(d0) <= abs(d1) else d1
        if 0.22 <= abs(best) <= 2.65:
            return best
    return default_sign * math.radians(84.0)


def render_single_leaf_svg(lines, hx, hy, leaf_len_px, closed_ang, is_open, swing_rad, is_locked):
    """绘制单扇门板: 关闭=琥珀金实线(+上锁红芯), 打开=门洞留空+绕合页转开+CAD虚线摆动弧。"""
    fx = hx + math.cos(closed_ang) * leaf_len_px
    fy = hy + math.sin(closed_ang) * leaf_len_px

    if not is_open:
        lines.append(
            f'    <line x1="{hx:.1f}" y1="{hy:.1f}" x2="{fx:.1f}" y2="{fy:.1f}" '
            f'stroke="#f5b041" stroke-width="3.2" stroke-linecap="round"/>'
        )
        if is_locked:
            mx = (hx + fx) * 0.5
            my = (hy + fy) * 0.5
            dx = math.cos(closed_ang) * min(leaf_len_px * 0.22, 6.0)
            dy = math.sin(closed_ang) * min(leaf_len_px * 0.22, 6.0)
            lines.append(
                f'    <line x1="{mx - dx:.1f}" y1="{my - dy:.1f}" x2="{mx + dx:.1f}" y2="{my + dy:.1f}" '
                f'stroke="#ff5a5f" stroke-width="3.6" stroke-linecap="round"/>'
            )
            lines.append(f'    <circle cx="{mx:.1f}" cy="{my:.1f}" r="2.2" fill="#ffd2d2"/>')
        lines.append(f'    <circle cx="{hx:.1f}" cy="{hy:.1f}" r="2.2" fill="#ffe4ad"/>')
        return

    open_ang = closed_ang + swing_rad
    ox = hx + math.cos(open_ang) * leaf_len_px
    oy = hy + math.sin(open_ang) * leaf_len_px
    sweep = 1 if swing_rad >= 0.0 else 0
    large_arc = 1 if abs(swing_rad) > math.pi else 0

    # CAD 门扇摆动轨迹虚线弧 + 门框闭合侧微小参考点
    lines.append(
        f'    <path d="M{fx:.1f},{fy:.1f} A{leaf_len_px:.1f},{leaf_len_px:.1f} 0 {large_arc},{sweep} {ox:.1f},{oy:.1f}" '
        f'fill="none" stroke="#f5b041" stroke-width="1.2" stroke-dasharray="3,2.5" opacity="0.55"/>'
    )
    lines.append(
        f'    <line x1="{hx:.1f}" y1="{hy:.1f}" x2="{ox:.1f}" y2="{oy:.1f}" '
        f'stroke="#f5b041" stroke-width="3.0" stroke-linecap="round"/>'
    )
    lines.append(f'    <circle cx="{hx:.1f}" cy="{hy:.1f}" r="2.2" fill="#ffe4ad"/>')


def render_floor_svg(
    floor_info,
    flat_rects,
    high_rects,
    low_rects,
    stair_rects,
    wall_segs,
    cover_segs,
    doors,
    pois,
    bounds,
    canvas_w,
    canvas_h,
    scale,
    padding,
    map_name,
):
    min_x, min_y = bounds["min_x"], bounds["min_y"]

    def tx(wx):
        return padding + (wx - min_x) * scale

    def ty(wy):
        return padding + (wy - min_y) * scale

    u_scale = scale / 0.35
    g_step = 40.0 * u_scale
    s_pat = 8.0 * u_scale
    lines = []
    lines.append(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {canvas_w:.1f} {canvas_h:.1f}" '
        f'width="{int(round(canvas_w))}" height="{int(round(canvas_h))}">'
    )
    lines.append("  <defs>")
    lines.append(
        f'    <pattern id="gridMinor" width="{g_step:.2f}" height="{g_step:.2f}" patternUnits="userSpaceOnUse">'
        f'<path d="M {g_step:.2f} 0 L 0 0 0 {g_step:.2f}" fill="none" stroke="#162130" stroke-width="{0.8 * u_scale:.2f}"/>'
        "</pattern>"
    )
    lines.append(
        f'    <pattern id="stairHatch" width="{s_pat:.2f}" height="{s_pat:.2f}" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">'
        f'<rect width="{s_pat:.2f}" height="{s_pat:.2f}" fill="#23364d"/>'
        f'<line x1="0" y1="0" x2="0" y2="{s_pat:.2f}" stroke="#3b5e82" stroke-width="{2.2 * u_scale:.2f}"/>'
        "</pattern>"
    )
    lines.append("  </defs>")

    # 背景与战术网格
    lines.append(f'  <rect width="{canvas_w:.1f}" height="{canvas_h:.1f}" fill="#0b1119"/>')
    lines.append(f'  <rect width="{canvas_w:.1f}" height="{canvas_h:.1f}" fill="url(#gridMinor)"/>')

    # 可行走室内区域 (主平地 + 错层低地台/高地台轻微明暗分层，使用紧凑 <path> 体积缩小 ~3 倍)
    def append_rect_path(gid, rects, fill_color):
        if not rects:
            return
        d_parts = []
        for rx, ry, rw, rh in rects:
            x0 = tx(rx)
            y0 = ty(ry)
            w_px = rw * scale + 0.4
            h_px = rh * scale + 0.4
            d_parts.append(f"M{x0:.1f},{y0:.1f}h{w_px:.1f}v{h_px:.1f}h-{w_px:.1f}z")
        lines.append(f'  <path id="{gid}" d="{"".join(d_parts)}" fill="{fill_color}" stroke="none"/>')

    append_rect_path("walkable-floor", flat_rects, "#1a2636")
    append_rect_path("terrace-low", low_rects, "#141f2d")
    append_rect_path("terrace-high", high_rects, "#213146")

    # 真实楼梯 / 斜坡踏步区
    if stair_rects:
        s_parts = []
        for rx, ry, rw, rh in stair_rects:
            x0 = tx(rx)
            y0 = ty(ry)
            w_px = rw * scale + 0.4
            h_px = rh * scale + 0.4
            s_parts.append(f"M{x0:.1f},{y0:.1f}h{w_px:.1f}v{h_px:.1f}h-{w_px:.1f}z")
        lines.append(
            f'  <path id="stairs" d="{"".join(s_parts)}" fill="url(#stairHatch)" '
            f'stroke="#487099" stroke-width="{0.6 * u_scale:.2f}"/>'
        )

    # 矮掩体 / 车 / 柜台 / 窗台
    if cover_segs:
        d_parts = []
        for x0, y0, x1, y1 in cover_segs:
            d_parts.append(f"M{tx(x0):.1f},{ty(y0):.1f}L{tx(x1):.1f},{ty(y1):.1f}")
        lines.append(
            f'  <path id="low-cover" d="{" ".join(d_parts)}" fill="none" '
            f'stroke="#6e92b5" stroke-width="{1.7 * u_scale:.2f}" stroke-linecap="round" '
            f'stroke-dasharray="{4.0 * u_scale:.2f},{2.5 * u_scale:.2f}" opacity="0.88"/>'
        )

    # 全高实墙 (底阴影 + 主亮白墙线)
    if wall_segs:
        d_parts = []
        for x0, y0, x1, y1 in wall_segs:
            d_parts.append(f"M{tx(x0):.1f},{ty(y0):.1f}L{tx(x1):.1f},{ty(y1):.1f}")
        path_d = " ".join(d_parts)
        lines.append(
            f'  <path id="walls-shadow" d="{path_d}" fill="none" '
            f'stroke="#05080d" stroke-width="{4.6 * u_scale:.2f}" stroke-linecap="round"/>'
        )
        lines.append(
            f'  <path id="walls-main" d="{path_d}" fill="none" '
            f'stroke="#dce9f8" stroke-width="{2.6 * u_scale:.2f}" stroke-linecap="round"/>'
        )

    # 门框标注 (建筑 CAD 风格: 关闭=琥珀金实线+合页点, 上锁=红芯锁闩, 打开=门洞留空+实测角度门板+摆动弧线)
    if doors:
        lines.append('  <g id="doors">')
        for d in doors:
            if not is_interactive_door(d):
                continue
            rad = (d["yaw"] / 65536.0) * (2.0 * math.pi)
            raw_w = float(d.get("w", 0.0))
            is_dbl = bool(d.get("dbl")) or len(d.get("models", [])) >= 2
            draw_w = raw_w if (40.0 <= raw_w <= 165.0) else (120.0 if is_dbl else 78.0)
            half_w = draw_w * 0.5
            ux, uy = math.cos(rad), math.sin(rad)

            p0_wx, p0_wy = d["x"] - ux * half_w, d["y"] - uy * half_w
            p1_wx, p1_wy = d["x"] + ux * half_w, d["y"] + uy * half_w
            p0x, p0y = tx(p0_wx), ty(p0_wy)
            p1x, p1y = tx(p1_wx), ty(p1_wy)

            open_dir = int(d.get("open_dir", 0))
            is_open = bool(d.get("open")) or (open_dir > 0)
            is_locked = bool(d.get("locked"))
            models = d.get("models") or []
            # open_dir: 1=open_left (-), 2=open_right (+)
            dir_sign = 1.0 if open_dir == 2 else -1.0

            if is_dbl:
                leaf_px = half_w * scale - 0.8
                m0 = models[0] if len(models) > 0 else None
                m1 = models[1] if len(models) > 1 else None
                sw0 = resolve_door_swing_rad(d, m0, rad, dir_sign) if is_open else 0.0
                sw1 = resolve_door_swing_rad(d, m1, rad + math.pi, -dir_sign) if is_open else 0.0
                render_single_leaf_svg(lines, p0x, p0y, leaf_px, rad, is_open, sw0, is_locked)
                render_single_leaf_svg(lines, p1x, p1y, leaf_px, rad + math.pi, is_open, sw1, is_locked)
            else:
                leaf_px = draw_w * scale
                m0 = models[0] if models else None
                use_p1_hinge = False
                if m0:
                    d0 = math.hypot(m0["x"] - p0_wx, m0["y"] - p0_wy)
                    d1 = math.hypot(m0["x"] - p1_wx, m0["y"] - p1_wy)
                    if abs(d0 - d1) > 6.0:
                        use_p1_hinge = (d1 < d0)
                    else:
                        use_p1_hinge = (m0.get("side") == "R")
                hx, hy = (p1x, p1y) if use_p1_hinge else (p0x, p0y)
                closed_ang = (rad + math.pi) if use_p1_hinge else rad
                def_sign = -dir_sign if use_p1_hinge else dir_sign
                swing = resolve_door_swing_rad(d, m0, rad, def_sign) if is_open else 0.0
                render_single_leaf_svg(lines, hx, hy, leaf_px, closed_ang, is_open, swing, is_locked)
        lines.append("  </g>")

    # 战术点位 (聚类后的出生区域 / 拆弹点 / VIP目标)
    if pois:
        clustered_pois = cluster_spawns(pois)
        lines.append('  <g id="pois" font-family="Segoe UI, Arial, sans-serif" font-size="10" font-weight="700">')
        for p in clustered_pois:
            px, py = tx(p["x"]), ty(p["y"])
            kind = p.get("kind", "poi")
            if kind == "bomb":
                lines.append(f'    <circle cx="{px:.1f}" cy="{py:.1f}" r="9" fill="#d94848" fill-opacity="0.28" stroke="#ff6b6b" stroke-width="1.6"/>')
                lines.append(f'    <text x="{px:.1f}" y="{py + 3.5:.1f}" text-anchor="middle" fill="#ffd2d2">B</text>')
            elif kind == "vip_goal":
                lines.append(f'    <rect x="{px - 8:.1f}" y="{py - 8:.1f}" width="16" height="16" rx="3" fill="#2ecc71" fill-opacity="0.25" stroke="#58d68d" stroke-width="1.5"/>')
                lines.append(f'    <text x="{px:.1f}" y="{py + 3.5:.1f}" text-anchor="middle" fill="#c8f7dc">V</text>')
            elif kind == "spawn":
                side = p.get("side", "mp")
                col = "#e74c3c" if side == "sus" else ("#3498db" if side == "swat" else "#7f9bb8")
                tag = "S" if side == "sus" else ("P" if side == "swat" else "MP")
                r_px = 9.0 if p.get("count", 1) >= 4 else 6.5
                lines.append(f'    <circle cx="{px:.1f}" cy="{py:.1f}" r="{r_px:.1f}" fill="{col}" fill-opacity="0.18" stroke="{col}" stroke-width="1.3" stroke-dasharray="3,2"/>')
                lines.append(f'    <text x="{px:.1f}" y="{py + 3.2:.1f}" text-anchor="middle" fill="{col}" font-size="8.5">{tag}</text>')
        lines.append("  </g>")

    # 右下角水印标题
    if floor_info.get("is_relative"):
        ord_num = floor_info["label"].lstrip("#")
        fl_tag = f'{floor_info["label"]} (Ground/1F)' if ord_num == "1" else f'{floor_info["label"]} ({ord_num}F)'
    else:
        fl_tag = f'{floor_info["label"]} (Z≈{floor_info["z_peak"]:.0f})'
    lines.append(
        f'  <text x="{canvas_w - 14:.1f}" y="{canvas_h - 14:.1f}" text-anchor="end" '
        f'font-family="Consolas, Segoe UI, monospace" font-size="12" fill="#5e7694">'
        f'{xml_escape(map_name)} · {xml_escape(fl_tag)}</text>'
    )
    lines.append("</svg>")
    return "\n".join(lines)


def build_blueprint(scan_path, out_root, target_size=None, px_per_uu=0.35, max_size=8192, padding=48.0, no_doors=False):
    with open(scan_path, "r", encoding="utf-8") as f:
        data = json.load(f)

    map_name = data.get("map") or os.path.splitext(os.path.basename(scan_path))[0]
    grid_step = float(data.get("grid_step", 12.0))
    layer_bin = float(data.get("floor_layer_bin", 72.0))
    cells = data.get("cells", [])
    wall_hits = data.get("wall_hits", [])
    doors = data.get("doors", [])
    movers = data.get("movers", [])
    pois = data.get("pois", [])

    if not cells:
        raise ValueError(f"Scan file {scan_path} contains 0 walkable cells.")

    # 计算全局世界坐标系包围盒 (所有楼层共享完全一致的 XY 投影矩阵!)
    min_x = min(c[0] * grid_step for c in cells)
    max_x = max((c[0] + 1) * grid_step for c in cells)
    min_y = min(c[1] * grid_step for c in cells)
    max_y = max((c[1] + 1) * grid_step for c in cells)
    for d in doors:
        min_x = min(min_x, d["x"] - 48.0)
        max_x = max(max_x, d["x"] + 48.0)
        min_y = min(min_y, d["y"] - 48.0)
        max_y = max(max_y, d["y"] + 48.0)
    for m in movers:
        pad_m = max(float(m.get("w", 64.0)), float(m.get("d", 64.0))) * 0.5 + 24.0
        min_x = min(min_x, float(m.get("x", 0.0)) - pad_m)
        max_x = max(max_x, float(m.get("x", 0.0)) + pad_m)
        min_y = min(min_y, float(m.get("y", 0.0)) - pad_m)
        max_y = max(max_y, float(m.get("y", 0.0)) + pad_m)

    span_x = max(max_x - min_x, 64.0)
    span_y = max(max_y - min_y, 64.0)
    max_span = max(span_x, span_y)
    if target_size is not None and int(target_size) > 0:
        usable = float(target_size) - padding * 2.0
        scale = usable / max_span
    else:
        scale = min(float(px_per_uu), (float(max_size) - padding * 2.0) / max_span)
    canvas_w = span_x * scale + padding * 2.0
    canvas_h = span_y * scale + padding * 2.0

    bounds = {
        "min_x": round(min_x, 2),
        "max_x": round(max_x, 2),
        "min_y": round(min_y, 2),
        "max_y": round(max_y, 2),
    }

    floor_mode, floors, cell_floor, stack_splits_meta, rel_tile_map = detect_hybrid_floors(
        cells, grid_step=grid_step, layer_bin=layer_bin, doors=doors
    )
    use_relative = (floor_mode == "relative")
    rel_step = float(stack_splits_meta["step"]) if stack_splits_meta else 48.0

    safe_dir = "".join(c if (c.isalnum() or c in "-_.") else "_" for c in map_name).strip("._") or "map"
    out_dir = os.path.join(out_root, safe_dir)
    os.makedirs(out_dir, exist_ok=True)

    # Pre-bucket cells, wall hits, doors, and POIs by floor index in O(N)
    n_floors = len(floors)
    cells_by_fl = [[] for _ in range(n_floors)]
    for i, c in enumerate(cells):
        cells_by_fl[cell_floor[i]].append(c)

    wall_hits_by_fl = [[] for _ in range(n_floors)]
    cover_hits_by_fl = [[] for _ in range(n_floors)]
    doors_by_fl = [[] for _ in range(n_floors)]
    pois_by_fl = [[] for _ in range(n_floors)]

    if use_relative:
        for h in wall_hits:
            fi = lookup_relative_floor(h[0], h[1], h[2], 0.0, rel_step, rel_tile_map, n_floors)
            if h[5] == 0:
                wall_hits_by_fl[fi].append((h[0], h[1], h[3], h[4]))
            else:
                cover_hits_by_fl[fi].append((h[0], h[1], h[3], h[4]))
        for d in doors:
            fi = lookup_relative_floor(d["x"], d["y"], d["z"], 88.0, rel_step, rel_tile_map, n_floors)
            doors_by_fl[fi].append(d)
        for p in pois:
            fi = lookup_relative_floor(p["x"], p["y"], p["z"], 72.0, rel_step, rel_tile_map, n_floors)
            pois_by_fl[fi].append(p)
    else:
        for fi, fl in enumerate(floors):
            z_lo, z_hi = fl["z_min"], fl["z_max"]
            wall_hits_by_fl[fi] = [(h[0], h[1], h[3], h[4]) for h in wall_hits if z_lo <= h[2] < z_hi and h[5] == 0]
            cover_hits_by_fl[fi] = [(h[0], h[1], h[3], h[4]) for h in wall_hits if z_lo <= h[2] < z_hi and h[5] == 1]
            doors_by_fl[fi] = [d for d in doors if z_lo <= (d["z"] - 88.0) < z_hi]
            pois_by_fl[fi] = [p for p in pois if z_lo <= (p["z"] - 72.0) < z_hi]

    meta_floors = []
    for fi, fl in enumerate(floors):
        fl_cells = cells_by_fl[fi]
        fl_wall_hits = wall_hits_by_fl[fi]
        fl_cover_hits = cover_hits_by_fl[fi]
        fl_doors_all = doors_by_fl[fi]
        fl_doors = [d for d in fl_doors_all if is_interactive_door(d)]
        fl_pois = pois_by_fl[fi]
        walkable_xy = set((c[0], c[1]) for c in fl_cells)

        flat_rects, high_rects, low_rects, stair_rects = merge_walkable_rects(
            fl_cells, grid_step, fl["z_peak"], is_relative=use_relative, is_relative_ground=(use_relative and fi == 0)
        )
        wall_segs = (
            vectorize_wall_hits(fl_wall_hits, grid_step, True, walkable_xy, fl_doors_all)
            if fl_wall_hits else fallback_grid_edges(fl_cells, grid_step, False)
        )
        cover_segs = vectorize_wall_hits(fl_cover_hits, grid_step, False) if fl_cover_hits else fallback_grid_edges(fl_cells, grid_step, True)

        svg_name = f"floor_{fl['id']}.svg"
        svg_path = os.path.join(out_dir, svg_name)
        svg_text = render_floor_svg(
            fl, flat_rects, high_rects, low_rects, stair_rects, wall_segs, cover_segs,
            ([] if no_doors else fl_doors), fl_pois, bounds, canvas_w, canvas_h, scale, padding, map_name
        )
        with open(svg_path, "w", encoding="utf-8") as sf:
            sf.write(svg_text)

        fl_meta_entry = {
            "id": fl["id"],
            "label": fl["label"],
            "z_peak": fl["z_peak"],
            "z_min": fl["z_min"],
            "z_max": fl["z_max"],
            "svg_file": svg_name,
            "stats": {
                "cells": len(fl_cells),
                "rects": len(flat_rects) + len(high_rects) + len(low_rects) + len(stair_rects),
                "wall_segments": len(wall_segs),
                "cover_segments": len(cover_segs),
                "doors": len(fl_doors),
            },
        }
        if use_relative:
            fl_meta_entry["is_relative"] = True
        meta_floors.append(fl_meta_entry)

    meta = {
        "format": "swat4-blueprint-v1",
        "map": map_name,
        "title": data.get("title", map_name),
        "grid_step": grid_step,
        "static_doors_baked": (not no_doors),
        "floor_mode": floor_mode,
        "canvas": {
            "width": round(canvas_w, 2),
            "height": round(canvas_h, 2),
            "padding": round(padding, 2),
            "scale": round(scale, 6),
        },
        "bounds": bounds,
        "floors": meta_floors,
        "doors": doors,
        "movers": movers,
        "pois": pois,
    }
    if stack_splits_meta is not None:
        meta["stack_splits"] = stack_splits_meta

    meta_path = os.path.join(out_dir, "meta.json")
    with open(meta_path, "w", encoding="utf-8") as mf:
        json.dump(meta, mf, ensure_ascii=False, indent=2)

    return out_dir, meta


def main():
    parser = argparse.ArgumentParser(description="Convert SWAT4 LiDAR *.scan.json into multi-floor SVG blueprints")
    parser.add_argument("scan_json", help="Path to *.scan.json generated by scanner-dll")
    parser.add_argument("-o", "--out", default="blueprints", help="Output root directory")
    parser.add_argument("--px-per-uu", type=float, default=0.35, help="Unified physical scale in SVG px per Unreal Unit (default 0.35)")
    parser.add_argument("--max-size", type=int, default=8192, help="Maximum SVG longest side in pixels (default 8192)")
    parser.add_argument("--size", type=int, default=0, help="Optional fixed longest side override (0 = use unified --px-per-uu up to --max-size)")
    parser.add_argument("--no-doors", action="store_true", help="Export pure architectural floor SVGs without static baked doors (for dynamic per-round replay overlays)")
    args = parser.parse_args()

    out_dir, meta = build_blueprint(
        args.scan_json,
        args.out,
        target_size=(args.size if args.size > 0 else None),
        px_per_uu=args.px_per_uu,
        max_size=args.max_size,
        no_doors=args.no_doors,
    )
    mode_str = meta.get("floor_mode", "global_z")
    if mode_str == "relative" and "stack_splits" in meta:
        mode_str += f" ({len(meta['stack_splits']['tiles'])} split tiles)"
    print(f"[OK] Built blueprint for '{meta['map']}' [mode={mode_str}] -> {out_dir}")
    for fl in meta["floors"]:
        st = fl["stats"]
        z_desc = "relative" if fl.get("is_relative") else f"Z={fl['z_peak']} [{fl['z_min']}..{fl['z_max']}]"
        print(
            f"  - {fl['label']} ({z_desc}) "
            f"-> {fl['svg_file']} | cells={st['cells']} rects={st['rects']} walls={st['wall_segments']} "
            f"cover={st['cover_segments']} doors={st['doors']}"
        )


if __name__ == "__main__":
    main()
