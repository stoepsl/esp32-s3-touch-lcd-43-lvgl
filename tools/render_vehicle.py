#!/usr/bin/env python3
"""
3D-Modell des Citroen Jumper (Kastenwagen/Wohnmobil, BJ ~2010) als
halbtransparente Technik-Illustration fuer den Tab "Lage" des
ESP32-S3-Touch-LCD-4.3 (LVGL 9).

Das Skript ist das 3D-Modell: Geometrie (Boxen/Prismen um den Jumper),
eine kleine Software-Renderer-Pipeline (Perspektivprojektion, Painter's
Algorithmus, Alpha-Blending via PIL) und der Export als

  - images/jumper_3d.png   Referenz-Render (RGBA, transparenter Hintergrund)
  - src/vehicle_img.c/.h   LVGL-Image (ARGB8888, Byte-Order B,G,R,A) plus
                           projizierte Rad-Marker-Positionen fuer die
                           live einfaerbbaren Rad-Anzeigen in ui.cpp

Aufruf im Repo-Root:  python3 tools/render_vehicle.py
Benötigt: Pillow (pip install pillow)

Koordinaten: x = rechts, y = vorne, z = oben (Meter).
Kamera: hinter dem Fahrzeug erhoeht (wie das Referenzfoto images/jumper.png,
aber steiler), damit alle vier Raeder sichtbar bleiben und "vorne" im Bild
oben bleibt.
"""

import math
import os
from PIL import Image, ImageDraw

# ----------------------------- Ausgabe-Groesse -----------------------------
OUT_W, OUT_H = 380, 350          # finale Bildgroesse (LVGL)
SS = 3                           # Supersampling-Faktor

# ----------------------------- Kamera --------------------------------------
CAM_AZIMUTH_DEG = 30.0           # 0 = direkt hinten, positiv = nach links
CAM_ELEVATION_DEG = 25.0         # Hoehe ueber dem Horizont
CAM_DIST = 15.9                  # Abstand zum Zielpunkt (m); kompensiert die
                                 # kuerzere L2-Laenge fuer gleiche Bildgroesse
CAM_TARGET = (0.0, 0.174, 1.00)  # Blickpunkt (m); y = Fahrzeugmitte
                                 # ((Y_FRONT+Y_REAR)/2 = +0,274) - 0,1
CAM_FOV_DEG = 17.0               # vertikales Sichtfeld
CAM_SHIFT_X = -15.0                 # Bild-Verschiebung in Final-Pixeln
CAM_SHIFT_Y = 6.0

# ----------------------------- Farben (RGBA) -------------------------------
C_BODY      = (0xE9, 0xEC, 0xEF, 108)   # Karosserie weiss-silber, halbtransparent
C_ROOF      = (0xF2, 0xF4, 0xF6, 110)   # Dach etwas heller/durchsichtiger
C_GLASS     = (0x2E, 0x3A, 0x4A, 165)   # Scheiben dunkel
C_SKIRT     = (0x23, 0x27, 0x2E, 140)   # untere Verkleidung/Stossstangen
C_TIRE      = (0x15, 0x17, 0x1B, 205)   # Reifen (links, nahe Seite)
C_TIRE_R    = (0x15, 0x17, 0x1B, 105)   # Reifen rechts: durchsichtiger,
                                        # damit die rechten Marker durchscheinen
C_HUB_R     = (0xB9, 0xC0, 0xC8, 130)   # Radkappe rechts ebenso
C_HUB       = (0xB9, 0xC0, 0xC8, 225)   # Radkappe
C_EDGE      = (0xD5, 0xDD, 0xE6, 185)   # Kantenlinien (Technik-Look)
C_EDGE_DARK = (0x9A, 0xA3, 0xAE, 160)   # Kanten dunkler Bauteile
C_HEADLL    = (0xF5, 0xF0, 0xD8, 190)   # Scheinwerfer
C_TAILL     = (0xC0, 0x3A, 0x2E, 190)   # Rueckleuchten
C_PLATE     = (0xD8, 0xDC, 0xE0, 170)   # Kennzeichen
C_RACK      = (0x3A, 0x3F, 0x46, 170)   # Fahrradtraeger hinten

# ----------------------------- Vektor-Helfer -------------------------------
def vsub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def vadd(a, b): return (a[0]+b[0], a[1]+b[1], a[2]+b[2])
def vmul(a, s): return (a[0]*s, a[1]*s, a[2]*s)
def vdot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def vcross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def vnorm(a):
    l = math.sqrt(vdot(a, a)) or 1.0
    return (a[0]/l, a[1]/l, a[2]/l)

# ----------------------------- Mesh ----------------------------------------
# Eine Face: (punkte[(x,y,z)...], fuellfarbe RGBA, kante RGBA oder None)
FACES = []

def face(points, fill, edge=C_EDGE):
    FACES.append((list(points), fill, edge))

def quad(p0, p1, p2, p3, fill, edge=C_EDGE):
    face([p0, p1, p2, p3], fill, edge)

def box(x0, y0, z0, x1, y1, z1, fill, edge=C_EDGE, skip=()):
    """Achsenparallele Box; skip enthaelt Seiten, die weggelassen werden
    ('bottom','top','left','right','front','rear')."""
    if 'bottom' not in skip:
        quad((x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0), fill, edge)
    if 'top' not in skip:
        quad((x0,y0,z1),(x0,y1,z1),(x1,y1,z1),(x1,y0,z1), fill, edge)
    if 'left' not in skip:
        quad((x0,y0,z0),(x0,y0,z1),(x0,y1,z1),(x0,y1,z0), fill, edge)
    if 'right' not in skip:
        quad((x1,y0,z0),(x1,y1,z0),(x1,y1,z1),(x1,y0,z1), fill, edge)
    if 'rear' not in skip:
        quad((x0,y0,z0),(x0,y1,z0),(x1,y1,z0),(x1,y0,z0), fill, edge)
    if 'front' not in skip:
        quad((x0,y1,z0),(x0,y1,z1),(x1,y1,z1),(x1,y1,z0), fill, edge)

def prism_x(profile_yz, x0, x1, fill, edge=C_EDGE, caps=True, skip_closing=False):
    """Profil in der y-z-Ebene entlang x extrudieren (Fahrzeug-Seitenprofil).
    skip_closing: das schliessende Segment (letzter -> erster Punkt) weglassen;
    dort schliesst ein anderes Bauteil an (keine Trennwand)."""
    n = len(profile_yz)
    for i in range(n - 1 if skip_closing else n):
        y0, z0 = profile_yz[i]
        y1, z1 = profile_yz[(i+1) % n]
        quad((x0,y0,z0),(x0,y1,z1),(x1,y1,z1),(x1,y0,z0), fill, edge)
    if caps:
        face([(x0,y,z) for (y,z) in profile_yz], fill, edge)
        face([(x1,y,z) for (y,z) in reversed(profile_yz)], fill, edge)

def cylinder_x(cx, cy, cz, r, x0, x1, fill, edge=C_EDGE, seg=16, cap_fill=None):
    """Zylinder um die x-Achse (Rad); cap_fill = Farbe derDeckel."""
    cap_fill = cap_fill or fill
    pts0, pts1 = [], []
    for i in range(seg):
        a = 2*math.pi*i/seg
        y = cy + r*math.cos(a)
        z = cz + r*math.sin(a)
        pts0.append((x0, y, z))
        pts1.append((x1, y, z))
    for i in range(seg):
        j = (i+1) % seg
        quad(pts0[i], pts0[j], pts1[j], pts1[i], fill, edge)
    face(pts0, cap_fill, edge)
    face(list(reversed(pts1)), cap_fill, edge)

# ----------------------------- Fahrzeug-Geometrie --------------------------
# Citroen Jumper L2 (5,41 m) mit Bavariacamp-Hochdach: Breite 2,05 m,
# Hoehe 2,72 m (Hochdach), Radstand 3,45 m, Ueberhaenge 1,00 m vorn /
# 0,97 m hinten. FRONT-verankert: Y_FRONT bleibt fest, die Fahrerkabine
# ist bei allen Laengenvarianten identisch — ein Variantenwechsel
# (L2/L3/L4) aendert nur Y_REAR, AXLE_R, das Dachfenster (heckverankert)
# und CAM_TARGET (y = Fahrzeugmitte - 0,1).
W = 1.025          # halbe Breite
Y_FRONT = 2.98     # Bug (vorne) — fixer Anker
Y_REAR  = -2.433   # Heck: Gesamtlaenge 5,413 m (L2)
Z_FLOOR = 0.42     # Unterkante Karosserie
Z_ROOF  = 2.72     # Hochdach (Mitte); die Seitenwaende enden bei Z_ROOF-0.12,
                   # darueber rundet das Dach ueber zwei Ringstufen ein
Y_ROOF_FRONT = 2.00  # vordere Kante des ebenen Dachs = Oberkante der steilen
                     # Frontschräge ueber der Windschutzscheibe
AXLE_F, AXLE_R = 1.982, -1.468  # Radstand 3,45 m (L2); Ueberhaenge
                                 # 1,00 m vorn / 0,97 m hinten
WHEEL_R, WHEEL_W = 0.38, 0.26
WHEEL_X = 0.96     # Radmitte; Aussenflanke bei 1.09 (steht leicht ueber die Karosserie)


def rounded_rect(x0, y0, x1, y1, r_rear, r_front, seg=5):
    """Top-View-Profil (x,y) mit gerundeten Ecken; r_rear an y0 (Heck),
    r_front an y1 (Front). Punktzahl immer 4*(seg+1) -> Ringe paarbar."""
    pts = []
    def arc(cx, cy, r, a0, a1):
        for i in range(seg + 1):
            a = math.radians(a0 + (a1 - a0) * i / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    arc(x0 + r_rear,  y0 + r_rear,  r_rear,  180, 270)   # Heck links
    arc(x1 - r_rear,  y0 + r_rear,  r_rear,  270, 360)   # Heck rechts
    arc(x1 - r_front, y1 - r_front, r_front, 0,   90)    # Front rechts
    arc(x0 + r_front, y1 - r_front, r_front, 90,  180)   # Front links
    return pts

def extrude_z(profile, z0, z1, fill, edge=C_EDGE, cap_top=None, open_front=False):
    """Profil (x,y) vertikal extrudieren; cap_top = Farbe der Deckflaeche.
    open_front: Segmente an der vorderen Kante (max y) weglassen — dort
    schliesst die Fahrerkabine an (keine Trennwand)."""
    n = len(profile)
    ymax = max(y for (_, y) in profile)
    for i in range(n):
        ax, ay = profile[i]
        bx, by = profile[(i + 1) % n]
        if open_front and ay >= ymax - 1e-9 and by >= ymax - 1e-9:
            continue
        quad((ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1), fill, edge)
    if cap_top is not None:
        face([(x, y, z1) for (x, y) in profile], cap_top, edge)

def ring_z(p_out, p_in, z0, z1, fill, edge=C_EDGE):
    """Ringstreifen zwischen zwei Profilen gleicher Punktzahl (Dachrundung)."""
    n = len(p_out)
    for i in range(n):
        ax, ay = p_out[i]
        bx, by = p_out[(i + 1) % n]
        cx, cy = p_in[i]
        dx, dy = p_in[(i + 1) % n]
        quad((ax, ay, z0), (bx, by, z0), (dx, dy, z1), (cx, cy, z1), fill, edge)

def build_vehicle():
    # --- Karosserie: durchgehender Kasten, KEINE abgesetzte Fahrerkabine ---
    # Wie auf images/jumper.png: Das Hochdach ueberdeckt die Kabine praktisch
    # auf Hinterdach-Hoehe — der Anstieg passiert nur ganz vorn als steile
    # Schräge direkt ueber der Windschutzscheiben-Oberkante (siehe
    # cab_profile). Der Kasten laeuft bis zur vorderen Dachkante
    # (Y_ROOF_FRONT) mit ebener Dachkante; Heck mit gerundeten Ecken.
    # Bei open_front bleibt die Vorderwand weg: Kabine und Heckkabine
    # bilden einen durchgehenden Raum (keine Trennwand).
    R_REAR = 0.22
    body = rounded_rect(-W, Y_REAR, W, Y_ROOF_FRONT, R_REAR, 0.0)
    extrude_z(body, Z_FLOOR, Z_ROOF - 0.12, C_BODY, open_front=True)
    # Heller Innenboden ueber das ganze Fahrzeug, damit die Durchsicht
    # nicht ins Leere geht
    face([(-W+0.06, Y_REAR+0.06, Z_FLOOR+0.01), (W-0.06, Y_REAR+0.06, Z_FLOOR+0.01),
          (W-0.06, Y_FRONT-0.06, Z_FLOOR+0.01), (-W+0.06, Y_FRONT-0.06, Z_FLOOR+0.01)],
         (0xC9, 0xCE, 0xD4, 95), C_EDGE_DARK)

    # Dachkanten gerundet (2 Ringstufen) + Dachflaeche ueber den ganzen
    # ebenen Dachbereich (vordere Dachkante bis Heck). Die Ringstufen
    # laufen auch ueber die vordere Kante: der Uebergang von der steilen
    # Frontschräge ins ebene Dach wird so abgerundet (Dachrundung vorn).
    p1 = rounded_rect(-W+0.05, Y_REAR+0.05, W-0.05, Y_ROOF_FRONT-0.05, R_REAR-0.05, 0.0)
    p2 = rounded_rect(-W+0.12, Y_REAR+0.12, W-0.12, Y_ROOF_FRONT-0.12, R_REAR-0.12, 0.0)
    ring_z(body, p1, Z_ROOF - 0.12, Z_ROOF - 0.05, C_BODY)
    ring_z(p1, p2, Z_ROOF - 0.05, Z_ROOF, C_ROOF)
    face([(x, y, Z_ROOF) for (x, y) in p2], C_ROOF, C_EDGE)

    # --- Dachfenster (Wohnmobil), auf dem flachen Hochdach-Hinterteil ---
    # am Heck verankert (0,68..1,43 m vor dem Heck) -> folgt dem Variantenwechsel
    box(-0.35, Y_REAR+0.68, Z_ROOF, 0.35, Y_REAR+1.43, Z_ROOF+0.10, C_ROOF, C_EDGE)
    quad((-0.28, Y_REAR+0.75, Z_ROOF+0.104), (-0.28, Y_REAR+1.36, Z_ROOF+0.104),
         (0.28, Y_REAR+1.36, Z_ROOF+0.104), (0.28, Y_REAR+0.75, Z_ROOF+0.104),
         (0x8F, 0x9A, 0xA8, 150), C_EDGE_DARK)  # helles Dachfenster-Glas

    # --- Frontpartie: Kabine mit Hochdach auf Hinterdach-Hoehe ---
    # Wie auf images/jumper.png: kurze steile Motorhaube, tief ansetzende
    # stark geneigte Windschutzscheibe (~28 Grad). Die Scheibe reicht bis
    # zur Oberkante 2,12 m (wie alle Fenster); darueber steigt das Dach als
    # steile Schräge auf die volle Wandhoehe (Z_ROOF-0.12) an — das
    # Kabinen dach liegt so auf Hinterdach-Hoehe. Ab Y_ROOF_FRONT
    # uebernimmt der Kasten mit seinen Ringstufen die Dachrundung.
    cab_profile = [
        (Y_ROOF_FRONT, Z_FLOOR), (Y_FRONT, Z_FLOOR), (Y_FRONT, 0.95),
        (2.72, 1.10), (2.168, 2.12), (Y_ROOF_FRONT, Z_ROOF - 0.12),
    ]
    # skip_closing laesst die Wand an der vorderen Dachkante weg
    # (durchgehender Raum, keine Trennwand)
    prism_x(cab_profile, -W, W, C_BODY, skip_closing=True)

    # Windschutzscheibe (auf der Schraege, leicht nach aussen versetzt).
    # Scheiben-Ebene: (2.72,1.10) -> (2.168,2.12); Glas um 0.06 entlang der
    # Ebene eingerueckt und 0.006 entlang der Normalen nach aussen versetzt.
    quad((-W+0.10, 2.696, 1.156), (-W+0.10, 2.202, 2.070),
         (W-0.10, 2.202, 2.070), (W-0.10, 2.696, 1.156), C_GLASS)

    # Seitenscheiben Fahrerhaus (beide Seiten): Trapez, dessen Vorderkante
    # der A-Saeulen-Neigung folgt (Foto: Fenster vorn abgeschraegt).
    # Oberkante auf 2,12 m hochgezogen (wie alle Fenster), Vorderkante
    # mit gleicher Neigung wie bisher.
    for sx in (-1, 1):
        x = sx * (W + 0.004)
        quad((x, 1.70, 1.16), (x, 2.42, 1.16), (x, 2.01, 2.12), (x, 1.70, 2.12),
             C_GLASS, C_EDGE_DARK)

    # --- Fenster im Kasten (je Seite) ---
    for sx in (-1, 1):
        x = sx * (W + 0.004)
        quad((x, -0.75, 1.52), (x, -0.75, 2.12), (x, 0.35, 2.12), (x, 0.35, 1.52),
             C_GLASS, C_EDGE_DARK)

    # --- Heck (flache Heckflaeche: |x| <= W-R_REAR = 0.805) ---
    yr = Y_REAR - 0.004
    quad((-0.76, yr, 1.50), (-0.76, yr, 2.12), (-0.10, yr, 2.12), (-0.10, yr, 1.50),
         C_GLASS, C_EDGE_DARK)
    quad((0.10, yr, 1.50), (0.10, yr, 2.12), (0.76, yr, 2.12), (0.76, yr, 1.50),
         C_GLASS, C_EDGE_DARK)
    quad((-0.025, yr, Z_FLOOR), (-0.025, yr, Z_ROOF-0.12), (0.025, yr, Z_ROOF-0.12),
         (0.025, yr, Z_FLOOR), C_SKIRT, None)          # Tuerspalt
    for sx in (-1, 1):                                    # Rueckleuchten
        x0, x1 = sorted((sx*0.60, sx*0.76))
        quad((x0, yr, 0.78), (x0, yr, 1.38), (x1, yr, 1.38), (x1, yr, 0.78),
             C_TAILL, C_EDGE_DARK)
    quad((-0.26, yr, 0.80), (-0.26, yr, 1.02), (0.26, yr, 1.02), (0.26, yr, 0.80),
         C_PLATE, C_EDGE_DARK)                            # Kennzeichen
    quad((-0.16, yr, 2.50), (-0.16, yr, 2.58), (0.16, yr, 2.58), (0.16, yr, 2.50),
         C_TAILL, C_EDGE_DARK)                            # 3. Bremsleuchte

    # --- Untere Verkleidung: gerundete Kontur rundum ---
    skirt = rounded_rect(-W-0.006, Y_REAR-0.006, W+0.006, Y_FRONT+0.006, R_REAR, 0.10)
    extrude_z(skirt, Z_FLOOR, 0.72, C_SKIRT, C_EDGE_DARK)

    # --- Front (nach images/images.jpeg): breites schwarzes Grillband mit
    # Doppelwinkel, grosse Scheinwerfer (ziehen nach aussen hoch und um die
    # Ecke auf den Kotfluegel), unterer Lufteinlass, Nebler, Kennzeichen ---
    yf = Y_FRONT + 0.004
    C_GRILL = (0x1A, 0x1D, 0x22, 225)
    quad((-0.50, yf, 0.58), (-0.50, yf, 0.90), (0.50, yf, 0.90), (0.50, yf, 0.58),
         C_GRILL, C_EDGE_DARK)                       # Grillband
    quad((-0.10, yf+0.002, 0.80), (-0.10, yf+0.002, 0.88),
         (0.10, yf+0.002, 0.88), (0.10, yf+0.002, 0.80),
         (0xC9, 0xCE, 0xD4, 235), None)              # Doppelwinkel (andedeutet)
    for sx in (-1, 1):
        xi, xo = sorted((sx*0.52, sx*0.97))
        # Keilform wie im Foto: innen schmal (0.68..0.84), nach aussen hoeher
        # werdend (0.64..0.88); ueber dem Scheinwerfer bleibt ein
        # Karosserestreifen bis zur Haubenkante (0.95).
        quad((xi, yf, 0.68), (xo, yf, 0.64), (xo, yf, 0.88), (xi, yf, 0.84),
             C_HEADLL, C_EDGE_DARK)                  # Scheinwerfer vorn
        xs = sx * (W + 0.002)
        quad((xs, 2.90, 0.64), (xs, 2.978, 0.64), (xs, 2.978, 0.82), (xs, 2.90, 0.82),
             C_HEADLL, C_EDGE_DARK)                  # um die Ecke gezogener Anteil
    quad((-0.40, yf, 0.44), (-0.40, yf, 0.56), (0.40, yf, 0.56), (0.40, yf, 0.44),
         C_GRILL, C_EDGE_DARK)                       # unterer Lufteinlass
    for sx in (-1, 1):
        x0, x1 = sorted((sx*0.70, sx*0.86))
        quad((x0, yf, 0.46), (x0, yf, 0.56), (x1, yf, 0.56), (x1, yf, 0.46),
             C_HEADLL, C_EDGE_DARK)                  # Nebelscheinwerfer
    quad((-0.15, yf+0.002, 0.44), (-0.15, yf+0.002, 0.58),
         (0.15, yf+0.002, 0.58), (0.15, yf+0.002, 0.44),
         C_PLATE, C_EDGE_DARK)                       # Kennzeichen vorn

    # --- Aussenspiegel: schwarzer Kopf am Fusspunkt der A-Saeule ---
    for sx in (-1, 1):
        xa, xb = sorted((sx*(W+0.02), sx*(W+0.20)))
        box(xa, 2.28, 1.16, xb, 2.42, 1.48, C_SKIRT, C_EDGE_DARK)

    # --- Radhaeuser als Halbkreis-Baender + Seiten-Details ---
    for sx in (-1, 1):
        x = sx * (W + 0.004)
        for ay in (AXLE_F, AXLE_R):
            r_out, r_in = WHEEL_R + 0.11, WHEEL_R + 0.03
            seg = 10
            prev = None
            for i in range(seg + 1):
                a = math.pi * i / seg
                po = (x, ay + r_out * math.cos(a), WHEEL_R + r_out * math.sin(a))
                pi_ = (x, ay + r_in * math.cos(a), WHEEL_R + r_in * math.sin(a))
                if prev is not None:
                    quad(prev[0], po, pi_, prev[1], C_SKIRT, C_EDGE_DARK)
                prev = (po, pi_)
        # Zierleiste entlang der Seite (ab dem runden Heckbereich)
        quad((x, Y_REAR+0.30, 1.02), (x, Y_REAR+0.30, 1.10),
             (x, 1.50, 1.10), (x, 1.50, 1.02), C_SKIRT, None)
        # Schiebetuer-Schiene (horizontale Linie in Tuerhoehe)
        quad((x, -1.05, 1.30), (x, -1.05, 1.36), (x, 1.45, 1.36), (x, 1.45, 1.30),
             C_SKIRT, None)
    # Tankklappe links hinter dem Fahrerhaus
    xl = -(W + 0.004)
    quad((xl, 0.72, 0.86), (xl, 0.72, 1.06), (xl, 0.94, 1.06), (xl, 0.94, 0.86),
         C_BODY, C_EDGE_DARK)

    # --- Raeder (Achse entlang x) ---
    for (ay, tag) in ((AXLE_F, 'F'), (AXLE_R, 'R')):
        for sx in (-1, 1):
            xin  = sx * (WHEEL_X - WHEEL_W/2)
            xout = sx * (WHEEL_X + WHEEL_W/2)
            x0, x1 = min(xin, xout), max(xin, xout)
            tire = C_TIRE if sx < 0 else C_TIRE_R
            hub  = C_HUB  if sx < 0 else C_HUB_R
            cylinder_x(0, ay, WHEEL_R, WHEEL_R, x0, x1, tire, C_EDGE_DARK)
            # Radkappe auf der Aussenseite
            xcap = xout + sx*0.004
            cylinder_x(0, ay, WHEEL_R, 0.19, min(xcap, xcap+sx*0.01),
                       max(xcap, xcap+sx*0.01), hub, C_EDGE_DARK, seg=12)

# ----------------------------- Kamera/Projektion ---------------------------
class Camera:
    def __init__(self):
        az = math.radians(CAM_AZIMUTH_DEG)
        el = math.radians(CAM_ELEVATION_DEG)
        # Kamera hinter dem Fahrzeug (y negativ), azimuth nach links (x negativ)
        hx = -math.sin(az) * math.cos(el)
        hy = -math.cos(az) * math.cos(el)
        hz = math.sin(el)
        self.eye = vadd(CAM_TARGET, vmul((hx, hy, hz), CAM_DIST))
        self.fwd = vnorm(vsub(CAM_TARGET, self.eye))
        self.right = vnorm(vcross(self.fwd, (0, 0, 1)))
        self.up = vcross(self.right, self.fwd)
        self.focal = (OUT_H * SS / 2) / math.tan(math.radians(CAM_FOV_DEG) / 2)
        self.cx = OUT_W * SS / 2 + CAM_SHIFT_X * SS
        self.cy = OUT_H * SS / 2 + CAM_SHIFT_Y * SS

    def project(self, p):
        d = vsub(p, self.eye)
        depth = vdot(d, self.fwd)
        if depth < 0.05:
            depth = 0.05
        x = vdot(d, self.right)
        y = vdot(d, self.up)
        return (self.cx + self.focal * x / depth,
                self.cy - self.focal * y / depth,
                depth)

# ----------------------------- Renderer ------------------------------------
def render():
    cam = Camera()
    img = Image.new('RGBA', (OUT_W*SS, OUT_H*SS), (0, 0, 0, 0))

    # Faces nach mittlerer Tiefe sortieren (fern zuerst = Painter's Algorithm)
    projected = []
    for points, fill, edge in FACES:
        pts = [cam.project(p) for p in points]
        depth = sum(p[2] for p in pts) / len(pts)
        projected.append((depth, [(p[0], p[1]) for p in pts], fill, edge))
    projected.sort(key=lambda f: -f[0])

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
    print("Projizierte BBox (Final-Pixel): x %d..%d, y %d..%d" % (
        min(xs)/SS, max(xs)/SS, min(ys)/SS, max(ys)/SS))
    return img.resize((OUT_W, OUT_H), Image.LANCZOS), cam

# ----------------------------- Export --------------------------------------
def export_lvGL(img, cam, c_path, h_path):
    """RGBA-PNG -> LVGL ARGB8888 (Byte-Order B,G,R,A) als C-Array."""
    px = img.load()
    data = bytearray()
    for y in range(OUT_H):
        for x in range(OUT_W):
            r, g, b, a = px[x, y]
            data += bytes((b, g, r, a))

    def fmt_array(name, buf):
        lines = [f"static const uint8_t {name}[] = {{"]
        for i in range(0, len(buf), 12):
            chunk = ", ".join(f"0x{v:02X}" for v in buf[i:i+12])
            lines.append("    " + chunk + ",")
        lines.append("};")
        return "\n".join(lines)

    # Rad-Marker: flache Ellipsen AUF DEM BODEN. Ein Bodenkreis um den
    # Berührpunkt jedes Reifens (Aussenflanke, z=0) wird projiziert; die
    # Bounding-Box der projizierten Punkte liefert Mittelpunkt (X/Y) und
    # Radien (RX/RY) der achsenparallelen Ellipse in Bild-Pixeln.
    # ui.cpp erzeugt einen Kreis mit Durchmesser 2*RX und staucht ihn per
    # transform_scale_y auf RY/RX — das Auto "steht" so auf den Marker-
    # Ellipsen. Die Marker liegen HINTER dem halbtransparenten Bild:
    # nahe Raeder (links) stehen sichtbar darauf, ferne (rechts) scheinen
    # gedimmt durch die Karosserie hindurch.
    MARKER_R_M = 0.75   # Radius des Bodenkreises um den Berührpunkt (m)
    wheels = {}
    for tag, (sx_, wy) in {'FL': (-1, AXLE_F), 'FR': (1, AXLE_F),
                           'RL': (-1, AXLE_R), 'RR': (1, AXLE_R)}.items():
        wx = sx_ * (WHEEL_X + WHEEL_W / 2)   # Aussenflanke des Reifens
        pts = []
        for i in range(32):
            a = 2 * math.pi * i / 32
            px, py, _ = cam.project((wx + MARKER_R_M * math.cos(a),
                                     wy + MARKER_R_M * math.sin(a), 0.0))
            pts.append((px / SS, py / SS))
        xs = [q[0] for q in pts]
        ys = [q[1] for q in pts]
        wheels[tag] = (round((min(xs) + max(xs)) / 2),
                       round((min(ys) + max(ys)) / 2),
                       round((max(xs) - min(xs)) / 2),
                       round((max(ys) - min(ys)) / 2))

    with open(h_path, 'w') as f:
        f.write("""#pragma once
// VON tools/render_vehicle.py GENERIERT — nicht per Hand editieren.
// Halbtransparentes 3D-Modell des Citroen Jumper fuer den Tab "Lage".
#include "lvgl.h"

#define VEH_IMG_W   %d
#define VEH_IMG_H   %d

// Boden-Ellipsen der Rad-Marker in Bild-Pixeln: X/Y = Mittelpunkt,
// RX/RY = Radien. ui.cpp zeichnet einen Kreis mit Durchmesser 2*RX und
// staucht ihn per transform_scale_y auf RY/RX (Marker liegen HINTER dem
// Bild; Position im Tab = Bildposition + X/Y).
#define VEH_WHEEL_FL_X   %d
#define VEH_WHEEL_FL_Y   %d
#define VEH_WHEEL_FL_RX  %d
#define VEH_WHEEL_FL_RY  %d
#define VEH_WHEEL_FR_X   %d
#define VEH_WHEEL_FR_Y   %d
#define VEH_WHEEL_FR_RX  %d
#define VEH_WHEEL_FR_RY  %d
#define VEH_WHEEL_RL_X   %d
#define VEH_WHEEL_RL_Y   %d
#define VEH_WHEEL_RL_RX  %d
#define VEH_WHEEL_RL_RY  %d
#define VEH_WHEEL_RR_X   %d
#define VEH_WHEEL_RR_Y   %d
#define VEH_WHEEL_RR_RX  %d
#define VEH_WHEEL_RR_RY  %d

extern const lv_image_dsc_t vehicle_img;
""" % (OUT_W, OUT_H,
       wheels['FL'][0], wheels['FL'][1], wheels['FL'][2], wheels['FL'][3],
       wheels['FR'][0], wheels['FR'][1], wheels['FR'][2], wheels['FR'][3],
       wheels['RL'][0], wheels['RL'][1], wheels['RL'][2], wheels['RL'][3],
       wheels['RR'][0], wheels['RR'][1], wheels['RR'][2], wheels['RR'][3]))

    with open(c_path, 'w') as f:
        f.write("""// VON tools/render_vehicle.py GENERIERT — nicht per Hand editieren.
#include "vehicle_img.h"

""")
        f.write(fmt_array("vehicle_img_data", data))
        f.write("""

const lv_image_dsc_t vehicle_img = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_ARGB8888,
        .flags = 0,
        .w = VEH_IMG_W,
        .h = VEH_IMG_H,
        .stride = VEH_IMG_W * 4,
        .reserved_2 = 0,
    },
    .data_size = sizeof(vehicle_img_data),
    .data = vehicle_img_data,
    .reserved = NULL,
    .reserved_2 = NULL,
};
""")
    return wheels

def main():
    build_vehicle()
    img, cam = render()
    os.makedirs('images', exist_ok=True)
    img.save('images/jumper_3d.png')
    wheels = export_lvGL(img, cam, 'src/vehicle_img.c', 'src/vehicle_img.h')
    print("Faces:", len(FACES))
    print("Rad-Marker (Bild-Pixel):", wheels)
    print("Geschrieben: images/jumper_3d.png, src/vehicle_img.c, src/vehicle_img.h")

if __name__ == '__main__':
    main()
