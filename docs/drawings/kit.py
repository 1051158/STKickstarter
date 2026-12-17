"""Drawing helpers for the poster, the case drawings and the board document. Units are mm on paper."""
import html, os, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, '../..')
VERSION, DATE = 'versie A', '17 december 2026'
INK, GREY, LINE, PLAN, BG = '#16202c', '#66717e', '#c9d1da', '#8a5a00', '#f5f7f9'
o = []
add = o.append
E = html.escape


def text(x, y, s, size=2.5, fill=INK, anchor='start', weight=400, rot=None, style=''):
    add(f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" font-weight="{weight}"' + (f' transform="rotate({rot} {x:.2f} {y:.2f})"' if rot else '') + f' {style}>{E(s)}</text>')


def rect(x, y, w, h, fill='none', stroke=INK, sw=0.3, r=0, dash=None):
    add(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"' + (f' stroke-dasharray="{dash}"' if dash else '') + '/>')


def line(pts, color=INK, sw=0.3, dash=None, halo=False):
    d = ' '.join(f'{x:.2f},{y:.2f}' for x, y in pts)
    if halo: add(f'<polyline points="{d}" fill="none" stroke="#fff" stroke-width="{sw + 0.9}"/>')
    add(f'<polyline points="{d}" fill="none" stroke="{color}" stroke-width="{sw}" stroke-linejoin="round"' + (f' stroke-dasharray="{dash}"' if dash else '') + '/>')


def circle(x, y, r, fill='none', stroke=INK, sw=0.3, dash=None):
    add(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"' + (f' stroke-dasharray="{dash}"' if dash else '') + '/>')


def dot(x, y, c): circle(x, y, 0.75, c, '#fff', 0.15)


def panel(n, x, y, w, h, title, sub=''):
    rect(x, y, w, h, '#fff', LINE, 0.3, 1.5)
    circle(x + 5, y + 5, 2.6, INK, 'none'); text(x + 5, y + 6.15, str(n), 3.2, '#fff', 'middle', 700)
    text(x + 9.5, y + 6.3, title, 3.9, INK, weight=700)
    if sub: text(x + w - 4, y + 6.1, sub, 2.4, GREY, 'end')


def dim(x1, y1, x2, y2, label, off):
    """Dimension line, `off` mm to the side (horizontal: down, vertical: right)."""
    if y1 == y2:
        y = y1 + off
        for x in (x1, x2): line([(x, y1 + (0.8 if off > 0 else -0.8)), (x, y + (0.8 if off > 0 else -0.8))], GREY, 0.15)
        a, b = (x1, y), (x2, y); text((x1 + x2) / 2, y - 0.7, label, 2.4, INK, 'middle')
    else:
        x = x1 + off
        for y in (y1, y2): line([(x1 + (0.8 if off > 0 else -0.8), y), (x + (0.8 if off > 0 else -0.8), y)], GREY, 0.15)
        a, b = (x, y1), (x, y2); text(x - 0.7, (y1 + y2) / 2, label, 2.4, INK, 'middle', rot=-90)
    add(f'<line x1="{a[0]:.2f}" y1="{a[1]:.2f}" x2="{b[0]:.2f}" y2="{b[1]:.2f}" stroke="{GREY}" stroke-width="0.2" marker-start="url(#a)" marker-end="url(#a)"/>')


def table(x, y, cols, rows, lh, size=2.4, swatch={}):
    cx = [x]
    for _, w in cols: cx.append(cx[-1] + w)
    for (h, _), c in zip(cols, cx): text(c + 1, y, h, size, GREY, weight=700)
    for i, r in enumerate(rows):
        yy = y + lh * (i + 1)
        if i % 2 == 0: rect(x, yy - lh * 0.7, cx[-1] - x, lh, BG, 'none')
        for s, c in zip(r, cx):
            if s in swatch and c == cx[0]: rect(c + 1, yy - size * 0.78, 4.5, size * 0.85, swatch[s], 'none', r=0.4); text(c + 7, yy, s, size, INK, weight=700)
            else: text(c + 1, yy, s, size)


def sheet(nr, title, scale, note=''):
    """A4 frame with title block."""
    rect(0, 0, 297, 210, '#fff', 'none'); rect(6, 6, 285, 198, 'none', INK, 0.35)
    rect(181, 180, 110, 24, '#fff', INK, 0.35); line([(181, 190), (291, 190)]); line([(181, 197), (291, 197)]); line([(230, 190), (230, 204)]); line([(262, 190), (262, 204)])
    text(184, 187, title, 5, INK, weight=700); text(288, 186.8, f'Buddy · {nr}', 3, GREY, 'end')
    for x, y, a, b in ((184, 194.6, 'Schaal', scale), (233, 194.6, 'Maten', 'mm'), (265, 194.6, 'Versie', VERSION[-1]), (184, 201.6, 'Team', 'Smart Things'), (233, 201.6, 'Status', 'concept'), (265, 201.6, '', DATE)):
        text(x, y, a, 2.3, GREY); text(x + (11 if a else 0), y, b, 2.5, INK, weight=700)
    if note: text(11, 200, note, 2.5, GREY)


def flush():
    """The SVG drawn so far; starts a new page."""
    s = ''.join(o); o.clear(); return s


def save(name, title, pages, w=297, h=210, png=0):
    """Write pages (from flush) to pdf/<name>.pdf with Chrome."""
    defs = f'''<defs><marker id="a" viewBox="0 0 6 6" refX="6" refY="3" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0 1.5 6 3 0 4.5z" fill="{GREY}"/></marker>
<marker id="b" viewBox="0 0 6 6" refX="5" refY="3" markerWidth="4" markerHeight="4" orient="auto"><path d="M0 0 6 3 0 6z" fill="{INK}"/></marker>
<pattern id="h" width="1.4" height="1.4" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width="1.4" height="1.4" fill="#fff"/><line x1="0" y1="0" x2="0" y2="1.4" stroke="#b3261e" stroke-width="0.35"/></pattern>
<pattern id="i" width="1.4" height="1.4" patternUnits="userSpaceOnUse" patternTransform="rotate(-45)"><rect width="1.4" height="1.4" fill="#fff"/><line x1="0" y1="0" x2="0" y2="1.4" stroke="#1c57a5" stroke-width="0.3"/></pattern></defs>'''
    svg = ''.join(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" font-family="Helvetica Neue, Helvetica, Arial, sans-serif">{defs if i == 0 else ""}{p}</svg>' for i, p in enumerate(pages))
    page, pdf = os.path.join(HERE, 'page.html'), os.path.join(HERE, 'pdf', name + '.pdf')
    open(page, 'w').write(f'<!doctype html><meta charset="utf-8"><title>{html.escape(title)}</title><style>@page{{size:{w}mm {h}mm;margin:0}}html,body{{margin:0}}svg{{display:block;width:{w}mm;height:{h - 0.1}mm;break-after:page}}svg:last-child{{break-after:auto}}</style>{svg}')
    subprocess.run(['/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', '--headless', '--disable-gpu', '--no-pdf-header-footer', '--print-to-pdf=' + pdf, 'file://' + page], check=True, stderr=subprocess.DEVNULL)
    os.remove(page)
    if png: subprocess.run(['pdftoppm', '-r', str(png), '-png', '-singlefile', pdf, pdf[:-4]], check=True)
    info = subprocess.run(['pdfinfo', pdf], capture_output=True, text=True).stdout
    print(name, next(l for l in info.splitlines() if l.startswith('Pages')))
