"""Document of the carrier board (A4 landscape, 5 pages) to order and build it. Input: folder with the SVG exports, see build.sh."""
import base64, csv, io, re, sys
from PIL import Image
from kit import *

HW = os.path.join(ROOT, 'hardware/carrier-pcb/')
g = {}
src = open(HW + 'generate.py').read()
exec(src[src.index("ROW = 25.4"):src.index("PLACE = ")], g)
ROW, HE, COL, TL, TT, WIN = g['ROW'], g['HE'], g['COL'], g['TAB_L'], g['TAB_T'], g['WINDOW']
BW, BH = HE[2] - TL, HE[3] - HE[1]
f = lambda n: f'{round(n, 2):g}'.replace('.', ',')


def svg(name, x, y, w, h, vb=None):
    t = open(os.path.join(sys.argv[1], name + '.svg')).read()
    body = t[t.index('>', t.index('<svg')) + 1:t.rindex('</svg>')]
    body = re.sub(r'<title>.*?</title>|<desc>.*?</desc>', '', body, flags=re.S)
    add(f'<svg x="{x}" y="{y}" width="{w}" height="{h}" viewBox="{vb or re.search(chr(118) + "iewBox=.([^" + chr(34) + "]+)", t).group(1)}">{body}</svg>')


def photo(side, x, y, w):
    im = Image.open(HW + f'output/{side}.png'); im = im.crop(im.getchannel('A').getbbox()); im.thumbnail((1500, 1500)); b = io.BytesIO(); im.save(b, 'PNG')
    add(f'<image x="{x}" y="{y}" width="{w}" height="{w * im.size[1] / im.size[0]:.2f}" href="data:image/png;base64,{base64.b64encode(b.getvalue()).decode()}"/>')


def rows(x, y, items, w=34, lh=5.6, size=2.9):
    for i, (a, b) in enumerate(items): text(x, y + lh * i, a, size, INK, weight=700); text(x + w, y + lh * i, b, size)


pages, RED = [], '#b3261e'
# ---------------------------------------------------------------- 1 order sheet
sheet('printplaat 1/5', 'Bestelblad', 'geen')
text(11, 18, 'Buddy Carrier, versie A', 6, INK, weight=800); text(11, 24, 'Printplaat waar de Heltec Wireless Tracker op komt, met aansluitingen voor scherm, kompas, knop, schakelaar en accu.', 3, GREY)
photo('top', 12, 36, 66); photo('bottom', 84, 36, 66); text(62, 33, 'Bovenkant', 3, INK, 'middle', 700); text(104, 33, 'Onderkant', 3, INK, 'middle', 700)
text(160, 35, 'Instellingen bij de fabrikant', 4, INK, weight=700)
rows(160, 42, [('Base material', 'FR-4'), ('Layers', '2'), ('Dimensions', f'{BW:.1f} × {BH:.1f} mm'), ('PCB quantity', '5 (meestal het minimum)'), ('Thickness', '1.6 mm'), ('Colour', 'green, met witte opdruk'), ('Surface finish', 'lead-free HASL'), ('Copper weight', '1 oz'), ('Min. track / space', '0.25 / 0.20 mm'), ('Min. hole', '0.30 mm'), ('Via covering', 'tented'), ('Castellated holes', 'no'), ('Impedance control', 'no')])
text(160, 122, 'Wat je meestuurt', 4, INK, weight=700)
rows(160, 129, [('gerbers.zip', 'altijd: de printplaat zelf'), ('bom.csv', 'alleen als zij ook de kleine onderdelen solderen'), ('positions.csv', 'idem: de plek van elk onderdeel (onderkant)')])
text(160, 152, 'Solderen zij, kies dan "assembly, bottom side" en controleer', 2.9); text(160, 156.5, 'in hun voorbeeld of elk onderdeel goed ligt en goed gedraaid is.', 2.9)
rect(11, 128, 140, 42, '#fdf1f0', RED, 0.35, 1.5); text(15, 135, 'Nog niet bestellen. Eerst deze punten:', 3.6, RED, weight=700)
for i, s in enumerate(('Meet de afstand tussen de pinrijen van de Heltec. Aangenomen: 25,4 mm.', 'Print blad 2 op 100% en leg de Heltec op het passtuk (1:1).', 'Meet waar de accustekker onder de Heltec zit. Die moet in de opening vallen.', 'Controleer plus en min van jullie accu tegen de opdruk bij ACCU.', 'Laat iemand met ervaring naar het schema kijken, bijvoorbeeld een docent.')):
    rect(15, 139.1 + 5.6 * i, 2.3, 2.3, '#fff', INK, 0.25, 0.3)
    text(19.5, 141.2 + 5.6 * i, s, 2.8)
text(11, 200, 'Ontwerpcontroles in KiCad 10: 0 fouten. De printplaat is nog nooit gebouwd of getest.', 2.8, GREY)
pages.append(flush())

# ---------------------------------------------------------------- 2 dimensions
sheet('printplaat 2/5', 'Maattekening', '2:1', 'Bovenaanzicht. Alle hoeken van de rand: R 1. Hoeken van de opening: R 1,5.')
S, x0, y0 = 2, 38, 30
X, Y = lambda x: x0 + (x - TL) * S, lambda y: y0 + (y - HE[1]) * S
svg('outline', x0, y0, BW * S, BH * S)
dim(X(TL), Y(HE[3]), X(HE[2]), Y(HE[3]), f(BW), 14); dim(X(TL), Y(HE[3]), X(COL), Y(HE[3]), f(COL - TL), 7); dim(X(COL), Y(HE[3]), X(0), Y(HE[3]), f(-COL), 7); dim(X(0), Y(HE[3]), X(ROW), Y(HE[3]), f(ROW) + '  pinrijen, nameten', 7)
dim(X(HE[2]), Y(HE[1]), X(HE[2]), Y(HE[3]), f(BH), 20); dim(X(HE[2]), Y(HE[1]), X(HE[2]), Y(WIN[1]), f(WIN[1] - HE[1]), 10); dim(X(HE[2]), Y(WIN[1]), X(HE[2]), Y(WIN[3]), f(WIN[3] - WIN[1]), 10); dim(X(HE[2]), Y(WIN[3]), X(HE[2]), Y(HE[3]), f(HE[3] - WIN[3]), 10)
dim(X(g['EDGE_L']), Y(HE[1]), X(WIN[0]), Y(HE[1]), f(WIN[0] - g['EDGE_L']), -5); dim(X(WIN[0]), Y(HE[1]), X(WIN[2]), Y(HE[1]), f(WIN[2] - WIN[0]), -5); dim(X(WIN[2]), Y(HE[1]), X(HE[2]), Y(HE[1]), f(HE[2] - WIN[2]), -5)
dim(X(TL), Y(TT), X(TL), Y(HE[3]), f(HE[3] - TT), -7); dim(X(TL), Y(HE[1]), X(TL), Y(TT), f(TT - HE[1]), -7)
text(X(12.7), Y(26), 'opening voor', 3, GREY, 'middle'); text(X(12.7), Y(28), 'de accustekker', 3, GREY, 'middle')
text(184, 28, 'Gaten', 4, INK, weight=700)
drl = {}
import zipfile
z = zipfile.ZipFile(HW + 'output/gerbers.zip')
for n in z.namelist():
    if n.endswith('.drl'):
        tool, dia = None, {}
        for l in z.read(n).decode().splitlines():
            m = re.match(r'(T\d+)C([\d.]+)$', l)
            if m: dia[m[1]] = float(m[2])
            elif re.match(r'T\d+$', l): tool = l
            elif l[:1] == 'X': drl[dia[tool], 'NPTH' in n] = drl.get((dia[tool], 'NPTH' in n), 0) + 1
USE = {0.3: 'doorverbindingen (via)', 0.75: 'accustekker JST-PH', 1.0: 'pinnen en draden', 2.2: 'uitlijngaten, zonder koper'}
table(183, 34, [('Ø', 14), ('Aantal', 18), ('Waarvoor', 62)], [(f(d), str(n), USE.get(d, '')) for (d, _), n in sorted(drl.items())], 5.4, 2.8)
text(184, 68, 'Verder', 4, INK, weight=700)
rows(184, 75, [('Pinafstand', '2,54 mm, tussen pin 8 en 9 één plek leeg'), ('Dikte', '1,6 mm'), ('Uitlijngaten', f'midden van de Heltec, op {f(3.4 - HE[1])} en {f(53 - HE[1])} van boven')], 25, 5.2, 2.7)
text(184, 98, 'Passtuk, schaal 1:1', 4, INK, weight=700); text(184, 103, 'Print op 100% en leg de Heltec erop.', 2.8, GREY); svg('outline', 206, 108, BW, BH)
rect(184, 160, 10, 0.5, INK, 'none'); text(184, 165, '10 mm', 2.6); text(184, 168.6, 'controle', 2.4, GREY)
pages.append(flush())

# ---------------------------------------------------------------- 3 schematic
sheet('printplaat 3/5', 'Schema', 'geen', 'Zelfde namen betekent: met elkaar verbonden. Kruisje = niet aangesloten. Doorgekruist onderdeel = alleen plaatsen als het nodig is.')
svg('buddy-carrier', 10, 12, 277, 166, '22 28 275 182')
pages.append(flush())

# ---------------------------------------------------------------- 4 copper
sheet('printplaat 4/5', 'Koperlagen', '2:1', 'Alleen om te bekijken. De fabrikant gebruikt de Gerber-bestanden.')
for n, t, x in (('front', 'Bovenkant', 24), ('back', 'Onderkant (van onderen gezien)', 158)): text(x + BW, 18, t, 3.4, INK, 'middle', 700); svg(n, x, 24, BW * 2, BH * 2)
pages.append(flush())

# ---------------------------------------------------------------- 5 build
sheet('printplaat 5/5', 'Onderdelen en solderen', '1,6:1')
NL = {'J1': ('JST-PH-stekker, 2 pins, recht', 'accu'), 'J6': ('2 draden naar SH1.25-stekker', 'naar de accustekker van de Heltec'), 'J2': ('11 draden', 'scherm ZJY180-TV2.0'), 'J3': ('4 draden', 'kompas GY-271'), 'J4': ('4 draden', 'vrij: kantelsensor of trilmotor'), 'J5': ('3 draden', 'zijknop en schuifschakelaar'),
      'Q1,Q2': ('AO3401A, SOT-23', 'accubeveiliging en aan/uit'), 'R1,R2': ('33 Ω, 0603', 'SPI-lijnen'), 'R3': ('10 kΩ, 0603', 'PEN naar 3V3'), 'R6': ('470 kΩ, 0603', 'schakelaar'), 'C1': ('10 µF 10 V, 0805', 'bij het scherm'), 'C2': ('100 nF, 0603', 'bij het scherm'), 'U1': ('Heltec Wireless Tracker V1.1', 'met 2 × 8 en 2 × 16 pinheaders')}
bom = [(r['Refs'].replace(',', ', '), r['Qty'], *NL[r['Refs']]) for r in csv.DictReader(open(HW + 'output/bom.csv'))]
bom.append(('R4, R5', '0', '4,7 kΩ, 0603', 'alleen als het kompas geen pull-ups heeft'))
text(11, 18, 'Onderdelen', 4, INK, weight=700); table(10, 24, [('Nr', 16), ('Aantal', 14), ('Onderdeel', 54), ('Waarvoor', 62)], bom, 5.2, 2.7)
text(11, 107, 'Volgorde van solderen', 4, INK, weight=700)
for i, s in enumerate(('De kleine onderdelen op de onderkant: R, C en Q.', 'De accustekker J1 op de bovenkant.', 'De Heltec met pinheaders. Let op: USB bij de tekst USB, scherm naar boven.', 'De draden: J6, dan scherm, kompas, knop en schakelaar.')): text(11, 113.5 + 5.2 * i, f'{i + 1}.', 2.8, GREY); text(16, 113.5 + 5.2 * i, s, 2.8)
text(11, 141, 'Testen voordat de accu erop gaat', 4, INK, weight=700)
for i, s in enumerate(('Meet met een multimeter: geen kortsluiting tussen 3V3 en GND, en tussen ACCU + en −.', 'Zet USB op de Heltec, nog zonder accu. Tussen 3V3 en GND hoort 3,3 V te staan.', 'Haal USB eraf en sluit de accu aan, stekker J6 nog los van de Heltec. Schakelaar aan: accuspanning op J6. Uit: 0 V.', 'Controleer plus en min op J6 tegen de stekker van de Heltec. Pas daarna verbinden.', 'Laad op met de schakelaar aan. Blijf er de eerste keer bij.')): text(11, 147.5 + 5.2 * i, f'{i + 1}.', 2.8, GREY); text(16, 147.5 + 5.2 * i, s, 2.8)
text(240, 18, 'Onderkant (van onderen gezien)', 3.2, INK, 'middle', 700); svg('assembly', 194, 24, BW * 1.6, BH * 1.6)
pages.append(flush())
save('printplaat-buddy-carrier', 'Buddy Carrier, versie A', pages)
