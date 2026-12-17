"""Buddy carrier board Rev A: the Heltec Wireless Tracker as a module, plus all wiring of the prototype.

Writes the KiCad schematic, the footprint library and the placed (unrouted) board. Run with KiCad's own Python, see README.md.
The pin numbers come from firmware-display/src/boards/board_heltec_tracker.h.
"""
import json, os, re, subprocess, sys, uuid
HERE = os.path.dirname(os.path.abspath(__file__))
APP = '/Applications/KiCad/KiCad.app/Contents'
SYM, FP = APP + '/SharedSupport/symbols/', APP + '/SharedSupport/footprints/'
NAME = 'buddy-carrier'
os.chdir(HERE)

# ---- Heltec header pins, top view, USB up: (silk name, net or None) ----
L = [('5V', None), ('GND', 'GND'), ('3V3', '+3V3'), ('GND', 'GND'), ('3V3', '+3V3'), ('GND', 'GND'), ('Vext', None), ('GND', 'GND'),
     ('RST', None), ('0', 'USER_BTN'), ('1', None), ('2', None), ('3', None), ('19', None), ('20', None), ('21', None),
     ('26', 'TFT_CS'), ('48', None), ('47', None), ('33', None), ('34', None), ('35', None), ('36', None), ('37', 'TFT_BL')]
R = [('18', None), ('17', 'TOUCH_IRQ'), ('16', None), ('15', None), ('7', 'TFT_RST'), ('6', 'I2C_SCL'), ('5', 'I2C_SDA'), ('4', 'TOUCH_CS'),
     ('46', None), ('45', None), ('44', 'SPI_MISO'), ('43', None), ('14', None), ('13', None), ('12', None), ('11', None),
     ('10', None), ('9', None), ('8', None), ('42', 'GPIO42'), ('41', 'GPIO41'), ('40', 'TFT_DC'), ('39', None), ('38', None)]
P = 2.54
PIN_Y = [P * (i + (i > 7)) for i in range(24)]          # one position is skipped between the 8-pin and 16-pin header

# ---- parts: ref, library symbol, value, footprint, sheet x, y, nets per pin, dnp ----
HDR = 'Connector_PinHeader_2.54mm:PinHeader_1x%02d_P2.54mm_Vertical'
DISP = [('VCC', '+3V3'), ('GND', 'GND'), ('CLK', 'SPI_CLK'), ('MOSI', 'SPI_MOSI'), ('RES', 'TFT_RST'), ('DC', 'TFT_DC'), ('BLK', 'TFT_BL'),
        ('MISO', 'SPI_MISO'), ('CS1', 'TFT_CS'), ('CS2', 'TOUCH_CS'), ('PEN', 'TOUCH_IRQ')]
I2C = [('VCC', '+3V3'), ('GND', 'GND'), ('SCL', 'I2C_SCL'), ('SDA', 'I2C_SDA')]
KEYS = [('BTN', 'USER_BTN'), ('GND', 'GND'), ('SW', 'PWR_SW')]
R06, C06, C08, SOT = 'Resistor_SMD:R_0603_1608Metric', 'Capacitor_SMD:C_0603_1608Metric', 'Capacitor_SMD:C_0805_2012Metric', 'Package_TO_SOT_SMD:SOT-23'
PARTS = [
    ('J1', 'Connector_Generic:Conn_01x02', 'LiPo 3.7V (JST-PH)', 'Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical', 50.8, 50.8, ['BAT_IN', 'GND'], 0),
    ('Q1', 'Transistor_FET:AO3401A', 'AO3401A', SOT, 91.44, 50.8, ['GND', 'VBAT_MID', 'BAT_IN'], 0),
    ('Q2', 'Transistor_FET:AO3401A', 'AO3401A', SOT, 137.16, 50.8, ['PWR_SW', 'VBAT_MID', 'VBAT_OUT'], 0),
    ('R6', 'Device:R', '470k', R06, 165.1, 50.8, ['VBAT_MID', 'PWR_SW'], 0),
    ('J6', 'Connector_Generic:Conn_01x02', 'To Heltec battery plug', HDR % 2, 205.74, 50.8, ['VBAT_OUT', 'GND'], 0),
    ('J2', 'Connector_Generic:Conn_01x11', 'Display ZJY180-TV2.0', HDR % 11, 281.94, 106.68, [n for _, n in DISP], 0),
    ('J3', 'Connector_Generic:Conn_01x04', 'Compass GY-271', HDR % 4, 281.94, 147.32, [n for _, n in I2C], 0),
    ('J4', 'Connector_Generic:Conn_01x04', 'I2C spare (tilt/haptic)', HDR % 4, 281.94, 172.72, [n for _, n in I2C], 0),
    ('J5', 'Connector_Generic:Conn_01x03', 'Button + power switch', HDR % 3, 281.94, 198.12, [n for _, n in KEYS], 0),
    ('R1', 'Device:R', '33R', R06, 203.2, 106.68, ['GPIO41', 'SPI_CLK'], 0),
    ('R2', 'Device:R', '33R', R06, 218.44, 106.68, ['GPIO42', 'SPI_MOSI'], 0),
    ('R3', 'Device:R', '10k', R06, 203.2, 142.24, ['+3V3', 'TOUCH_IRQ'], 0),
    ('R4', 'Device:R', '4k7', R06, 218.44, 142.24, ['+3V3', 'I2C_SCL'], 1),
    ('R5', 'Device:R', '4k7', R06, 233.68, 142.24, ['+3V3', 'I2C_SDA'], 1),
    ('C1', 'Device:C', '10uF', C08, 203.2, 177.8, ['+3V3', 'GND'], 0),
    ('C2', 'Device:C', '100nF', C06, 218.44, 177.8, ['+3V3', 'GND'], 0),
]
uid = lambda s: str(uuid.uuid5(uuid.NAMESPACE_URL, 'buddy-carrier/' + s))


def block(text, start):
    """The balanced (...) that starts at `start`."""
    d, q, i = 0, False, start
    while True:
        c = text[i]
        if c == '"' and text[i - 1] != '\\': q = not q
        elif not q: d += (c == '(') - (c == ')')
        i += 1
        if d == 0: return text[start:i]


def libsym(lib_id):
    lib, name = lib_id.split(':')
    t = open(SYM + lib + '.kicad_sym').read()
    b = block(t, t.index('(symbol "%s"' % name))
    m = re.search(r'\(extends "([^"]+)"\)', b)
    if m:                                               # flatten a derived symbol: graphics of the parent
        parent = m.group(1)
        b = block(t, t.index('(symbol "%s"' % parent)).replace('"%s' % parent, '"%s' % name)
    return b.replace('(symbol "%s"' % name, '(symbol "%s"' % lib_id, 1)


def heltec_symbol():
    s = ['(symbol "buddy:Heltec_Wireless_Tracker" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes)',
         '(property "Reference" "U" (at 0 36.83 0) (effects (font (size 1.27 1.27))))',
         '(property "Value" "Heltec_Wireless_Tracker" (at 0 -36.83 0) (effects (font (size 1.27 1.27))))',
         '(property "Footprint" "buddy:Heltec_Wireless_Tracker" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))',
         '(property "Datasheet" "https://heltec.org" (at 0 0 0) (hide yes) (effects (font (size 1.27 1.27))))',
         '(symbol "Heltec_Wireless_Tracker_0_1" (rectangle (start -15.24 34.29) (end 15.24 -34.29) (stroke (width 0.254) (type default)) (fill (type background)))',
         '(text "USB-C" (at 0 31.75 0) (effects (font (size 1.27 1.27)))) (text "GNSS patch" (at 0 -31.75 0) (effects (font (size 1.27 1.27)))))',
         '(symbol "Heltec_Wireless_Tracker_1_1"']
    for side, pins, x, a in (('L', L, -20.32, 0), ('R', R, 20.32, 180)):
        for i, (n, _) in enumerate(pins):
            kind = 'power_out' if (side, i) == ('L', 2) else 'passive'
            nm = n if not n.isdigit() else 'GPIO' + n
            s.append('(pin %s line (at %g %g %d) (length 5.08) (name "%s" (effects (font (size 1.27 1.27)))) (number "%d" (effects (font (size 1.27 1.27)))))'
                     % (kind, x, round(30.48 - PIN_Y[i], 3), a, nm, i + 1 + 24 * (side == 'R')))
    return '\n'.join(s) + '))'


def schematic():
    h = heltec_symbol()
    open('buddy.kicad_sym', 'w').write('(kicad_symbol_lib (version 20241209) (generator "buddy")\n' + h.replace('"buddy:', '"', 1) + ')\n')
    open('sym-lib-table', 'w').write('(sym_lib_table (version 7) (lib (name "buddy")(type "KiCad")(uri "${KIPRJMOD}/buddy.kicad_sym")(options "")(descr "")))\n')
    open('fp-lib-table', 'w').write('(fp_lib_table (version 7) (lib (name "buddy")(type "KiCad")(uri "${KIPRJMOD}/buddy.pretty")(options "")(descr "")))\n')
    libs = {i: libsym(i) for i in sorted({p[1] for p in PARTS} | {'power:GND', 'power:+3V3', 'power:PWR_FLAG'})}
    libs['buddy:Heltec_Wireless_Tracker'] = h
    root, out, n = uid('sheet'), [], [0]
    fx = '(effects (font (size 1.27 1.27))%s)'

    def sym(lib_id, ref, val, fp, x, y, pins, dnp=0, hide_ref=False, ry=None):
        box = 3.81 if ry is None else ry
        out.append('(symbol (lib_id "%s") (at %g %g 0) (unit 1) (exclude_from_sim no) (in_bom %s) (on_board yes) (dnp %s) (uuid "%s")' %
                   (lib_id, x, y, 'no' if ref[0] == '#' else 'yes', 'yes' if dnp else 'no', uid(ref)))
        side = re.match(r'[RCQ]\d', ref)                # two-pin parts: text to the right, the nets are above and below
        rx, ry_, vx, vy = (x + (6.35 if ref[0] == 'Q' else 2.54), y - 1.27, x + (6.35 if ref[0] == 'Q' else 2.54), y + 1.27) if side else (x, y - box - 2.54, x, y + box + (2.54 if not hide_ref else 0))
        fxt = fx % (' (justify left)' if side else '')
        out.append('(property "Reference" "%s" (at %g %g 0) %s %s)' % (ref, rx, ry_, '(hide yes)' if hide_ref else '', fxt))
        out.append('(property "Value" "%s" (at %g %g 0) %s)' % (val, vx, vy, fxt))
        out.append('(property "Footprint" "%s" (at %g %g 0) (hide yes) %s)' % (fp, x, y, fx % ''))
        out.append(''.join('(pin "%s" (uuid "%s"))' % (p, uid(ref + '.' + p)) for p in pins))
        out.append('(instances (project "%s" (path "/%s" (reference "%s") (unit 1)))))' % (NAME, root, ref))

    def power(name, x, y):
        n[0] += 1
        ref = '#PWR%02d' % n[0] if name != 'PWR_FLAG' else '#FLG%02d' % n[0]
        sym('power:' + name, ref, name, '', x, y, ['1'], hide_ref=True, ry=3.81 if name == 'GND' else -3.81)

    def attach(x, y, a, net):
        """Stub + label (or ground/supply symbol) on a pin; `a` is the pin angle in the symbol."""
        if net is None:
            out.append('(no_connect (at %g %g) (uuid "%s"))' % (x, y, uid('nc%g,%g' % (x, y))))
            return
        dx, dy = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}[a]
        k = 15.24 if net in ('GND', '+3V3') and dx else 2.54     # supply labels stand clear of the signal names
        x2, y2 = round(x + dx * k, 3), round(y + dy * k, 3)
        out.append('(wire (pts (xy %g %g) (xy %g %g)) (stroke (width 0) (type default)) (uuid "%s"))' % (x, y, x2, y2, uid('w%g,%g' % (x, y))))
        if net in ('GND', '+3V3') and not dx: power(net, x2, y2)
        else:
            rot, just = {(-1, 0): (180, 'right'), (1, 0): (0, 'left'), (0, 1): (270, 'right'), (0, -1): (90, 'left')}[(dx, dy)]
            kind = 'global_label' if net in ('GND', '+3V3') else 'label'
            extra = '(shape passive)' if kind == 'global_label' else ''
            out.append('(%s "%s" %s (at %g %g %d) (effects (font (size 1.27 1.27)) (justify %s%s)) (uuid "%s"))' %
                       (kind, net, extra, x2, y2, rot, just, '' if extra else ' bottom', uid('l%g,%g' % (x, y))))

    def place(lib_id, ref, val, fp, x, y, nets, dnp=0, ry=None):
        pins = re.findall(r'\(pin\s+\w+\s+\w+\s+\(at ([-\d.]+) ([-\d.]+) (\d+)\).*?\(number "(\d+)"', libs[lib_id], re.S)
        ys = [abs(float(p[1])) for p in pins]
        sym(lib_id, ref, val, fp, x, y, [p[3] for p in pins], dnp, ry=max(ys) + 2.54 if ry is None else ry)
        for px, py, a, num in pins:
            attach(round(x + float(px), 3), round(y - float(py), 3), int(a), nets[int(num) - 1])

    place('buddy:Heltec_Wireless_Tracker', 'U1', 'Heltec Wireless Tracker V1.1', 'buddy:Heltec_Wireless_Tracker', 109.22, 149.86, [n for _, n in L + R], ry=35.56)
    for ref, lib, val, fp, x, y, nets, dnp in PARTS: place(lib, ref, val, fp, x, y, nets, dnp)
    for net, x in (('GND', 233.68), ('BAT_IN', 248.92), ('+3V3', 264.16)):       # tell ERC these nets are fed
        if net == '+3V3': continue
        power('PWR_FLAG', x, 50.8)
        attach(x, 50.8, 90, net)
    for x, y, t in ((38.1, 33.02, 'POWER: reverse-polarity protection (Q1) and on/off (Q2). The slide switch on J5 only pulls the gate low, so it carries no battery current.'),
                    (38.1, 96.52, 'MODULE: Heltec Wireless Tracker V1.1, top view, USB up'),
                    (187.96, 91.44, 'SPI series resistors'), (187.96, 127, 'Pull-ups (R4/R5: only if no I2C module has its own)'), (187.96, 162.56, 'Decoupling at the display'),
                    (248.92, 83.82, 'TO THE LID (wires)')):
        out.append('(text "%s" (exclude_from_sim no) (at %g %g 0) (effects (font (size 1.8 1.8) bold) (justify left bottom)) (uuid "%s"))' % (t, x, y, uid(t)))
    open(NAME + '.kicad_sch', 'w').write(
        '(kicad_sch (version 20250114) (generator "buddy") (uuid "%s") (paper "A3")\n(title_block (title "Buddy carrier board") (rev "A") (company "Smart Things") '
        '(comment 1 "First draft: check footprints against the real parts before ordering"))\n(lib_symbols\n%s)\n%s\n(sheet_instances (path "/" (page "1"))))\n'
        % (root, '\n'.join(libs.values()), '\n'.join(out)))
    cls = lambda name, w, pr: dict(name=name, clearance=0.2, track_width=w, via_diameter=0.7, via_drill=0.3, priority=pr, diff_pair_gap=0.25, diff_pair_width=0.2,
                                   microvia_diameter=0.3, microvia_drill=0.1, wire_width=6, bus_width=12, line_style=0, pcb_color='rgba(0, 0, 0, 0.000)', schematic_color='rgba(0, 0, 0, 0.000)')
    json.dump({'meta': {'filename': NAME + '.kicad_pro', 'version': 3},
               'board': {'design_settings': {'rules': {'min_clearance': 0.2, 'min_track_width': 0.2, 'min_copper_edge_clearance': 0.3, 'min_hole_to_hole': 0.5, 'min_through_hole_diameter': 0.3, 'min_via_diameter': 0.6, 'min_resolved_spokes': 1}}},
               'net_settings': {'classes': [cls('Default', 0.25, 2147483647), cls('Power', 0.5, 0), cls('Battery', 0.8, 1)], 'meta': {'version': 4},
                                'netclass_patterns': [dict(netclass='Power', pattern='+3V3')] + [dict(netclass='Battery', pattern=p) for p in ('BAT_IN', 'VBAT_*', '/BAT_IN', '/VBAT_*')]}},
              open(NAME + '.kicad_pro', 'w'), indent=2)


# ---- board; origin = Heltec pin 1 (5V), mm, y down, USB at the top ----
OX, OY = 100.0, 60.0
ROW = 25.4                                              # distance between the two header rows, EST: datasheet drawing scales to 25.2
HE = (-1.3, -1.34, ROW + 1.3, 62.3)                     # Heltec outline 28.0 x 63.64
COL = -4.6                                              # column of wire pads next to the Heltec
EDGE_L, TAB_L, TAB_T = COL - 1.7, -24.9, 55.8
WINDOW = (5.7, 6.5, 19.7, 48.0)                         # free space for the battery plug under the Heltec
COIL = (19.7, 19.0, 26.7, 21.6)                         # 2.4 GHz spring antenna: no copper here
PLACE = {'U1': (0, 0, 0, 0), 'J5': (COL, 3.0, 0, 0), 'J3': (COL, 11.8, 0, 0), 'J4': (COL, 23.2, 0, 0), 'J2': (COL, 34.6, 0, 0),   # ref: x, y, angle, bottom
         'J1': (-22.0, 58.2, 0, 0), 'Q1': (-16.2, 58.9, 180, 1), 'Q2': (-12.0, 58.9, 0, 1), 'J6': (-8.1, 57.8, 0, 0), 'R6': (-14.1, 61.4, 0, 1),
         'C1': (3.0, 34.3, 90, 1), 'C2': (3.0, 38.0, 90, 1), 'R3': (3.0, 28.6, 90, 1), 'R4': (3.0, 14.0, 90, 1), 'R5': (3.0, 18.0, 90, 1),
         'R1': (21.6, 53.34, 180, 1), 'R2': (21.6, 50.8, 180, 1)}


def board():
    import pcbnew as k
    mm = lambda x, y: k.VECTOR2I_MM(x + OX, y + OY)

    def text(parent, s, x, y, size=0.8, layer=k.F_SilkS, rot=0, just=None, w=None):
        t = k.PCB_TEXT(parent)
        t.SetText(s); t.SetPosition(mm(x, y) if parent.GetClass() == 'BOARD' else k.VECTOR2I_MM(x, y)); t.SetLayer(layer)
        t.SetTextSize(k.VECTOR2I_MM(size * 0.9, size)); t.SetTextThickness(k.FromMM(w or max(0.1, size * 0.15))); t.SetTextAngleDegrees(rot)
        if just is not None: t.SetHorizJustify(just)
        if layer == k.B_SilkS: t.SetMirrored(True)
        parent.Add(t)

    def rect(parent, r, layer, w, rel=False):
        s = k.PCB_SHAPE(parent, k.SHAPE_T_RECT)
        f = k.VECTOR2I_MM if rel else mm
        s.SetStart(f(r[0], r[1])); s.SetEnd(f(r[2], r[3])); s.SetLayer(layer); s.SetWidth(k.FromMM(w)); parent.Add(s)

    # footprint of the Heltec module
    os.makedirs('buddy.pretty', exist_ok=True)           # KiCad only recognises the folder as a library when it holds a footprint
    open('buddy.pretty/Heltec_Wireless_Tracker.kicad_mod', 'w').write('(footprint "Heltec_Wireless_Tracker" (version 20241229) (generator "buddy") (layer "F.Cu"))')
    f = k.FOOTPRINT(None)
    f.SetFPID(k.LIB_ID('buddy', 'Heltec_Wireless_Tracker')); f.SetAttributes(k.FP_THROUGH_HOLE)
    f.Reference().SetPosition(k.VECTOR2I_MM(ROW / 2, 4.6)); f.Value().SetLayer(k.F_Fab); f.Value().SetPosition(k.VECTOR2I_MM(ROW / 2, 30)); f.Value().SetTextSize(k.VECTOR2I_MM(1, 1))
    f.Reference().SetLayer(k.F_Fab)
    for side, pins, x in ((0, L, 0.0), (1, R, ROW)):
        for i, (n, _) in enumerate(pins):
            p = k.PAD(f)
            p.SetNumber(str(i + 1 + 24 * side)); p.SetAttribute(k.PAD_ATTRIB_PTH); p.SetLayerSet(k.PAD.PTHMask())
            p.SetShape(k.PAD_SHAPE_RECT if not side and not i else k.PAD_SHAPE_CIRCLE)
            p.SetSize(k.VECTOR2I_MM(1.7, 1.7)); p.SetDrillSize(k.VECTOR2I_MM(1.0, 1.0)); p.SetPosition(k.VECTOR2I_MM(x, PIN_Y[i])); f.Add(p)
            text(f, n, x + (-1.2 if side else 1.2), PIN_Y[i], 0.8, k.F_SilkS, 0, k.GR_TEXT_H_ALIGN_RIGHT if side else k.GR_TEXT_H_ALIGN_LEFT)
    rect(f, HE, k.F_Fab, 0.1, True)
    for x in (0, ROW): rect(f, (x - 1.3, HE[1], x + 1.3, HE[3]), k.F_CrtYd, 0.05, True)      # only the pin rows: the space between them is used
    k.FootprintSave('buddy.pretty', f)

    subprocess.run([APP + '/MacOS/kicad-cli', 'sch', 'export', 'netlist', '--format', 'kicadsexpr', '-o', NAME + '.net', NAME + '.kicad_sch'], check=True, stdout=subprocess.DEVNULL)
    t = open(NAME + '.net').read(); os.remove(NAME + '.net')
    nets = {}
    for m in re.finditer(r'\(net\s+\(code', t):
        b = block(t, m.start()); name = re.search(r'\(name "([^"]*)"', b).group(1)
        for r, p in re.findall(r'\(node\s+\(ref "([^"]+)"\)\s+\(pin "([^"]+)"', b): nets[r, p] = name
    stamps = dict(re.findall(r'\(comp\s+\(ref "([^"]+)"\).*?\(tstamps "([^"]+)"\)\)', t, re.S))

    path = NAME + '.kicad_pcb'
    if os.path.exists(path): os.remove(path)
    b = k.NewBoard(path)
    made = {}
    info = {p[0]: p for p in PARTS}
    for ref, (x, y, a, bottom) in PLACE.items():
        fpid = 'buddy:Heltec_Wireless_Tracker' if ref == 'U1' else info[ref][3]
        lib, name = fpid.split(':')
        fp = k.FootprintLoad('buddy.pretty' if lib == 'buddy' else FP + lib + '.pretty', name)
        fp.SetFPID(k.LIB_ID(lib, name)); fp.SetReference(ref); fp.SetValue('Heltec Wireless Tracker V1.1' if ref == 'U1' else info[ref][2])
        fp.SetPath(k.KIID_PATH('/' + uid(ref)))
        b.Add(fp); fp.SetPosition(mm(x, y))
        if bottom: fp.Flip(mm(x, y), k.FLIP_DIRECTION_LEFT_RIGHT)
        fp.SetOrientationDegrees(a)
        if ref != 'U1' and info[ref][7]: fp.SetDNP(True)
        if ref[0] == 'J':
            fp.Reference().SetLayer(k.F_Fab)
            if lib != 'Connector_JST':                  # bare wire pads: drop the pin header outline and its 3D model
                for g in list(fp.GraphicalItems()):
                    if g.GetLayer() in (k.F_SilkS, k.F_CrtYd): fp.Remove(g)
                fp.Models().clear()
        if bottom: fp.Reference().SetTextSize(k.VECTOR2I_MM(0.7, 0.8)); fp.Reference().SetTextThickness(k.FromMM(0.12))
        for p in fp.Pads():
            net = nets.get((ref, p.GetNumber()))
            if net is None: continue
            if net not in made:
                made[net] = k.NETINFO_ITEM(b, net); b.Add(made[net])
            p.SetNet(made[net])
        made[ref] = fp
    for ref, names in (('J2', DISP), ('J3', I2C), ('J4', I2C), ('J5', KEYS)):
        for i, (n, _) in enumerate(names):
            for lay in (k.F_SilkS, k.B_SilkS): text(b, n, COL + 1.15, PLACE[ref][1] + P * i, 0.8, lay, 0, k.GR_TEXT_H_ALIGN_LEFT if lay == k.F_SilkS else k.GR_TEXT_H_ALIGN_RIGHT)
    for ref, s in (('J5', 'KNOP'), ('J3', 'KOMPAS'), ('J4', 'I2C'), ('J2', 'SCHERM')): text(b, s, -3.4, PLACE[ref][1] - 1.8, 0.8)
    # SMD references: next to the part, towards the window
    for ref in ('C1', 'C2', 'R3', 'R4', 'R5'): made[ref].Reference().SetPosition(mm(3.0, PLACE[ref][1] - 2.0))
    made['C1'].Reference().SetPosition(mm(3.0, 31.9 + 0.1)); made['C2'].Reference().SetPosition(mm(3.0, 39.9))
    for ref in ('Q1', 'Q2'): made[ref].Reference().SetPosition(mm(PLACE[ref][0], 56.7))
    made['R6'].Reference().SetPosition(mm(-17.0, 61.4))
    for ref in ('R1', 'R2'): made[ref].Reference().SetPosition(mm(18.8, PLACE[ref][1]))
    for x, s in ((-22.0, '+'), (-20.0, '-')): text(b, s, x, 61.65, 0.8)
    text(b, 'ACCU', -17.1, 59.4, 0.9, rot=90); text(b, '+', -9.7, 57.8, 1.0); text(b, '-', -9.7, 60.34, 1.0); text(b, 'NAAR', -13.2, 58.6, 0.8); text(b, 'HELTEC', -13.2, 59.9, 0.8)
    text(b, 'BUDDY CARRIER  REV A', ROW / 2, 59.7, 1.1); text(b, 'Smart Things 2026', ROW / 2, 57.9, 0.9)
    text(b, 'USB', ROW / 2, 0.2, 1.2); text(b, 'BUDDY CARRIER REV A', 12.7, 60.6, 0.9, k.B_SilkS)

    # outline with rounded corners, window, two alignment holes
    pts = [(EDGE_L, HE[1]), (HE[2], HE[1]), (HE[2], HE[3]), (TAB_L, HE[3]), (TAB_L, TAB_T), (EDGE_L, TAB_T)]
    def poly(pts, r):
        out = []
        for i, c in enumerate(pts):
            a, d = pts[i - 1], pts[(i + 1) % len(pts)]
            u = lambda q: ((q[0] > c[0]) - (q[0] < c[0]), (q[1] > c[1]) - (q[1] < c[1]))
            (ax, ay), (dx, dy) = u(a), u(d)
            s, e = (c[0] + ax * r, c[1] + ay * r), (c[0] + dx * r, c[1] + dy * r)
            o = (c[0] + (ax + dx) * r, c[1] + (ay + dy) * r); h = r * 0.70710678
            out.append((s, (o[0] - (ax + dx) * h, o[1] - (ay + dy) * h), e))
        for i, (s, m, e) in enumerate(out):
            g = k.PCB_SHAPE(b, k.SHAPE_T_ARC); g.SetArcGeometry(mm(*s), mm(*m), mm(*e)); g.SetLayer(k.Edge_Cuts); g.SetWidth(k.FromMM(0.1)); b.Add(g)
            g = k.PCB_SHAPE(b, k.SHAPE_T_SEGMENT); g.SetStart(mm(*e)); g.SetEnd(mm(*out[(i + 1) % len(out)][0])); g.SetLayer(k.Edge_Cuts); g.SetWidth(k.FromMM(0.1)); b.Add(g)
    poly(pts, 1.0)
    x0, y0, x1, y1 = WINDOW; poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], 1.5)
    for i, (x, y) in enumerate(((ROW / 2, 3.4), (ROW / 2, 53.0))):
        fp = k.FootprintLoad(FP + 'MountingHole.pretty', 'MountingHole_2.2mm_M2'); fp.SetFPID(k.LIB_ID('MountingHole', 'MountingHole_2.2mm_M2')); fp.SetReference('H%d' % (i + 1))
        fp.SetAttributes(k.FP_BOARD_ONLY | k.FP_EXCLUDE_FROM_BOM | k.FP_EXCLUDE_FROM_POS_FILES); b.Add(fp); fp.SetPosition(mm(x, y)); fp.Reference().SetLayer(k.F_Fab)
        for g in list(fp.GraphicalItems()):
            if g.GetLayer() in (k.F_CrtYd, k.B_CrtYd): fp.Remove(g)

    def zone(r, layers, net=None, fill=False):
        z = k.ZONE(b); ls = k.LSET()
        for l in layers: ls.AddLayer(l)
        z.SetLayerSet(ls); o = z.Outline(); o.NewOutline()
        for x, y in ((r[0], r[1]), (r[2], r[1]), (r[2], r[3]), (r[0], r[3])): o.Append(mm(x, y))
        if net: z.SetNet(net); z.SetLocalClearance(k.FromMM(0.25)); z.SetMinThickness(k.FromMM(0.25)); z.SetThermalReliefSpokeWidth(k.FromMM(0.4)); z.SetThermalReliefGap(k.FromMM(0.3)); z.SetIslandRemovalMode(k.ISLAND_REMOVAL_MODE_ALWAYS)
        else:
            z.SetIsRuleArea(True); z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True); z.SetDoNotAllowZoneFills(not fill); z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
        b.Add(z)
    zone((TAB_L, HE[1], HE[2], HE[3]), (k.F_Cu, k.B_Cu), made['GND']); zone(COIL, (k.F_Cu, k.B_Cu))
    m = 0.35                                            # keep tracks away from the board edge and the window
    zone((x0 - m, y0 - m, x1 + m, y1 + m), (k.F_Cu, k.B_Cu), fill=True)
    for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]): zone((min(ax, bx) - m, min(ay, by) - m, max(ax, bx) + m, max(ay, by) + m), (k.F_Cu, k.B_Cu), fill=True)
    # battery path by hand: 0.8 mm wide, locked, so the autorouter cannot squeeze it
    at = lambda ref, num: next(((p.GetPosition().x / 1e6 - OX, p.GetPosition().y / 1e6 - OY) for p in made[ref].Pads() if p.GetNumber() == num))
    for net, pts, w in (('/BAT_IN', [at('J1', '1'), (-22.0, 60.4), (-18.5, 60.4), at('Q1', '3')], 0.8), ('/VBAT_MID', [at('Q1', '2'), at('Q2', '2')], 0.8),
                        ('/VBAT_OUT', [at('Q2', '3'), (-9.9, 57.8), at('J6', '1')], 0.8), ('/VBAT_MID', [at('Q1', '2'), at('R6', '1')], 0.4), ('/PWR_SW', [at('Q2', '1'), at('R6', '2')], 0.25)):
        for p, q in zip(pts, pts[1:]):
            t = k.PCB_TRACK(b); t.SetStart(mm(*p)); t.SetEnd(mm(*q)); t.SetWidth(k.FromMM(w)); t.SetLayer(k.B_Cu); t.SetNet(made[net]); t.SetLocked(True); b.Add(t)
    b.BuildConnectivity(); k.SaveBoard(path, b)
    print('EXPORT', k.ExportSpecctraDSN(b, sys.argv[2]))


def finish():
    """Import the routed session, fill the ground planes, save."""
    import pcbnew as k
    b = k.LoadBoard(NAME + '.kicad_pcb')
    print('IMPORT', k.ImportSpecctraSES(b, sys.argv[2]))
    k.ZONE_FILLER(b).Fill(b.Zones()); k.SaveBoard(NAME + '.kicad_pcb', b)


{'sch': schematic, 'pcb': board, 'finish': finish}[sys.argv[1]]()
