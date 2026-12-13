#!/usr/bin/env python3
"""Render annotated multi-panel technical SVG diagram from helm_fit_results.json.

Pure Python 3 stdlib only. Zero external dependencies.
"""
from __future__ import annotations

import json
import math
import xml.etree.ElementTree as ET
from pathlib import Path
from xml.sax.saxutils import escape


def build_svg(data: dict) -> str:
    W, H = 1600, 1020
    out = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
        "<style>",
        "  text { font-family: 'DejaVu Sans Mono', 'Liberation Mono', monospace; fill: #e6edf3; }",
        "  .title { font-size: 20px; font-weight: bold; fill: #ffffff; }",
        "  .sub { font-size: 12px; fill: #8b949e; }",
        "  .ptitle { font-size: 14px; font-weight: bold; fill: #79c0ff; }",
        "  .lbl { font-size: 11px; fill: #c9d1d9; }",
        "  .small { font-size: 10px; fill: #8b949e; }",
        "  .warn { font-size: 11px; font-weight: bold; fill: #ff7b72; }",
        "  .ok { font-size: 11px; font-weight: bold; fill: #3fb950; }",
        "  .amber { font-size: 11px; font-weight: bold; fill: #f2cc60; }",
        "  .cyan { font-size: 11px; font-weight: bold; fill: #56d4dd; }",
        "</style>",
        f'<rect width="{W}" height="{H}" fill="#0d1117"/>',
        # Header
        '<rect x="16" y="14" width="1568" height="62" rx="6" fill="#161b22" stroke="#30363d"/>',
        '<text x="32" y="40" class="title">KEEL BRIDGE HELM OFFLINE FIT AUDIT — VERDICT: UNSAFE / RETURN (0/7 CANDIDATES SAFE)</text>',
        '<text x="32" y="62" class="sub">Mesh: SM_SB_Kit_KeelShell_BridgeConsole.fbx (SHA256 e2faaa19…188e, 6,336 tris) | Base: c91559ef | 4 Cover Blocks: 200×300×110 cm @ (±4500, ±750, Z=350..460)</text>',
    ]

    # =========================================================================
    # PANEL A: XZ SIDE CROSS-SECTION (Y = 0 local, Red -Y block at X = -4500)
    # =========================================================================
    ax0, ay0, aw, ah = 16, 90, 774, 470
    out.append(f'<rect x="{ax0}" y="{ay0}" width="{aw}" height="{ah}" rx="6" fill="#161b22" stroke="#30363d"/>')
    out.append(f'<text x="{ax0+16}" y="{ay0+26}" class="ptitle">A. XZ SIDE SECTION (Y=0 local, Red -Y @ X=-4500, Yaw=0°, +X faces Window)</text>')
    out.append(f'<text x="{ax0+16}" y="{ay0+43}" class="small">World Z (cm) vs Local X (cm). Shows screen burial (72.5% bare / 81.4% FloorMetal), fin above eye Z=506, and C3a phantom cover (97.3% peek block).</text>')

    # Coordinate mapping: local X in [-200, +200] -> px; world Z in [340, 560] -> py
    def map_a(lx: float, wz: float) -> tuple[float, float]:
        px = ax0 + 75 + (lx - (-200.0)) / 400.0 * (aw - 140)
        py = ay0 + ah - 45 - (wz - 340.0) / 220.0 * (ah - 105)
        return px, py

    # Grid lines
    for wz in [350, 412, 460, 506, 520, 534]:
        gx0, gy = map_a(-195, wz)
        gx1, _ = map_a(195, wz)
        col = "#30363d"
        dash = "4,4"
        if wz == 350:
            col, dash = "#6e7681", ""
        elif wz == 460:
            col, dash = "#8b949e", "6,3"
        elif wz == 506:
            col, dash = "#ff7b72", "6,3"
        elif wz == 520:
            col, dash = "#d2a8ff", "3,3"
        elif wz == 534:
            col, dash = "#8b949e", "2,4"
        da = f' stroke-dasharray="{dash}"' if dash else ""
        out.append(f'<line x1="{gx0:.1f}" y1="{gy:.1f}" x2="{gx1:.1f}" y2="{gy:.1f}" stroke="{col}" stroke-width="1"{da}/>')
        out.append(f'<text x="{ax0+12}" y="{gy+4:.1f}" class="small">Z={wz}</text>')

    # Peek window shading (Z=460..534)
    pw_x0, pw_y1 = map_a(125, 534)
    pw_x1, pw_y0 = map_a(190, 460)
    out.append(f'<rect x="{pw_x0:.1f}" y="{pw_y1:.1f}" width="{pw_x1-pw_x0:.1f}" height="{pw_y0-pw_y1:.1f}" fill="#ff7b72" fill-opacity="0.10" stroke="#ff7b72" stroke-opacity="0.4"/>')
    out.append(f'<text x="{pw_x0+4:.1f}" y="{pw_y1+14:.1f}" class="warn">Peek 461..534</text>')
    out.append(f'<text x="{pw_x0+4:.1f}" y="{pw_y1+28:.1f}" class="small">Base: 0% blk</text>')
    out.append(f'<text x="{pw_x0+4:.1f}" y="{pw_y1+41:.1f}" class="cyan">C0: 66.2% blk</text>')
    out.append(f'<text x="{pw_x0+4:.1f}" y="{pw_y1+54:.1f}" class="amber">C3a: 97.3% blk</text>')

    # Bare 200x300x110 collision block (X=-100..+100, Z=350..460)
    bx0, by1 = map_a(-100, 460)
    bx1, by0 = map_a(100, 350)
    out.append(f'<rect x="{bx0:.1f}" y="{by1:.1f}" width="{bx1-bx0:.1f}" height="{by0-by1:.1f}" fill="#484f58" fill-opacity="0.45" stroke="#c9d1d9" stroke-width="1.5"/>')
    out.append(f'<text x="{(bx0+bx1)/2 - 72:.1f}" y="{(by0+by1)/2 + 12:.1f}" class="lbl">200×300×110 Collision Block</text>')

    # Real FloorMetal (X=-100..+100, Z=455..461) & BandAccent (+-X: 102..112, Z=350..460)
    fmx0, fmy1 = map_a(-100, 461)
    fmx1, fmy0 = map_a(100, 455)
    out.append(f'<rect x="{fmx0:.1f}" y="{fmy1:.1f}" width="{fmx1-fmx0:.1f}" height="{fmy0-fmy1:.1f}" fill="#f85149" fill-opacity="0.55" stroke="#ff7b72" stroke-width="1"/>')
    for sgn in (-1, 1):
        bax0, bay1 = map_a(sgn * 102 if sgn > 0 else -112, 460)
        bax1, bay0 = map_a(112 if sgn > 0 else -102, 350)
        out.append(f'<rect x="{bax0:.1f}" y="{bay1:.1f}" width="{bax1-bax0:.1f}" height="{bay0-bay1:.1f}" fill="#f85149" fill-opacity="0.35" stroke="#ff7b72" stroke-width="1"/>')

    # Helper to draw BridgeConsole XZ silhouette at given (sx, sz)
    def draw_console_xz(sx: float, sz: float, stroke: str, dash: str = "", sw: float = 2.0):
        da = f' stroke-dasharray="{dash}"' if dash else ""
        # Pedestal profile (local X, Z)
        ped_pts = [(-106, 0), (106, 0), (106, 12), (103, 16), (103, 62), (-103, 62), (-103, 16), (-106, 12)]
        pstr = " ".join(f"{map_a(x*sx, 350+z*sz)[0]:.1f},{map_a(x*sx, 350+z*sz)[1]:.1f}" for x, z in ped_pts)
        out.append(f'<polygon points="{pstr}" fill="none" stroke="{stroke}" stroke-width="{sw}"{da}/>')
        # Body profile (sloped top: back -111 at 117.05 -> front +110.9 at 96.87)
        body_pts = [(-104, 62.05), (104, 62.05), (110.9, 96.87), (-111.1, 117.05)]
        bstr = " ".join(f"{map_a(x*sx, 350+z*sz)[0]:.1f},{map_a(x*sx, 350+z*sz)[1]:.1f}" for x, z in body_pts)
        out.append(f'<polygon points="{bstr}" fill="none" stroke="{stroke}" stroke-width="{sw}"{da}/>')
        # Emitter bar (-107..-93, Z=117..125)
        ex0, ey1 = map_a(-107 * sx, 350 + 125 * sz)
        ex1, ey0 = map_a(-93 * sx, 350 + 117 * sz)
        out.append(f'<rect x="{ex0:.1f}" y="{ey1:.1f}" width="{ex1-ex0:.1f}" height="{ey0-ey1:.1f}" fill="{stroke}" fill-opacity="0.25" stroke="{stroke}" stroke-width="{sw}"{da}/>')
        # Vertical holo fin (-100.5..-99.5, Z=125..159)
        fx0, fy1 = map_a(-100.5 * sx, 350 + 159 * sz)
        fx1, fy0 = map_a(-99.5 * sx, 350 + 125 * sz)
        out.append(f'<rect x="{fx0-1.5:.1f}" y="{fy1:.1f}" width="{max(3.0, fx1-fx0):.1f}" height="{fy0-fy1:.1f}" fill="{stroke}" stroke="{stroke}" stroke-width="1"/>')
        # Sloped desk screen (-44.17, 112.96) -> (+65.30, 102.21)
        sx0, sy0 = map_a(-44.17 * sx, 350 + 112.96 * sz)
        sx1, sy1 = map_a(65.30 * sx, 350 + 102.21 * sz)
        out.append(f'<line x1="{sx0:.1f}" y1="{sy0:.1f}" x2="{sx1:.1f}" y2="{sy1:.1f}" stroke="{stroke}" stroke-width="{sw+1.5}"{da}/>')

    draw_console_xz(1.0, 1.0, "#56d4dd", "", 2.0)
    draw_console_xz(1.08, 1.134, "#f2cc60", "6,3", 1.8)

    # Annotations in Panel A
    p_fin0 = map_a(-100, 509)
    p_fin3 = map_a(-108, 530.3)
    p_scr_buried = map_a(25, 456)
    p_cam15 = map_a(-185, 520)
    out.append(f'<text x="{p_fin0[0]+10:.1f}" y="{p_fin0[1]+2:.1f}" class="cyan">C0 Fin Z=509 (+3 cm &gt; eye 506)</text>')
    out.append(f'<text x="{p_fin3[0]+14:.1f}" y="{p_fin3[1]-4:.1f}" class="amber">C3a Fin Z=530.3 (+24.3 &gt; eye, +10.3 &gt; Cam15!)</text>')
    out.append(f'<text x="{p_cam15[0]+5:.1f}" y="{p_cam15[1]-4:.1f}" style="font-size:10px;fill:#d2a8ff;">15_hero_console eye Z=520</text>')
    out.append(f'<text x="{p_scr_buried[0]-15:.1f}" y="{p_scr_buried[1]+26:.1f}" class="warn">↑ C0 Screen 72.5% buried (81.4% w/ FloorMetal)</text>')
    out.append(f'<text x="{ax0+80}" y="{ay0+ah-14}" class="cyan">━ C0 Unmodified (1.0×)</text>')
    out.append(f'<text x="{ax0+265}" y="{ay0+ah-14}" class="amber">┅ C3a Min Bare Scale (1.08,1.08,1.134)</text>')
    out.append(f'<text x="{ax0+540}" y="{ay0+ah-14}" class="warn">■ FloorMetal / BandAccent</text>')

    # =========================================================================
    # PANEL B: XY TOP PLAN VIEW OF RED -Y BRIDGE BAY
    # =========================================================================
    bx_p, by_p, bw_p, bh_p = 808, 90, 776, 470
    out.append(f'<rect x="{bx_p}" y="{by_p}" width="{bw_p}" height="{bh_p}" rx="6" fill="#161b22" stroke="#30363d"/>')
    out.append(f'<text x="{bx_p+16}" y="{by_p+26}" class="ptitle">B. XY PLAN VIEW — RED -Y COVER BAY (X=[-4860,-3900], Y=[-1200,-420])</text>')
    out.append(f'<text x="{bx_p+16}" y="{by_p+43}" class="small">Shows 4 sharp block corners poking 9.87 cm diag outside pedestal chamfer, BandAccent clash, and MIN_GAP=200 corridor violation.</text>')

    # Map world X in [-4860, -3900] (960 cm), Y in [-1200, -420] (780 cm) with equal aspect ratio!
    scale_b = min((bw_p - 90) / 960.0, (bh_p - 100) / 780.0)
    ox_b = bx_p + 55
    oy_b = by_p + 62

    def map_b(wx: float, wy: float) -> tuple[float, float]:
        px = ox_b + (wx - (-4860.0)) * scale_b
        py = oy_b + ((-420.0) - wy) * scale_b  # -420 (toward flag Y=0) at top, -1200 (ramp) at bottom
        return px, py

    # Overwatch wall (X <= -4800) + wall cladding (-4788)
    wx0, wy0 = map_b(-4860, -420)
    wx1, wy1 = map_b(-4800, -1200)
    out.append(f'<rect x="{wx0:.1f}" y="{wy0:.1f}" width="{wx1-wx0:.1f}" height="{wy1-wy0:.1f}" fill="#30363d" stroke="#8b949e"/>')
    wcx, _ = map_b(-4788, -420)
    out.append(f'<line x1="{wcx:.1f}" y1="{wy0:.1f}" x2="{wcx:.1f}" y2="{wy1:.1f}" stroke="#ff7b72" stroke-dasharray="4,3"/>')
    out.append(f'<text x="{wx0+4:.1f}" y="{wy0+18:.1f}" class="small">OW Wall</text>')
    out.append(f'<text x="{wx0+4:.1f}" y="{wy0+31:.1f}" class="small">-4800</text>')

    # Window wall (X >= -3930)
    winx0, _ = map_b(-3930, -420)
    winx1, _ = map_b(-3900, -1200)
    out.append(f'<rect x="{winx0:.1f}" y="{wy0:.1f}" width="{winx1-winx0:.1f}" height="{wy1-wy0:.1f}" fill="#1f6feb" fill-opacity="0.35" stroke="#58a6ff"/>')
    out.append(f'<text x="{winx0-58:.1f}" y="{wy0+18:.1f}" class="small">Window -3930</text>')

    # Overwatch ramp (X=[-4800,-4100], Y=[-1200,-1100])
    rx0, ry0 = map_b(-4800, -1100)
    rx1, ry1 = map_b(-4100, -1200)
    out.append(f'<rect x="{rx0:.1f}" y="{ry0:.1f}" width="{rx1-rx0:.1f}" height="{ry1-ry0:.1f}" fill="#d29922" fill-opacity="0.30" stroke="#f2cc60"/>')
    out.append(f'<text x="{rx0+12:.1f}" y="{ry0+20:.1f}" class="amber">Overwatch Ramp #2 (Y=-1100..-1400, width 300 cm)</text>')

    # Bare 200x300 cover block (-4600..-4400, -900..-600)
    cbx0, cby0 = map_b(-4600, -600)
    cbx1, cby1 = map_b(-4400, -900)
    out.append(f'<rect x="{cbx0:.1f}" y="{cby0:.1f}" width="{cbx1-cbx0:.1f}" height="{cby1-cby0:.1f}" fill="#484f58" fill-opacity="0.55" stroke="#ffffff" stroke-width="1.5"/>')

    # BandAccent 4 strips (+-102..112 X, +-152..162 Y)
    for x0, x1, y0, y1 in [
        (-4400 + 2, -4400 + 12, -900, -600),
        (-4600 - 12, -4600 - 2, -900, -600),
        (-4600, -4400, -600 + 2, -600 + 12),
        (-4600, -4400, -900 - 12, -900 - 2),
    ]:
        p0x, p0y = map_b(x0, y1)
        p1x, p1y = map_b(x1, y0)
        out.append(f'<rect x="{p0x:.1f}" y="{p0y:.1f}" width="{p1x-p0x:.1f}" height="{p1y-p0y:.1f}" fill="#f85149" fill-opacity="0.45" stroke="#ff7b72" stroke-width="1"/>')

    # Chamfered octagon helper around (-4500, -750)
    def oct_poly(ax: float, ay: float, ch: float, sx: float, sy: float, stroke: str, dash: str = "", sw: float = 1.8):
        pts = [
            (ax, -ay + ch), (ax, ay - ch), (ax - ch, ay), (-ax + ch, ay),
            (-ax, ay - ch), (-ax, -ay + ch), (-ax + ch, -ay), (ax - ch, -ay),
        ]
        pstr = " ".join(f"{map_b(-4500 + x*sx, -750 + y*sy)[0]:.1f},{map_b(-4500 + x*sx, -750 + y*sy)[1]:.1f}" for x, y in pts)
        da = f' stroke-dasharray="{dash}"' if dash else ""
        out.append(f'<polygon points="{pstr}" fill="none" stroke="{stroke}" stroke-width="{sw}"{da}/>')

    # C0 pedestal shaft (103, 153, c=20) & body lip (111, 161, c=25.2)
    oct_poly(103, 153, 20, 1.0, 1.0, "#56d4dd", "", 2.0)
    oct_poly(111, 161, 25.2, 1.0, 1.0, "#56d4dd", "3,2", 1.3)
    # C3u uniform bare scale (1.129) outer body lip
    oct_poly(111, 161, 25.2, 1.129, 1.129, "#f2cc60", "6,3", 1.8)

    # Highlight the 4 protruding bare block corners
    for cx_s in (-4600, -4400):
        for cy_s in (-900, -600):
            px, py = map_b(cx_s, cy_s)
            out.append(f'<circle cx="{px:.1f}" cy="{py:.1f}" r="4.5" fill="#ff7b72" stroke="#ffffff" stroke-width="1"/>')

    # Dimension arrows for OW wall gap & ramp gap (C3u)
    g_ow0 = map_b(-4800, -750)
    g_ow1 = map_b(-4500 - 111.1 * 1.129, -750)
    out.append(f'<line x1="{g_ow0[0]:.1f}" y1="{g_ow0[1]:.1f}" x2="{g_ow1[0]:.1f}" y2="{g_ow1[1]:.1f}" stroke="#ff7b72" stroke-width="2"/>')
    out.append(f'<text x="{g_ow0[0]+4:.1f}" y="{g_ow0[1]-8:.1f}" class="warn">174.6 cm</text>')
    out.append(f'<text x="{g_ow0[0]+4:.1f}" y="{g_ow0[1]+14:.1f}" class="small">(clad 162.6)</text>')

    g_rmp0 = map_b(-4500, -750 - 161.0 * 1.129)
    g_rmp1 = map_b(-4500, -1100)
    out.append(f'<line x1="{g_rmp0[0]:.1f}" y1="{g_rmp0[1]:.1f}" x2="{g_rmp1[0]:.1f}" y2="{g_rmp1[1]:.1f}" stroke="#ff7b72" stroke-width="2"/>')
    out.append(f'<text x="{g_rmp0[0]+8:.1f}" y="{(g_rmp0[1]+g_rmp1[1])/2 + 4:.1f}" class="warn">Ramp gap 168.2 cm &lt; MIN_GAP 200!</text>')

    # Corner callout & legend
    pc_call = map_b(-4400, -600)
    out.append(f'<text x="{pc_call[0]+18:.1f}" y="{pc_call[1]-6:.1f}" class="warn">● 4 block corners poke 9.87 cm diag</text>')
    out.append(f'<text x="{pc_call[0]+28:.1f}" y="{pc_call[1]+8:.1f}" class="small">outside C0 pedestal (|x|+|y| 250 vs 236)</text>')
    out.append(f'<text x="{bx_p+360}" y="{by_p+100}" class="lbl">↑ Toward Center Aisle &amp; Red Flag (-4400, 0)</text>')
    out.append(f'<text x="{bx_p+24}" y="{by_p+bh_p-14}" class="cyan">━ C0 Pedestal/Lip (1.0×)</text>')
    out.append(f'<text x="{bx_p+220}" y="{by_p+bh_p-14}" class="amber">┅ C3u Bare Scale (1.129×)</text>')
    out.append(f'<text x="{bx_p+420}" y="{by_p+bh_p-14}" class="warn">■ BandAccent (+12 cm)  ● Corner Poke</text>')

    # =========================================================================
    # PANEL C (Bottom-Left): VIEW 21 FRUSTUM + MANDATORY NEGATIVE CONTROLS
    # =========================================================================
    cx0, cy0, cw, ch = 16, 576, 774, 428
    out.append(f'<rect x="{cx0}" y="{cy0}" width="{cw}" height="{ch}" rx="6" fill="#161b22" stroke="#30363d"/>')
    out.append(f'<text x="{cx0+16}" y="{cy0+26}" class="ptitle">C. VIEW 21 (21_hero_canopy, 90° HFOV 16:9) PROJECTION &amp; NEGATIVE CONTROLS</text>')
    out.append(f'<text x="{cx0+16}" y="{cy0+43}" class="small">Zoomed crop u∈[54%,76%], v∈[63%,81%] of View 21 (-4000,-1600,620)→(-4500,300,820) framing Red -Y console.</text>')

    # Zoomed viewport box inside Panel C
    vx0, vy0, vw, vh = cx0 + 48, cy0 + 60, 440, 290
    out.append(f'<rect x="{vx0}" y="{vy0}" width="{vw}" height="{vh}" fill="#0d1117" stroke="#30363d"/>')

    def map_v21(u_pct: float, v_pct: float) -> tuple[float, float]:
        px = vx0 + (u_pct - 54.0) / 22.0 * vw
        py = vy0 + (v_pct - 63.0) / 18.0 * vh
        return px, py

    for u_tick in [55, 60, 65, 70, 75]:
        px, _ = map_v21(u_tick, 63)
        out.append(f'<line x1="{px:.1f}" y1="{vy0}" x2="{px:.1f}" y2="{vy0+vh}" stroke="#21262d"/>')
        out.append(f'<text x="{px-10:.1f}" y="{vy0+vh+14}" class="small">{u_tick}%</text>')
    for v_tick in [65, 70, 75, 80]:
        _, py = map_v21(54, v_tick)
        out.append(f'<line x1="{vx0}" y1="{py:.1f}" x2="{vx0+vw}" y2="{py:.1f}" stroke="#21262d"/>')
        out.append(f'<text x="{vx0-34}" y="{py+3:.1f}" class="small">{v_tick}%</text>')

    v21 = data["view21_and_cameras"]
    neg = data["negative_controls"]

    def draw_v21_box(u_rng, v_rng, stroke, fill, fo, label, dy_lbl=0, dash=""):
        p0 = map_v21(u_rng[0], v_rng[0])
        p1 = map_v21(u_rng[1], v_rng[1])
        da = f' stroke-dasharray="{dash}"' if dash else ""
        out.append(f'<rect x="{p0[0]:.1f}" y="{p0[1]:.1f}" width="{p1[0]-p0[0]:.1f}" height="{p1[1]-p0[1]:.1f}" fill="{fill}" fill-opacity="{fo}" stroke="{stroke}" stroke-width="1.8"{da}/>')
        out.append(f'<text x="{p0[0]+2:.1f}" y="{p0[1]-4+dy_lbl:.1f}" style="font-size:10px;fill:{stroke};font-weight:bold;">{escape(label)}</text>')

    # Draw C0a screen & fin
    c0a_s = v21["C0a_unmod_clad"]["view21_90"]["screen"]
    c0a_f = v21["C0a_unmod_clad"]["view21_90"]["fin"]
    draw_v21_box(c0a_s["u_range"], c0a_s["v_range"], "#56d4dd", "#56d4dd", 0.14, "C0 Screen (20.2% vis clad / 28.0% bare)", dy_lbl=108)
    draw_v21_box(c0a_f["u_range"], c0a_f["v_range"], "#56d4dd", "#56d4dd", 0.25, "C0 Fin", dy_lbl=0)

    # Draw C3u screen & fin
    c3u_s = v21["C3u_scale_bare_unif"]["view21_90"]["screen"]
    c3u_f = v21["C3u_scale_bare_unif"]["view21_90"]["fin"]
    draw_v21_box(c3u_s["u_range"], c3u_s["v_range"], "#f2cc60", "#f2cc60", 0.12, "C3u Screen (100% vis)", dy_lbl=-2, dash="5,3")
    draw_v21_box(c3u_f["u_range"], c3u_f["v_range"], "#f2cc60", "#f2cc60", 0.22, "C3u Fin (Yaw 0°)", dy_lbl=-4, dash="5,3")

    # Draw Reversed-Transform Negative Control (Yaw=180°) fin & screen!
    rev_f = neg["reversed_yaw_view21"]["fin"]
    rev_s = neg["reversed_yaw_view21"]["screen"]
    draw_v21_box(rev_f["u_range"], rev_f["v_range"], "#ff7b72", "#ff7b72", 0.30, "NEG CTRL: Flipped Yaw 180° Fin!", dy_lbl=-4)
    draw_v21_box(rev_s["u_range"], rev_s["v_range"], "#ff7b72", "#ff7b72", 0.08, "", dash="2,2")

    # Summary callout box on right side of Panel C
    sx_c = vx0 + vw + 16
    out.append(f'<text x="{sx_c}" y="{vy0+18}" class="ptitle">Negative Controls (PASS)</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+42}" class="warn">1. Reversed Transform (Yaw 180°):</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+58}" class="small">• Fin shifts u: 67.7..71.6% → 57.5..60.2%</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+73}" class="small">• Approach scr vis: 100.0% → 0.0%</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+88}" class="small">• Facing dot: +0.1265 → -0.0694</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+114}" class="warn">2a. Natural Occlusion (View 21):</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+130}" class="small">• C0a (FloorMetal): 20.2% scr vis</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+145}" class="small">• C0b (bare 110cm): 28.0% scr vis</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+160}" class="small">• C0c (hidden blk): 100.0% scr vis</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+186}" class="warn">2b. Synthetic Baffle (Y=-1250..-1150):</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+202}" class="small">• View 21 scr: 0.0% (425/425 blocked)</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+217}" class="small">• View 21 fin: 0.0% (225/225 blocked)</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+245}" class="cyan">4-Block Symmetry (Approach→Eye):</text>')
    out.append(f'<text x="{sx_c}" y="{vy0+261}" class="small">Red±Y &amp; Blue±Y identical: 1312.3 cm</text>')
    out.append(f'<text x="{cx0+16}" y="{cy0+ch-14}" class="small">View 21 @ 78° HFOV also tested: 425/425 screen rays remain inside frustum with identical visibility percentages.</text>')

    # =========================================================================
    # PANEL D (Bottom-Right): 7-GATE SAFETY VERDICT MATRIX & INSTANCE BUDGET
    # =========================================================================
    dx0, dy0, dw, dh = 808, 576, 776, 428
    out.append(f'<rect x="{dx0}" y="{dy0}" width="{dw}" height="{dh}" rx="6" fill="#161b22" stroke="#30363d"/>')
    out.append(f'<text x="{dx0+16}" y="{dy0+26}" class="ptitle">D. HARD SAFETY GATE MATRIX (0/7 PASS → UNSAFE / RETURN)</text>')
    out.append(f'<text x="{dx0+16}" y="{dy0+43}" class="small">Every affine placement family fails ≥3 hard safety gates. Pitch-leveling (+5.61°) also tilts base ±10.4 cm &amp; stays &lt;110 cm.</text>')

    gate_cols = [
        ("screen_unburied_ge_95pct", "Scr≥95%"),
        ("corners_and_top_enclosed", "Enclose"),
        ("grounded_on_deck_dz0", "Ground"),
        ("no_invisible_collision_block", "NoInvis"),
        ("corridor_gaps_ge_200cm", "Gap≥200"),
        ("fin_below_standing_eye_506cm", "Fin≤506"),
        ("cam15_z520_clearance", "Cam15"),
    ]
    rows = [
        ("C0a_unmod_clad", "C0a Unmod+Clad"),
        ("C0b_unmod_unclad", "C0b Unmod Bare"),
        ("C0c_unmod_hidden_block", "C0c Hide Block"),
        ("C1_zlift_only", "C1 Z-Lift +8.3"),
        ("C2_scale_clad", "C2 Scale 1.139"),
        ("C3u_scale_bare_unif", "C3u Bare 1.129"),
        ("C3a_scale_bare_aniso", "C3a 1.08×1.134"),
    ]
    tx, ty = dx0 + 16, dy0 + 66
    col_w = 78
    name_w = 140
    # Header row
    out.append(f'<rect x="{tx}" y="{ty}" width="{name_w + len(gate_cols)*col_w + 56}" height="24" fill="#21262d"/>')
    out.append(f'<text x="{tx+6}" y="{ty+16}" class="lbl">Candidate</text>')
    for gi, (_, glbl) in enumerate(gate_cols):
        out.append(f'<text x="{tx+name_w+gi*col_w+8}" y="{ty+16}" class="lbl">{glbl}</text>')
    out.append(f'<text x="{tx+name_w+len(gate_cols)*col_w+6}" y="{ty+16}" class="lbl">Fails</text>')

    for ri, (cid, rlbl) in enumerate(rows):
        ry = ty + 24 + ri * 28
        bg = "#0d1117" if ri % 2 == 0 else "#161b22"
        out.append(f'<rect x="{tx}" y="{ry}" width="{name_w + len(gate_cols)*col_w + 56}" height="28" fill="{bg}" stroke="#21262d"/>')
        out.append(f'<text x="{tx+6}" y="{ry+18}" class="lbl">{rlbl}</text>')
        gmap = data["gate_results"][cid]["gates"]
        nf = len(data["gate_results"][cid]["failed"])
        for gi, (gkey, _) in enumerate(gate_cols):
            ok = gmap[gkey]
            cx_cell = tx + name_w + gi * col_w
            cfill = "#238636" if ok else "#da3633"
            out.append(f'<rect x="{cx_cell+4}" y="{ry+4}" width="{col_w-8}" height="20" rx="3" fill="{cfill}" fill-opacity="0.28" stroke="{cfill}"/>')
            cls = "ok" if ok else "warn"
            txt = "PASS" if ok else "FAIL"
            out.append(f'<text x="{cx_cell+22}" y="{ry+18}" class="{cls}">{txt}</text>')
        out.append(f'<text x="{tx+name_w+len(gate_cols)*col_w+10}" y="{ry+18}" class="warn">{nf}/7</text>')

    # Geometry / instance budget footer in Panel D
    fy = ty + 24 + len(rows) * 28 + 18
    out.append(f'<rect x="{tx}" y="{fy}" width="{dw-32}" height="104" rx="4" fill="#0d1117" stroke="#30363d"/>')
    out.append(f'<text x="{tx+12}" y="{fy+20}" class="ptitle">Added Geometry / Instance Budget (Offline Only — Zero FPS / Appearance Claims)</text>')
    out.append(f'<text x="{tx+12}" y="{fy+40}" class="lbl">• 4× BridgeConsole: +1 ISMC, +4 instances, +25,344 instanced tris (4 slots, 0 lights, 0 dynamic MIDs, CastShadow=false)</text>')
    out.append(f'<text x="{tx+12}" y="{fy+58}" class="lbl">• Existing cladding on 4 cover blocks: 4× FloorMetal (752) + 16× BandAccent (1,792) = 20 instances, 2,544 tris</text>')
    out.append(f'<text x="{tx+12}" y="{fy+76}" class="lbl">• Net if cladding kept: +4 inst / +25,344 tris  |  Net if cladding skipped: -16 inst / +22,800 tris</text>')
    out.append(f'<text x="{tx+12}" y="{fy+94}" class="amber">• Required fix to unblock future fit: re-author BridgeConsole mesh (flat/raised top ≥111 cm, un-chamfered/wider foot, fin ≤490 cm)</text>')

    out.append("</svg>")
    return "\n".join(out) + "\n"


def main():
    base = Path("docs/playtests/helm-fit")
    data = json.loads((base / "helm_fit_results.json").read_text())
    svg = build_svg(data)
    ET.fromstring(svg)  # verify well-formed XML
    out_path = base / "helm_fit_diagram.svg"
    out_path.write_text(svg)
    print(f"Wrote {out_path} ({len(svg)} bytes, XML valid)")


if __name__ == "__main__":
    main()
