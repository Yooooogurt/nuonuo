"""
Articulated 2D Puppet Rig for Nuonuo (Spine2D-style procedural sprite sheet generator).
Fixes feline hind-leg hock biomechanics (hock bends FORWARD counter-clockwise when tucked,
extends straight backward on push-off — true cat Z-shape anatomy, opposite of front wrist!),
and computes exact sub-pixel mouth coordinates so hair-tie biting & carrying clamp directly
into Nuonuo's mouth!
"""

import math
import os
import sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from slice_sprites import remove_chroma_green


def extract_clean_base_cat(sheet_path: str) -> Image.Image:
    sheet = Image.open(sheet_path).convert("RGBA")
    clean = remove_chroma_green(sheet)
    w, h = clean.size
    tl = clean.crop((0, 0, int(w * 0.33), int(h * 0.48)))
    arr = np.asarray(tl).copy()
    fg = arr[:, :, 3] > 20
    labeled, num = ndimage.label(ndimage.binary_dilation(fg, iterations=3))
    if num > 1:
        sizes = ndimage.sum(fg, labeled, range(1, num + 1))
        main_lbl = int(np.argmax(sizes)) + 1
        keep = ndimage.binary_dilation(labeled == main_lbl, iterations=2)
        arr[~keep] = 0
    img = Image.fromarray(arr, mode="RGBA")
    return img.crop(img.getbbox())


def build_parts(base: Image.Image):
    """Segment base cat (~350x281) into crisp, zero-smudge overlapping puppet layers."""
    arr = np.asarray(base, dtype=np.float32)
    h, w, _ = arr.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)

    def poly_mask(pts):
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).polygon(pts, fill=255)
        return np.asarray(m, dtype=np.float32) / 255.0

    # --- 1. TAIL ---
    tail_poly = poly_mask([(0, 0), (68, 0), (74, 96), (62, 128), (0, 136)])
    tail_arr = arr.copy()
    t_fade = np.clip((72.0 - xx) / 16.0, 0.0, 1.0)
    tail_m = tail_poly * np.where((xx > 52) & (yy > 84), t_fade, 1.0)
    tail_arr[:, :, 3] *= np.clip(tail_m, 0.0, 1.0)
    tail_img = Image.fromarray(np.clip(tail_arr, 0, 255).astype(np.uint8), mode="RGBA")
    troot = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(troot).ellipse([58, 107, 86, 133], fill=(246, 243, 236, 255))
    tail_img = Image.alpha_composite(troot, tail_img)

    # --- 2. HIND LEG (crisp feline thigh + true hock + paw, ZERO belly-smudge overhang!) ---
    hind_poly = poly_mask([
        (36, 166), (74, 166), (76, 194), (66, 214),
        (52, 228), (48, 281), (10, 281), (12, 206), (26, 180)
    ])
    hip_v = np.clip((yy - 166.0) / 22.0, 0.0, 1.0)
    hip_v = hip_v * hip_v * (3.0 - 2.0 * hip_v)
    hip_r = np.clip((76.0 - xx) / 14.0, 0.0, 1.0)
    hind_m = hind_poly * np.where(yy < 192, hip_v, 1.0) * np.where((yy < 218) & (xx > 60), hip_r, 1.0)
    hind_arr = arr.copy()
    hind_arr[:, :, 3] *= np.clip(hind_m, 0.0, 1.0)
    hind_img = Image.fromarray(np.clip(hind_arr, 0, 255).astype(np.uint8), mode="RGBA")
    # Soft white fur hip cap strictly INSIDE the rump/thigh outline (x>=42) so nothing pokes out the back!
    hcap = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(hcap).ellipse([42, 174, 74, 208], fill=(246, 243, 236, 255))
    hcap_arr = np.asarray(hcap, dtype=np.float32)
    hcap_arr[:, :, 3] *= np.clip((yy - 172.0) / 14.0, 0.0, 1.0) * np.clip((72.0 - xx) / 12.0, 0.0, 1.0)
    hind_img = Image.alpha_composite(Image.fromarray(np.clip(hcap_arr, 0, 255).astype(np.uint8), mode="RGBA"), hind_img)

    # --- 3. FRONT LEG (crisp shoulder + forearm + paw) ---
    front_poly = poly_mask([
        (174, 174), (230, 174), (232, 206), (232, 281), (176, 281), (174, 208)
    ])
    sh_v = np.clip((yy - 174.0) / 30.0, 0.0, 1.0)
    sh_v = sh_v * sh_v * (3.0 - 2.0 * sh_v)
    front_m = front_poly * np.where(yy < 206, sh_v, 1.0)
    front_arr = arr.copy()
    front_arr[:, :, 3] *= np.clip(front_m, 0.0, 1.0)
    front_img = Image.fromarray(np.clip(front_arr, 0, 255).astype(np.uint8), mode="RGBA")

    # --- 4. HEAD (exact mouth in base coords = (293, 117)) ---
    head_poly = poly_mask([
        (206, 22), (344, 22), (344, 124), (322, 136), (294, 141), (264, 142), (236, 142), (210, 132)
    ])
    neck_feather = np.clip((142.0 - yy) / 14.0, 0.0, 1.0)
    head_m = head_poly * np.where((yy > 128) & (xx < 268), neck_feather, 1.0)
    head_arr = arr.copy()
    head_arr[:, :, 3] *= np.clip(head_m, 0.0, 1.0)
    head_img = Image.fromarray(np.clip(head_arr, 0, 255).astype(np.uint8), mode="RGBA")

    # Expressive eating-head variants (focused half-squint & blissful closed-eye munching!)
    # Eye boxes measured on base head: near eye=(252..280, 78..102), far eye=(298..320, 78..101)
    def make_eat_head(closed_tight: bool) -> Image.Image:
        eh = head_img.copy()
        ed = ImageDraw.Draw(eh)
        fur = (246, 243, 236, 255)
        lid_shade = (224, 218, 212, 255)
        ink = (58, 45, 39, 255)
        if closed_tight:
            # Soft furry eyelids cleanly covering both eyes + happy focused curved munch eyes (︶ ︶)
            ed.ellipse([250, 77, 282, 103], fill=fur)
            ed.ellipse([296, 77, 322, 102], fill=fur)
            ed.arc([252, 81, 280, 99], start=12, end=168, fill=lid_shade, width=5)
            ed.arc([297, 81, 320, 98], start=12, end=168, fill=lid_shade, width=5)
            ed.arc([253, 83, 279, 98], start=10, end=170, fill=ink, width=3)
            ed.arc([298, 83, 319, 97], start=10, end=170, fill=ink, width=3)
        else:
            # Focused half-squinted eyelids lowered 60% looking down into the kibble bowl!
            ed.pieslice([250, 76, 282, 102], start=175, end=365, fill=fur)
            ed.rectangle([251, 77, 281, 91], fill=fur)
            ed.pieslice([296, 76, 322, 101], start=175, end=365, fill=fur)
            ed.rectangle([297, 77, 321, 91], fill=fur)
            ed.arc([252, 84, 280, 97], start=15, end=165, fill=ink, width=3)
            ed.arc([297, 84, 320, 96], start=15, end=165, fill=ink, width=3)
        return eh

    head_eat_half = make_eat_head(closed_tight=False)
    head_eat_closed = make_eat_head(closed_tight=True)

    # --- 5. CLEAN SEALED TORSO + ADORABLE SOFT PRIMORDIAL POUCH (小肚腩) ---
    torso_poly = poly_mask([
        (52, 108), (92, 84), (148, 76), (222, 86), (274, 114),
        (282, 150), (268, 180), (240, 200), (192, 207), (126, 205),
        (72, 200), (44, 178), (44, 136)
    ])
    torso_arr = arr.copy()
    torso_arr[:, :, 3] *= torso_poly

    torso_base = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    td = ImageDraw.Draw(torso_base)
    td.ellipse([44, 86, 280, 207], fill=(246, 243, 236, 255))
    tbase_arr = np.asarray(torso_base, dtype=np.float32)
    tbase_arr[:, :, 3] *= ndimage.binary_dilation(torso_poly > 0.5, iterations=1).astype(np.float32)
    orig_body_alpha = np.where((yy < 168), arr[:, :, 3] / 255.0, 1.0)
    tbase_arr[:, :, 3] *= orig_body_alpha
    torso_img = Image.fromarray(np.clip(tbase_arr, 0, 255).astype(np.uint8), mode="RGBA")

    orig_torso_img = Image.fromarray(np.clip(torso_arr, 0, 255).astype(np.uint8), mode="RGBA")
    torso_img = Image.alpha_composite(torso_img, orig_torso_img)

    # Keep clean trim ink outline along the front-mid belly (x=130..240) so front/mid belly stays flat & trim!
    ink_layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    idraw = ImageDraw.Draw(ink_layer)
    idraw.arc([44, 86, 280, 207], start=16, end=156, fill=(64, 52, 46, 255), width=3)
    ink_arr = np.asarray(ink_layer, dtype=np.float32)
    belly_vis = np.clip((xx - 128.0) / 14.0, 0.0, 1.0) * np.clip((192.0 - xx) / 14.0, 0.0, 1.0)
    chest_vis = np.clip((xx - 232.0) / 14.0, 0.0, 1.0)
    ink_mask = np.clip(belly_vis + chest_vis, 0.0, 1.0) * np.clip((yy - 162.0) / 14.0, 0.0, 1.0)
    ink_arr[:, :, 3] *= ink_mask
    torso_img = Image.alpha_composite(torso_img, Image.fromarray(np.clip(ink_arr, 0, 255).astype(np.uint8), mode="RGBA"))

    # Anatomically accurate feline PRIMORDIAL POUCH (原始袋):
    # Strictly a loose, soft drooping skin fold at the REAR lower abdomen right IN FRONT OF the hind thigh (x=64..136)!
    # Front chest & mid-belly (x>136) remain completely trim & flat; the pouch drops into an asymmetric teardrop/flap
    # peaking around x=92 (y=221) right before the hind leg, then tucks back up into the thigh flank!
    def cubic_bezier(p0, p1, p2, p3, n=24):
        pts = []
        for k in range(n + 1):
            t = k / float(n)
            u = 1.0 - t
            x = (u**3)*p0[0] + 3*(u**2)*t*p1[0] + 3*u*(t**2)*p2[0] + (t**3)*p3[0]
            y = (u**3)*p0[1] + 3*(u**2)*t*p1[1] + 3*u*(t**2)*p2[1] + (t**3)*p3[1]
            pts.append((x, y))
        return pts

    # Bottom contour sweeping smoothly from flat mid-belly (136,204) -> drooping pocket (92,221) -> rear thigh tuck (64,200)
    pouch_bot = (
        cubic_bezier((138.0, 203.0), (122.0, 206.0), (110.0, 222.0), (92.0, 221.0), 18)[:-1]
        + cubic_bezier((92.0, 221.0), (76.0, 220.0), (68.0, 210.0), (62.0, 196.0), 14)
    )
    # Closed polygon seamlessly tucked high inside the lower flank fur (y=184)
    pouch_poly = pouch_bot + [(64.0, 184.0), (138.0, 184.0)]

    # Supersample 4x for razor-sharp smooth hand-inked skin fold curve
    S_p = 4
    p_hi = Image.new("RGBA", (w * S_p, h * S_p), (0, 0, 0, 0))
    pd = ImageDraw.Draw(p_hi)
    pd.polygon([(px * S_p, py * S_p) for px, py in pouch_poly], fill=(246, 243, 236, 255))

    # Subtle soft warm-gray skin-fold drape shading inside the hanging flap (gives loose-skin feel, NOT bloated!)
    fold_shade = cubic_bezier((126.0, 205.0), (108.0, 217.0), (84.0, 217.0), (70.0, 204.0), 18)
    pd.line([(px * S_p, py * S_p) for px, py in fold_shade], fill=(224, 218, 211, 225), width=6 * S_p, joint="curve")
    # Delicate soft flank fold crease right where loose skin drapes forward from hind thigh
    crease = cubic_bezier((112.0, 200.0), (96.0, 206.0), (82.0, 204.0), (72.0, 196.0), 12)
    pd.line([(px * S_p, py * S_p) for px, py in crease], fill=(192, 184, 176, 115), width=2 * S_p, joint="curve")

    # Crisp dark-brown comic ink outline along the drooping flap underside
    pd.line([(px * S_p, py * S_p) for px, py in pouch_bot], fill=(64, 52, 46, 255), width=3 * S_p, joint="curve")

    pouch_img = p_hi.resize((w, h), Image.LANCZOS)
    # Feather ONLY the upper flank transition (y=180..192) so opaque fur cleanly covers the old flat belly line at y=204!
    p_arr = np.asarray(pouch_img, dtype=np.float32)
    top_f = np.clip((yy - 180.0) / 10.0, 0.0, 1.0)
    p_arr[:, :, 3] *= np.where(yy < 191.0, top_f, 1.0)
    pouch_img = Image.fromarray(np.clip(p_arr, 0, 255).astype(np.uint8), mode="RGBA")

    def shade_far(img: Image.Image, factor=0.90) -> Image.Image:
        a = np.asarray(img, dtype=np.float32).copy()
        luma = 0.299 * a[:, :, 0] + 0.587 * a[:, :, 1] + 0.114 * a[:, :, 2]
        bright = (luma > 110.0) & (a[:, :, 3] > 20)
        a[bright, 0] *= factor * 0.99
        a[bright, 1] *= factor * 0.99
        a[bright, 2] *= factor * 1.01
        return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), mode="RGBA")

    return {
        "base_size": (w, h),
        "tail": tail_img,
        "tail_pivot": (74.0, 114.0),
        "hind_near": hind_img,
        "hind_far": shade_far(hind_img, 0.90),
        "hind_pivot": (56.0, 186.0),
        "front_near": front_img,
        "front_far": shade_far(front_img, 0.90),
        "front_pivot": (206.0, 186.0),
        "torso": torso_img,
        "torso_center": (172.0, 150.0),
        "pouch": pouch_img,
        "pouch_pivot": (96.0, 200.0),
        "head": head_img,
        "head_eat_half": head_eat_half,
        "head_eat_closed": head_eat_closed,
        "head_pivot": (246.0, 132.0),
        "mouth_local": (293.0, 117.0),  # Exact pixel of Nuonuo's mouth in rig_base_cat!
    }


def warp_leg_articulated(
    leg_img: Image.Image,
    pivot: tuple,
    hip_angle_deg: float,
    lower_bend_deg: float,
    canvas_w: int,
    canvas_h: int,
    dst_pivot: tuple,
    joint_x: float = 0.0,
    joint_y: float = 38.0,
) -> Image.Image:
    """
    2-bone articulated leg warp:
    - hip_angle_deg: +clockwise swings leg BACK (left); -counter-clockwise swings leg FORWARD (right)
    - lower_bend_deg:
        * For FRONT leg wrist: +positive curls paw BACKWARD (left, under chest)
        * For HIND leg hock:   -negative folds lower foot FORWARD (right, authentic feline Z-hock!)
                               +positive straightens/extends hock backward during push-off!
    """
    src = np.asarray(leg_img, dtype=np.float32)
    px, py = pivot
    dpx, dpy = dst_pivot

    rx0 = max(0, int(dpx - 155))
    rx1 = min(canvas_w, int(dpx + 155))
    ry0 = max(0, int(dpy - 90))
    ry1 = min(canvas_h, int(dpy + 160))

    yy, xx = np.mgrid[ry0:ry1, rx0:rx1].astype(np.float32)
    dx = xx - dpx
    dy = yy - dpy

    rad1 = math.radians(-hip_angle_deg)
    c1, s1 = math.cos(rad1), math.sin(rad1)
    ux = dx * c1 - dy * s1
    uy = dx * s1 + dy * c1

    if abs(lower_bend_deg) > 0.1:
        t = np.clip((uy - (joint_y - 10.0)) / 20.0, 0.0, 1.0)
        t = t * t * (3.0 - 2.0 * t)
        rad2 = -math.radians(lower_bend_deg) * t
        c2, s2 = np.cos(rad2), np.sin(rad2)
        kx = ux - joint_x
        ky = uy - joint_y
        rx = kx * c2 - ky * s2 + joint_x
        ry = kx * s2 + ky * c2 + joint_y
        ux, uy = rx, ry

    sx = ux + px
    sy = uy + py

    a = src[:, :, 3:4] / 255.0
    premul = np.concatenate([src[:, :, :3] * a, src[:, :, 3:4]], axis=-1)

    out_roi = np.zeros((ry1 - ry0, rx1 - rx0, 4), dtype=np.float32)
    for ch in range(4):
        out_roi[:, :, ch] = ndimage.map_coordinates(
            premul[:, :, ch], [sy, sx], order=1, mode="constant", cval=0.0
        )

    oa = out_roi[:, :, 3:4] / 255.0
    rgb = np.where(oa > 1e-4, out_roi[:, :, :3] / np.maximum(oa, 1e-4), 0.0)
    rgba_roi = np.concatenate([np.clip(rgb, 0, 255), np.clip(out_roi[:, :, 3:4], 0, 255)], axis=-1)

    out = np.zeros((canvas_h, canvas_w, 4), dtype=np.uint8)
    out[ry0:ry1, rx0:rx1] = rgba_roi.astype(np.uint8)
    return Image.fromarray(out, mode="RGBA")


def warp_tail_wave(
    tail_img: Image.Image,
    pivot: tuple,
    base_angle_deg: float,
    wave_deg: float,
    canvas_w: int,
    canvas_h: int,
    dst_pivot: tuple,
) -> Image.Image:
    src = np.asarray(tail_img, dtype=np.float32)
    px, py = pivot
    dpx, dpy = dst_pivot

    rx0 = max(0, int(dpx - 175))
    rx1 = min(canvas_w, int(dpx + 90))
    ry0 = max(0, int(dpy - 165))
    ry1 = min(canvas_h, int(dpy + 125))

    yy, xx = np.mgrid[ry0:ry1, rx0:rx1].astype(np.float32)
    dx = xx - dpx
    dy = yy - dpy

    dist = np.hypot(dx, dy)
    t = np.clip(dist / 115.0, 0.0, 1.2)
    ang = -np.radians(base_angle_deg + wave_deg * (t * t))
    ca, sa = np.cos(ang), np.sin(ang)
    sx = dx * ca - dy * sa + px
    sy = dx * sa + dy * ca + py

    a = src[:, :, 3:4] / 255.0
    premul = np.concatenate([src[:, :, :3] * a, src[:, :, 3:4]], axis=-1)

    out_roi = np.zeros((ry1 - ry0, rx1 - rx0, 4), dtype=np.float32)
    for ch in range(4):
        out_roi[:, :, ch] = ndimage.map_coordinates(
            premul[:, :, ch], [sy, sx], order=1, mode="constant", cval=0.0
        )

    oa = out_roi[:, :, 3:4] / 255.0
    rgb = np.where(oa > 1e-4, out_roi[:, :, :3] / np.maximum(oa, 1e-4), 0.0)
    rgba_roi = np.concatenate([np.clip(rgb, 0, 255), np.clip(out_roi[:, :, 3:4], 0, 255)], axis=-1)

    out = np.zeros((canvas_h, canvas_w, 4), dtype=np.uint8)
    out[ry0:ry1, rx0:rx1] = rgba_roi.astype(np.uint8)
    return Image.fromarray(out, mode="RGBA")


def transform_part(
    part_img: Image.Image,
    pivot: tuple,
    angle_deg: float,
    scale_x: float,
    scale_y: float,
    canvas_w: int,
    canvas_h: int,
    dst_pivot: tuple,
) -> Image.Image:
    src = np.asarray(part_img, dtype=np.float32)
    px, py = pivot
    dpx, dpy = dst_pivot

    yy, xx = np.mgrid[0:canvas_h, 0:canvas_w].astype(np.float32)
    dx = xx - dpx
    dy = yy - dpy

    rad = math.radians(-angle_deg)
    ca, sa = math.cos(rad), math.sin(rad)
    ux = (dx * ca - dy * sa) / scale_x
    uy = (dx * sa + dy * ca) / scale_y
    sx = ux + px
    sy = uy + py

    a = src[:, :, 3:4] / 255.0
    premul = np.concatenate([src[:, :, :3] * a, src[:, :, 3:4]], axis=-1)
    out = np.zeros((canvas_h, canvas_w, 4), dtype=np.float32)
    for ch in range(4):
        out[:, :, ch] = ndimage.map_coordinates(
            premul[:, :, ch], [sy, sx], order=1, mode="constant", cval=0.0
        )
    oa = out[:, :, 3:4] / 255.0
    rgb = np.where(oa > 1e-4, out[:, :, :3] / np.maximum(oa, 1e-4), 0.0)
    rgba = np.concatenate([np.clip(rgb, 0, 255), np.clip(out[:, :, 3:4], 0, 255)], axis=-1)
    return Image.fromarray(rgba.astype(np.uint8), mode="RGBA")


def compute_exact_mouth(parts, params, ox=88.0, oy=74.0):
    """Compute exact (mouth_x, mouth_y) in render_pose canvas coordinates!"""
    body_dx = params.get("body_dx", 0.0)
    body_dy = params.get("body_dy", 0.0)
    body_tilt = params.get("body_tilt", 0.0)
    body_sx = params.get("body_sx", 1.0)
    body_sy = params.get("body_sy", 1.0)
    tcx, tcy = parts["torso_center"]

    hp = parts["head_pivot"]
    lx = (hp[0] - tcx) * body_sx
    ly = (hp[1] - tcy) * body_sy
    rad_b = math.radians(body_tilt)
    head_dst_x = ox + tcx + (lx * math.cos(rad_b) - ly * math.sin(rad_b)) + body_dx + params.get("head_dx", 0.0)
    head_dst_y = oy + tcy + (lx * math.sin(rad_b) + ly * math.cos(rad_b)) + body_dy + params.get("head_dy", 0.0)

    ml = parts["mouth_local"]
    mdx = ml[0] - hp[0]
    mdy = ml[1] - hp[1]
    rad_h = math.radians(params["head_tilt"])
    mx = head_dst_x + (mdx * math.cos(rad_h) - mdy * math.sin(rad_h))
    my = head_dst_y + (mdx * math.sin(rad_h) + mdy * math.cos(rad_h))
    return (mx, my)


def render_pose(parts, params, canvas_w=520, canvas_h=420):
    ox, oy = 88.0, 74.0
    body_dx = params.get("body_dx", 0.0)
    body_dy = params.get("body_dy", 0.0)
    body_tilt = params.get("body_tilt", 0.0)
    body_sx = params.get("body_sx", 1.0)
    body_sy = params.get("body_sy", 1.0)

    tcx, tcy = parts["torso_center"]

    def body_point(local_pt):
        lx = (local_pt[0] - tcx) * body_sx
        ly = (local_pt[1] - tcy) * body_sy
        rad = math.radians(body_tilt)
        rx = lx * math.cos(rad) - ly * math.sin(rad)
        ry = lx * math.sin(rad) + ly * math.cos(rad)
        return (ox + tcx + rx + body_dx, oy + tcy + ry + body_dy)

    canvas = Image.new("RGBA", (canvas_w, canvas_h), (0, 0, 0, 0))

    # 1. Back Layer: Tail
    tail_dst = body_point(parts["tail_pivot"])
    canvas = Image.alpha_composite(canvas, warp_tail_wave(
        parts["tail"], parts["tail_pivot"],
        params["tail_base"] + body_tilt * 0.55, params["tail_wave"],
        canvas_w, canvas_h, tail_dst
    ))

    # 2. Far Legs (true feline hock pivot at (-24, 36) for hind legs, wrist (0, 38) for front legs!)
    hind_lift_y = params.get("hind_lift_y", params.get("leg_lift_y", 0.0))
    front_lift_y = params.get("front_lift_y", params.get("leg_lift_y", 0.0))
    far_hind_dst = body_point((parts["hind_pivot"][0] + 28.0, parts["hind_pivot"][1] - 5.0 - hind_lift_y))
    canvas = Image.alpha_composite(canvas, warp_leg_articulated(
        parts["hind_far"], parts["hind_pivot"],
        params["fh_ang"], params["fh_knee"],
        canvas_w, canvas_h, far_hind_dst, joint_x=-24.0, joint_y=36.0
    ))

    far_front_dst = body_point((parts["front_pivot"][0] + 22.0, parts["front_pivot"][1] - 5.0 - front_lift_y))
    canvas = Image.alpha_composite(canvas, warp_leg_articulated(
        parts["front_far"], parts["front_pivot"],
        params["ff_ang"], params["ff_knee"],
        canvas_w, canvas_h, far_front_dst, joint_x=0.0, joint_y=38.0
    ))

    # 3. Sealed Torso + Hanging Primordial Pouch (小肚腩 with subtle inertia bounce!)
    torso_dst = (ox + tcx + body_dx, oy + tcy + body_dy)
    canvas = Image.alpha_composite(canvas, transform_part(
        parts["torso"], parts["torso_center"],
        body_tilt, body_sx, body_sy,
        canvas_w, canvas_h, torso_dst
    ))
    pouch_dst = body_point(parts["pouch_pivot"])
    pouch_dst = (pouch_dst[0] + params.get("pouch_dx", 0.0), pouch_dst[1] + params.get("pouch_dy", 0.0))
    canvas = Image.alpha_composite(canvas, transform_part(
        parts["pouch"], parts["pouch_pivot"],
        body_tilt + params.get("pouch_tilt", 0.0),
        body_sx * params.get("pouch_sx", 1.0),
        body_sy * params.get("pouch_sy", 1.0),
        canvas_w, canvas_h, pouch_dst
    ))

    # 4. Near Legs
    near_hind_dst = body_point((parts["hind_pivot"][0], parts["hind_pivot"][1] - hind_lift_y))
    canvas = Image.alpha_composite(canvas, warp_leg_articulated(
        parts["hind_near"], parts["hind_pivot"],
        params["nh_ang"], params["nh_knee"],
        canvas_w, canvas_h, near_hind_dst, joint_x=-24.0, joint_y=36.0
    ))

    near_front_dst = body_point((parts["front_pivot"][0], parts["front_pivot"][1] - front_lift_y))
    canvas = Image.alpha_composite(canvas, warp_leg_articulated(
        parts["front_near"], parts["front_pivot"],
        params["nf_ang"], params["nf_knee"],
        canvas_w, canvas_h, near_front_dst, joint_x=0.0, joint_y=38.0
    ))

    # 5. Front Layer: Head
    head_dst = body_point(parts["head_pivot"])
    head_dst = (head_dst[0] + params.get("head_dx", 0.0), head_dst[1] + params.get("head_dy", 0.0))
    canvas = Image.alpha_composite(canvas, transform_part(
        parts["head"], parts["head_pivot"],
        params["head_tilt"], 1.0, 1.0,
        canvas_w, canvas_h, head_dst
    ))
    return canvas


def generate_cycles(sheet_path: str, out_dir: str, preview_dir: str):
    base = extract_clean_base_cat(sheet_path)
    parts = build_parts(base)

    # --- A. 12-FRAME ULTRA-FLUID WALK CYCLE (TRUE FELINE HIND-LEG HOCK ANATOMY!) ---
    walk_frames_hi = []
    n_walk = 12
    for i in range(n_walk):
        ph = (i / float(n_walk)) * 2.0 * math.pi

        def front_walk_leg(p):
            s = math.sin(p)
            c = math.cos(p)
            ang = -(s * 26.0) if s >= 0 else -(s * 22.0)
            # Front wrist bends BACKWARD (+clockwise) when lifting forward!
            wrist = max(0.0, c) * 24.0
            return ang, wrist

        def hind_walk_leg(p):
            s = math.sin(p)
            c = math.cos(p)
            # Forward step (-angle) -> backward push (+angle)
            ang = -(s * 22.0) if s >= 0 else -(s * 24.0)
            # TRUE FELINE HOCK: folds FORWARD (-counter-clockwise) as paw swings forward under belly,
            # straightens slightly (+clockwise) during backward push-off!
            hock = -max(0.0, c) * 18.0 + max(0.0, -s) * 8.0
            return ang, hock

        nh_ang, nh_knee = hind_walk_leg(ph + 0.0)
        nf_ang, nf_knee = front_walk_leg(ph + math.pi * 0.55)
        fh_ang, fh_knee = hind_walk_leg(ph + math.pi)
        ff_ang, ff_knee = front_walk_leg(ph + math.pi * 1.55)

        bob = -abs(math.sin(ph)) * 4.5
        params = {
            "body_dx": 0.0,
            "body_dy": bob,
            "body_tilt": math.sin(ph) * 1.8,
            "body_sx": 1.0,
            "body_sy": 1.0,
            "pouch_dx": math.sin(ph - 0.5) * 2.2,
            "pouch_dy": math.sin(ph * 2.0 - 0.7) * 1.8,
            "pouch_tilt": math.sin(ph - 0.6) * 4.5,
            "tail_base": -12.0 + math.sin(ph - 0.4) * 14.0,
            "tail_wave": math.sin(ph - 1.3) * 18.0,
            "nh_ang": nh_ang, "nh_knee": nh_knee,
            "nf_ang": nf_ang, "nf_knee": nf_knee,
            "fh_ang": fh_ang, "fh_knee": fh_knee,
            "ff_ang": ff_ang, "ff_knee": ff_knee,
            "head_tilt": -math.sin(ph) * 1.8,
        }
        walk_frames_hi.append(render_pose(parts, params))

    # --- B. 12-FRAME FELINE ROTARY PARKOUR GALLOP (TRUE CAT HIND HOCKS!) ---
    run_frames_hi = []
    n_run = 12
    for i in range(n_run):
        ph = (i / float(n_run)) * 2.0 * math.pi
        stretch = math.sin(ph)          # +1 flying stretch; -1 coiled under belly
        stretch_lag = math.sin(ph - 0.35)
        vel = math.cos(ph)

        # Front pair: reach straight FORWARD (-angle) on stretch; curl wrists BACK (+bend) when tucked!
        nf_ang = -stretch * 38.0 - 4.0
        ff_ang = -stretch_lag * 36.0 - 2.0
        nf_knee = max(0.0, -stretch) * 34.0 + max(0.0, vel) * 10.0
        ff_knee = max(0.0, -stretch_lag) * 32.0 + 6.0

        # Hind pair (TRUE CAT ANATOMY around exact hock bone (-24, 36)!):
        #   stretch > 0 (flying leap): thighs kick straight BACK (+32 deg), hocks EXTEND straight (+20 deg)
        #   stretch < 0 (coiled tuck): thighs swing moderately FORWARD (-20 deg) keeping the sharp heel behind,
        #                              and the lower foot folds cleanly FORWARD (-26 deg) around the real hock!
        nh_ang = (+stretch * 32.0 + 4.0) if stretch >= 0 else (+stretch * 20.0 + 4.0)
        fh_ang = (+stretch_lag * 30.0 + 2.0) if stretch_lag >= 0 else (+stretch_lag * 18.0 + 2.0)
        nh_knee = -max(0.0, -stretch) * 26.0 + max(0.0, stretch) * 20.0
        fh_knee = -max(0.0, -stretch_lag) * 24.0 + max(0.0, stretch_lag) * 18.0

        params = {
            "body_dx": 0.0,
            "body_dy": -max(0.0, stretch) * 14.0 + max(0.0, -stretch) * 8.0,
            "body_tilt": -vel * 7.5,
            "body_sx": 1.0 + stretch * 0.10,
            "body_sy": 1.0 - stretch * 0.06,
            # Authentic feline gusset physics: primordial pouch pulls TAUT/FLAT when hind legs stretch back (stretch > 0),
            # and hangs/bunches loosely in front of hind thigh when coiled (stretch < 0)!
            "pouch_dy": -max(0.0, stretch) * 5.0 + max(0.0, -stretch) * 2.5,
            "pouch_sy": 1.0 - max(0.0, stretch) * 0.45,
            "pouch_tilt": -stretch * 8.0,
            "tail_base": -44.0 + stretch * 14.0,
            "tail_wave": math.sin(ph - 1.0) * 18.0,
            "nh_ang": nh_ang, "nh_knee": nh_knee,
            "nf_ang": nf_ang, "nf_knee": nf_knee,
            "fh_ang": fh_ang, "fh_knee": fh_knee,
            "ff_ang": ff_ang, "ff_knee": ff_knee,
            "head_tilt": vel * 2.0,
        }
        run_frames_hi.append(render_pose(parts, params))

    def save_cycle(frames, prefix, canvas_size=256, bottom_margin=10):
        union = None
        for f in frames:
            bb = f.getbbox()
            if bb:
                if union is None:
                    union = list(bb)
                else:
                    union[0] = min(union[0], bb[0])
                    union[1] = min(union[1], bb[1])
                    union[2] = max(union[2], bb[2])
                    union[3] = max(union[3], bb[3])
        ux0, uy0, ux1, uy1 = union
        uw, uh = ux1 - ux0, uy1 - uy0
        scale = min(244.0 / uw, 212.0 / uh)
        nw = max(1, int(round(uw * scale)))
        nh = max(1, int(round(uh * scale)))
        ox = (canvas_size - nw) // 2
        oy = max(2, canvas_size - bottom_margin - nh)

        out_imgs = []
        os.makedirs(out_dir, exist_ok=True)
        for idx, f in enumerate(frames, start=1):
            crop = f.crop((ux0, uy0, ux1, uy1))
            arr = np.asarray(crop, dtype=np.float32)
            a = arr[:, :, 3:4] / 255.0
            pm = np.concatenate([arr[:, :, :3] * a, arr[:, :, 3:4]], axis=-1)
            r_pm = Image.fromarray(np.clip(pm, 0, 255).astype(np.uint8), mode="RGBA").resize((nw, nh), Image.LANCZOS)
            ra = np.asarray(r_pm, dtype=np.float32)
            alpha = ra[:, :, 3:4] / 255.0
            rgb = np.where(alpha > 1e-4, ra[:, :, :3] / np.maximum(alpha, 1e-4), 0.0)
            clean = Image.fromarray(np.concatenate([np.clip(rgb, 0, 255), ra[:, :, 3:4]], axis=-1).astype(np.uint8), mode="RGBA")

            c = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
            c.paste(clean, (ox, oy), clean)
            out_path = os.path.join(out_dir, f"{prefix}_{idx}.png")
            c.save(out_path, "PNG", optimize=True)
            out_imgs.append(c)
        print(f"Saved {len(out_imgs)} rigged frames for '{prefix}_1..{len(out_imgs)}'")
        return out_imgs

    w_imgs = save_cycle(walk_frames_hi, "walk")
    r_imgs = save_cycle(run_frames_hi, "run")

    # --- C. 5 SIGNATURE NUONUO ACTION SPRITES (WITH EXACT MOUTH-LOCKED HAIR TIE!) ---
    def draw_hair_tie_clamped(img: Image.Image, paw_x: float, paw_y: float, mouth_x: float, mouth_y: float, stretched: bool):
        """
        Draw a realistic comic black elastic hair tie pinned under front paws at (paw_x, paw_y)
        AND clamped directly into Nuonuo's exact mouth at (mouth_x, mouth_y)!
        """
        tie = Image.new("RGBA", img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(tie)

        # Build a smooth elastic band loop connecting the pinned paw base straight up into her exact mouth!
        dx = mouth_x - paw_x
        dy = mouth_y - paw_y
        dist = max(12.0, math.hypot(dx, dy))
        # Unit vector along band & perpendicular width
        ux, uy = dx / dist, dy / dist
        px_n, py_n = -uy, ux

        pts = []
        n_pts = 36
        # Width narrows cleanly when pulled taut in pounce_bite_2, rounder when chomping down in pounce_bite_1
        half_w = 13.0 if stretched else 19.0
        for k in range(n_pts):
            ang = (k / float(n_pts)) * 2.0 * math.pi
            # Parametric closed loop: along-axis s in [0..1] (0 = paws, 1 = mouth), perp offset p
            s = 0.5 - 0.5 * math.cos(ang)       # 0 at paw end, 1 at mouth end
            side = math.sin(ang)                # -1 .. +1 across band width
            # Pinch tighter right inside the mouth (s -> 1) and flatten nicely under paws (s -> 0)!
            taper = (1.0 - 0.72 * (s ** 1.6)) * (0.85 + 0.15 * math.sin(s * math.pi))
            w_off = side * half_w * taper
            bx = paw_x + dx * s + px_n * w_off
            by = paw_y + dy * s + py_n * w_off
            pts.append((bx, by))
        pts.append(pts[0])

        # Soft shadow under pinned paw base
        d.ellipse([paw_x - 20, paw_y - 4, paw_x + 20, paw_y + 10], fill=(24, 20, 26, 65))
        # Crisp braided black rubber band
        d.line(pts, fill=(30, 26, 34, 255), width=8, joint="curve")
        d.line(pts, fill=(88, 80, 100, 255), width=2, joint="curve")
        return Image.alpha_composite(img, tie)

    def save_single_pose(hi_img: Image.Image, name: str, max_w=240, max_h=228, align="bottom", bottom_margin=10):
        bb = hi_img.getbbox()
        crop = hi_img.crop(bb)
        cw, ch = crop.size
        scale = min(max_w / cw, max_h / ch)
        nw = max(1, int(round(cw * scale)))
        nh = max(1, int(round(ch * scale)))
        arr = np.asarray(crop, dtype=np.float32)
        a = arr[:, :, 3:4] / 255.0
        pm = np.concatenate([arr[:, :, :3] * a, arr[:, :, 3:4]], axis=-1)
        r_pm = Image.fromarray(np.clip(pm, 0, 255).astype(np.uint8), mode="RGBA").resize((nw, nh), Image.LANCZOS)
        ra = np.asarray(r_pm, dtype=np.float32)
        alpha = ra[:, :, 3:4] / 255.0
        rgb = np.where(alpha > 1e-4, ra[:, :, :3] / np.maximum(alpha, 1e-4), 0.0)
        clean = Image.fromarray(np.concatenate([np.clip(rgb, 0, 255), ra[:, :, 3:4]], axis=-1).astype(np.uint8), mode="RGBA")
        c = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
        ox = (256 - nw) // 2
        oy = (256 - nh) // 2 if align == "center" else max(2, 256 - bottom_margin - nh)
        c.paste(clean, (ox, oy), clean)
        out_path = os.path.join(out_dir, f"{name}.png")
        c.save(out_path, "PNG", optimize=True)
        print(f"Saved signature pose {out_path}")
        return c

    # 1. wall_kick: Explosive Hollow-Knight wall-kick rebound!
    #    Hind legs coiled tightly pressing hard into the wall like a loaded spring;
    #    front paws & head driving eagerly AWAY from the wall for raw launch energy!
    wk_raw = render_pose(parts, {
        "body_dx": 16.0, "body_dy": 16.0,
        "body_tilt": -64.0,
        "body_sx": 0.90, "body_sy": 1.06,
        "pouch_dy": -2.0, "pouch_sy": 0.85,
        "tail_base": -22.0, "tail_wave": 28.0,
        "nh_ang": -76.0, "nh_knee": -36.0,
        "fh_ang": -66.0, "fh_knee": -30.0,
        "nf_ang": -50.0, "nf_knee": 24.0,
        "ff_ang": -42.0, "ff_knee": 20.0,
        "head_tilt": -18.0, "head_dx": -6.0, "head_dy": -6.0,
    }, canvas_w=560, canvas_h=520)
    wk_img = save_single_pose(wk_raw.transpose(Image.FLIP_LEFT_RIGHT), "wall_kick", max_w=228, max_h=236, align="center")

    # 2. skid_drift: Whole body crouched low & flat skimming the ground, all 4 paws planted level!
    skid_drift_hi = render_pose(parts, {
        "body_dx": 0.0, "body_dy": 26.0,
        "body_tilt": 0.0,
        "body_sx": 1.08, "body_sy": 0.85,
        "hind_lift_y": 19.0, "front_lift_y": 26.0,
        "tail_base": -56.0, "tail_wave": 16.0,
        "nh_ang": -18.0, "nh_knee": -32.0,
        "fh_ang": -10.0, "fh_knee": -28.0,
        "nf_ang": 14.0, "nf_knee": -46.0,
        "ff_ang": 20.0, "ff_knee": -42.0,
        "head_tilt": -1.5, "head_dy": 10.0,
    })
    sd_img = save_single_pose(skid_drift_hi, "skid_drift", max_w=246, max_h=168, align="bottom", bottom_margin=10)

    # 3. stalk_crouch: Authentic feline predatory stalk — chest pressed super low, haunches coiled low,
    #    all 4 paws grounded flat on the same floor plane, tail stretched low behind!
    stalk_hi = render_pose(parts, {
        "body_dx": 0.0, "body_dy": 26.0,
        "body_tilt": 1.5,
        "body_sx": 1.08, "body_sy": 0.84,
        "hind_lift_y": 15.0, "front_lift_y": 26.0,
        "tail_base": -76.0, "tail_wave": -10.0,
        "nh_ang": -24.0, "nh_knee": -32.0,
        "fh_ang": -16.0, "fh_knee": -28.0,
        "nf_ang": 18.0, "nf_knee": -34.0,
        "ff_ang": 24.0, "ff_knee": -30.0,
        "head_tilt": 2.0, "head_dy": 11.0,
    })
    st_img = save_single_pose(stalk_hi, "stalk_crouch", max_w=246, max_h=168, align="bottom", bottom_margin=10)

    # 4. pounce_bite_1: Authentic feline low-crouch feeding/hunting bite!
    #    All 4 paws grounded flat & level on the floor, hindquarters anchored low (NEVER lifted up!).
    #    Front paws pin the black hair tie flat on the floor; head dips down chomping right on it!
    bite1_params = {
        "body_dx": 0.0, "body_dy": 26.0,
        "body_tilt": -1.0,
        "body_sx": 1.05, "body_sy": 0.87,
        "hind_lift_y": 20.0, "front_lift_y": 26.0,
        "tail_base": -52.0, "tail_wave": 16.0,
        "nh_ang": -20.0, "nh_knee": -32.0,
        "fh_ang": -12.0, "fh_knee": -28.0,
        "nf_ang": 12.0, "nf_knee": -44.0,
        "ff_ang": 18.0, "ff_knee": -40.0,
        "head_tilt": 16.0, "head_dx": 2.0, "head_dy": 12.0,
    }
    bite1_base = render_pose(parts, bite1_params)
    m1x, m1y = compute_exact_mouth(parts, bite1_params)
    b1_arr = np.asarray(bite1_base)
    ys1, xs1 = np.where(b1_arr[:, :, 3] > 120)
    floor_y1 = float(np.max(ys1))
    front_paw_xs1 = xs1[(ys1 >= floor_y1 - 8) & (xs1 > 280)]
    paw1_x = float(np.percentile(front_paw_xs1, 65)) if len(front_paw_xs1) else 348.0
    paw1_y = floor_y1 - 4.0
    bite1_hi = draw_hair_tie_clamped(bite1_base, paw_x=paw1_x, paw_y=paw1_y, mouth_x=m1x, mouth_y=m1y + 2.0, stretched=False)
    b1_img = save_single_pose(bite1_hi, "pounce_bite_1", max_w=246, max_h=172, align="bottom", bottom_margin=10)

    # 5. pounce_bite_2: Whole body & all 4 paws stay rock-solid LOW & FLAT on the floor while head pulls
    #    back & up, stretching the elastic black hair tie taut between pinned front paws and mouth!
    bite2_params = {
        "body_dx": 0.0, "body_dy": 25.0,
        "body_tilt": -1.5,
        "body_sx": 1.04, "body_sy": 0.88,
        "hind_lift_y": 21.0, "front_lift_y": 26.0,
        "tail_base": -44.0, "tail_wave": 22.0,
        "nh_ang": -20.0, "nh_knee": -32.0,
        "fh_ang": -12.0, "fh_knee": -28.0,
        "nf_ang": 12.0, "nf_knee": -44.0,
        "ff_ang": 18.0, "ff_knee": -40.0,
        "head_tilt": 2.0, "head_dx": -4.0, "head_dy": 3.0,
    }
    bite2_base = render_pose(parts, bite2_params)
    m2x, m2y = compute_exact_mouth(parts, bite2_params)
    b2_arr = np.asarray(bite2_base)
    ys2, xs2 = np.where(b2_arr[:, :, 3] > 120)
    floor_y2 = float(np.max(ys2))
    front_paw_xs2 = xs2[(ys2 >= floor_y2 - 8) & (xs2 > 280)]
    paw2_x = float(np.percentile(front_paw_xs2, 65)) if len(front_paw_xs2) else 348.0
    paw2_y = floor_y2 - 4.0
    bite2_hi = draw_hair_tie_clamped(bite2_base, paw_x=paw2_x, paw_y=paw2_y, mouth_x=m2x, mouth_y=m2y + 2.0, stretched=True)
    b2_img = save_single_pose(bite2_hi, "pounce_bite_2", max_w=246, max_h=172, align="bottom", bottom_margin=10)

    # 6. 6-FRAME ULTRA-SMOOTH EATING CYCLE (eat_bowl_1..6, union-stabilized for ZERO body jitter!)
    #    - Entire body & soft belly pouch lie COMPLETELY FLAT on the ground ("整个身子全部趴到地上")!
    #    - Head & ears plunge deep into the Homerunpet Real bowl LOWER than her rounded rump ("头的高度比屁股还低")!
    #    - Expressive focused/closed eating eyes, smooth continuous dip-chomp-crunch-gulp head/cheek/shoulder motion,
    #      gentle happy tail swish, and subtle crunch sparks right at her nose!
    def render_eat_pose(p_dict: dict):
        ox, oy = 88.0, 74.0
        canvas_w, canvas_h = 540, 440
        body_dx = p_dict.get("body_dx", 0.0)
        body_dy = p_dict.get("body_dy", 0.0)
        body_tilt = p_dict.get("body_tilt", 0.0)
        body_sx = p_dict.get("body_sx", 1.0)
        body_sy = p_dict.get("body_sy", 1.0)
        tcx, tcy = parts["torso_center"]

        def body_pt(local_pt):
            lx = (local_pt[0] - tcx) * body_sx
            ly = (local_pt[1] - tcy) * body_sy
            rad = math.radians(body_tilt)
            return (ox + tcx + lx * math.cos(rad) - ly * math.sin(rad) + body_dx,
                    oy + tcy + lx * math.sin(rad) + ly * math.cos(rad) + body_dy)

        canvas = Image.new("RGBA", (canvas_w, canvas_h), (0, 0, 0, 0))
        # Tail resting low & softly swishing behind
        tail_dst = body_pt(parts["tail_pivot"])
        canvas = Image.alpha_composite(canvas, warp_tail_wave(
            parts["tail"], parts["tail_pivot"],
            p_dict["tail_base"] + body_tilt * 0.45, p_dict["tail_wave"],
            canvas_w, canvas_h, tail_dst
        ))
        hind_lift_y = p_dict["hind_lift_y"]
        front_lift_y = p_dict["front_lift_y"]
        # Far legs tucked completely flat on floor
        canvas = Image.alpha_composite(canvas, warp_leg_articulated(
            parts["hind_far"], parts["hind_pivot"], p_dict["fh_ang"], p_dict["fh_knee"],
            canvas_w, canvas_h, body_pt((parts["hind_pivot"][0] + 28.0, parts["hind_pivot"][1] - 5.0 - hind_lift_y)),
            joint_x=-24.0, joint_y=36.0
        ))
        canvas = Image.alpha_composite(canvas, warp_leg_articulated(
            parts["front_far"], parts["front_pivot"], p_dict["ff_ang"], p_dict["ff_knee"],
            canvas_w, canvas_h, body_pt((parts["front_pivot"][0] + 22.0, parts["front_pivot"][1] - 5.0 - front_lift_y)),
            joint_x=0.0, joint_y=38.0
        ))
        # Torso + squished-flat primordial pouch resting directly on floor!
        canvas = Image.alpha_composite(canvas, transform_part(
            parts["torso"], parts["torso_center"], body_tilt, body_sx, body_sy,
            canvas_w, canvas_h, (ox + tcx + body_dx, oy + tcy + body_dy)
        ))
        pouch_dst = body_pt(parts["pouch_pivot"])
        canvas = Image.alpha_composite(canvas, transform_part(
            parts["pouch"], parts["pouch_pivot"], body_tilt, body_sx * 1.02, body_sy * 0.72,
            canvas_w, canvas_h, (pouch_dst[0], pouch_dst[1] - 2.0)
        ))
        # Near legs folded flat on floor
        canvas = Image.alpha_composite(canvas, warp_leg_articulated(
            parts["hind_near"], parts["hind_pivot"], p_dict["nh_ang"], p_dict["nh_knee"],
            canvas_w, canvas_h, body_pt((parts["hind_pivot"][0], parts["hind_pivot"][1] - hind_lift_y)),
            joint_x=-24.0, joint_y=36.0
        ))
        canvas = Image.alpha_composite(canvas, warp_leg_articulated(
            parts["front_near"], parts["front_pivot"], p_dict["nf_ang"], p_dict["nf_knee"],
            canvas_w, canvas_h, body_pt((parts["front_pivot"][0], parts["front_pivot"][1] - front_lift_y)),
            joint_x=0.0, joint_y=38.0
        ))
        # Smooth rounded fluffy white fur bridge seamlessly covering the torso shoulder crease!
        hd = body_pt(parts["head_pivot"])
        hd = (hd[0] + p_dict.get("head_dx", 0.0), hd[1] + p_dict.get("head_dy", 0.0))
        sh = body_pt((202.0, 96.0))
        neck = Image.new("RGBA", (canvas_w, canvas_h), (0, 0, 0, 0))
        nd = ImageDraw.Draw(neck)
        nbox = [sh[0] - 24, sh[1] - 6, hd[0] + 18, hd[1] + 30]
        nd.ellipse(nbox, fill=(246, 243, 236, 255))
        nd.arc(nbox, start=258, end=336, fill=(64, 52, 46, 255), width=3)
        canvas = Image.alpha_composite(canvas, neck)

        # Blissfully focused closed-eye eating head with smooth cheek chomp squash!
        canvas = Image.alpha_composite(canvas, transform_part(
            parts["head_eat_closed"], parts["head_pivot"],
            p_dict["head_tilt"],
            0.96 * p_dict.get("head_sx", 1.0),
            0.96 * p_dict.get("head_sy", 1.0),
            canvas_w, canvas_h, hd
        ))

        # Crisp tiny golden manga chew-crunch lines popping cleanly ABOVE her lowered head / bowl rim (never on face!)
        spark_phase = p_dict.get("spark_phase", 0)
        if spark_phase > 0:
            sp = Image.new("RGBA", (canvas_w, canvas_h), (0, 0, 0, 0))
            sd = ImageDraw.Draw(sp)
            # Clean open air above-right of her bowed ears/snout
            ax = hd[0] + 52
            ay = hd[1] - 46
            rays = [(-14, -6, -24, -14), (2, -12, 4, -24), (18, -6, 28, -14)] if spark_phase == 1 else \
                   [(-18, -10, -30, -20), (2, -16, 5, -30), (22, -10, 34, -20)]
            for x0, y0, x1, y1 in rays:
                sd.line([(ax + x0, ay + y0), (ax + x1, ay + y1)], fill=(58, 45, 39, 220), width=5)
                sd.line([(ax + x0, ay + y0), (ax + x1, ay + y1)], fill=(255, 224, 118, 255), width=2)
            canvas = Image.alpha_composite(canvas, sp)
        return canvas

    eat_frames_hi = []
    n_eat = 6
    for i in range(n_eat):
        ph = (i / float(n_eat)) * 2.0 * math.pi
        dip = math.sin(ph)          # +1 deepest plunge chomp, -1 slight crunch lift
        crunch = math.cos(ph * 2.0) # lively double-beat jaw/cheek chew pulse!
        eat_p = {
            "body_dx": 0.0,
            "body_dy": 38.0 + dip * 1.4,
            "body_tilt": 1.0 + dip * 1.0,
            "body_sx": 1.07 + crunch * 0.015,
            "body_sy": 0.90 - crunch * 0.015,
            "hind_lift_y": 32.0,
            "front_lift_y": 38.0,
            "tail_base": -80.0 + math.sin(ph - 0.5) * 10.0,
            "tail_wave": math.cos(ph) * 16.0,
            "nh_ang": -24.0, "nh_knee": -46.0,
            "fh_ang": -14.0, "fh_knee": -40.0,
            "nf_ang": 30.0, "nf_knee": -62.0,
            "ff_ang": 36.0, "ff_knee": -56.0,
            "head_tilt": 45.0 + dip * 5.5,
            "head_dx": 13.0 + dip * 2.5,
            "head_dy": 33.0 + dip * 4.5,
            "head_sx": 1.0 + max(0.0, crunch) * 0.042,
            "head_sy": 1.0 - max(0.0, crunch) * 0.036,
            "spark_phase": 1 if i == 2 else (2 if i == 3 else 0),
        }
        eat_frames_hi.append(render_eat_pose(eat_p))

    e_imgs = save_cycle(eat_frames_hi, "eat_bowl", canvas_size=256, bottom_margin=10)

    # Optional visual verification strips when preview_dir is provided
    if preview_dir:
        os.makedirs(preview_dir, exist_ok=True)
        sig_cell = 230
        sig_strip = Image.new("RGB", (6 * sig_cell, sig_cell), (38, 44, 54))
        for i, im in enumerate([wk_img, sd_img, st_img, b1_img, b2_img, e_imgs[2]]):
            sm = im.resize((210, 210), Image.LANCZOS)
            sig_strip.paste(sm, (i * sig_cell + 10, 10), sm)
        sig_strip.save(os.path.join(preview_dir, "rigged_signature.png"), "PNG")

        eat_strip = Image.new("RGB", (6 * 220, 220), (38, 44, 54))
        for i, im in enumerate(e_imgs):
            sm = im.resize((204, 204), Image.LANCZOS)
            eat_strip.paste(sm, (i * 220 + 8, 8), sm)
            ImageDraw.Draw(eat_strip).text((i * 220 + 8, 6), f"eat_{i+1}", fill=(255, 255, 0))
        eat_strip.save(os.path.join(preview_dir, "verify_eat_6frames.png"), "PNG")

        cell = 200
        strip = Image.new("RGB", (6 * cell, 4 * cell), (38, 44, 54))
        all_rows = [w_imgs[:6], w_imgs[6:], r_imgs[:6], r_imgs[6:]]
        for row_idx, imgs in enumerate(all_rows):
            for col_idx, im in enumerate(imgs):
                sm = im.resize((184, 184), Image.LANCZOS)
                strip.paste(sm, (col_idx * cell + 8, row_idx * cell + 8), sm)
        strip.save(os.path.join(preview_dir, "rigged_24.png"), "PNG")

        rc = Image.new("RGB", (6 * 256, 256), (38, 44, 54))
        for idx, rnum in enumerate([3, 4, 5, 9, 10, 11]):
            im = r_imgs[rnum - 1]
            rc.paste(im, (idx * 256, 0), im)
            ImageDraw.Draw(rc).text((idx * 256 + 8, 8), f"run_{rnum}", fill=(255, 255, 0))
        rc.save(os.path.join(preview_dir, "run_closeup.png"), "PNG")
    print(f"Exact bite1 mouth=({m1x:.1f},{m1y:.1f}), bite2 mouth=({m2x:.1f},{m2y:.1f})")


if __name__ == "__main__":
    import argparse

    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser = argparse.ArgumentParser(description="Generate rigged 2D sprites for NuonuoPet.")
    parser.add_argument("sheet", help="Path to the chroma-green side-profile base cat sheet.")
    parser.add_argument(
        "--out-dir",
        default=os.path.join(repo_root, "assets"),
        help="Output directory for generated PNG sprites (default: ./assets).",
    )
    parser.add_argument(
        "--preview-dir",
        default="",
        help="Optional directory to save sprite contact sheets for visual inspection.",
    )
    args = parser.parse_args()
    generate_cycles(args.sheet, args.out_dir, args.preview_dir)
