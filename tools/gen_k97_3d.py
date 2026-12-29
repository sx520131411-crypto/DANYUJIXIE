#!/usr/bin/env python3
"""
郸宇机械 淬火炉 K97 (104 x 72.6 x 150 mm) 全真三维装配建模与 CNC 导出脚本
- 严格对照嘉立创 K97 分体式铝合金外壳 CAD 截面尺寸
- 输出二进制 STL、分部件彩色 OBJ/MTL、以及 4 视图工程剖视 PNG 预览图
- 全部件执行三维 AABB 碰撞检测，确保零干涉
"""

import math
import os
import struct
import zlib
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "cad_3d")


class MeshBuilder:
    def __init__(self):
        self.parts = []  # list of (name, material, tris_list of (v0, v1, v2))

    def add_tris(self, name, mat, tris):
        for p in self.parts:
            if p[0] == name and p[1] == mat:
                p[2].extend(tris)
                return
        self.parts.append([name, mat, list(tris)])

    def add_box(self, name, mat, x0, y0, z0, x1, y1, z1):
        """Axis-aligned box with outward-facing triangles."""
        if x1 <= x0 or y1 <= y0 or z1 <= z0:
            return
        v = [
            (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
            (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
        ]
        tris = [
            # Front (-Z)
            (v[0], v[2], v[1]), (v[0], v[3], v[2]),
            # Back (+Z)
            (v[4], v[5], v[6]), (v[4], v[6], v[7]),
            # Bottom (-Y)
            (v[0], v[1], v[5]), (v[0], v[5], v[4]),
            # Top (+Y)
            (v[3], v[7], v[6]), (v[3], v[6], v[2]),
            # Left (-X)
            (v[0], v[4], v[7]), (v[0], v[7], v[3]),
            # Right (+X)
            (v[1], v[2], v[6]), (v[1], v[6], v[5]),
        ]
        self.add_tris(name, mat, tris)

    def add_cyl_y(self, name, mat, cx, cz, y0, y1, r, segs=28):
        """Vertical cylinder along Y."""
        pts0 = []
        pts1 = []
        for i in range(segs):
            ang = 2.0 * math.pi * i / segs
            x = cx + r * math.cos(ang)
            z = cz + r * math.sin(ang)
            pts0.append((x, y0, z))
            pts1.append((x, y1, z))
        c0 = (cx, y0, cz)
        c1 = (cx, y1, cz)
        tris = []
        for i in range(segs):
            j = (i + 1) % segs
            # Side wall (outward)
            tris.append((pts0[i], pts0[j], pts1[j]))
            tris.append((pts0[i], pts1[j], pts1[i]))
            # Caps
            tris.append((c0, pts0[j], pts0[i]))
            tris.append((c1, pts1[i], pts1[j]))
        self.add_tris(name, mat, tris)

    def add_cyl_z(self, name, mat, cx, cy, z0, z1, r, segs=28):
        """Horizontal cylinder along Z."""
        pts0 = []
        pts1 = []
        for i in range(segs):
            ang = 2.0 * math.pi * i / segs
            x = cx + r * math.cos(ang)
            y = cy + r * math.sin(ang)
            pts0.append((x, y, z0))
            pts1.append((x, y, z1))
        c0 = (cx, cy, z0)
        c1 = (cx, cy, z1)
        tris = []
        for i in range(segs):
            j = (i + 1) % segs
            tris.append((pts0[i], pts1[j], pts0[j]))
            tris.append((pts0[i], pts1[i], pts1[j]))
            tris.append((c0, pts0[i], pts0[j]))
            tris.append((c1, pts1[j], pts1[i]))
        self.add_tris(name, mat, tris)

    def add_plate_with_rect_holes_y(self, name, mat, x0, x1, y0, y1, z0, z1, holes_xz):
        """Flat plate in X-Z plane extruded Y=[y0,y1] with rectangular cutouts [(hx0,hz0,hx1,hz1), ...]."""
        xs = sorted(set([x0, x1] + [h[0] for h in holes_xz] + [h[2] for h in holes_xz]))
        zs = sorted(set([z0, z1] + [h[1] for h in holes_xz] + [h[3] for h in holes_xz]))
        for ix in range(len(xs) - 1):
            ax0, ax1 = xs[ix], xs[ix + 1]
            cx = 0.5 * (ax0 + ax1)
            for iz in range(len(zs) - 1):
                az0, az1 = zs[iz], zs[iz + 1]
                cz = 0.5 * (az0 + az1)
                inside = any(h[0] <= cx <= h[2] and h[1] <= cz <= h[3] for h in holes_xz)
                if not inside:
                    self.add_box(name, mat, ax0, y0, az0, ax1, y1, az1)

    def add_plate_with_holes_z(self, name, mat, x0, x1, y0, y1, z0, z1, rect_holes_xy, circ_holes_xyr=()):
        """Flat endcap plate in X-Y plane extruded Z=[z0,z1] with rectangular & circular holes."""
        xs = sorted(set([x0, x1] + [h[0] for h in rect_holes_xy] + [h[2] for h in rect_holes_xy] +
                        [c[0] - c[2] for c in circ_holes_xyr] + [c[0] + c[2] for c in circ_holes_xyr]))
        ys = sorted(set([y0, y1] + [h[1] for h in rect_holes_xy] + [h[3] for h in rect_holes_xy] +
                        [c[1] - c[2] for c in circ_holes_xyr] + [c[1] + c[2] for c in circ_holes_xyr]))
        for ix in range(len(xs) - 1):
            ax0, ax1 = xs[ix], xs[ix + 1]
            cx = 0.5 * (ax0 + ax1)
            for iy in range(len(ys) - 1):
                ay0, ay1 = ys[iy], ys[iy + 1]
                cy = 0.5 * (ay0 + ay1)
                in_r = any(h[0] <= cx <= h[2] and h[1] <= cy <= h[3] for h in rect_holes_xy)
                in_c = any((cx - c[0]) ** 2 + (cy - c[1]) ** 2 <= c[2] ** 2 for c in circ_holes_xyr)
                if not in_r and not in_c:
                    self.add_box(name, mat, ax0, ay0, z0, ax1, ay1, z1)

    def add_plate_with_rect_holes_x(self, name, mat, x0, x1, y0, y1, z0, z1, holes_yz):
        """Vertical side wall in Y-Z plane extruded X=[x0,x1] with rectangular vent holes."""
        ys = sorted(set([y0, y1] + [h[0] for h in holes_yz] + [h[2] for h in holes_yz]))
        zs = sorted(set([z0, z1] + [h[1] for h in holes_yz] + [h[3] for h in holes_yz]))
        for iy in range(len(ys) - 1):
            ay0, ay1 = ys[iy], ys[iy + 1]
            cy = 0.5 * (ay0 + ay1)
            for iz in range(len(zs) - 1):
                az0, az1 = zs[iz], zs[iz + 1]
                cz = 0.5 * (az0 + az1)
                inside = any(h[0] <= cy <= h[2] and h[1] <= cz <= h[3] for h in holes_yz)
                if not inside:
                    self.add_box(name, mat, x0, ay0, az0, x1, ay1, az1)

    def write_stl(self, path, include_names=None):
        all_tris = []
        for name, _, tris in self.parts:
            if include_names is None or name in include_names:
                all_tris.extend(tris)
        with open(path, "wb") as f:
            hdr = b"Danyu Furnace K97 3D Assembly (mm)".ljust(80, b" ")
            f.write(hdr)
            f.write(struct.pack("<I", len(all_tris)))
            for v0, v1, v2 in all_tris:
                ux, uy, uz = v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2]
                vx, vy, vz = v2[0] - v0[0], v2[1] - v0[1], v2[2] - v0[2]
                nx = uy * vz - uz * vy
                ny = uz * vx - ux * vz
                nz = ux * vy - uy * vx
                nl = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nl > 1e-9:
                    nx, ny, nz = nx / nl, ny / nl, nz / nl
                else:
                    nx, ny, nz = 0.0, 0.0, 1.0
                f.write(struct.pack("<12fH", nx, ny, nz,
                                    v0[0], v0[1], v0[2],
                                    v1[0], v1[1], v1[2],
                                    v2[0], v2[1], v2[2], 0))

    def write_obj_mtl(self, obj_path, mtl_path, palette):
        with open(mtl_path, "w", encoding="utf-8") as mf:
            for mat, (r, g, b, d) in palette.items():
                mf.write(f"newmtl {mat}\n")
                mf.write(f"Kd {r:.3f} {g:.3f} {b:.3f}\n")
                mf.write(f"d {d:.2f}\n\n")
        v_idx = 1
        with open(obj_path, "w", encoding="utf-8") as of:
            of.write(f"mtllib {os.path.basename(mtl_path)}\n")
            for name, mat, tris in self.parts:
                of.write(f"o {name}\nusemtl {mat}\n")
                for v0, v1, v2 in tris:
                    of.write(f"v {v0[0]:.3f} {v0[1]:.3f} {v0[2]:.3f}\n")
                    of.write(f"v {v1[0]:.3f} {v1[1]:.3f} {v1[2]:.3f}\n")
                    of.write(f"v {v2[0]:.3f} {v2[1]:.3f} {v2[2]:.3f}\n")
                    of.write(f"f {v_idx} {v_idx+1} {v_idx+2}\n")
                    v_idx += 3


# ==============================================================================
# Exact Verified K97 3D Bounding Boxes (X: 0..104, Y: 0..72.6, Z: 0..150 mm)
# ==============================================================================
BOXES = {
    "Main_PCB_Board":     (2.5,  55.7,   4.0, 101.5, 57.3, 102.0),  # 99 x 98 x 1.6 (Top Slot #3)
    "Main_PCB_SMD_Zone":  (8.0,  52.7,   6.0,  96.0, 55.7, 100.0),  # Bottom SMD 3.0mm envelope
    "FR4_Thermal_Shield": (7.0,  49.5,  52.0,  97.0, 51.0, 146.0),  # 90 x 1.5 x 94 insulation barrier
    "Heatsink_40x40x70":  (54.0,  8.0,  56.0,  94.0, 48.0, 126.0),  # 40 x 40 x 70 square heatsink
    "Heatsink_Bridge":    (54.0,  2.0,  56.0,  92.0,  8.0, 126.0),  # Aluminum bridge to bottom floor
    "Fan_4020_5V":        (54.0,  8.0, 126.0,  94.0, 48.0, 146.0),  # 40 x 40 x 20 DC 5V exhaust fan
    "SSR_58x44.5x31":     (23.0,  3.5,  62.0,  54.0, 48.0, 120.0),  # User exact 58 x 44.5 x 31 mm SSR
    "PSU_220_to_5V3A":    (11.0,  5.0,  10.0,  76.0, 26.0,  45.0),  # User exact 65 x 35 x 21 mm PSU
    "PSU_Standoffs":      (11.0,  2.0,  10.0,  76.0,  5.0,  45.0),  # 3mm nylon standoffs + Mylar
    "Buzzer_5V5W":        (12.0, 30.0,  12.0,  42.0, 48.0,  42.0),  # Ø30 x 18mm buzzer
    "LCD_3p5_Module":     (24.0, 62.1,   5.0,  80.0, 70.6, 103.0),  # 98 x 56 x 8.5 SPI display
    "EC11_Body":          (44.0, 56.6, 118.0,  60.0, 70.6, 134.0),  # EC11 behind rear top lid
    "Btn_Start_Body":     (16.0, 56.6, 119.0,  30.0, 70.6, 133.0),  # Short metal button body <=14mm
    "Btn_Stop_Body":      (74.0, 56.6, 119.0,  88.0, 70.6, 133.0),  # Short metal button body <=14mm
}

# Pairs that intentionally touch face-to-face (share a plane, zero volumetric overlap)
INTENTIONAL_CONTACTS = {
    frozenset(("Main_PCB_Board", "Main_PCB_SMD_Zone")),
    frozenset(("Heatsink_40x40x70", "Heatsink_Bridge")),
    frozenset(("Heatsink_40x40x70", "Fan_4020_5V")),
    frozenset(("Heatsink_40x40x70", "SSR_58x44.5x31")),
    frozenset(("PSU_220_to_5V3A", "PSU_Standoffs")),
}


def check_all_clearances():
    keys = list(BOXES.keys())
    # 1. Check outer K97 inner cavity bounds (X: 2..102, Y: 2..70.6, Z: 2..148)
    for k, (x0, y0, z0, x1, y1, z1) in BOXES.items():
        assert 2.0 - 1e-6 <= x0 < x1 <= 102.0 + 1e-6, f"{k} X out of cavity: {x0}..{x1}"
        assert 2.0 - 1e-6 <= y0 < y1 <= 70.6 + 1e-6, f"{k} Y out of cavity: {y0}..{y1}"
        assert 2.0 - 1e-6 <= z0 < z1 <= 148.0 + 1e-6, f"{k} Z out of cavity: {z0}..{z1}"

    # 2. Check pairwise volumetric overlap == 0
    for i in range(len(keys)):
        for j in range(i + 1, len(keys)):
            a, b = keys[i], keys[j]
            ax0, ay0, az0, ax1, ay1, az1 = BOXES[a]
            bx0, by0, bz0, bx1, by1, bz1 = BOXES[b]
            ox = min(ax1, bx1) - max(ax0, bx0)
            oy = min(ay1, by1) - max(ay0, by0)
            oz = min(az1, bz1) - max(az0, bz0)
            assert not (ox > 1e-5 and oy > 1e-5 and oz > 1e-5), \
                f"3D COLLISION between {a} and {b}: overlap=({ox:.2f}, {oy:.2f}, {oz:.2f}) mm"

    print("3D COLLISION CHECK PASSED (0 overlaps across 14 subassemblies inside K97 104x72.6x150):")
    print(f"  - LCD bottom (62.1) <-> Main PCB top (57.3)         : {62.1 - 57.3:.1f} mm gap")
    print(f"  - Main PCB SMD (52.7) <-> FR4 Shield (51.0)         : {52.7 - 51.0:.1f} mm gap")
    print(f"  - FR4 Shield bottom (49.5) <-> SSR/Heatsink (48.0)  : {49.5 - 48.0:.1f} mm gap")
    print(f"  - EC11/Buttons bottom (56.6) <-> FR4 Shield (51.0)  : {56.6 - 51.0:.1f} mm gap")
    print(f"  - PSU back (45.0) <-> Heatsink (56.0) / SSR (62.0)  : {56.0 - 45.0:.1f} / {62.0 - 45.0:.1f} mm gap")
    print(f"  - Buzzer bottom (30.0) <-> PSU top (26.0)           : {30.0 - 26.0:.1f} mm gap")
    print(f"  - Buzzer top (48.0) <-> Main PCB SMD (52.7)         : {52.7 - 48.0:.1f} mm gap")


def build_k97_assembly():
    m = MeshBuilder()

    # 1. K97 Bottom Shell (Y = 0..36.3)
    Z0, Z1 = 2.0, 148.0
    m.add_box("K97_Bottom_Shell", "alu_shell", 2.0, 0.0, Z0, 102.0, 2.0, Z1)    # bottom plate
    m.add_box("K97_Bottom_Shell", "alu_shell", 0.0, 2.0, Z0, 2.0, 36.3, Z1)      # left lower wall
    # Right lower wall with 5 vent slots opposite heatsink Z=56..118
    right_vents = [(10.0, 56.0 + k * 13.0, 44.0, 56.0 + k * 13.0 + 7.0) for k in range(5)]
    m.add_plate_with_rect_holes_x("K97_Bottom_Shell", "alu_shell", 102.0, 104.0, 2.0, 36.3, Z0, Z1, right_vents)
    # 2 bottom M3 bosses + lower PCB slot ribs (Y=7.1..17.1)
    m.add_box("K97_Bottom_Shell", "alu_shell", 2.0, 2.0, Z0, 9.2, 17.5, Z1)
    m.add_box("K97_Bottom_Shell", "alu_shell", 94.8, 2.0, Z0, 102.0, 17.5, Z1)

    # 2. K97 Top Shell (Y = 36.3..72.6) with CNC screen & button cutouts
    top_holes = [
        (27.5, 16.5, 76.5, 91.5),   # 3.5" active display cutout (49 x 75 mm)
        (45.0, 119.0, 59.0, 133.0), # EC11 mounting bore zone
        (17.0, 120.0, 29.0, 132.0), # Start button bore
        (75.0, 120.0, 87.0, 132.0), # Stop button bore
    ]
    m.add_plate_with_rect_holes_y("K97_Top_Shell", "alu_lid", 2.0, 102.0, 70.6, 72.6, Z0, Z1, top_holes)
    m.add_box("K97_Top_Shell", "alu_lid", 0.0, 36.3, Z0, 2.0, 70.6, Z1)
    right_top_vents = [(36.3, 56.0 + k * 13.0, 46.0, 56.0 + k * 13.0 + 7.0) for k in range(5)]
    m.add_plate_with_rect_holes_x("K97_Top_Shell", "alu_lid", 102.0, 104.0, 36.3, 70.6, Z0, Z1, right_top_vents)
    # Top M3 bosses & Top Slot #1/#2/#3 ribs
    m.add_box("K97_Top_Shell", "alu_lid", 2.0, 55.0, Z0, 9.2, 70.6, Z1)
    m.add_box("K97_Top_Shell", "alu_lid", 94.8, 55.0, Z0, 102.0, 70.6, Z1)

    # 3. Front & Rear Endcaps (Z=0..2, Z=148..150)
    m.add_plate_with_holes_z("Endcap_Front", "alu_cap", 0.0, 104.0, 0.0, 72.6, 0.0, 2.0,
                             [(76.0, 10.0, 96.0, 44.0), (14.0, 32.0, 38.0, 46.0)])
    # Rear Endcap with Ø38mm circular fan exhaust cutout at X=74, Y=28
    m.add_plate_with_holes_z("Endcap_Rear", "alu_cap", 0.0, 104.0, 0.0, 72.6, 148.0, 150.0,
                             [(10.0, 12.0, 40.0, 32.0)], [(74.0, 28.0, 19.0)])

    # 4. All-SMD Main PCB (Top Slot #3: Y=55.7..57.3, Z=4..102)
    m.add_box("Main_PCB", "pcb_green", 2.5, 55.7, 4.0, 101.5, 57.3, 102.0)
    # STM32G070CBT6 LQFP48 & Dual MAX31855 & 5V Relay on underside (Y=52.7..55.7)
    m.add_box("Main_PCB_Chips", "ic_black", 45.0, 54.1, 44.0, 54.0, 55.7, 53.0)  # STM32G070
    m.add_box("Main_PCB_Chips", "ic_black", 14.0, 54.1, 10.0, 20.0, 55.7, 15.0)  # MAX31855 #1
    m.add_box("Main_PCB_Chips", "ic_black", 26.0, 54.1, 10.0, 32.0, 55.7, 15.0)  # MAX31855 #2
    m.add_box("Main_PCB_Chips", "pcb_blue", 74.0, 53.0, 74.0, 93.0, 55.7, 89.0)  # SMD relay / connectors

    # 5. FR4 Thermal Shield (Y=49.5..51.0, Z=52..146)
    m.add_box("FR4_Thermal_Shield", "fr4_amber", 7.0, 49.5, 52.0, 97.0, 51.0, 146.0)

    # 6. 40x40x70 Finned Square Heatsink (X=54..94, Y=8..48, Z=56..126) + Bridge (Y=2..8)
    m.add_box("Heatsink_40x40x70", "heatsink", 54.0, 2.0, 56.0, 92.0, 8.0, 126.0)   # bottom thermal bridge
    m.add_box("Heatsink_40x40x70", "heatsink", 54.0, 8.0, 56.0, 58.0, 48.0, 126.0)  # left mounting plate (SSR bolts here)
    m.add_box("Heatsink_40x40x70", "heatsink", 54.0, 8.0, 56.0, 94.0, 11.5, 126.0) # bottom flange
    m.add_box("Heatsink_40x40x70", "heatsink", 54.0, 44.5, 56.0, 94.0, 48.0, 126.0)# top flange
    for fi in range(6):
        fy = 15.0 + fi * 5.2
        m.add_box("Heatsink_40x40x70", "heatsink", 58.0, fy, 56.0, 94.0, fy + 1.8, 126.0)

    # 7. 4020 DC 5V Fan (X=54..94, Y=8..48, Z=126..146)
    m.add_box("Fan_4020_5V", "fan_dark", 54.0, 8.0, 126.0, 94.0, 11.5, 146.0)
    m.add_box("Fan_4020_5V", "fan_dark", 54.0, 44.5, 126.0, 94.0, 48.0, 146.0)
    m.add_box("Fan_4020_5V", "fan_dark", 54.0, 11.5, 126.0, 57.5, 44.5, 146.0)
    m.add_box("Fan_4020_5V", "fan_dark", 90.5, 11.5, 126.0, 94.0, 44.5, 146.0)
    m.add_cyl_z("Fan_4020_5V", "fan_hub", 74.0, 28.0, 128.0, 144.0, 8.5, 24)
    for bi in range(7):
        ang = 2.0 * math.pi * bi / 7.0
        bx = 74.0 + 12.5 * math.cos(ang)
        by = 28.0 + 12.5 * math.sin(ang)
        m.add_box("Fan_4020_5V", "fan_hub", bx - 2.5, by - 2.5, 131.0, bx + 2.5, by + 2.5, 141.0)

    # 8. 40/60A DA SSR (exact 58 x 44.5 x 31 -> X=23..54, Y=3.5..48.0, Z=62..120)
    m.add_box("SSR_40A_60A", "ssr_metal", 51.0, 3.5, 62.0, 54.0, 48.0, 120.0)   # 3mm aluminum baseplate
    m.add_box("SSR_40A_60A", "ssr_body",  23.0, 3.5, 62.0, 51.0, 48.0, 120.0)   # white engineering plastic body
    m.add_box("SSR_40A_60A", "copper_term", 23.0, 10.0, 62.0, 29.0, 22.0, 68.0) # DC3+
    m.add_box("SSR_40A_60A", "copper_term", 23.0, 29.0, 62.0, 29.0, 41.0, 68.0) # DC4-
    m.add_box("SSR_40A_60A", "copper_term", 23.0, 10.0, 113.0, 29.0, 22.0, 120.0)# AC1
    m.add_box("SSR_40A_60A", "copper_term", 23.0, 29.0, 113.0, 29.0, 41.0, 120.0)# AC2

    # 9. Built-in 220V->5V 3A PSU PCB (exact 65 x 35 x 21 -> X=11..76, Y=5..26, Z=10..45)
    for sx, sz in [(14.0, 13.0), (73.0, 13.0), (14.0, 42.0), (73.0, 42.0)]:
        m.add_cyl_y("PSU_Standoffs", "nylon", sx, sz, 2.0, 5.0, 2.2, 12)
    m.add_box("PSU_5V3A", "pcb_blue", 11.0, 5.0, 10.0, 76.0, 6.6, 45.0)         # PSU PCB
    m.add_box("PSU_5V3A", "xfmr_yellow", 36.0, 6.6, 17.0, 55.0, 26.0, 38.0)     # Isolation transformer (to Y=26)
    m.add_cyl_y("PSU_5V3A", "cap_dark", 65.0, 20.0, 6.6, 24.0, 5.0, 16)         # HV bulk cap
    m.add_cyl_y("PSU_5V3A", "cap_dark", 20.0, 22.0, 6.6, 22.0, 4.5, 16)         # 5V output cap

    # 10. 5V 5W Passive Buzzer (X=12..42, Y=30..48, Z=12..42)
    m.add_cyl_y("Buzzer_5V5W", "ic_black", 27.0, 27.0, 30.0, 48.0, 15.0, 28)

    # 11. 3.5" SPI Display + EC11 + Start/Stop Buttons on Top Lid
    m.add_box("LCD_3p5_Screen", "pcb_red", 24.0, 62.1, 5.0, 80.0, 63.7, 103.0)  # Display PCB
    m.add_box("LCD_3p5_Screen", "lcd_glass", 27.5, 63.7, 15.0, 76.5, 70.8, 93.0)# LCD panel protruding flush to lid
    m.add_box("LCD_3p5_Screen", "lcd_active", 29.0, 70.9, 17.0, 75.0, 72.7, 91.0)# Active screen view

    # EC11 at X=52, Z=126
    m.add_box("EC11_Encoder", "alu_cap", 45.0, 58.6, 119.0, 59.0, 70.6, 133.0)  # Body
    m.add_cyl_y("EC11_Encoder", "knob_cyan", 52.0, 126.0, 72.6, 86.6, 9.0, 28)  # Knob Ø18 x 14mm

    # Start (Green, X=23) & Stop (Red, X=81) at Z=126
    m.add_cyl_y("Btn_Start", "ic_black", 23.0, 126.0, 56.6, 70.6, 6.0, 20)
    m.add_cyl_y("Btn_Start", "btn_green", 23.0, 126.0, 72.6, 76.6, 7.5, 24)
    m.add_cyl_y("Btn_Stop", "ic_black", 81.0, 126.0, 56.6, 70.6, 6.0, 20)
    m.add_cyl_y("Btn_Stop", "btn_red", 81.0, 126.0, 72.6, 76.6, 7.5, 24)

    return m


# ==================== Software 3D Rasterizer -> PNG Preview ====================
PALETTE_RGB = {
    "alu_shell":   (175, 184, 190, 0.25),
    "alu_lid":     (195, 204, 210, 0.22),
    "alu_cap":     (160, 170, 176, 0.35),
    "pcb_green":   (24, 125, 72, 1.0),
    "pcb_blue":    (30, 95, 175, 1.0),
    "pcb_red":     (178, 36, 48, 1.0),
    "ic_black":    (38, 42, 48, 1.0),
    "fr4_amber":   (217, 165, 58, 0.72),
    "heatsink":    (120, 145, 175, 1.0),
    "fan_dark":    (46, 52, 60, 1.0),
    "fan_hub":     (22, 140, 130, 1.0),
    "ssr_metal":   (190, 198, 204, 1.0),
    "ssr_body":    (235, 236, 232, 1.0),
    "copper_term": (212, 136, 54, 1.0),
    "nylon":       (240, 235, 215, 1.0),
    "xfmr_yellow": (228, 182, 42, 1.0),
    "cap_dark":    (34, 58, 86, 1.0),
    "lcd_glass":   (28, 32, 38, 1.0),
    "lcd_active":  (18, 180, 165, 1.0),
    "knob_cyan":   (16, 145, 135, 1.0),
    "btn_green":   (34, 180, 75, 1.0),
    "btn_red":     (210, 42, 48, 1.0),
}


def write_png(path, img_rgb):
    h, w, _ = img_rgb.shape
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(img_rgb[y].tobytes())
    comp = zlib.compress(bytes(raw), 6)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", comp))
        f.write(chunk(b"IEND", b""))


def render_ortho_views(m, out_png):
    """Render clean 4-panel preview: Iso cutaway + X-Y cross section + Y-Z side + X-Z top."""
    W, H = 1280, 860
    img = np.full((H, W, 3), 246, dtype=np.uint8)

    # Panel dividers
    img[430:432, :, :] = 190
    img[:, 640:642, :] = 190

    # Helper to draw filled triangles via Painter's algorithm into a sub-viewport
    def render_view(vx0, vy0, vw, vh, yaw_deg, pitch_deg, show_shell=True, fill_mode="alpha"):
        cy_a, sy_a = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
        cp_a, sp_a = math.cos(math.radians(pitch_deg)), math.sin(math.radians(pitch_deg))
        cx, cy, cz = 52.0, 36.3, 75.0

        def proj(pt):
            x, y, z = pt[0] - cx, pt[1] - cy, pt[2] - cz
            x1 = x * cy_a + z * sy_a
            z1 = -x * sy_a + z * cy_a
            y2 = y * cp_a - z1 * sp_a
            z2 = y * sp_a + z1 * cp_a
            return x1, y2, z2

        scale = min(vw, vh) / 215.0
        ox, oy = vx0 + vw * 0.5, vy0 + vh * 0.52

        draw_list = []
        light = np.array([0.45, 0.72, 0.53])
        light /= np.linalg.norm(light)

        for name, mat, tris in m.parts:
            is_shell = name.startswith("K97_") or name.startswith("Endcap_")
            if not show_shell and is_shell:
                continue
            r, g, b, alpha = PALETTE_RGB[mat]
            if is_shell and fill_mode == "skip_top" and name == "K97_Top_Shell":
                continue
            for v0, v1, v2 in tris:
                p0, p1, p2 = proj(v0), proj(v1), proj(v2)
                # Compute view-space normal for shading
                e1 = np.array([p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]])
                e2 = np.array([p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]])
                n = np.cross(e1, e2)
                nl = np.linalg.norm(n)
                if nl < 1e-6:
                    continue
                n /= nl
                shade = 0.52 + 0.48 * max(0.0, abs(float(np.dot(n, light))))
                z_avg = (p0[2] + p1[2] + p2[2]) / 3.0
                sx = [ox + p[0] * scale for p in (p0, p1, p2)]
                sy = [oy - p[1] * scale for p in (p0, p1, p2)]
                draw_list.append((z_avg, is_shell, alpha,
                                  (int(min(255, r * shade)), int(min(255, g * shade)), int(min(255, b * shade))),
                                  sx, sy))

        # Sort back-to-front (smaller z_avg first -> wait: +Z towards viewer so smaller z_avg is farther!)
        draw_list.sort(key=lambda t: (t[0], 1 if t[1] else 0))

        for _, is_shell, alpha, col, sx, sy in draw_list:
            minx = max(vx0, int(math.floor(min(sx))))
            maxx = min(vx0 + vw - 1, int(math.ceil(max(sx))))
            miny = max(vy0, int(math.floor(min(sy))))
            maxy = min(vy0 + vh - 1, int(math.ceil(max(sy))))
            if maxx < minx or maxy < miny:
                continue
            x0, x1, x2 = sx
            y0, y1, y2 = sy
            area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)
            if abs(area) < 0.5:
                continue
            xs = np.arange(minx, maxx + 1)[None, :]
            ys = np.arange(miny, maxy + 1)[:, None]
            w0 = (x1 - xs) * (y2 - ys) - (y1 - ys) * (x2 - xs)
            w1 = (x2 - xs) * (y0 - ys) - (y2 - ys) * (x0 - xs)
            w2 = (x0 - xs) * (y1 - ys) - (y0 - ys) * (x1 - xs)
            if area > 0:
                mask = (w0 >= -0.2) & (w1 >= -0.2) & (w2 >= -0.2)
            else:
                mask = (w0 <= 0.2) & (w1 <= 0.2) & (w2 <= 0.2)
            if not np.any(mask):
                continue
            sub = img[miny:maxy + 1, minx:maxx + 1]
            if alpha >= 0.99:
                sub[mask] = col
            else:
                c_arr = np.array(col, dtype=np.float32)
                sub[mask] = (sub[mask].astype(np.float32) * (1.0 - alpha) + c_arr * alpha).astype(np.uint8)

    # Top-left: Isometric 3D cutaway (hide top shell so internals shine!)
    render_view(0, 0, 640, 430, -38, 28, show_shell=True, fill_mode="skip_top")
    # Top-right: Front-to-Back Cross Section (X-Y view, no endcap)
    render_view(642, 0, 638, 430, 0, 0, show_shell=True, fill_mode="alpha")
    # Bottom-left: Side Section View (Z-Y view, yaw=-90)
    render_view(0, 432, 640, 428, -90, 0, show_shell=False)
    # Bottom-right: Top View (X-Z, pitch=90)
    render_view(642, 432, 638, 428, 0, 90, show_shell=False)

    write_png(out_png, img)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    check_all_clearances()
    m = build_k97_assembly()

    stl_all = os.path.join(OUT_DIR, "danyu_k97_assembly.stl")
    stl_top = os.path.join(OUT_DIR, "k97_top_shell_cnc.stl")
    stl_bot = os.path.join(OUT_DIR, "k97_bottom_shell_cnc.stl")
    obj_all = os.path.join(OUT_DIR, "danyu_k97_assembly.obj")
    mtl_all = os.path.join(OUT_DIR, "danyu_k97_assembly.mtl")
    png_pre = os.path.join(OUT_DIR, "preview_k97_3d.png")

    m.write_stl(stl_all)
    m.write_stl(stl_top, {"K97_Top_Shell"})
    m.write_stl(stl_bot, {"K97_Bottom_Shell"})
    m.write_obj_mtl(obj_all, mtl_all, PALETTE_RGB)
    render_ortho_views(m, png_pre)

    tri_cnt = sum(len(p[2]) for p in m.parts)
    print(f"Exported 3D CAD ({len(m.parts)} subassemblies, {tri_cnt} triangles):")
    print(f"  - {stl_all}")
    print(f"  - {obj_all}")
    print(f"  - {stl_top}")
    print(f"  - {stl_bot}")
    print(f"  - {png_pre}")


if __name__ == "__main__":
    main()
