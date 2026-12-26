#!/usr/bin/env python3
"""
Transform xLODGen Tamriel LOD8 diffuse + normal DDS tiles into a 100% coordinate-exact,
hand-drawn medieval cartographer's parchment & iron-gall ink 4K WebP map for Atlas (Skyrim SE/AE).
"""

import argparse
import json
import math
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import binary_closing, binary_opening, distance_transform_edt, gaussian_filter, label, sobel

CELL_SIZE = 4096.0  # Skyrim world units per exterior cell


def stitch_lod(input_dir: Path, lod: int = 8):
    pattern = re.compile(rf"^tamriel\.{lod}\.(-?\d+)\.(-?\d+)(_n)?\.dds$", re.IGNORECASE)
    diff_tiles = {}
    norm_tiles = {}

    for p in input_dir.rglob("*.dds"):
        m = pattern.match(p.name)
        if not m:
            continue
        cx, cy = int(m.group(1)), int(m.group(2))
        if m.group(3):
            norm_tiles[(cx, cy)] = p
        else:
            diff_tiles[(cx, cy)] = p

    if not diff_tiles:
        raise FileNotFoundError(f"No tamriel.{lod}.*.dds tiles found in {input_dir}")

    xs = sorted({k[0] for k in diff_tiles})
    ys = sorted({k[1] for k in diff_tiles})
    min_x, max_x = xs[0], xs[-1]
    min_y, max_y = ys[0], ys[-1]

    tw, th = 256, 256
    cols = (max_x - min_x) // lod + 1
    rows = (max_y - min_y) // lod + 1

    print(
        f"Stitching LOD {lod}: {cols}x{rows} tiles ({cols * tw}x{rows * th}px) | "
        f"X:[{min_x},{max_x + lod}] Y:[{min_y},{max_y + lod}]"
    )

    diff_canvas = Image.new("RGB", (cols * tw, rows * th), (46, 42, 36))
    norm_canvas = Image.new("RGB", (cols * tw, rows * th), (128, 255, 128))

    for (cx, cy), path in diff_tiles.items():
        px = ((cx - min_x) // lod) * tw
        py = ((max_y - cy) // lod) * th
        tile = Image.open(path).convert("RGB")
        if tile.size != (tw, th):
            tile = tile.resize((tw, th), Image.BILINEAR)
        diff_canvas.paste(tile, (px, py))

    for (cx, cy), path in norm_tiles.items():
        px = ((cx - min_x) // lod) * tw
        py = ((max_y - cy) // lod) * th
        tile = Image.open(path).convert("RGB")
        if tile.size != (tw, th):
            tile = tile.resize((tw, th), Image.BILINEAR)
        norm_canvas.paste(tile, (px, py))

    bounds = {
        "minCellX": min_x,
        "maxCellX": max_x + lod,
        "minCellY": min_y,
        "maxCellY": max_y + lod,
        "tilePixels": tw,
        "lod": lod,
    }
    return diff_canvas, norm_canvas, bounds


def crop_to_skyrim(diff_img: Image.Image, norm_img: Image.Image, full_bounds: dict):
    """Crop cleanly to playable Skyrim + Sea of Ghosts margin with exact cell math."""
    lod = full_bounds["lod"]
    ppc = full_bounds["tilePixels"] / lod  # 32 px/cell for LOD8 at 256px

    crop_min_cx, crop_max_cx = -58, 62
    crop_min_cy, crop_max_cy = -44, 52

    x0 = int(round((crop_min_cx - full_bounds["minCellX"]) * ppc))
    x1 = int(round((crop_max_cx - full_bounds["minCellX"]) * ppc))
    y0 = int(round((full_bounds["maxCellY"] - crop_max_cy) * ppc))
    y1 = int(round((full_bounds["maxCellY"] - crop_min_cy) * ppc))

    diff_crop = diff_img.crop((x0, y0, x1, y1))
    norm_crop = norm_img.crop((x0, y0, x1, y1))

    world_bounds = {
        "minWorldX": crop_min_cx * CELL_SIZE,
        "maxWorldX": crop_max_cx * CELL_SIZE,
        "minWorldY": crop_min_cy * CELL_SIZE,
        "maxWorldY": crop_max_cy * CELL_SIZE,
        "width": diff_crop.width,
        "height": diff_crop.height,
    }
    return diff_crop, norm_crop, world_bounds


def draw_alpine_peak(draw: ImageDraw.ImageDraw, cx: float, cy: float, size: float, is_snowy: bool, rng: np.random.Generator):
    """Draw a Tolkien/Skyrim-style hand-inked Alpine mountain peak with concave slopes and nib hatching."""
    w = size * rng.uniform(1.15, 1.55)
    h = size * rng.uniform(0.62, 0.96)
    peak_dx = rng.uniform(-0.18, 0.18) * w
    px, py = cx + peak_dx, cy - h

    # Concave curved left slope (5 organic points)
    left_pts = []
    for i in range(6):
        t = i / 5.0
        # t=0 at left foot, t=1 at peak
        x = (cx - w) * (1.0 - t) + px * t
        curve = t ** 1.45  # concave sweep up to sharp summit
        y = cy * (1.0 - curve) + py * curve + (rng.uniform(-1.5, 1.5) if 0 < i < 5 else 0.0)
        left_pts.append((x, y))

    # Concave curved right slope (from peak down to right foot)
    right_pts = []
    for i in range(1, 6):
        t = i / 5.0
        x = px * (1.0 - t) + (cx + w) * t
        curve = (1.0 - t) ** 1.45
        y = cy * (1.0 - curve) + py * curve + (rng.uniform(-1.5, 1.5) if i < 5 else 0.0)
        right_pts.append((x, y))

    # Central winding ridge line from summit down to base
    ridge_pts = [(px, py)]
    cur_x = px
    for i in range(1, 5):
        t = i / 4.0
        cur_x += rng.uniform(-0.04, 0.11) * w
        ry = py + (cy - py) * t
        ridge_pts.append((cur_x, ry))

    # Soft parchment fills (sunlit west slope, shaded east slope)
    fill_lit = (245, 239, 224) if is_snowy else (234, 219, 189)
    fill_shd = (212, 192, 157) if is_snowy else (196, 169, 129)
    ink_dark = (58, 37, 19)
    ink_hatch = (86, 58, 33)

    # Full mountain body (occludes peaks behind it)
    body_poly = left_pts + right_pts + [(cx + w * 0.4, cy + 2), (cx - w * 0.4, cy + 2)]
    draw.polygon(body_poly, fill=fill_lit)

    # Shaded east face
    shade_poly = ridge_pts + list(reversed(right_pts))
    draw.polygon(shade_poly, fill=fill_shd)

    # Hand-drawn diagonal pen-and-ink hatch strokes along the east flank
    num_hatches = max(3, int(size / 8.0))
    for i in range(1, num_hatches):
        t = i / (num_hatches + 0.4)
        idx = min(len(ridge_pts) - 2, int(t * (len(ridge_pts) - 1)))
        frac = t * (len(ridge_pts) - 1) - idx
        sx = ridge_pts[idx][0] * (1 - frac) + ridge_pts[idx + 1][0] * frac
        sy = ridge_pts[idx][1] * (1 - frac) + ridge_pts[idx + 1][1] * frac

        r_idx = min(len(right_pts) - 1, idx)
        ex, ey = right_pts[r_idx]
        reach = rng.uniform(0.55, 0.90)
        hx = sx + (ex - sx) * reach
        hy = sy + (ey - sy) * reach + rng.uniform(1.5, 4.0)
        draw.line([(sx, sy), (hx, hy)], fill=ink_hatch, width=max(1, int(size / 28)))

    # Crisp iron-gall ink silhouette (open at the bottom so it melts into the parchment!)
    sw = max(2, int(round(size / 24.0)))
    draw.line(left_pts + right_pts, fill=ink_dark, width=sw, joint="curve")
    draw.line(ridge_pts, fill=ink_dark, width=max(1, sw - 1), joint="curve")


def draw_foothill(draw: ImageDraw.ImageDraw, cx: float, cy: float, size: float, rng: np.random.Generator):
    """Draw a gentle hand-inked rolling hill arc."""
    w = size * rng.uniform(1.2, 1.65)
    h = size * rng.uniform(0.28, 0.44)
    pts = []
    for i in range(9):
        t = i / 8.0
        x = cx - w + 2.0 * w * t
        y = cy - math.sin(t * math.pi) * h + rng.uniform(-0.8, 0.8)
        pts.append((x, y))
    draw.line(pts, fill=(92, 63, 36), width=2, joint="curve")
    # 3 subtle ink hatch ticks on east side
    for k in range(3):
        tx = cx + w * (0.20 + k * 0.22)
        ty = cy - math.sin((0.60 + k * 0.11) * math.pi) * h
        draw.line([(tx, ty + 1.5), (tx + 4.5, ty + 6.5)], fill=(108, 76, 44), width=1)


def draw_pine_tree(draw: ImageDraw.ImageDraw, cx: float, cy: float, size: float, rng: np.random.Generator):
    """Draw a delicate hand-inked Skyrim pine/spruce glyph."""
    h = size * rng.uniform(0.85, 1.22)
    w = h * rng.uniform(0.34, 0.45)
    ink = (56, 42, 24)
    foliage = (138, 138, 98) if rng.random() > 0.35 else (122, 126, 88)

    tri = [(cx, cy - h), (cx - w, cy - h * 0.16), (cx + w, cy - h * 0.16)]
    draw.polygon(tri, fill=foliage)
    draw.line([(cx, cy - h), (cx, cy + 1.5)], fill=ink, width=1)
    for frac, bw in ((0.74, 0.52), (0.50, 0.78), (0.25, 1.0)):
        by = cy - h * frac
        draw.line([(cx - w * bw, by + 2.0), (cx, by - 1.0), (cx + w * bw, by + 2.0)], fill=ink, width=1)


def stylize_hand_drawn_map(diff_img: Image.Image, norm_img: Image.Image) -> Image.Image:
    """Turn exact Skyrim xLODGen diffuse + normal maps into a hand-drawn cartographic parchment map."""
    diff = np.asarray(diff_img, dtype=np.float32) / 255.0
    norm = np.asarray(norm_img, dtype=np.float32) / 255.0
    h, w, _ = diff.shape

    r, g, b = diff[:, :, 0], diff[:, :, 1], diff[:, :, 2]
    lum = 0.299 * r + 0.587 * g + 0.114 * b

    # 1. CRITICAL: Skyrim object-space terrain normal maps store UP in the GREEN channel!
    # G ≈ 0.96-1.00 on flat plains/water; G < 0.80 on steep mountain slopes.
    up = np.clip(norm[:, :, 1], 0.0, 1.0)
    raw_slope = np.clip(1.0 - up, 0.0, 1.0)
    slope_med = gaussian_filter(raw_slope, sigma=8.0)
    slope_broad = gaussian_filter(raw_slope, sigma=20.0)

    yy_norm = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    xx_norm = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]

    # 2. Exact Sea of Ghosts detection via connected component touching the northern edge (zero straight edges!)
    # Open Sea of Ghosts sits north of Skyrim's coast; only real bright islands/peninsulas (lum > 0.28 or sloped) break the water.
    is_far_north_sea = (yy_norm < 0.21) & (lum < 0.31) & (up > 0.92)
    is_coastal_sea = (yy_norm < 0.39) & (xx_norm > 0.06) & (xx_norm < 0.94) & (lum < 0.23) & (up > 0.945)
    sea_candidate = is_far_north_sea | is_coastal_sea | (yy_norm < 0.06)
    sea_candidate = binary_closing(binary_opening(sea_candidate, iterations=3), iterations=4)
    lbl, _ = label(sea_candidate)
    top_labels = set(np.unique(lbl[0:8, :])) - {0}
    sea_bin = np.isin(lbl, list(top_labels))
    # Drop tiny offshore noise specks (< 320 px)
    land_lbl, _ = label(~sea_bin)
    land_counts = np.bincount(land_lbl.ravel())
    tiny_islets = (land_lbl > 0) & (land_counts[land_lbl] < 320)
    sea_bin = sea_bin | tiny_islets

    # Detect ONLY major contiguous inland lakes (Lake Ilinalta, Lake Honrich, Lake Yorgrim) — zero marsh specks!
    in_playable = (xx_norm > 0.14) & (xx_norm < 0.88) & (yy_norm > 0.24) & (yy_norm < 0.84)
    lake_raw = in_playable & (up > 0.985) & (lum < 0.145) & (~sea_bin)
    lake_raw = binary_closing(binary_opening(lake_raw, iterations=3), iterations=3)
    lk_lbl, _ = label(lake_raw)
    lk_counts = np.bincount(lk_lbl.ravel())
    lake_bin = (lk_lbl > 0) & (lk_counts[lk_lbl] >= 2200)

    water_bin = sea_bin | lake_bin
    water_mask = gaussian_filter(water_bin.astype(np.float32), sigma=2.6)

    # Distance from water (so we don't stamp mountains onto tiny offshore icebergs/islets)
    dist_from_water = distance_transform_edt(~water_bin).astype(np.float32)

    # 3. Playable Skyrim border mask (smoothly clears unplayable outer void into warm parchment)
    edge_dist = np.sqrt(((xx_norm - 0.50) * 1.94) ** 2 + ((yy_norm - 0.53) * 1.98) ** 2)
    outer_void = np.clip((edge_dist - 0.77) * 3.8, 0.0, 1.0) * (1.0 - water_mask)
    outer_void = gaussian_filter(outer_void, sigma=24.0)
    playable_land = np.clip((1.0 - water_mask) * (1.0 - outer_void * 0.96), 0.0, 1.0)

    # 4. Soft watercolor biome washes (NO satellite texture!)
    snow_wash = gaussian_filter(np.clip((lum - 0.35) * 3.6, 0.0, 1.0), sigma=16.0) * playable_land
    # Forests: dark/mid green-olive lowlands in Falkreath, the Rift, Riverwood, Haafingar
    greenness = g - 0.48 * (r + b)
    forest_raw = (
        (lum > 0.12)
        & (lum < 0.30)
        & (raw_slope < 0.12)
        & (greenness > -0.005)
        & (~water_bin)
    ).astype(np.float32)
    forest_density = gaussian_filter(forest_raw, sigma=14.0) * playable_land * (1.0 - snow_wash * 0.9)
    tundra_wash = gaussian_filter(
        np.clip(((r + g) * 0.5 - b - 0.015) * 5.0, 0.0, 1.0), sigma=18.0
    ) * playable_land * (1.0 - snow_wash)

    # 5. Compose bright, clean hand-painted antique parchment & watercolor washes
    vellum_base = np.array([0.922, 0.862, 0.742], dtype=np.float32)      # #ebdcbda warm antique vellum
    tundra_col = np.array([0.878, 0.796, 0.635], dtype=np.float32)       # warm golden-ochre plains
    forest_col = np.array([0.818, 0.800, 0.640], dtype=np.float32)       # muted sage-ochre woodland wash
    snow_col = np.array([0.964, 0.946, 0.896], dtype=np.float32)         # antique cream snowfields
    water_col = np.array([0.675, 0.745, 0.722], dtype=np.float32)        # muted slate-teal sea & lakes
    water_deep = np.array([0.608, 0.682, 0.670], dtype=np.float32)       # deeper Sea of Ghosts wash
    ink_col = np.array([0.235, 0.150, 0.082], dtype=np.float32)          # iron-gall sepia ink

    out = np.empty((h, w, 3), dtype=np.float32)
    out[:] = vellum_base
    out = out * (1.0 - tundra_wash[:, :, None] * 0.52) + tundra_col * (tundra_wash[:, :, None] * 0.52)
    out = out * (1.0 - forest_density[:, :, None] * 0.60) + forest_col * (forest_density[:, :, None] * 0.60)
    out = out * (1.0 - snow_wash[:, :, None] * 0.70) + snow_col * (snow_wash[:, :, None] * 0.70)

    # Soft sepia-ochre watercolor wash beneath major mountain ranges
    mtn_wash = np.clip((slope_broad - 0.065) * 3.5, 0.0, 0.42) * playable_land
    mtn_base_col = np.array([0.828, 0.738, 0.588], dtype=np.float32)
    out = out * (1.0 - mtn_wash[:, :, None]) + mtn_base_col * mtn_wash[:, :, None]

    # Blend Sea of Ghosts & inland lakes + concentric hand-drawn coastal ripple lines
    dist_from_land = distance_transform_edt(water_bin).astype(np.float32)
    sea_depth = np.clip(dist_from_land / 180.0, 0.0, 1.0)
    water_grad = water_col * (1.0 - sea_depth[:, :, None] * 0.72) + water_deep * (sea_depth[:, :, None] * 0.72)
    out = out * (1.0 - water_mask[:, :, None]) + water_grad * water_mask[:, :, None]

    rng = np.random.default_rng(1337)
    wobble_small = gaussian_filter(rng.normal(0.0, 1.8, size=(h // 8, w // 8)).astype(np.float32), sigma=2.0)
    wobble = (
        np.asarray(
            Image.fromarray(((wobble_small + 6.0) * 18.0).clip(0, 255).astype(np.uint8)).resize((w, h), Image.BILINEAR),
            dtype=np.float32,
        )
        / 18.0
        - 6.0
    )
    d_wob = dist_from_land + wobble

    ripples = np.zeros((h, w), dtype=np.float32)
    for r_dist, strength in ((8.5, 0.42), (20.0, 0.28), (34.0, 0.18), (50.0, 0.10)):
        ring = np.exp(-((d_wob - r_dist) ** 2) / 3.6)
        ripples = np.maximum(ripples, ring * strength)
    ripples *= water_mask

    coast_grad = np.hypot(sobel(water_mask, axis=1), sobel(water_mask, axis=0))
    coast_ink = np.clip(coast_grad * 1.05, 0.0, 0.74)
    shore_ink = np.clip(coast_ink + ripples * 0.58, 0.0, 0.78)
    out = out * (1.0 - shore_ink[:, :, None]) + ink_col * shore_ink[:, :, None]

    # 6. Subtle antique parchment paper fiber grain & soft foxing
    fine_grain = rng.normal(0.0, 0.010, size=(h, w)).astype(np.float32)
    stain_low = gaussian_filter(rng.normal(0.0, 0.055, size=(h // 16, w // 16)).astype(np.float32), sigma=3.5)
    stain = (
        np.asarray(
            Image.fromarray(((stain_low + 0.25) * 255).clip(0, 255).astype(np.uint8)).resize((w, h), Image.BILINEAR),
            dtype=np.float32,
        )
        / 255.0
        - 0.25
    )
    out = np.clip(out + (fine_grain + stain * 0.15)[:, :, None], 0.0, 1.0)

    canvas = Image.fromarray((out * 255.0).astype(np.uint8), mode="RGB")
    draw = ImageDraw.Draw(canvas)

    # 7. Faint nautical rhumb lines across the open Sea of Ghosts
    compass_cx, compass_cy = int(w * 0.89), int(h * 0.12)
    for deg in range(0, 360, 22):
        rad = math.radians(deg)
        x2 = compass_cx + math.cos(rad) * w * 1.1
        y2 = compass_cy + math.sin(rad) * w * 1.1
        steps = 120
        prev = None
        for s in range(3, steps):
            px = int(compass_cx + (x2 - compass_cx) * (s / steps))
            py = int(compass_cy + (y2 - compass_cy) * (s / steps))
            if 0 <= px < w and 0 <= py < h and sea_bin[py, px]:
                if prev is not None:
                    draw.line([prev, (px, py)], fill=(140, 150, 140), width=1)
                prev = (px, py)
            else:
                prev = None

    # 8. Place hand-drawn Alpine mountains, foothills, and pine forests ONLY where Skyrim actually has them!
    land_slopes = slope_med[(playable_land > 0.5) & (dist_from_water > 18.0)]
    mtn_thresh = float(np.percentile(land_slopes, 68))   # Top 32% steepest terrain = real mountain ranges
    hill_thresh = float(np.percentile(land_slopes, 50))  # Next 18% = gentle rolling foothills
    p95_slope = float(np.percentile(land_slopes, 95))
    print(f"Auto-calibrated slope thresholds: hill={hill_thresh:.3f}, mountain={mtn_thresh:.3f}, p95={p95_slope:.3f}")

    features = []

    # 8a. Mountains & foothills
    step_mtn = 52
    for gy in range(48, h - 48, step_mtn):
        for gx in range(48, w - 48, step_mtn):
            jx = int(np.clip(gx + rng.uniform(-20, 20), 24, w - 25))
            jy = int(np.clip(gy + rng.uniform(-18, 18), 24, h - 25))
            if water_bin[jy, jx] or playable_land[jy, jx] < 0.42 or dist_from_water[jy, jx] < 18.0:
                continue
            s_val = float(slope_med[jy, jx])
            if s_val > mtn_thresh:
                norm_h = np.clip((s_val - mtn_thresh) / max(0.02, p95_slope - mtn_thresh), 0.0, 1.35)
                sz = float(28.0 + norm_h * 46.0)
                is_snowy = bool(snow_wash[jy, jx] > 0.36)
                features.append((jy, "mountain", jx, jy, sz, is_snowy))
            elif s_val > hill_thresh and rng.random() < 0.45:
                sz = float(rng.uniform(18.0, 28.0))
                features.append((jy, "hill", jx, jy, sz, False))

    # 8b. Hand-drawn pine tree clusters in Skyrim's real forested valleys (Falkreath, Rift, Haafingar, Riverwood)
    step_tree = 28
    for gy in range(48, h - 48, step_tree):
        for gx in range(48, w - 48, step_tree):
            jx = int(np.clip(gx + rng.uniform(-11, 11), 20, w - 21))
            jy = int(np.clip(gy + rng.uniform(-11, 11), 20, h - 21))
            if water_bin[jy, jx] or playable_land[jy, jx] < 0.50 or dist_from_water[jy, jx] < 12.0:
                continue
            if slope_med[jy, jx] > mtn_thresh * 0.92:
                continue
            fd = float(forest_density[jy, jx])
            if fd > 0.30 and rng.random() < min(0.82, fd * 1.25):
                sz = float(rng.uniform(14.0, 22.0))
                features.append((jy, "tree", jx, jy, sz, False))

    features.sort(key=lambda item: item[0])
    counts = {k: sum(1 for f in features if f[1] == k) for k in ("mountain", "hill", "tree")}
    print(f"Inking {len(features)} hand-drawn features: {counts}")

    for _, kind, fx, fy, sz, is_snowy in features:
        if kind == "mountain":
            draw_alpine_peak(draw, fx, fy, sz, is_snowy, rng)
        elif kind == "hill":
            draw_foothill(draw, fx, fy, sz, rng)
        else:
            draw_pine_tree(draw, fx, fy, sz, rng)

    # 9. Warm antique vignette
    final_arr = np.asarray(canvas, dtype=np.float32) / 255.0
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dist = np.sqrt(((xx / w - 0.5) * 1.92) ** 2 + ((yy / h - 0.5) * 1.92) ** 2)
    vignette = 1.0 - np.clip((dist - 0.72) * 0.34, 0.0, 0.24)
    final_arr *= vignette[:, :, None]

    return Image.fromarray((np.clip(final_arr, 0.0, 1.0) * 255.0).astype(np.uint8), mode="RGB")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True, type=Path, help="Folder containing tamriel.8.*.dds tiles")
    parser.add_argument("--out-webp", required=True, type=Path, help="Output 4K parchment WebP path")
    parser.add_argument("--out-bounds", required=True, type=Path, help="Output JSON bounds path")
    parser.add_argument("--preview-jpg", type=Path, help="Optional preview JPEG path")
    parser.add_argument("--lod", type=int, default=8)
    args = parser.parse_args()

    diff_full, norm_full, full_bounds = stitch_lod(args.input, lod=args.lod)
    diff_crop, norm_crop, world_bounds = crop_to_skyrim(diff_full, norm_full, full_bounds)
    parchment = stylize_hand_drawn_map(diff_crop, norm_crop)

    args.out_webp.parent.mkdir(parents=True, exist_ok=True)
    parchment.save(args.out_webp, format="WEBP", quality=86, method=5)
    args.out_bounds.write_text(json.dumps(world_bounds, indent=2), encoding="utf-8")

    size_mb = args.out_webp.stat().st_size / (1024 * 1024)
    print(f"Saved {args.out_webp} ({parchment.width}x{parchment.height}, {size_mb:.2f} MB)")
    print(f"Saved exact world bounds to {args.out_bounds}: {world_bounds}")

    if args.preview_jpg:
        prev = parchment.copy()
        prev.thumbnail((1600, 1280), Image.LANCZOS)
        prev.save(args.preview_jpg, format="JPEG", quality=90)
        print(f"Saved preview JPEG to {args.preview_jpg}")


if __name__ == "__main__":
    main()
