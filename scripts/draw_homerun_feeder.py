"""
Generate hand-inked comic-style sprites for the Homerunpet Real (霍曼 Real)
automatic cat feeder matching Nuonuo's warm comic ink outline (#3A2D27) and palette.

Default orientation faces LEFT (tower on right, white Dehua ceramic bowl protruding left)
so placing the feeder near the right corner of the taskbar/Dock naturally opens toward Nuonuo.
Flip horizontally when placed on the left side of the screen.
"""

import math
import os
import random
from PIL import Image, ImageDraw


INK = (58, 45, 39, 255)
INK_SOFT = (96, 82, 74, 255)
BODY_WHITE = (252, 250, 246, 255)
BODY_SHADE = (233, 229, 222, 255)
BODY_HI = (255, 255, 253, 255)
LID_TRIM = (224, 220, 214, 255)
HOPPER_GLASS = (236, 240, 244, 235)
HOPPER_TINT = (216, 222, 228, 255)
CHUTE_DARK = (74, 64, 60, 255)
CHUTE_INNER = (48, 40, 38, 255)
BOWL_WHITE = (255, 254, 250, 255)
BOWL_SHADE = (226, 230, 236, 255)
BOWL_INNER = (212, 218, 226, 255)
KIBBLE_DARK = (118, 72, 42, 255)
KIBBLE_MID = (152, 98, 56, 255)
KIBBLE_HI = (186, 130, 82, 255)


def draw_kibble_pellet(d: ImageDraw.ImageDraw, cx: float, cy: float, rx: float, ry: float, shade: int = 0):
    col = KIBBLE_MID if shade == 0 else (KIBBLE_DARK if shade == 1 else KIBBLE_HI)
    d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=col, outline=INK, width=3)
    d.ellipse([cx - rx * 0.45, cy - ry * 0.48, cx + rx * 0.15, cy + ry * 0.05], fill=(214, 166, 118, 175))


def render_homerun_feeder(mode: str, out_size: int = 256) -> Image.Image:
    """
    mode:
      - 'empty'      : standby LED, empty ceramic bowl
      - 'dispense_1' : glowing green dispense LED + falling kibble frame 1 + small mound + comic sound ticks
      - 'dispense_2' : glowing green dispense LED + falling kibble frame 2 + growing mound + comic sound ticks
      - 'full'       : standby LED, heaped full mound of kibble in ceramic bowl
      - 'half'       : standby LED, half-eaten mound in ceramic bowl
    """
    S = 4  # 4x supersampling (1024x1024 -> 256x256) for razor-sharp comic ink lines!
    W = out_size * S
    H = out_size * S
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    floor_y = 972  # Matches Nuonuo's bottom_margin=10 on 256px canvas (256-10=246 -> 984; base bottom ~972)
    ink_w = 11

    # --- 1. Soft floor contact shadow ---
    d.ellipse([96, floor_y - 26, 944, floor_y + 22], fill=(42, 34, 28, 54))

    # --- 2. Base tray extending forward-left to cradle the ceramic bowl ---
    # Back-right tower footprint: x = 448..904; front-left bowl tray: x = 116..520
    d.rounded_rectangle([144, floor_y - 96, 896, floor_y], radius=44, fill=BODY_SHADE, outline=INK, width=ink_w)
    d.rounded_rectangle([156, floor_y - 96, 888, floor_y - 26], radius=36, fill=BODY_WHITE, outline=None)
    # Re-stroke clean base outline
    d.rounded_rectangle([144, floor_y - 96, 896, floor_y], radius=44, fill=None, outline=INK, width=ink_w)

    # --- 3. Sleek Rounded White Homerunpet Real Main Tower (right side, x = 452..896, y = 178..floor_y) ---
    tx0, ty0, tx1, ty1 = 452, 186, 896, floor_y
    # Full white rounded body
    d.rounded_rectangle([tx0, ty0, tx1, ty1], radius=76, fill=BODY_WHITE, outline=INK, width=ink_w)
    # Soft right-side cylindrical volume shading (warm gray-cream)
    shade = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    sd.rounded_rectangle([tx1 - 122, ty0 + 18, tx1 - 8, ty1 - 14], radius=56, fill=(224, 219, 212, 175))
    # Subtle left specular rim highlight
    sd.rounded_rectangle([tx0 + 26, ty0 + 96, tx0 + 66, ty1 - 120], radius=18, fill=(255, 255, 255, 190))
    # Mask shading strictly inside tower rounded rect and ALPHA COMPOSITE (never overwrite white body!)
    tmask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(tmask).rounded_rectangle([tx0 + 6, ty0 + 6, tx1 - 6, ty1 - 6], radius=70, fill=255)
    shade_masked = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shade_masked.paste(shade, (0, 0), tmask)
    img = Image.alpha_composite(img, shade_masked)
    d = ImageDraw.Draw(img)

    # --- 4. Top Translucent Visual Kibble Hopper (upper half of Homerunpet Real tower!) ---
    hx0, hy0, hx1, hy1 = tx0 + 18, ty0 + 54, tx1 - 18, 548
    d.rounded_rectangle([hx0, hy0, hx1, hy1], radius=44, fill=HOPPER_GLASS, outline=INK_SOFT, width=6)

    # Fill visible kibble pellets inside the translucent hopper window!
    hopper_kibble = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hopper_kibble)
    rng = random.Random(2026)
    hd.rectangle([hx0, 352, hx1, hy1], fill=(176, 126, 84, 215))
    for _ in range(84):
        px = rng.uniform(hx0 + 22, hx1 - 22)
        py = rng.uniform(358, hy1 - 14)
        rx = rng.uniform(14, 22)
        ry = rng.uniform(10, 16)
        col = rng.choice([(136, 86, 52, 225), (162, 108, 66, 225), (188, 134, 86, 220)])
        hd.ellipse([px - rx, py - ry, px + rx, py + ry], fill=col, outline=(92, 58, 36, 175), width=3)
    # Alpha-composite frosted translucent white glaze + vertical specular shine OVER the kibble!
    glaze = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glaze)
    gd.rectangle([hx0, hy0, hx1, hy1], fill=(244, 248, 252, 118))
    gd.rounded_rectangle([hx0 + 28, hy0 + 22, hx0 + 78, hy1 - 22], radius=22, fill=(255, 255, 255, 175))
    hopper_layer = Image.alpha_composite(hopper_kibble, glaze)
    hmask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(hmask).rounded_rectangle([hx0 + 4, hy0 + 4, hx1 - 4, hy1 - 4], radius=40, fill=255)
    hopper_masked = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    hopper_masked.paste(hopper_layer, (0, 0), hmask)
    img = Image.alpha_composite(img, hopper_masked)
    d = ImageDraw.Draw(img)

    # Clean seam ring separating hopper and lower machine body
    d.line([(tx0 + 8, 558), (tx1 - 8, 558)], fill=INK_SOFT, width=7)
    d.line([(tx0 + 12, 567), (tx1 - 12, 567)], fill=(255, 255, 255, 210), width=4)

    # --- 5. Top Sealed Lid (360° silicone-sealed sleek flat-domed Homerunpet Real lid!) ---
    d.rounded_rectangle([tx0 - 6, ty0 - 24, tx1 + 6, ty0 + 62], radius=34, fill=BODY_WHITE, outline=INK, width=ink_w)
    # Subtle silicone seal groove line & top glossy rim
    d.line([(tx0 + 20, ty0 + 38), (tx1 - 20, ty0 + 38)], fill=LID_TRIM, width=8)
    d.rounded_rectangle([tx0 + 146, ty0 - 38, tx1 - 146, ty0 - 6], radius=14, fill=BODY_SHADE, outline=INK, width=8)

    # Re-stroke clean outer tower outline so seams stay razor-sharp
    d.rounded_rectangle([tx0, ty0, tx1, ty1], radius=76, fill=None, outline=INK, width=ink_w)

    # --- 6. Minimalist Front Details: Status LED + Subtle "REAL" Indicator Pill ---
    dispensing = mode in ("dispense_1", "dispense_2")
    led_cx, led_cy = 674, 628
    if dispensing:
        # Soft glowing emerald/mint dispense ring!
        d.ellipse([led_cx - 32, led_cy - 32, led_cx + 32, led_cy + 32], fill=(92, 224, 148, 95))
        d.ellipse([led_cx - 18, led_cy - 18, led_cx + 18, led_cy + 18], fill=(64, 214, 128, 255), outline=INK, width=5)
        d.ellipse([led_cx - 7, led_cy - 9, led_cx + 3, led_cy + 1], fill=(225, 255, 236, 220))
    else:
        # Calm pale-blue standby dot
        d.ellipse([led_cx - 14, led_cy - 14, led_cx + 14, led_cy + 14], fill=(156, 202, 238, 255), outline=INK_SOFT, width=4)

    # Minimalist recessed round manual-feed button emblem right below LED (signature Homerunpet touch!)
    d.rounded_rectangle([622, 676, 726, 704], radius=14, fill=BODY_SHADE, outline=INK_SOFT, width=5)

    # --- 7. Recessed Kibble Dispense Chute (lower-left front of tower, angling down into bowl!) ---
    chute_poly = [(452, 668), (546, 668), (546, 816), (452, 844)]
    d.polygon(chute_poly, fill=CHUTE_DARK, outline=INK)
    d.line(chute_poly + [chute_poly[0]], fill=INK, width=9, joint="curve")
    # Deep inner chute cavity
    d.polygon([(458, 692), (528, 692), (528, 796), (458, 820)], fill=CHUTE_INNER)
    # Angled smooth chute ramp lip protruding slightly over ceramic bowl
    ramp = [(392, 812), (484, 774), (496, 810), (404, 842)]
    d.polygon(ramp, fill=BODY_SHADE, outline=INK)
    d.line(ramp + [ramp[0]], fill=INK, width=8, joint="curve")

    # --- 8. Iconic White Dehua Ceramic Bowl (德化白瓷碗) on Front-Left Tray! ---
    # Bowl center x = 296, rim y = 842, height ~114 -> sits low & wide right at floor level!
    bx0, by0, bx1, by1 = 114, 834, 478, 962
    # Outer smooth curved ceramic bowl body
    d.rounded_rectangle([bx0 + 18, by0 + 24, bx1 - 18, by1], radius=52, fill=BOWL_WHITE, outline=INK, width=ink_w)
    # Lower porcelain curve shading
    d.arc([bx0 + 24, by0 + 48, bx1 - 24, by1 - 6], start=10, end=170, fill=BOWL_SHADE, width=22)
    d.rounded_rectangle([bx0 + 18, by0 + 24, bx1 - 18, by1], radius=52, fill=None, outline=INK, width=ink_w)

    # Top open ellipse rim of the white ceramic bowl
    rim_rect = [bx0, by0, bx1, by0 + 82]
    d.ellipse(rim_rect, fill=BOWL_WHITE, outline=INK, width=ink_w)
    # Inner concave ceramic well
    inner_rect = [bx0 + 22, by0 + 14, bx1 - 22, by0 + 70]
    d.ellipse(inner_rect, fill=BOWL_INNER, outline=INK_SOFT, width=5)

    # --- 9. Kibble Mound inside the Ceramic Bowl (varies by state!) ---
    if mode in ("dispense_1", "dispense_2", "full", "half"):
        kibble_rng = random.Random(777)
        if mode == "full":
            mound_pts = [
                (296, 868, 22, 16), (256, 874, 21, 15), (336, 874, 21, 15),
                (224, 882, 20, 14), (368, 882, 20, 14), (274, 854, 21, 15),
                (318, 854, 21, 15), (296, 840, 22, 16), (242, 862, 19, 14),
                (350, 862, 19, 14), (296, 886, 22, 15), (260, 888, 20, 14),
                (332, 888, 20, 14), (206, 884, 18, 13), (386, 884, 18, 13),
                (278, 872, 20, 15), (314, 872, 20, 15), (296, 856, 20, 14),
            ]
        elif mode == "half":
            mound_pts = [
                (252, 884, 19, 13), (296, 882, 20, 14), (340, 884, 19, 13),
                (274, 872, 19, 14), (318, 872, 19, 14), (296, 868, 19, 14),
                (226, 886, 17, 12), (364, 886, 17, 12),
            ]
        elif mode == "dispense_1":
            mound_pts = [
                (272, 884, 19, 13), (316, 884, 19, 13), (296, 874, 20, 14),
                (244, 886, 17, 12), (346, 886, 17, 12),
            ]
        else:  # dispense_2
            mound_pts = [
                (260, 884, 20, 14), (332, 884, 20, 14), (296, 878, 21, 15),
                (278, 864, 20, 14), (316, 864, 20, 14), (296, 852, 20, 14),
                (232, 884, 18, 13), (360, 884, 18, 13),
            ]
        for idx, (kx, ky, krx, kry) in enumerate(mound_pts):
            draw_kibble_pellet(d, kx, ky, krx, kry, shade=(idx % 3))

    # Re-draw clean front lip arc of the ceramic bowl so kibble sits INSIDE the ceramic rim!
    d.arc(rim_rect, start=8, end=172, fill=BOWL_WHITE, width=18)
    d.arc(rim_rect, start=4, end=176, fill=INK, width=ink_w)

    # --- 10. Animated Falling Kibble Pellets + Comic Dispense Lines ("哗啦啦~") ---
    if mode == "dispense_1":
        falling = [(420, 772, 16, 13), (378, 804, 16, 13), (336, 834, 17, 13), (358, 782, 14, 12)]
        for i, (fx, fy, frx, fry) in enumerate(falling):
            draw_kibble_pellet(d, fx, fy, frx, fry, shade=i % 3)
        # Cute comic sound/action lines around chute!
        for x0, y0, x1, y1 in [(334, 718, 372, 744), (308, 756, 352, 766), (296, 796, 332, 792)]:
            d.line([(x0, y0), (x1, y1)], fill=INK, width=8)
            d.line([(x0, y0), (x1, y1)], fill=(255, 224, 112, 255), width=4)
    elif mode == "dispense_2":
        falling = [(402, 788, 16, 13), (356, 818, 17, 13), (314, 842, 17, 13), (392, 756, 14, 12)]
        for i, (fx, fy, frx, fry) in enumerate(falling):
            draw_kibble_pellet(d, fx, fy, frx, fry, shade=(i + 1) % 3)
        for x0, y0, x1, y1 in [(324, 704, 366, 734), (294, 746, 342, 760), (288, 790, 324, 786)]:
            d.line([(x0, y0), (x1, y1)], fill=INK, width=8)
            d.line([(x0, y0), (x1, y1)], fill=(255, 224, 112, 255), width=4)

    # Premultiplied alpha LANCZOS downsample to crisp 256x256 PNG
    import numpy as np
    arr = np.asarray(img, dtype=np.float32)
    a = arr[:, :, 3:4] / 255.0
    pm = np.concatenate([arr[:, :, :3] * a, arr[:, :, 3:4]], axis=-1)
    pm_small = Image.fromarray(np.clip(pm, 0, 255).astype(np.uint8), mode="RGBA").resize((out_size, out_size), Image.LANCZOS)
    ra = np.asarray(pm_small, dtype=np.float32)
    alpha = ra[:, :, 3:4] / 255.0
    rgb = np.where(alpha > 1e-4, ra[:, :, :3] / np.maximum(alpha, 1e-4), 0.0)
    return Image.fromarray(np.concatenate([np.clip(rgb, 0, 255), ra[:, :, 3:4]], axis=-1).astype(np.uint8), mode="RGBA")


def main():
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = os.path.join(repo_root, "assets")
    os.makedirs(out_dir, exist_ok=True)
    modes = ["empty", "dispense_1", "dispense_2", "full", "half"]
    imgs = []
    for m in modes:
        im = render_homerun_feeder(m, out_size=256)
        p = os.path.join(out_dir, f"feeder_{m}.png")
        im.save(p, "PNG", optimize=True)
        imgs.append(im)
        print(f"Saved {p}")


if __name__ == "__main__":
    main()
