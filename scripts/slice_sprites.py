"""
Chroma-key sprite sheet extractor & icon generator for Nuonuo Desktop Pet.
Extracts 2x2 comic sprite sheets on pure #00FF00 green into clean,
despilled, anti-aliased transparent PNGs aligned on a consistent baseline.
"""

import json
import os
import sys
from pathlib import Path
import numpy as np
from PIL import Image
from scipy import ndimage


def remove_chroma_green(img_rgba: Image.Image) -> Image.Image:
    """
    Remove pure #00FF00 chroma-key green background with flood-fill protection,
    edge alpha matting, and mathematical green despill for crisp comic outlines.
    """
    arr = np.asarray(img_rgba.convert("RGBA"), dtype=np.float32)
    r = arr[:, :, 0]
    g = arr[:, :, 1]
    b = arr[:, :, 2]

    max_rb = np.maximum(r, b)
    # Green excess over max(R, B)
    g_excess = g - max_rb

    # Strong background mask: clearly chroma-key green
    sure_bg = (g > 110.0) & (g_excess > 42.0)

    # Flood-fill sure_bg from all 4 image edges so interior pixels are never punched out
    h, w = sure_bg.shape
    seed = np.zeros_like(sure_bg, dtype=bool)
    seed[0, :] = sure_bg[0, :]
    seed[-1, :] = sure_bg[-1, :]
    seed[:, 0] = sure_bg[:, 0]
    seed[:, -1] = sure_bg[:, -1]

    # Also allow flood-fill into enclosed loops (like between legs/tail) if strongly green
    very_strong_green = (g > 155.0) & (g_excess > 75.0) & (r < 120.0) & (b < 120.0)
    bg_region = ndimage.binary_propagation(seed, mask=sure_bg) | very_strong_green

    # Soft transition band: pixels within 3px of bg_region that still have green tint
    near_bg = ndimage.binary_dilation(bg_region, iterations=3)
    soft_band = near_bg & (~bg_region) & (g_excess > 6.0)

    alpha = np.ones((h, w), dtype=np.float32)
    alpha[bg_region] = 0.0

    # Smooth alpha ramp across the 1-2px anti-aliased edge
    # At g_excess == 6 -> alpha ~ 1.0; at g_excess == 60 -> alpha ~ 0.0
    t = np.clip((g_excess - 6.0) / 54.0, 0.0, 1.0)
    alpha[soft_band] = 1.0 - t[soft_band]

    # Mathematical color decontamination (un-premultiply against pure green (0,255,0))
    out_r = r.copy()
    out_g = g.copy()
    out_b = b.copy()

    # Despill any pixel near background that has excess green
    despill_mask = (near_bg | (alpha < 0.999)) & (alpha > 0.02)
    a_safe = np.maximum(alpha, 0.08)

    # Recover foreground RGB: C = a * F + (1 - a) * (0, 255, 0)
    fg_r = np.clip(r / a_safe, 0.0, 255.0)
    fg_b = np.clip(b / a_safe, 0.0, 255.0)
    fg_g = np.clip((g - (1.0 - alpha) * 255.0) / a_safe, 0.0, 255.0)
    # Clamp green channel on edge pixels to max(fg_r, fg_b) to guarantee zero green halo
    fg_g = np.minimum(fg_g, np.maximum(fg_r, fg_b))

    out_r[despill_mask] = fg_r[despill_mask]
    out_g[despill_mask] = fg_g[despill_mask]
    out_b[despill_mask] = fg_b[despill_mask]

    # Also subtly despill any stray 1px green cast anywhere on the outer rim
    rim = ndimage.binary_dilation(bg_region, iterations=4) & (alpha > 0.0) & (out_g > np.maximum(out_r, out_b) + 4.0)
    out_g[rim] = np.maximum(out_r[rim], out_b[rim])

    # Clear RGB where fully transparent
    zero_a = alpha < 0.03
    alpha[zero_a] = 0.0
    out_r[zero_a] = 0.0
    out_g[zero_a] = 0.0
    out_b[zero_a] = 0.0

    # Keep only meaningful connected foreground components (drop stray dust speckles)
    fg_mask = alpha > 0.15
    labeled, num = ndimage.label(fg_mask)
    if num > 1:
        sizes = ndimage.sum(fg_mask, labeled, range(1, num + 1))
        max_size = float(np.max(sizes))
        keep = np.zeros_like(fg_mask, dtype=bool)
        for idx, sz in enumerate(sizes, start=1):
            # Keep main cat body and any substantial detached comic element >= 0.5% of main body
            if sz >= max(40.0, max_size * 0.005):
                keep |= (labeled == idx)
        # Dilate keep by 2px to preserve soft anti-aliased edges of kept components
        keep_soft = ndimage.binary_dilation(keep, iterations=2)
        alpha[~keep_soft] = 0.0
        out_r[~keep_soft] = 0.0
        out_g[~keep_soft] = 0.0
        out_b[~keep_soft] = 0.0

    result = np.stack([out_r, out_g, out_b, alpha * 255.0], axis=-1)
    return Image.fromarray(np.clip(result, 0, 255).astype(np.uint8), mode="RGBA")


def place_on_canvas(
    sprite: Image.Image,
    canvas_size: int = 180,
    max_w: int = 160,
    max_h: int = 160,
    align: str = "bottom",
    bottom_margin: int = 8,
    fixed_scale: float = None,
) -> Image.Image:
    """Trim sprite alpha bbox, downscale smoothly, and align consistently."""
    bbox = sprite.getbbox()
    if bbox is None:
        return Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))

    cropped = sprite.crop(bbox)
    cw, ch = cropped.size
    if fixed_scale is not None:
        scale = min(fixed_scale, (canvas_size - 4) / cw, (canvas_size - 4) / ch)
    else:
        scale = min(max_w / cw, max_h / ch)
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))

    # Premultiply alpha before LANCZOS downscale to prevent dark/light halos
    arr = np.asarray(cropped, dtype=np.float32)
    a = arr[:, :, 3:4] / 255.0
    premul = np.concatenate([arr[:, :, :3] * a, arr[:, :, 3:4]], axis=-1)
    premul_img = Image.fromarray(np.clip(premul, 0, 255).astype(np.uint8), mode="RGBA")
    resized_premul = premul_img.resize((nw, nh), Image.LANCZOS)

    rarr = np.asarray(resized_premul, dtype=np.float32)
    ra = rarr[:, :, 3:4] / 255.0
    rgb = np.where(ra > 1e-4, rarr[:, :, :3] / np.maximum(ra, 1e-4), 0.0)
    final_arr = np.concatenate([np.clip(rgb, 0, 255), rarr[:, :, 3:4]], axis=-1).astype(np.uint8)
    resized = Image.fromarray(final_arr, mode="RGBA")

    canvas = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    x = (canvas_size - nw) // 2
    if align == "bottom":
        y = canvas_size - bottom_margin - nh
    elif align == "top":
        y = bottom_margin
    else:
        y = (canvas_size - nh) // 2
    y = max(2, min(canvas_size - nh - 2, y))
    canvas.paste(resized, (x, y), resized)
    return canvas


def extract_grid_sheet(
    sheet_path: str,
    specs: list,
    out_dir: str,
    canvas_size: int = 256,
    rows: int = 2,
    cols: int = 2,
):
    """
    Smart connected-component grid sprite extractor (supports 2x2, 3x2, 4x2, etc.):
    Removes chroma green on the full sheet first, isolates the (rows*cols) largest
    cat silhouettes by connected components so long tails crossing grid lines are NEVER clipped,
    and sorts them cleanly row-by-row left-to-right!
    """
    expected = rows * cols
    img = Image.open(sheet_path).convert("RGBA")
    clean_full = remove_chroma_green(img)
    arr = np.asarray(clean_full)
    fg = arr[:, :, 3] > 20

    # Dilate slightly to merge nearby whiskers/thin ink tips belonging to the same cat
    merged = ndimage.binary_dilation(fg, iterations=4)
    labeled, num = ndimage.label(merged)

    if num >= expected:
        sizes = ndimage.sum(fg, labeled, range(1, num + 1))
        top_labels = [int(i + 1) for i in np.argsort(sizes)[-expected:]]
        blobs = []
        for lbl in top_labels:
            ys, xs = np.where((labeled == lbl) & fg)
            cy = float(np.mean(ys))
            cx = float(np.mean(xs))
            y0, y1 = max(0, int(ys.min()) - 4), min(arr.shape[0], int(ys.max()) + 5)
            x0, x1 = max(0, int(xs.min()) - 4), min(arr.shape[1], int(xs.max()) + 5)
            blobs.append((cy, cx, lbl, x0, y0, x1, y1))

        # Sort into rows top-to-bottom, then within each row left-to-right
        blobs.sort(key=lambda b: b[0])
        ordered = []
        for r in range(rows):
            row_blobs = sorted(blobs[r * cols : (r + 1) * cols], key=lambda b: b[1])
            ordered.extend(row_blobs)

        # Optional sheet-wide unified scale so multi-frame animation cycles keep exact head size!
        shared_scale = None
        if any(spec.get("lock_sheet_scale", False) for spec in specs):
            scales = []
            for (cy, cx, lbl, x0, y0, x1, y1), spec in zip(ordered, specs):
                bw = max(1, x1 - x0)
                bh = max(1, y1 - y0)
                scales.append(min(spec.get("max_w", 240) / bw, spec.get("max_h", 200) / bh))
            shared_scale = min(scales)

        os.makedirs(out_dir, exist_ok=True)
        saved = []
        for (cy, cx, lbl, x0, y0, x1, y1), spec in zip(ordered, specs):
            sub_arr = arr[y0:y1, x0:x1].copy()
            sub_mask = ndimage.binary_dilation(labeled[y0:y1, x0:x1] == lbl, iterations=2)
            sub_arr[~sub_mask] = 0
            clean = Image.fromarray(sub_arr, mode="RGBA")
            if spec.get("flip", False):
                clean = clean.transpose(Image.FLIP_LEFT_RIGHT)
            final = place_on_canvas(
                clean,
                canvas_size=canvas_size,
                max_w=spec.get("max_w", 220),
                max_h=spec.get("max_h", 220),
                align=spec.get("align", "bottom"),
                bottom_margin=spec.get("bottom_margin", 10),
                fixed_scale=shared_scale,
            )
            out_path = os.path.join(out_dir, f"{spec['name']}.png")
            final.save(out_path, "PNG", optimize=True)
            saved.append(out_path)
            print(f"Saved {out_path} ({final.size}) [smart blob bbox=({x0},{y0},{x1},{y1})]")
        return saved

    # Fallback: strict grid crop
    w, h = img.size
    cw, ch = w // cols, h // rows
    os.makedirs(out_dir, exist_ok=True)
    saved = []
    idx = 0
    for r in range(rows):
        for c in range(cols):
            if idx >= len(specs):
                break
            spec = specs[idx]
            idx += 1
            x0, y0 = c * cw, r * ch
            x1 = w if c == cols - 1 else (c + 1) * cw
            y1 = h if r == rows - 1 else (r + 1) * ch
            cell = img.crop((x0, y0, x1, y1))
            clean = remove_chroma_green(cell)
            if spec.get("flip", False):
                clean = clean.transpose(Image.FLIP_LEFT_RIGHT)
            final = place_on_canvas(
                clean,
                canvas_size=canvas_size,
                max_w=spec.get("max_w", 220),
                max_h=spec.get("max_h", 220),
                align=spec.get("align", "bottom"),
                bottom_margin=spec.get("bottom_margin", 10),
            )
            out_path = os.path.join(out_dir, f"{spec['name']}.png")
            final.save(out_path, "PNG", optimize=True)
            saved.append(out_path)
            print(f"Saved {out_path} ({final.size})")
    return saved


def extract_2x2_sheet(sheet_path: str, specs: list, out_dir: str, canvas_size: int = 256):
    return extract_grid_sheet(sheet_path, specs, out_dir, canvas_size=canvas_size, rows=2, cols=2)


def build_contact_sheet(sprite_dir: str, out_path: str):
    """Create a visual verification sheet on split light/dark checkerboard."""
    pngs = sorted(Path(sprite_dir).glob("*.png"))
    if not pngs:
        return
    cols = 4
    rows = (len(pngs) + cols - 1) // cols
    sample = Image.open(pngs[0])
    cell = max(200, sample.width + 20)
    sheet = Image.new("RGB", (cols * cell, rows * cell), (40, 44, 52))

    # Draw alternating light/dark checkerboard per cell (top half light, bottom half dark)
    px = np.zeros((rows * cell, cols * cell, 3), dtype=np.uint8)
    for r in range(rows):
        for c in range(cols):
            y0, x0 = r * cell, c * cell
            # Light gray checkerboard on left half, dark navy on right half to spot ANY halo
            for yy in range(0, cell, 16):
                for xx in range(0, cell, 16):
                    chk = ((yy // 16) + (xx // 16)) % 2
                    if xx < cell // 2:
                        col = (235, 238, 242) if chk == 0 else (210, 215, 222)
                    else:
                        col = (34, 38, 48) if chk == 0 else (48, 54, 66)
                    px[y0 + yy : y0 + min(yy + 16, cell), x0 + xx : x0 + min(xx + 16, cell)] = col
    sheet = Image.fromarray(px, mode="RGB")

    for i, p in enumerate(pngs):
        im = Image.open(p).convert("RGBA")
        r, c = divmod(i, cols)
        ox = c * cell + (cell - im.width) // 2
        oy = r * cell + (cell - im.height) // 2
        sheet.paste(im, (ox, oy), im)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    sheet.save(out_path, "PNG")
    print(f"Saved contact sheet: {out_path}")


def generate_icon(source_png: str, ico_path: str):
    """Create a crisp circular comic-badge Windows .ico featuring Nuonuo's face."""
    from PIL import ImageDraw
    im = Image.open(source_png).convert("RGBA")
    bbox = im.getbbox()
    if bbox:
        cropped = im.crop(bbox)
    else:
        cropped = im

    # Render high-res 512px then supersample down to 256px for razor-sharp circle
    size = 512
    badge = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(badge)
    pad = 14
    # Soft pastel sky-blue comic badge matching Nuonuo's sapphire eyes
    draw.ellipse([pad, pad, size - pad, size - pad], fill=(235, 244, 255, 255))

    # Zoom onto Nuonuo's adorable head & cheeks cleanly
    cw, ch = cropped.size
    head = cropped.crop((int(cw * 0.16), 0, cw, int(ch * 0.78)))
    scale = (size * 0.86) / max(head.width, head.height)
    nw = max(1, int(round(head.width * scale)))
    nh = max(1, int(round(head.height * scale)))
    head_r = head.resize((nw, nh), Image.LANCZOS)

    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    layer.paste(head_r, ((size - nw) // 2 - int(size * 0.02), int(size * 0.10)), head_r)

    # Mask layer to inner circle so head sits cleanly inside badge
    mask = Image.new("L", (size, size), 0)
    mdraw = ImageDraw.Draw(mask)
    mdraw.ellipse([pad + 8, pad + 8, size - pad - 8, size - pad - 8], fill=255)
    badge = Image.composite(Image.alpha_composite(badge, layer), badge, mask)

    # Crisp comic dark-brown ink outline ring around badge
    draw = ImageDraw.Draw(badge)
    draw.ellipse([pad, pad, size - pad, size - pad], outline=(58, 45, 39, 255), width=16)

    sq_256 = badge.resize((256, 256), Image.LANCZOS)
    sq_256.save(
        ico_path,
        format="ICO",
        sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)],
    )
    print(f"Saved icon: {ico_path}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python slice_sprites.py <config.json>")
        sys.exit(1)
    cfg = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    out_dir = cfg["out_dir"]
    canvas_size = cfg.get("canvas_size", 180)
    for sheet in cfg["sheets"]:
        extract_grid_sheet(
            sheet["path"],
            sheet["specs"],
            out_dir,
            canvas_size=canvas_size,
            rows=sheet.get("rows", 2),
            cols=sheet.get("cols", 2),
        )
    if "contact_sheet" in cfg:
        build_contact_sheet(out_dir, cfg["contact_sheet"])
    if "icon_source" in cfg and "icon_out" in cfg:
        generate_icon(os.path.join(out_dir, cfg["icon_source"]), cfg["icon_out"])
