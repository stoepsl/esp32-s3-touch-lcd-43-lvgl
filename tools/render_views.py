"""Orthographische Zusatzansichten des Jumper-3D-Modells als Referenzbilder
unter images/ (jumper_3d_<ansicht>.png).

Unabhaengig vom LVGL-Export — aendert weder images/jumper_3d.png noch
src/vehicle_img.c/.h. Aufruf im Repo-Root:

    python3 tools/render_views.py           # alle Ansichten
    python3 tools/render_views.py right    # nur eine Ansicht

Ansichten:
  top    von oben, Bild-oben = Fahrzeugfront (+y), Bild-rechts = +x
  right  von rechts (+x), Bild-rechts = Fahrzeugfront (+y), Bild-oben = +z
"""

import os
import sys
import render_vehicle as rv
from PIL import Image, ImageDraw

SS = 3                      # Supersampling-Faktor
SCALE = 100.0               # Pixel pro Meter (final)
Y_MID = (rv.Y_FRONT + rv.Y_REAR) / 2.0        # Fahrzeugmitte in y
Z_MID = (0.0 + rv.Z_ROOF + 0.10) / 2.0        # 0 (Rad-bottom) .. Dachfenster

# name -> (Bildbreite, Bildhoehe)
VIEWS = {
    'top':   (280, 620),
    'right': (600, 340),
}


def make_project(view, cx, cy):
    """Orthographische Projektion; 3. Rueckgabewert = Tiefe (Achsenkoordinate,
    die zum Betrachter hin waechst — aufsteigend sortiert = fern zuerst)."""
    if view == 'top':       # Betrachter ueber dem Fahrzeug (+z)
        return lambda p: (cx + SCALE * SS * p[0],
                          cy - SCALE * SS * (p[1] - Y_MID),
                          p[2])
    # 'right': Betrachter auf der rechten Fahrzeugseite (+x)
    return lambda p: (cx + SCALE * SS * (p[1] - Y_MID),
                      cy - SCALE * SS * (p[2] - Z_MID),
                      p[0])


def render_view(view, out_w, out_h):
    cx = out_w * SS / 2.0
    cy = out_h * SS / 2.0
    project = make_project(view, cx, cy)

    img = Image.new('RGBA', (out_w * SS, out_h * SS), (0, 0, 0, 0))
    projected = []
    for points, fill, edge in rv.FACES:
        pts = [project(p) for p in points]
        depth = sum(p[2] for p in pts) / len(pts)
        projected.append((depth, [(p[0], p[1]) for p in pts], fill, edge))
    projected.sort(key=lambda f: f[0])   # fern zuerst (Painter's Algorithm)

    ew = max(1, SS // 2)
    for depth, pts, fill, edge in projected:
        layer = Image.new('RGBA', img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        d.polygon(pts, fill=fill)
        if edge is not None:
            d.line(pts + [pts[0]], fill=edge, width=ew, joint='curve')
        img = Image.alpha_composite(img, layer)

    xs = [p[0] for _, pts, _, _ in projected for p in pts]
    ys = [p[1] for _, pts, _, _ in projected for p in pts]
    print("  BBox (Final-Pixel): x %d..%d, y %d..%d" % (
        min(xs) / SS, max(xs) / SS, min(ys) / SS, max(ys) / SS))
    return img.resize((out_w, out_h), Image.LANCZOS)


def main():
    wanted = sys.argv[1:] or list(VIEWS)
    rv.build_vehicle()   # genau einmal: FACES ist global
    os.makedirs('images', exist_ok=True)
    for view in wanted:
        if view not in VIEWS:
            print("Unbekannte Ansicht:", view, "— wählbar:", ", ".join(VIEWS))
            sys.exit(1)
        out_w, out_h = VIEWS[view]
        img = render_view(view, out_w, out_h)
        out = 'images/jumper_3d_%s.png' % view
        img.save(out)
        print("Geschrieben: %s (%dx%d)" % (out, out_w, out_h))
    print("Faces:", len(rv.FACES))


if __name__ == '__main__':
    main()
