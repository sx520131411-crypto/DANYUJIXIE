#!/usr/bin/env python3
"""
Cross-check C material library (294 combinations: 98 materials x 3 workpieces)
directly against the JavaScript logic in danyu_hmi_v8.html.
"""

import json
import math
import os
import re
import subprocess
import sys

DEFAULT_HTML_PATH = r"c:\Users\m1753\xwechat_files\wxid_v44ict73v4ju22_aad4\msg\file\2026-12\danyu_hmi_v8.html"


def resolve_html_path():
    cand = [
        os.environ.get("DANYU_HMI_HTML", ""),
        sys.argv[2] if len(sys.argv) > 2 else "",
        os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "danyu_hmi_v8.html"),
        DEFAULT_HTML_PATH,
    ]
    for p in cand:
        if p and os.path.isfile(p):
            return p
    return None


def parse_cat_from_html(html_path):
    with open(html_path, "r", encoding="utf-8") as f:
        text = f.read()
    m = re.search(r"const CAT=(\[.*?\]);\s*\nconst MAT=", text, re.S)
    if not m:
        raise RuntimeError("Could not extract CAT array from danyu_hmi_v8.html")
    return json.loads(m.group(1))


def js_trunc(x):
    return int(x)


def js_dq(n, d):
    return js_trunc((2 * n + (-d if n < 0 else d)) / (2 * d))


def js_hOf(c, t):
    TG = [150, 200, 300, 400, 500, 600, 650]
    t = max(150, min(650, t))
    i = 0
    while i < 5 and t > TG[i + 1]:
        i += 1
    return c[i] + js_dq((c[i + 1] - c[i]) * (t - TG[i]), TG[i + 1] - TG[i])


def js_cool(qT, tT):
    x = qT - 25
    g = max(1, tT - 25)
    m = 0
    while x > g and m < 600:
        x = math.floor(x * 1565 / 1625)
        m += 1
    return m


def main(exe_path):
    html_path = resolve_html_path()
    if not html_path:
        print("PARITY SKIP: danyu_hmi_v8.html not found (set DANYU_HMI_HTML or place it in project root)")
        return
    CAT = parse_cat_from_html(html_path)
    MAT = []
    for ci, c in enumerate(CAT):
        for m in c[3]:
            MAT.append((m[0], m[1], m[2], m[3], [v + m[4] for v in c[1]], c[2] + m[4], ci))

    assert len(CAT) == 13 and len(MAT) == 98

    CASES = [
        {"sh": 0, "L": 60, "W": 40, "H": 20, "D": 30, "Ln": 100, "n": 1, "ty": 1},
        {"sh": 0, "L": 200, "W": 80, "H": 55, "D": 30, "Ln": 100, "n": 5, "ty": 2},
        {"sh": 1, "L": 60, "W": 40, "H": 20, "D": 35, "Ln": 120, "n": 8, "ty": 1},
    ]

    out = subprocess.check_output([exe_path, "--dump"], text=True, encoding="utf-8")
    lines = [ln.strip() for ln in out.splitlines() if ln.strip()]
    assert len(lines) == 294, f"Expected 294 rows, got {len(lines)}"

    mismatches = 0
    for ln in lines:
        parts = ln.split(",")
        mi = int(parts[0])
        ci = int(parts[1])
        name = parts[2]
        c_vals = [int(x) for x in parts[3:]]

        m = MAT[mi]
        a = CASES[ci]
        if a["sh"]:
            d = min(a["D"], a["Ln"])
            K = 100
            v = math.floor(a["D"] * a["D"] * 7854 / 10000) * a["Ln"]
        else:
            q = sorted([a["L"], a["W"], a["H"]])
            d = q[0]
            K = 133 + math.floor((min(400, math.floor(q[1] * 100 / q[0])) - 100) * 67 / 300)
            v = a["L"] * a["W"] * a["H"]
        wg = math.floor(v * 785 / 100000) * a["n"]

        pre = 1 if (d >= 50 or m[3] >= 20) else 0
        pT = 600
        pH = max(20, (d + 1) >> 1)
        qT = m[1]
        qH = max(15, math.floor((d * K * m[3] * (100 + min(30, 3 * (a["n"] - 1))) + 50000) / 100000))

        t0 = m[2]
        tT = (t0 if t0 >= 500 else 580) if a["ty"] == 2 else min(500, t0)
        hr = js_hOf(m[4], tT)
        tH = max(90 if a["ty"] == 2 else 60, math.ceil(d * 2 / 5) * 5)
        cool_m = js_cool(qT, tT)
        est_hrc = js_hOf(m[4], tT)
        q_hrc = m[5]

        js_vals = [d, K, wg, pre, pT, pH, qT, qH, tH, tT, hr, cool_m, est_hrc, q_hrc]
        if name != m[0] or c_vals != js_vals:
            print(f"MISMATCH mat={mi}({name}/{m[0]}) case={ci}: C={c_vals} JS={js_vals}")
            mismatches += 1

    if mismatches:
        sys.exit(1)
    print(f"PARITY PASS: 294/294 material x geometry combinations match danyu_hmi_v8.html 100%")


if __name__ == "__main__":
    main(sys.argv[1])
