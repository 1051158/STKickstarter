"""Dimensioned drawings of the pendant (A4 landscape), one PDF per part. Input: views.json from assets/3d/enclosure/views.py."""
import base64, io, json, sys
from PIL import Image
from kit import *
import kit

g = {}
src = open(os.path.join(ROOT, 'assets/3d/enclosure/build.py')).read()
exec(src[src.index('# ---- parts'):src.index('# ---- helpers')], g)
class C: pass
c = C(); c.__dict__.update(g)
V = json.load(open(sys.argv[1]))
f = lambda n: f'{round(n, 2):g}'.replace('.', ',')


def draw(segs, x0, y0, s=1):
    """Segments (right, up) with the origin of the model at paper (x0, y0)."""
    d = ''.join(f'M{x0 + a * s:.2f} {y0 - b * s:.2f}L{x0 + p * s:.2f} {y0 - q * s:.2f}' for a, b, p, q in segs)
    add(f'<path d="{d}" fill="none" stroke="{INK}" stroke-width="0.25" stroke-linecap="round"/>')


def cut(loops, x0, y0, s, fill, stroke=INK):
    if loops: add('<path d="' + ''.join('M' + 'L'.join(f'{x0 + a * s:.2f} {y0 - b * s:.2f}' for a, b in l) + 'Z' for l in loops) + f'" fill="{fill}" fill-rule="evenodd" stroke="{stroke}" stroke-width="0.25"/>')


def note(x, y, tx, ty, s, anchor='start'):
    """Text with a leader line to (x, y)."""
    line([(x, y), (tx, ty)], GREY, 0.18); circle(x, y, 0.45, GREY, 'none'); text(tx + (1 if anchor == 'start' else -1), ty + 0.8, s, 2.4, INK, anchor)


def img(path, x, y, w, crop=None):
    im = Image.open(path).convert('RGB'); im = im.crop(crop) if crop else im; im.thumbnail((1500, 1500)); b = io.BytesIO(); im.save(b, 'JPEG', quality=88)
    add(f'<image x="{x}" y="{y}" width="{w}" height="{w * im.size[1] / im.size[0]:.2f}" href="data:image/jpeg;base64,{base64.b64encode(b.getvalue()).decode()}"/>')


W, H, T = c.W, c.H, c.T
REN = os.path.join(ROOT, 'assets/3d/enclosure/renders/')

# ---------------------------------------------------------------- 1 overview
sheet('blad 1', 'Overzicht en montage', 'geen')
img(REN + '5-exploded.png', 11, 14, 118, (200, 120, 1200, 1530))
NR = [(75, 47, 1), (35, 68, 2), (72, 91, 3), (29, 120, 4), (114, 120, 5), (115, 136, 6), (29, 146, 7), (115, 57, 8), (36, 33, 9)]
for x, y, n in NR: circle(x, y, 3, '#fff', INK, 0.35); text(x, y + 1.15, str(n), 3.2, INK, 'middle', 700)
parts = [('1', 'Deksel', '1', '3D-print, transparant of wit'), ('2', 'Scherm ZJY180-TV2.0 1,8″', '1', '4 schroefjes M2 × 4 in het deksel'), ('3', 'Heltec Wireless Tracker V1.1', '1', 'zonder pinheaders, klikt in de bodem'), ('4', 'LiPo-accu 3,7 V, ± 1000 mAh', '1', f'ruimte voor {f(c.BAT_W)} × {f(c.BAT_H)} × {f(c.BAT_T)}'),
         ('5', 'LoRa-antenne 868 MHz', '1', 'ligt in de steunen'), ('6', 'Bodem', '1', '3D-print, rood'), ('7', 'Schroef M2,5 × 10', '2', 'vanaf de achterkant'), ('8', 'Kompas GY-271', '1', 'met dubbelzijdig tape in het deksel'), ('9', 'Schuifschakelaar en drukknop', '1 + 1', 'in de linkerzijkant')]
text(137, 18, 'Onderdelen', 4, INK, weight=700); table(136, 24, [('Nr', 9), ('Onderdeel', 56), ('Aantal', 16), ('Opmerking', 66)], parts, 5.4, 2.7)
text(137, 84, 'In elkaar zetten', 4, INK, weight=700)
for i, s in enumerate(('Soldeer alle draden en test of alles werkt, nog buiten de behuizing.', 'Schroef het scherm in het deksel en plak het kompas op zijn plek.', 'Zet de schakelaar en de knop in de zijkant van het deksel.', 'Klik de Heltec in de bodem, met de USB-poort in de uitsparing.', 'Leg de antenne in de steunen. Zet de Buddy nooit aan zonder antenne.', 'Leg de accu in het vak en sluit hem als laatste aan. Controleer plus en min.', 'Haak het deksel rechts vast, klap het dicht en draai de 2 schroeven aan.')): text(137, 91 + 5.2 * i, f'{i + 1}.', 2.8, GREY); text(143, 91 + 5.2 * i, s, 2.8)
text(137, 135, 'Printen', 4, INK, weight=700)
for i, (a, b) in enumerate((('Materiaal', 'PLA voor een pasmodel. PETG voor gebruik, dat kan beter tegen warmte en stoten.'), ('Laaghoogte', '0,2 mm, 3 wanden, 20% vulling'), ('Bodem', 'met de vlakke buitenkant op het printbed'), ('Deksel', 'met de voorkant op het printbed en support bij het oog'), ('Bestanden', 'bodem.stl en deksel.stl, schaal 100%'))): text(137, 142 + 5.2 * i, a, 2.8, INK, weight=700); text(160, 142 + 5.2 * i, b, 2.8)
text(11, 200, 'Dit is een concept. Vul eerst het meetblad in (blad 5), daarna passen we de maten aan.', 2.8, '#b3261e', weight=700)
overview = flush()

# ---------------------------------------------------------------- 2 base
sheet('blad 2', 'Bodem', '1:1', 'Algemene speling rond onderdelen: 0,2 tot 0,5 mm. Tolerantie ± 0,2 mm.')
x0, y0 = 30, 107; X, Y = lambda x: x0 + x, lambda y: y0 - y
text(x0 + W / 2, 18, 'Binnenkant', 3.2, INK, 'middle', 700); draw(V['base-in'], x0, y0)
dim(X(0), Y(H), X(W), Y(H), f(W), -5); dim(X(0), Y(H), X(0), Y(0), f(H), -13)
b0, b1 = c.BOSSES; dim(X(0), Y(b1[1]), X(0), Y(b0[1]), f(b1[1] - b0[1]), -6)
dim(X(0), Y(0), X(b0[0]), Y(0), f(b0[0]), 5); dim(X(c.HEL_X - .2), Y(0), X(c.HEL_X + c.HEL_W + .2), Y(0), f(c.HEL_W + .4), 5); dim(X(0), Y(0), X(c.ANT_X), Y(0), f(c.ANT_X), 11)
dim(X(W), Y(c.HOOKS[1] + c.HOOK_W), X(W), Y(c.HOOKS[1]), f(c.HOOK_W), 5); dim(X(W), Y(c.HOOKS[1]), X(W), Y(c.HOOKS[0]), f(c.HOOKS[1] - c.HOOKS[0]), 5); dim(X(W), Y(c.HOOKS[0]), X(W), Y(0), f(c.HOOKS[0]), 5)
text(X(12.8), Y(33), 'accu', 2.6, GREY, 'middle'); text(X(c.HEL_CX), Y(33), 'Heltec', 2.6, GREY, 'middle'); text(X(c.ANT_X), Y(26), 'antenne', 2.6, GREY, 'middle', rot=-90)
x1 = 190; text(x1 - W / 2, 18, 'Achterkant', 3.2, INK, 'middle', 700); draw(V['base-back'], x1, y0)
note(x1 - b1[0], Y(b1[1]), x1 + 5, Y(b1[1]) + 3, ''); text(x1 + 6, Y(b1[1]) + 3.8, f'2 × gat Ø {f(2 * c.SCREW_R)}', 2.4); text(x1 + 6, Y(b1[1]) + 7.2, f'kop Ø {f(2 * c.HEAD_R)}, {f(c.HEAD_D)} diep', 2.4)
note(x1 - c.R * .3, Y(c.R * .3), x1 + 5, Y(3), f'R {f(c.R)} (4 ×)')
x2 = 248; text(x2 + 4, 18, 'Zijkant', 3.2, INK, 'middle', 700); draw(V['base-right'], x2 + 10, y0)        # back of the case at the right
dim(x2 + 10 - c.SPLIT, y0, x2 + 10, y0, f(c.SPLIT), 5); dim(x2 + 10 - c.SPLIT - 4.6, y0, x2 + 10, y0, f(c.SPLIT + 4.6), 11); text(x2 + 12, 123, 'hoogte haken', 2.3, GREY)
xs, ys = 30, 168; text(xs, 134.5, 'Hoogtes vanaf de buitenkant van de bodem', 3.2, INK, weight=700)
table(xs - 1, 140, [('Wat', 62), ('Hoogte', 18), ('Waarvoor', 62)], [('Dikte van de vloer', f(c.WALL), ''), ('Rand (waar het deksel op rust)', f(c.SPLIT), ''), ('Opstaande rand', f(c.SPLIT + c.LIP), f'{f(c.LIP_T)} dik, valt {f(c.LIP_GAP)} los in het deksel'), ('Onderkant Heltec-print', f(c.HEL_BOT), f'{f(c.HEL_BELOW)} ruimte voor de accustekker'),
      ('Bovenkant Heltec-print', f(c.HEL_TOP), 'de klemmen grijpen hier overheen'), ('Midden van de antenne', f(c.ANT_Z), f'steunen passen om Ø {f(c.ANT_D + .2)}')], 5.4, 2.6)
base = flush()

# ---------------------------------------------------------------- 3 lid
sheet('blad 3', 'Deksel', '1:1', 'Wanddikte 2 mm. Tolerantie ± 0,2 mm.')
x0, y0 = 28, 100
text(X(W / 2), 18, 'Voorkant', 3.2, INK, 'middle', 700); draw(V['lid-front'], x0, y0)
wx, wy = (W - c.WIN_W) / 2, (H - c.WIN_H) / 2
dim(X(0), Y(H), X(W), Y(H), f(W), -5); dim(X(0), Y(H), X(0), Y(0), f(H), -12); dim(X(0), Y(wy + c.WIN_H), X(0), Y(wy), f(c.WIN_H), -5)
dim(X(wx), Y(0), X(wx + c.WIN_W), Y(0), f(c.WIN_W), 15); note(X(W / 2), Y(c.LOOP_Y - .8), X(W / 2 + 13), Y(-6), f'gat Ø {f(2 * c.LOOP_HOLE)}')
text(X(W / 2), Y(H / 2), 'venster, precies', 2.4, GREY, 'middle'); text(X(W / 2), Y(H / 2) + 3.4, 'in het midden', 2.4, GREY, 'middle')
x1 = 192; text(x1 - W / 2, 18, 'Binnenkant', 3.2, INK, 'middle', 700); draw(V['lid-in'], x1, y0); XX = lambda x: x1 - x
dx, dy = c.DIS_HOLE_X / 2, c.DIS_HOLE_Y / 2
dim(XX(c.DIS_CX + dx), Y(H), XX(c.DIS_CX - dx), Y(H), f(c.DIS_HOLE_X) + ' *', -5); dim(XX(W), Y(c.DIS_CY + dy), XX(W), Y(c.DIS_CY - dy), f(c.DIS_HOLE_Y) + ' *', -5); dim(XX(W), Y(c.DIS_CY - dy), XX(W), Y(0), f(c.DIS_CY - dy), -5)
dim(XX(0), Y(b1[1]), XX(0), Y(b0[1]), f(b1[1] - b0[1]), 6); dim(XX(b0[0]), Y(0), XX(0), Y(0), f(b0[0]), 5)
text(XX(W), 116, f'4 × schermbus Ø 4,2 met gat Ø 1,6 (schroef M2)', 2.4); text(XX(W), 119.6, f'2 × schroefbus Ø {f(2 * c.BOSS_R)} met gat Ø {f(2 * c.PILOT_R)}, 9 diep (schroef M2,5)', 2.4); text(XX(W), 123.2, '* geschat van de foto, eerst nameten', 2.4, '#b3261e')
x2 = 236; text(x2 + T / 2 + 3, 18, 'Linkerkant', 3.2, INK, 'middle', 700); draw(V['lid-switch'], x2, y0); Z = lambda z: x2 + z
dim(Z(c.SPLIT), Y(H), Z(T), Y(H), f(T - c.SPLIT), -5); dim(Z(T), Y(c.SW_Y), Z(T), Y(0), f(c.SW_Y), 13); dim(Z(T), Y(c.BTN_Y), Z(T), Y(0), f(c.BTN_Y), 6); dim(Z(c.SIDE_Z), Y(0), Z(T), Y(0), f(T - c.SIDE_Z), 5)
text(Z(T) + 15, Y(c.SW_Y) + 0.8, 'schakelaar', 2.4); text(Z(T) + 15, Y(c.SW_Y) + 4.2, '6 × 2,4', 2.4, GREY); text(Z(T) + 15, Y(c.BTN_Y) + 0.8, 'knop', 2.4); text(Z(T) + 15, Y(c.BTN_Y) + 4.2, 'gat Ø 4', 2.4, GREY)
x0, y0 = 95, 166; text(x0 - W / 2, 139, 'Bovenkant (USB-C)', 3.2, INK, 'middle', 700); draw(V['lid-usb'], x0, y0)
uz = c.USB_Z
dim(x0 - W, y0 - T, x0 - W, y0 - c.SPLIT, f(T - c.SPLIT), -5); dim(x0 - c.HEL_CX - 4.8, y0 - c.SPLIT, x0 - c.HEL_CX + 4.8, y0 - c.SPLIT, '9,6', 6); dim(x0 - c.HEL_CX + 4.8, y0 - c.SPLIT, x0, y0 - c.SPLIT, f(c.HEL_CX - 4.8), 6)
text(x0 + 6, y0 - 14, 'USB-opening loopt door tot de bodem.', 2.4); text(x0 + 6, y0 - 10.4, 'Verdieping van 0,8 rondom voor de stekker: 12,4 breed.', 2.4)
lid = flush()

# ---------------------------------------------------------------- 4 sections
sheet('blad 4', 'Doorsneden', '2:1', 'Rood gearceerd: 3D-print. Blauw: scherm en Heltec. Geel: accu.')
FILL = {'base': 'url(#h)', 'lid': 'url(#h)', 'display': '#cfe0f5', 'heltec': '#dfe9f5', 'battery': '#f8e7b8', 'compass': '#bcd2f0', 'antenna': '#555f6b', 'screws': '#c7ccd2', 'switch': '#8f99a5', 'button': '#8f99a5'}
def both(key, x0, y0, flip=1):
    for n in ('base', 'lid', 'heltec', 'battery', 'antenna', 'display', 'compass', 'switch', 'button', 'screws'): cut([[[b, a * flip] if key == 'long' else [a, b] for a, b in l] for l in V[key][n]], x0, y0, 2, FILL[n], '#b3261e' if n in ('base', 'lid') else INK)
x0, y0 = 34, 70; text(x0, 18, 'A: overdwars door het midden', 3.6, INK, weight=700); text(x0, 22.5, f'op {f(34.5)} mm vanaf de kant van het oog', 2.5, GREY); both('cross', x0, y0)
P = lambda x, z: (x0 + 2 * x, y0 - 2 * z)
dim(*P(0, T), *P(0, 0), f(T), -6); dim(*P(0, 0), *P(W, 0), f(W), 6)
for x, z, tx, ty, s in ((12, 8, 12, -8.5, 'accu'), (c.HEL_CX + 9, c.HEL_TOP - .8, 33, -8.5, 'Heltec'), (c.ANT_X, c.ANT_Z, 57, -8.5, 'antenne')): line([P(x, z), P(tx, ty + 2)], GREY, 0.2); a, b = P(tx, ty); text(a, b, s, 2.6, INK, 'middle')
a, b = P(W, c.DIS_PCB_TOP); note(*P(c.DIS_X + c.DIS_W - 1, c.DIS_PCB_TOP - .8), a + 8, b, 'scherm')
table(200, 24, [('Laag, van achter naar voren', 52), ('van', 12), ('tot', 12)], [('vloer', '0', f(c.WALL)), ('ruimte accustekker', f(c.HEL_BOT - c.HEL_BELOW), f(c.HEL_BOT)), ('Heltec-print', f(c.HEL_BOT), f(c.HEL_TOP)), ('onderdelen op de Heltec', f(c.HEL_TOP), f(c.HEL_TOP + c.HEL_GPS_H)), ('soldeer achter het scherm', f(c.DIS_PCB_TOP - c.DIS_PCB - c.DIS_BACK), f(c.DIS_PCB_TOP - c.DIS_PCB)), ('schermprint', f(c.DIS_PCB_TOP - c.DIS_PCB), f(c.DIS_PCB_TOP)), ('schermglas', f(c.DIS_PCB_TOP), f(c.FRONT_IN)), ('voorkant deksel', f(c.FRONT_IN), f(T)), ('accu', f(c.BAT_Z), f(c.BAT_Z + c.BAT_T))], 5, 2.6)
x0, y0 = 34, 158; text(x0, 104, 'B: in de lengte door de Heltec', 3.6, INK, weight=700); text(x0, 108.5, 'links het oog, rechts de USB-C-poort', 2.5, GREY)
for n in ('base', 'lid', 'heltec', 'battery', 'antenna', 'display', 'compass', 'screws'): cut([[[b, -a] for a, b in l] for l in V['long'][n]], x0, y0, 2, FILL[n], '#b3261e' if n in ('base', 'lid') else INK)
dim(*P(0, 0), *P(H, 0), f(H), 8); dim(*P(0, T), *P(0, 0), f(T), -22)
a, b = P(H, c.USB_Z); note(a + 2, b, a + 12, b, 'USB-C'); a, b = P(c.LOOP_Y - c.LOOP_R, c.LOOP_Z[1]); text(a + 4, b - 3, 'oog', 2.6, INK)
a, b = P(13, c.HEL_TOP + 2); text(a, b + 0.8, 'GPS', 2.4, INK, 'middle', 700)
sections = flush()

# ---------------------------------------------------------------- 5 measuring sheet
sheet('blad 5', 'Meetblad', 'geen', 'Meet met een schuifmaat op 0,1 mm. Maak van elk onderdeel ook een foto met de schuifmaat erop.')
text(11, 16, 'Meet deze onderdelen na en vul de maten in. Daarna zijn de behuizing en de printplaat pas zeker.', 3, INK, weight=700)
def box(i, title, rows, sk):
    x, y = 11 + 93 * (i % 3), 21 + 78 * (i // 3)
    rect(x, y, 90, 75, 'none', LINE, 0.3, 1.2); text(x + 3, y + 6, title, 3.4, INK, weight=700); sk(x, y)
    text(x + 46, y + 12, 'nu', 2.3, GREY); text(x + 60, y + 12, 'gemeten', 2.3, GREY)
    for k, (l, t, v) in enumerate(rows):
        yy = y + 18 + 8.2 * k; text(x + 32, yy, l, 2.9, '#1c57a5', weight=700); text(x + 46, yy, v, 2.6); line([(x + 60, yy + 0.8), (x + 86, yy + 0.8)], INK, 0.2); text(x + 32, yy + 3.2, t, 2.15, GREY)
def lab(x, y, s): circle(x, y, 1.7, '#fff', '#1c57a5', 0.25); text(x, y + 0.9, s, 2.5, '#1c57a5', 'middle', 700)
def sk_screen(x, y):
    rect(x + 6, y + 14, 20, 32, '#eef4fb', r=0.5); rect(x + 7, y + 17, 18, 25, '#0d2440')
    for a in (8, 24):
        for b in (15.6, 44.4): circle(x + a, y + b, 0.7, '#fff', INK, 0.2)
    lab(x + 16, y + 11.5, 'A'); lab(x + 28.4, y + 30, 'B'); line([(x + 8, y + 48.5), (x + 24, y + 48.5)], '#1c57a5', 0.25); lab(x + 16, y + 51, 'C'); line([(x + 3.8, y + 15.6), (x + 3.8, y + 44.4)], '#1c57a5', 0.25); lab(x + 3.8, y + 30, 'D'); rect(x + 6, y + 58, 20, 1.4, '#1c57a5', 'none'); rect(x + 7, y + 56, 18, 2, '#0d2440', 'none'); text(x + 6, y + 64, 'E = dikte totaal', 2.2, GREY)
def sk_heltec(x, y):
    rect(x + 8, y + 14, 16, 36, '#1d2733', r=0.5); rect(x + 13.5, y + 12.5, 5, 4, '#b9c2cc'); rect(x + 13.8, y + 18, 4.4, 3, '#e9e6dc')
    for k in range(14): circle(x + 9.2, y + 16 + 2.4 * k, 0.5, '#e2bd4f', 'none'); circle(x + 22.8, y + 16 + 2.4 * k, 0.5, '#e2bd4f', 'none')
    line([(x + 9.2, y + 52), (x + 22.8, y + 52)], '#1c57a5', 0.25); lab(x + 16, y + 54.5, 'A'); line([(x + 5.5, y + 14), (x + 5.5, y + 18)], '#1c57a5', 0.25); lab(x + 4, y + 21, 'B'); text(x + 5, y + 62, 'achterkant, USB boven', 2.2, GREY)
def sk_bat(x, y): rect(x + 8, y + 16, 14, 33, '#f8e7b8', r=1.5); line([(x + 12, y + 16), (x + 12, y + 11)], '#d62828', 0.5); line([(x + 15, y + 16), (x + 15, y + 11)], INK, 0.5); lab(x + 15, y + 51.8, 'A'); lab(x + 25, y + 32, 'B'); text(x + 5, y + 62, 'C = dikte', 2.2, GREY)
def sk_ant(x, y): rect(x + 13, y + 12, 5, 28, '#39424d', r=1.5); rect(x + 13.5, y + 40, 4, 9, '#d4aa5a'); rect(x + 14.6, y + 49, 1.8, 5, INK); lab(x + 15.5, y + 59, 'A'); lab(x + 23, y + 32, 'B'); text(x + 5, y + 66, 'A = dikte, B = lengte', 2.2, GREY)
def sk_sw(x, y): rect(x + 6, y + 22, 20, 8, '#c7ccd2'); rect(x + 15, y + 17, 4, 5, INK); lab(x + 16, y + 34, 'A'); lab(x + 28.5, y + 26, 'B'); text(x + 5, y + 44, 'C = diepte zonder pootjes', 2.1, GREY); text(x + 5, y + 48, 'D = hoe ver het schuifje', 2.1, GREY); text(x + 5, y + 51, 'uitsteekt', 2.1, GREY)
def sk_btn(x, y): rect(x + 8, y + 20, 14, 14, '#39424d', r=0.5); circle(x + 15, y + 27, 3.6, '#8f99a5'); lab(x + 15, y + 37.5, 'A'); lab(x + 25, y + 27, 'B'); text(x + 5, y + 48, 'C = totale hoogte', 2.1, GREY); text(x + 5, y + 51, 'met knopje', 2.1, GREY)
box(0, 'Scherm ZJY180-TV2.0', [('A', 'breedte print', f(c.DIS_W)), ('B', 'hoogte print', f(c.DIS_H)), ('C', 'gaten, hart op hart, breed', f(c.DIS_HOLE_X)), ('D', 'gaten, hart op hart, hoog', f(c.DIS_HOLE_Y)), ('E', 'dikte, zonder pinnen', f(c.DIS_PCB + c.DIS_GLASS_T)), ('F', 'diameter schroefgat', '2,2')], sk_screen)
box(1, 'Heltec Wireless Tracker', [('A', 'pinrijen, hart op hart', '25,4'), ('B', 'accustekker vanaf de USB-rand', '3'), ('C', 'hoogte accustekker', f(c.HEL_BELOW)), ('D', 'hoogste ander deel achterop', '?'), ('E', 'dikte print', f(c.HEL_PCB)), ('F', 'hoogte GPS-antenne', f(c.HEL_GPS_H))], sk_heltec)
box(2, 'Accu', [('A', 'breedte', f(c.BAT_W)), ('B', 'lengte zonder draden', f(c.BAT_H)), ('C', 'dikte', f(c.BAT_T)), ('D', 'capaciteit in mAh', '1000'), ('E', 'type stekker', 'JST-PH?')], sk_bat)
box(3, 'LoRa-antenne', [('A', 'dikte', f(c.ANT_D)), ('B', 'lengte met koperen deel', f(c.ANT_L)), ('C', 'lengte kabel', '?')], sk_ant)
box(4, 'Schuifschakelaar', [('A', 'breedte', f(c.SW_W)), ('B', 'hoogte', f(c.SW_H)), ('C', 'diepte', f(c.SW_D)), ('D', 'schuifje steekt uit', '?')], sk_sw)
box(5, 'Drukknop', [('A', 'breedte', f(c.TACT)), ('B', 'hoogte', f(c.TACT)), ('C', 'totale hoogte', '?')], sk_btn)
measure = flush()

P5 = [('1-overzicht-en-montage', overview), ('2-bodem', base), ('3-deksel', lid), ('4-doorsneden', sections), ('5-meetblad', measure)]
for n, p in P5: save('behuizing-' + n, 'Buddy: ' + n[2:].replace('-', ' '), [p])
