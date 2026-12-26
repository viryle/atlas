#!/usr/bin/env python3
"""
Stitch xLODGen Tamriel LOD8 diffuse + normal DDS tiles into a 100% coordinate-exact,
razor-sharp 4K Aged Parchment & Iron-Gall Ink WebP map for Atlas (Skyrim SE/AE).
"""

import argparse
import json
import os
import re
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, sobel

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

    print(f"Stitching LOD {lod}: {cols}x{rows} tiles ({cols * tw}x{rows * th}px) | X:[{min_x},{max_x + lod}] Y:[{min_y},{max_y + lod}]")

    diff_canvas = Image.new("RGB", (cols * tw, rows * th), (46, 42, 36))
    norm_canvas = Image.new("RGB", (cols * tw, rows * th), (128, 128, 255))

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

    # Playable Skyrim spans roughly X:[-57, 61], Y:[-43, 50].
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


def stylize_aged_parchment(diff_img: Image.Image, norm_img: Image.Image) -> Image.Image:
    """Transform orthographic Skyrim diffuse + normal maps into crisp, bright aged parchment & sepia ink."""
    diff = np.asarray(diff_img, dtype=np.float32) / 255.0
    norm = np.asarray(norm_img, dtype=np.float32) / 255.0
    h, w, _ = diff.shape

    # 1. Decode & gently smooth surface normals
    nx = gaussian_filter(norm[:, :, 0] * 2.0 - 1.0, sigma=1.0)
    ny = gaussian_filter(norm[:, :, 1] * 2.0 - 1.0, sigma=1.0)
    nz = np.clip(gaussian_filter(norm[:, :, 2] * 2.0 - 1.0, sigma=1.0), 0.12, 1.0)
    nlen = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-6
    nx, ny, nz = nx / nlen, ny / nlen, nz / nlen

    # Classic NW cartographic hillshade
    lx, ly, lz = -0.60, 0.56, 0.57
    shade = np.clip(nx * lx + ny * ly + nz * lz, 0.0, 1.0)
    slope = np.clip(1.0 - nz, 0.0, 1.0)

    # Clean cartographic mountain ridge & shadow ink
    gx = sobel(nx, axis=1)
    gy = sobel(ny, axis=0)
    ridge = np.hypot(gx, gy)
    ridge_ink = np.clip((ridge - 0.28) * 1.1, 0.0, 0.48)
    shadow_ink = np.clip((slope - 0.14) * 1.8, 0.0, 1.0) * np.clip((0.60 - shade) * 1.9, 0.0, 1.0) * 0.65
    ink_lines = np.clip(ridge_ink + shadow_ink, 0.0, 0.72)

    # 2. Biome detection from real xLODGen Skyrim diffuse colors
    r, g, b = diff[:, :, 0], diff[:, :, 1], diff[:, :, 2]
    lum = 0.299 * r + 0.587 * g + 0.114 * b

    # Detect unplayable flat-dark outer void outside Skyrim's mountain ring
    # In xLODGen diffuse, outer void is uniform dark brown/gray (lum < 0.21) near edges
    yy_norm = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    xx_norm = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]

    # Northern Sea of Ghosts: dark seabed / flat water in the northern 34% of the map
    is_north = np.clip((0.36 - yy_norm) * 5.0, 0.0, 1.0)
    dark_pixel = np.clip((0.23 - lum) * 9.0, 0.0, 1.0)
    sea_mask = gaussian_filter(is_north * dark_pixel, sigma=2.5)
    sea_mask = np.clip((sea_mask - 0.22) * 2.5, 0.0, 1.0)

    # Smooth outer border fade (suppresses blocky unplayable LOD terrain outside Skyrim's borders)
    edge_dist = np.sqrt(((xx_norm - 0.50) * 1.92) ** 2 + ((yy_norm - 0.52) * 1.95) ** 2)
    outer_fade = np.clip((edge_dist - 0.78) * 3.8, 0.0, 1.0) * (1.0 - sea_mask * 0.85)
    outer_fade = gaussian_filter(outer_fade, sigma=18.0)

    coast_edge = np.hypot(sobel(sea_mask, axis=1), sobel(sea_mask, axis=0))
    coast_ink = np.clip(coast_edge * 1.5, 0.0, 0.65)

    # Snowfields (pale blue-gray high-luminance snow in xLODGen diffuse)
    snow_mask = gaussian_filter(np.clip((lum - 0.36) * 3.4, 0.0, 1.0), sigma=1.4) * (1.0 - sea_mask)

    # Warm tundra / forested valleys
    warm_mask = gaussian_filter(np.clip(((r + g) * 0.5 - b - 0.025) * 6.0, 0.0, 1.0), sigma=1.5) * (1.0 - sea_mask) * (1.0 - snow_mask)

    # 3. Warm aged vellum palette matching our leather-bound folio UI
    parchment_land = np.array([0.895, 0.818, 0.665], dtype=np.float32)   # #e4d1aa warm vellum
    parchment_tundra = np.array([0.835, 0.745, 0.565], dtype=np.float32) # warm ochre tundra/woods
    parchment_snow = np.array([0.960, 0.935, 0.870], dtype=np.float32)   # #f5eedd antique ivory snow
    parchment_water = np.array([0.655, 0.720, 0.695], dtype=np.float32)  # antique slate-blue sea
    sepia_ink = np.array([0.230, 0.145, 0.075], dtype=np.float32)        # #3b2513 iron-gall ink

    detail_mod = 0.88 + 0.24 * np.clip(lum * 1.8, 0.0, 1.0)

    out = np.empty((h, w, 3), dtype=np.float32)
    out[:] = parchment_land
    out = out * (1.0 - warm_mask[:, :, None] * 0.55) + parchment_tundra * (warm_mask[:, :, None] * 0.55)
    out = out * (1.0 - snow_mask[:, :, None] * 0.65) + parchment_snow * (snow_mask[:, :, None] * 0.65)
    out *= detail_mod[:, :, None]

    # Directional hillshade relief on playable land
    relief = 0.78 + 0.34 * shade
    out *= (relief[:, :, None] * (1.0 - sea_mask[:, :, None]) + sea_mask[:, :, None])

    # Apply sepia ink mountain ridges & coastline
    total_ink = np.clip(ink_lines * (1.0 - sea_mask) * (1.0 - outer_fade) + coast_ink * 0.65, 0.0, 0.74)
    out = out * (1.0 - total_ink[:, :, None]) + sepia_ink * total_ink[:, :, None]

    # Blend antique watercolor Sea of Ghosts
    out = out * (1.0 - sea_mask[:, :, None] * 0.88) + parchment_water * (sea_mask[:, :, None] * 0.88)

    # Softly blend unplayable outer void into clean aged vellum
    out = out * (1.0 - outer_fade[:, :, None] * 0.82) + parchment_land * (outer_fade[:, :, None] * 0.82)

    # 4. Subtle parchment paper fiber grain + warm edge vignette
    rng = np.random.default_rng(42)
    fine_grain = rng.normal(0.0, 0.011, size=(h, w)).astype(np.float32)
    coarse = gaussian_filter(rng.normal(0.0, 0.045, size=(max(1, h // 10), max(1, w // 10))).astype(np.float32), sigma=3.0)
    coarse_up = np.asarray(Image.fromarray(((coarse + 0.2) * 255).clip(0, 255).astype(np.uint8)).resize((w, h), Image.BILINEAR), dtype=np.float32) / 255.0 - 0.2
    out = np.clip(out + (fine_grain + coarse_up * 0.13)[:, :, None], 0.0, 1.0)

    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dist = np.sqrt(((xx / w - 0.5) * 1.9) ** 2 + ((yy / h - 0.5) * 1.9) ** 2)
    vignette = 1.0 - np.clip((dist - 0.72) * 0.36, 0.0, 0.26)
    out *= vignette[:, :, None]

    return Image.fromarray((np.clip(out, 0.0, 1.0) * 255.0).astype(np.uint8), mode="RGB")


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
    parchment = stylize_aged_parchment(diff_crop, norm_crop)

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
