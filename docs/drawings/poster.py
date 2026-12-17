"""Technical poster (A3 landscape, vector, so it also prints on A1).

Pins: firmware-display/src/boards/board_heltec_tracker.h. Case sizes: read from assets/3d/enclosure/build.py. Board: hardware/carrier-pcb.
"""
import base64, io
from PIL import Image
from kit import *
NET = {'3V3': '#d62828', 'GND': '#16202c', 'PEN': '#8e44ad', 'RES': '#e67e22', 'CS2': '#0e8f74', 'MISO': '#2471c8', 'MOSI': '#2e9e44', 'CLK': '#b8930a', 'DC': '#c2185b',
       'CS1': '#795548', 'BLK': '#5b7486', 'SCL': '#0097b8', 'SDA': '#5b4bdb', 'KNOP': '#f4511e', 'ACCU': '#d62828'}

# ---------------------------------------------------------------- page
add('<rect width="420" height="297" fill="#e9edf1"/>')
text(9, 17.5, 'Buddy', 11, INK, weight=800); text(44, 17.5, 'technische tekeningen', 11, INK, weight=300)
text(9, 23, 'Prototype met Heltec Wireless Tracker V1.1, aanraakscherm, kompas, accu en draagkoord', 3, GREY)
text(411, 11.5, f'Smart Things · {VERSION} · {DATE}', 3, GREY, 'end')
line([(306, 17), (318, 17)], INK, 0.7); text(320, 18, 'zit in het prototype', 2.8)
line([(352, 17), (364, 17)], PLAN, 0.7, '1.6 1'); text(366, 18, 'gepland, nog niet gebouwd', 2.8, PLAN)
text(411, 23, 'Pinnen volgens board_heltec_tracker.h in de firmware', 2.6, GREY, 'end')

# ---------------------------------------------------------------- 1 wiring
panel(1, 8, 27, 262, 170, 'Aansluitschema'); text(132, 194, 'Heltec van boven gezien, USB-C naar boven', 2.4, GREY, 'middle')
BX0, BX1, P0, PP = 101.0, 163.0, 50.0, 4.75
L = [('5V', '5 V van USB'), ('GND', ''), ('3V3', 'uit, max. 500 mA'), ('GND', ''), ('3V3', ''), ('GND', ''), ('Vext', 'schakelbaar'), ('GND', ''), ('RST', 'resetknop'),
     ('0', 'USER-knop'), ('1', 'accuspanning'), ('2', 'meting aan/uit'), ('3', 'Vext aan/uit'), ('19', 'USB D−'), ('20', 'USB D+'), ('21', 'licht 0,96″'), ('26', 'CS1 scherm'), ('48', 'GNSS D_SEL'),
     ('47', 'GNSS boot'), ('33', 'GNSS TX'), ('34', 'GNSS RX'), ('35', 'GNSS reset'), ('36', 'GNSS PPS'), ('37', 'BLK scherm')]
R = [('18', 'led'), ('17', 'PEN touch'), ('16', '32 kHz'), ('15', '32 kHz'), ('7', 'RES scherm'), ('6', 'SCL I²C'), ('5', 'SDA I²C'), ('4', 'CS2 touch'), ('46', 'vrij laten'), ('45', 'vrij laten'),
     ('44', 'MISO'), ('43', 'vrij'), ('14', 'LoRa DIO1'), ('13', 'LoRa BUSY'), ('12', 'LoRa RST'), ('11', 'LoRa MISO'), ('10', 'LoRa MOSI'), ('9', 'LoRa SCK'), ('8', 'LoRa NSS'), ('42', 'MOSI'),
     ('41', 'CLK'), ('40', 'DC scherm'), ('39', 'reset 0,96″'), ('38', 'CS 0,96″')]
py = lambda i: P0 + PP * (i + (i > 7))
LY, RY = {n: py(i) for i, (n, _) in reversed(list(enumerate(L)))}, {n: py(i) for i, (n, _) in enumerate(R)}
W = lambda pts, net, dash=None: line(pts, NET[net], 0.65, dash, halo=True)
V33, VG = 182.5, 189.0
DX, CX = 222.0, 222.0

# rails, then signals (drawn before the parts, so the parts cover the ends)
W([(16, VG), (266, VG)], 'GND'); W([(86, V33), (262, V33)], '3V3')
text(17, VG - 1.2, 'GND (min)', 2.5, INK, weight=700); text(BX0 + 31, V33 - 1.1, '3V3 (plus)', 2.5, NET['3V3'], 'middle', 700)
W([(BX0, LY['3V3']), (90, LY['3V3']), (90, V33)], '3V3'); W([(BX0, py(1)), (85, py(1)), (85, VG)], 'GND')
for x, y, n in ((90, V33, '3V3'), (85, VG, 'GND')): dot(x, y, NET[n])
W([(BX0, LY['26']), (95, LY['26']), (95, 174), (210.5, 174), (210.5, 132), (DX, 132)], 'CS1')
W([(BX0, LY['37']), (98, LY['37']), (98, 177.5), (216, 177.5), (216, 138), (DX, 138)], 'BLK')
DP = {'PEN': 90, 'RES': 96, 'CS2': 102, 'MISO': 108, 'MOSI': 114, 'CLK': 120, 'DC': 126, 'CS1': 132, 'BLK': 138}
W([(BX1, RY['6']), (176, RY['6']), (176, 35), (CX, 35)], 'SCL'); W([(BX1, RY['5']), (181, RY['5']), (181, 39.5), (CX, 39.5)], 'SDA')
W([(176, 47.5), (CX, 47.5)], 'SCL', '1.6 1'); W([(181, 51.5), (CX, 51.5)], 'SDA', '1.6 1'); dot(176, 47.5, NET['SCL']); dot(181, 51.5, NET['SDA'])
for net, pin, lane in (('PEN', '17', 211), ('RES', '7', 206), ('CS2', '4', 201), ('MISO', '44', 196), ('MOSI', '42', 191), ('CLK', '41', 197), ('DC', '40', 203)):
    W([(BX1, RY[pin]), (lane, RY[pin]), (lane, DP[net]), (DX, DP[net])], net)
W([(237, 158), (237, V33)], '3V3'); W([(250, 158), (250, VG)], 'GND'); dot(237, V33, NET['3V3']); dot(250, VG, NET['GND'])
for y, n, x in ((35, '3V3', 262), (39.5, 'GND', 266), (47.5, '3V3', 262), (51.5, 'GND', 266)): W([(258, y), (x, y)], n, '1.6 1' if y > 45 else None)
W([(262, 35), (262, V33)], '3V3'); W([(266, 39.5), (266, VG)], 'GND'); dot(262, 47.5, NET['3V3']); dot(266, 51.5, NET['GND'])
# decoupling at the display
for y, s in ((164, '10 µF'), (171, '100 nF')):
    line([(237, y), (242.7, y)], NET['3V3'], 0.4); line([(244.3, y), (250, y)], INK, 0.4)
    for x in (242.7, 244.3): line([(x, y - 1.7), (x, y + 1.7)], INK, 0.5)
    dot(237, y, NET['3V3']); dot(250, y, NET['GND']); text(251.5, y + 0.9, s, 2.4)
text(251.5, 175, 'advies', 2.1, GREY)

# Heltec
rect(BX0, 44, BX1 - BX0, 127, '#1d2733', INK, 0.4, 1.5)
rect(126, 38.5, 12, 9, '#b9c2cc', INK, 0.3, 1.2); text(132, 43.6, 'USB-C', 2.5, INK, 'middle', 700); text(132, 36.8, 'laden + programmeren', 2.4, GREY, 'middle')
rect(125.5, 66, 13, 33, '#0b1016', '#5fd0c2', 0.7, 0.8); text(132, 82, '0,96″-scherm', 2.2, '#9fb0c0', 'middle', rot=-90)
text(132, 108, 'HELTEC', 3, '#fff', 'middle', 800); text(132, 111.8, 'Wireless', 2.5, '#fff', 'middle'); text(132, 115, 'Tracker V1.1', 2.5, '#fff', 'middle')
text(132, 120, 'ESP32-S3', 2.2, '#9fb0c0', 'middle'); text(132, 123, 'SX1262 · UC6580', 2.0, '#9fb0c0', 'middle')
rect(125, 139, 14, 14, '#e9e6dc', '#39424d', 1.2, 0.6); text(132, 145.6, 'GPS-', 2.4, INK, 'middle', 700); text(132, 148.6, 'antenne', 2.4, INK, 'middle', 700)
circle(132, 162.5, 1.5, '#d9b45b', '#fff', 0.2); text(132, 160, 'U.FL LoRa', 2.1, '#fff', 'middle'); text(132, 167.3, '868 MHz-antenne', 2.1, '#fff', 'middle')
used = {'17', '7', '6', '5', '4', '44', '42', '41', '40', '26', '37', '0', '3V3'}
for side, pins, x in ((0, L, BX0), (1, R, BX1)):
    for i, (n, f) in enumerate(pins):
        y, on = py(i), n in used or (n == 'GND')
        circle(x, y, 1.05, '#e2bd4f' if on else '#7c8894', '#1d2733', 0.25)
        s, a = (-1, 'end') if side else (1, 'start')
        text(x + s * 2.2, y + 0.85, n, 2.5, '#fff' if on else '#a9b5c1', a, 700); text(x + s * 8.4, y + 0.8, f, 2.1, '#fff' if on else '#8b98a5', a)

# signal names next to the Heltec
for net, pin in (('PEN', '17'), ('RES', '7'), ('SCL', '6'), ('SDA', '5'), ('CS2', '4'), ('MISO', '44'), ('MOSI', '42'), ('CLK', '41'), ('DC', '40')): text(BX1 + 2, RY[pin] - 0.9, net, 2.3, NET[net], weight=700)
text(BX0 + 4, 173.1, 'CS1', 2.3, NET['CS1'], weight=700); text(BX0 + 4, 176.6, 'BLK', 2.3, NET['BLK'], weight=700)


def part(x, y, w, h, title, sub, plan=False, tx=None):
    rect(x, y, w, h, '#fffaf0' if plan else '#eef4fb', PLAN if plan else INK, 0.45, 1.2, '1.6 1' if plan else None)
    cx = tx or x + w / 2
    text(cx, y + h / 2 - (0.2 if sub else -1), title, 2.8, INK, 'middle', 700)
    if sub: text(cx, y + h / 2 + 3, sub, 2.2, GREY, 'middle')


part(CX, 31, 36, 12, 'Kompas', 'GY-271, 0x2C', tx=240)
part(CX, 44.3, 36, 10.4, 'Uitbreiding', 'kantelen, trillen', True, tx=240)
rect(DX, 82, 36, 76, '#eef4fb', INK, 0.45, 1.2); rect(236, 88, 19, 54, '#0d2440', INK, 0.3, 0.8)
for r in (3, 5.6, 8.2): circle(245.5, 112, r, 'none', '#9cc3ea', 0.25)
text(245.5, 131, '1,8″', 3.2, '#fff', 'middle', 700); text(245.5, 135.5, '128 × 160', 2.3, '#cfe0f2', 'middle')
text(DX + 18, 148, 'Scherm ZJY180-TV2.0', 2.7, INK, 'middle', 700); text(DX + 18, 151.5, 'ST7735S + XPT2046 (touch)', 2.2, GREY, 'middle')
for n, y in DP.items(): circle(DX, y, 0.9, '#e2bd4f'); text(DX + 2, y + 0.85, n, 2.4, INK, weight=700)
for n, y in (('SCL', 35), ('SDA', 39.5), ('SCL', 47.5), ('SDA', 51.5)): circle(CX, y, 0.8, '#e2bd4f'); text(CX + 1.6, y + 0.8, n, 2.1, INK, weight=700)
for n, y in (('VCC', 35), ('GND', 39.5), ('VCC', 47.5), ('GND', 51.5)): circle(258, y, 0.8, '#e2bd4f'); text(256.4, y + 0.8, n, 2.1, INK, 'end', 700)
for n, x in (('VCC', 237), ('GND', 250)): circle(x, 158, 0.9, '#e2bd4f'); text(x, 156.2, n, 2.4, INK, 'middle', 700)

# battery, switch, plug
line([(54, 39), (64, 39)], NET['ACCU'], 0.65, '1.6 1'); line([(76, 39), (104, 39)], NET['ACCU'], 0.65, '1.6 1'); line([(54, 42.7), (104, 42.7)], INK, 0.65, '1.6 1')
part(14, 35, 40, 11, 'LiPo-accu 3,7 V', '1 cel, ± 1000 mAh', True, tx=31); text(52.6, 39.9, '+', 3, NET['ACCU'], 'end', 800); text(52.6, 43.6, '−', 3, INK, 'end', 800)
circle(64.5, 39, 0.7, '#fff', PLAN); circle(75.5, 39, 0.7, '#fff', PLAN); line([(65, 38.7), (74.5, 35.6)], PLAN, 0.6); text(70, 34.4, 'schuifschakelaar', 2.4, PLAN, 'middle')
rect(102, 36.3, 13, 8.7, '#fff', INK, 0.4, 0.6); text(108.5, 40, 'JP3', 2.5, INK, 'middle', 700); text(108.5, 43, 'SH1.25', 2.1, GREY, 'middle'); text(108.5, 34.9, 'onderkant print', 2.1, GREY, 'middle')
text(14, 50, 'Let op: controleer plus en min van de accustekker vóór het aansluiten.', 2.3, NET['3V3'], weight=700)
# side button
yb = LY['0']
W([(BX0, yb), (64, yb)], 'KNOP', '1.6 1'); W([(52, yb), (40, yb), (40, VG)], 'GND', '1.6 1'); dot(40, VG, INK)
circle(64, yb, 0.7, '#fff', PLAN); circle(52, yb, 0.7, '#fff', PLAN); line([(52, yb - 2.2), (64, yb - 2.2)], PLAN, 0.6); line([(58, yb - 2.2), (58, yb - 5)], PLAN, 0.6); line([(55.5, yb - 5), (60.5, yb - 5)], PLAN, 0.9)
text(58, yb - 6.5, 'zijknop', 2.6, PLAN, 'middle', 700); text(58, yb + 4, 'zelfde functie als USER', 2.2, GREY, 'middle')
# notes
rect(46, 112, 36, 57, BG, LINE, 0.3, 1); text(48, 116.5, 'Regels bij het bedraden', 2.5, INK, weight=700)
for i, s in enumerate(('• Draden korter dan 15 cm.', '• GND-draad naast CLK.', '• Condensatoren vlak bij', '   VCC en GND van het scherm.', '• 33 Ω in CLK en MOSI, aan', '   de kant van de Heltec.', '• 10 kΩ van PEN naar 3V3.', '• Geen 5 V op de modules.', '• Pin NC niet aansluiten.', '• GPIO 45 en 46 vrij laten:', '   die bepalen het opstarten.', '• Pinnen staan hier niet op', '   volgorde: lees de module.')): text(48, 121 + 3.75 * i, s, 2.25, style='xml:space="preserve"')

# ---------------------------------------------------------------- 2 pin table
panel(2, 274, 27, 138, 93, 'Pintabel', 'L/R = linker- of rechterrij, geteld vanaf de USB-kant')
rows = [('CLK', 'scherm CLK', '41', 'R21', 'SPI-klok, scherm en touch'), ('MOSI', 'scherm MOSI', '42', 'R20', 'SPI-data naar het scherm'), ('MISO', 'scherm MISO', '44', 'R11', 'SPI-data van de touch'),
        ('CS1', 'scherm CS1', '26', 'L17', 'kiest het scherm'), ('CS2', 'scherm CS2', '4', 'R8', 'kiest de touch'), ('DC', 'scherm DC', '40', 'R22', 'data of commando'), ('RES', 'scherm RES', '7', 'R5', 'reset van het scherm'),
        ('BLK', 'scherm BLK', '37', 'L24', 'achtergrondlicht (PWM)'), ('PEN', 'scherm PEN', '17', 'R2', 'aanraking (firmware leest nu via SPI)'), ('SCL', 'kompas SCL', '6', 'R6', 'I²C-klok'), ('SDA', 'kompas SDA', '5', 'R7', 'I²C-data'),
        ('KNOP', 'zijknop', '0', 'L10', 'naar GND schakelen'), ('3V3', 'VCC van alle modules', '–', 'L3, L5', 'samen max. 500 mA'), ('GND', 'GND van alle modules', '–', 'L2, 4, 6, 8', 'alles aan elkaar'), ('ACCU', 'LiPo + en −', '–', 'JP3', 'pin 1 = +, pin 2 = − (schema)')]
table(278, 39.5, [('Signaal', 22), ('Onderdeel', 33), ('GPIO', 12), ('Pin', 19), ('Functie', 44)], rows, 5.1, 2.5, NET)

# ---------------------------------------------------------------- 3 power
panel(3, 274, 123, 138, 74, 'Voeding', 'Heltec-schema V0.5')
def blk(x, y, w, t, s, plan=False, fill='#eef4fb', h=11):
    rect(x, y, w, h, '#fffaf0' if plan else fill, PLAN if plan else INK, 0.35, 1, '1.6 1' if plan else None); text(x + w / 2, y + 4.8, t, 2.5, INK, 'middle', 700); text(x + w / 2, y + 8.3, s, 2.1, GREY, 'middle')
def arr(pts, c=INK, dash=None): add(f'<polyline points="{" ".join(f"{x},{y}" for x, y in pts)}" fill="none" stroke="{c}" stroke-width="0.5" marker-end="url(#b)"' + (f' stroke-dasharray="{dash}"' if dash else '') + '/>')
blk(279, 135, 22, 'USB-C', '5 V'); arr([(301, 140.5), (306, 140.5)]); blk(307, 135, 22, 'Zekering', '500 mA')
arr([(329, 140.5), (336, 140.5)]); blk(337, 135, 26, 'Omschakeling', 'USB of accu')
arr([(318, 146), (318, 153)]); blk(305, 154, 26, 'Lader TP4054', '± 500 mA')
arr([(305, 159.5), (302, 159.5)], PLAN, '1.6 1'); blk(279, 154, 22, 'LiPo-accu', '3,0 – 4,2 V', True)
arr([(331, 159.5), (350, 159.5), (350, 147)])
arr([(363, 138.5), (373, 138.5)]); blk(374, 133, 33, '3V3-regelaar', 'altijd aan'); text(390.5, 147.2, 'ESP32, LoRa, scherm, kompas', 2.1, GREY, 'middle')
arr([(368, 138.5), (368, 158), (373, 158)]); circle(368, 138.5, 0.6, INK); blk(374, 152.5, 33, 'Vext-regelaar', 'aan via GPIO 3'); text(390.5, 166.7, 'GPS en 0,96″-scherm', 2.1, GREY, 'middle')
for i, (a, b) in enumerate((('Accumeting', 'GPIO 1 via 390 kΩ / 100 kΩ, alleen aan als GPIO 2 hoog is.'), ('Verbruik (schatting firmware)', '± 60 mA in balanced, ± 11 – 22 mA in ultra.'), ('Met 1000 mAh', '± 17 uur in balanced, ± 45 uur in ultra. Nog niet gemeten.'), ('Accustroom', 'Een losse schakelaar moet ± 0,5 A laadstroom aankunnen. Op de printplaat niet nodig.'))):
    text(279, 174 + 5.2 * i, a, 2.4, INK, weight=700); text(279 + 37, 174 + 5.2 * i, b, 2.35)

# ---------------------------------------------------------------- 4 case
src = open(os.path.join(ROOT, 'assets/3d/enclosure/build.py')).read()
g = {}
exec(src[src.index('# ---- parts'):src.index('# ---- helpers')], g)
class C: pass
c = C(); c.__dict__.update(g)
S = 0.8
panel(4, 8, 200, 186, 89, 'Behuizing (hanger)', 'schaal 4:5 op A3, maten in mm')
def view(x0, y0):
    """Case coordinates (x right, y up, USB at the top) to the page."""
    return lambda x, y: (x0 + x * S, y0 + (c.H - y) * S)
def vrect(v, x, y, w, h, **k): a, b = v(x, y + h); rect(a, b, w * S, h * S, **k)
def loop(v):
    a, b = v(c.W / 2, c.LOOP_Y); circle(a, b, c.LOOP_R * S, '#fff'); circle(a, b + 0.8 * S, c.LOOP_HOLE * S, '#fff')
Y0 = 218
v = view(18, Y0); loop(v)                                # front
vrect(v, 0, 0, c.W, c.H, fill='#fff', sw=0.45, r=c.R * S); vrect(v, c.ROUND, c.ROUND, c.W - 2 * c.ROUND, c.H - 2 * c.ROUND, stroke=LINE, sw=0.2, r=(c.R - 2) * S)
vrect(v, (c.W - c.WIN_W) / 2, (c.H - c.WIN_H) / 2, c.WIN_W, c.WIN_H, fill='#0d2440', sw=0.35, r=1)
vrect(v, c.DIS_X, c.DIS_Y, c.DIS_W, c.DIS_H, stroke=GREY, sw=0.2, dash='1 .8')
for sx in (-1, 1):
    for sy in (-1, 1): a, b = v(c.DIS_CX + sx * c.DIS_HOLE_X / 2, c.DIS_CY + sy * c.DIS_HOLE_Y / 2); circle(a, b, 0.9, 'none', GREY, 0.2)
f = lambda n: f'{n:g}'.replace('.', ',')
xa, ya = v(0, c.H); xb, yb2 = v(c.W, 0)
dim(xa, ya, xb, ya, f(c.W), -2.6); dim(xa, ya, xa, yb2, f(c.H), -3)
a, b = v((c.W - c.WIN_W) / 2, (c.H - c.WIN_H) / 2); e, _ = v((c.W + c.WIN_W) / 2, 0); dim(a, b, e, b, f(round(c.WIN_W, 1)), 3)
a, b = v(c.W / 2, c.H / 2); text(a, b, 'scherm', 2.5, '#fff', 'middle', 700); text(a, b + 3.4, f'venster {f(round(c.WIN_W, 1))} × {f(round(c.WIN_H, 1))}', 2.1, '#cfe0f2', 'middle')
text(xa + c.W * S / 2, 212, 'Voorkant', 2.8, INK, 'middle', 700)
text(xa + c.W * S / 2 + 7, 279, f'oog, gat Ø {f(2 * c.LOOP_HOLE)}', 2.2, GREY)
zx = 84.5; z = lambda t, y: (zx + (c.T - t) * S, Y0 + (c.H - y) * S)     # side, seen from the button side, front to the left
a, b = z(c.LOOP_Z[1], 0); rect(a, b - 0.2, (c.LOOP_Z[1] - c.LOOP_Z[0]) * S, (c.LOOP_R - c.LOOP_Y) * S, '#fff', r=0.8)
a, b = z(c.T, c.H); rect(a, b, c.T * S, c.H * S, '#fff', sw=0.45, r=2); a2, _ = z(c.SPLIT, 0); rect(a2, b, c.SPLIT * S, c.H * S, '#e4463b', INK, 0.3, 0.8)
for y, s in ((c.SW_Y, 'schakelaar'), (c.BTN_Y, 'zijknop')):
    p, q = z(c.SIDE_Z, y)
    if s == 'zijknop': circle(p, q, 1.4, INK)
    else: rect(p - 0.9, q - 2, 1.8, 4, '#fff', INK, 0.3); rect(p - 0.8, q - 1.6, 1.6, 1.5, INK, 'none')
    text(p + 2.8, q + 4.6, s, 2.1, GREY, 'middle')
dim(a, b, a + c.T * S, b, f(c.T), -2.6); dim(a2, b + c.H * S, a2 + c.SPLIT * S, b + c.H * S, f(c.SPLIT), 3.2); text(a + c.T * S / 2, 212, 'Zijkant', 2.8, INK, 'middle', 700)
v = view(114, Y0); loop(v)                               # inside
vrect(v, 0, 0, c.W, c.H, fill='#fbe3e1', stroke='#b3261e', sw=0.45, r=c.R * S); vrect(v, c.WALL, c.WALL, c.W - 2 * c.WALL, c.H - 2 * c.WALL, fill='#fff', stroke='#b3261e', sw=0.2, r=(c.R - c.WALL) * S)
def comp(x, y, w, h, t, s, fill='#eef4fb', rot=None, up=0, **k):
    vrect(v, x, y, w, h, fill=fill, r=0.5, **k); a, b = v(x + w / 2, y + h / 2 + up); text(a - (1.2 if rot else 0), b + (0 if rot else 0), t, 2.4, INK, 'middle', 700, rot); text(a + (1.9 if rot else 0), b + (0 if rot else 3), s, 2.1, GREY, 'middle', rot=rot)
comp(c.BAT_X, c.BAT_Y, c.BAT_W, c.BAT_H, 'Accu', '20 × 50 × 10 *', '#fffaf0', stroke=PLAN, dash='1.6 1')
vrect(v, c.HEL_CX - 4.5, c.HEL_Y + c.HEL_L - 5, 9, 5 + c.HEL_USB_OUT, fill='#b9c2cc')
comp(c.HEL_X, c.HEL_Y, c.HEL_W, c.HEL_L, 'Heltec', '28 × 63,64'); vrect(v, c.HEL_CX - 10, c.HEL_Y, 20, 20, fill='#e9e6dc', r=0.5); a, b = v(c.HEL_CX, c.HEL_Y + 10); text(a, b + 0.8, 'GPS', 2.3, INK, 'middle', 700)
comp(c.ANT_X - c.ANT_D / 2, c.ANT_Y, c.ANT_D, c.ANT_L, 'LoRa-antenne', '54 × Ø 8 *', rot=-90, up=11)
vrect(v, c.MAG_X, c.MAG_Y, c.MAG_W, c.MAG_H, fill='#ffffffcc', stroke='#1c57a5', sw=0.35, dash='1 .8'); a, b = v(c.MAG_X + c.MAG_W / 2, c.MAG_Y + c.MAG_H / 2); text(a, b, 'Kompas', 2.1, '#1c57a5', 'middle', 700); text(a, b + 2.8, '(in deksel)', 1.9, '#1c57a5', 'middle')
for p in c.BOSSES: a, b = v(*p); circle(a, b, c.BOSS_R * S, '#fff'); circle(a, b, c.SCREW_R * S, INK)
xa, ya = v(0, c.H); text(xa + c.W * S / 2, 212, 'Binnenkant (deksel eraf)', 2.8, INK, 'middle', 700)
a, b = v(*c.BOSSES[0]); dim(xa, v(0, c.BOSSES[1][1])[1], xa, b, f(round(c.BOSSES[1][1] - c.BOSSES[0][1], 1)), -3)
xr = 173
for i, s in enumerate(('Twee delen:', 'rode bodem en', 'transparant deksel.', '', '2 schroeven', 'M2,5 × 10 links,', '2 haken rechts.', '', 'Het oog zit tegenover', 'USB-C: de drager', 'leest het scherm', 'rechtop.', '', '* geschatte maat,', 'eerst nameten.')): text(xr - 1.2, 221 + 3.6 * i, s, 2.05, GREY if s.startswith(('*', 'eerst')) else INK)

# ---------------------------------------------------------------- 5 carrier board
panel(5, 198, 200, 124, 89, 'Printplaat op maat, versie A', 'eerste ontwerp, nog niet besteld')
def img(side, x, y, w):
    im = Image.open(os.path.join(ROOT, f'hardware/carrier-pcb/output/{side}.png')); im = im.crop(im.getchannel('A').getbbox()); im.thumbnail((1500, 1500)); f = io.BytesIO(); im.save(f, 'PNG')
    h = w * im.size[1] / im.size[0]
    add(f'<image x="{x}" y="{y}" width="{w}" height="{h}" href="data:image/png;base64,{base64.b64encode(f.getvalue()).decode()}"/>'); return h
h = img('top', 203, 217, 40); img('bottom', 250, 217, 40)
text(230, 213.2, 'Bovenkant', 2.6, INK, 'middle', 700); text(263, 213.2, 'Onderkant', 2.6, INK, 'middle', 700)
dim(203, 217 + h, 243, 217 + h, '51,6', 4.2)
dim(293.2, 217, 293.2, 217 + h, '63,6', 2.2)
for i, s in enumerate(('Heltec erop gesoldeerd', 'met pinheaders.', '', 'Scherm, kompas, knop', 'en schakelaar: 1 draad', 'per vlakje, naam erbij.', '', 'Q1: beveiligt tegen een', 'verkeerd om aange-', 'sloten accu.', '', 'Q2: schakelt de accu.', 'Door de schuifschake-', 'laar zelf loopt bijna', 'geen stroom.')): text(297.4, 220 + 3.5 * i, s, 2.0)
text(203, 277.5, 'Twee lagen, GND-vlak aan beide kanten. Uitsparing voor de accustekker onder de Heltec.', 2.2)
text(203, 281.3, 'KiCad-controles: 0 fouten. De hanger moet voor deze print iets breder en dikker worden.', 2.2)
text(203, 285.1, 'Bestanden: hardware/carrier-pcb in de repo (schema, printplaat, Gerbers, stuklijst).', 2.2)

# ---------------------------------------------------------------- 6 parts and open points
panel(6, 326, 200, 86, 89, 'Onderdelen en open punten')
parts = [('Heltec Wireless Tracker V1.1', 'in prototype'), ('Scherm ZJY180-TV2.0, 1,8″ touch', 'in prototype'), ('Kompas GY-271 (HW-246)', 'in prototype'), ('LoRa-antenne 868 MHz + U.FL-kabel', 'in prototype'), ('LiPo-accu met beveiliging, ± 1000 mAh', 'kiezen'), ('Schuifschakelaar, drukknop 6 × 6', 'kiezen'), ('10 µF, 100 nF, 2 × 33 Ω, 10 kΩ', 'op de print'), ('2 × AO3401A, 470 kΩ', 'op de print'), ('Trilmotor + DRV2605L (I²C)', 'later')]
for i, (a, b) in enumerate(parts):
    y = 212.5 + 4 * i
    if i % 2 == 0: rect(329, y - 2.9, 80, 4, BG, 'none')
    text(330, y, a, 2.35); text(408, y, b, 2.2, PLAN if b in ('kiezen', 'later') else GREY, 'end')
text(330, 252.3, 'Eerst meten of testen, dan bestellen', 2.7, INK, weight=700)
for i, s in enumerate(('Afstand tussen de pinrijen van de Heltec (aangenomen: 25,4 mm).', 'Plek en hoogte van de accustekker onder de Heltec.', 'Schroefgaten en dikte van het scherm, maten van accu en antenne.', 'Plus en min van de accu: merken verschillen.', 'GPS-ontvangst: het scherm zit vlak op de GPS-antenne. Vergelijk', 'buiten met en zonder scherm.', 'Kompas: afstand tot accu en schroeven, daarna kalibreren.')):
    cont = s.startswith('buiten')
    if not cont: rect(330, 254.6 + 4.2 * i, 1.9, 1.9, '#fff', INK, 0.25, 0.3)
    text(333.6, 256.4 + 4.2 * i, s, 2.2)
text(330, 286.2, 'Dit is een werktekening van een schoolprototype, geen productietekening.', 2.0, GREY)

save('buddy-poster-A3', 'Buddy: technische tekeningen', [flush()], 420, 297, 200)
