"""Build Terminal Damage's damage panel as an element of the game's own HUD: drawn by the game, in its font, with its
own entry in the HUD editor (move, scale, on/off).

usage: python build.py <addon folder> [preview folder]
Needs Python 3.14, numpy, Pillow and rsvg-convert. Reads the game's archives from F1_25_DIR (default: the Steam folder).

Two looks in one scene, switched by a leaf: 'game' (the game's own panels: a dark fade, a thin white edge, hatching) and
'halo' (Project Halo's broadcast cards: the lap time card's width, fills and bars). Each has a header, a strip of six icons
(option: always) and a row per problem, worst first. The DLL writes the leaves (view_model_data.hud_td_*,
probe/40b_native_panel.inc); leaves.txt lists them and a test compares the two.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'lib'))
import hudkit as H  # noqa: E402

KEY = 'terminal_damage'                       # the HUD editor's name is lng_hud_component_<key> (assets/text.json)
TMPL = 'hud_terminal_damage'
SCENE = H.P + 'art/osd/components/terminal_damage/td_panel.idf'
TEMPL = H.P + 'templates/terminal_damage_templates.ui'
PARTS = ['engine', 'ers', 'gearbox', 'brakes', 'suspension', 'power']     # dicons::icon's order
SLOTS = len(PARTS)
INK = ['#dadce6', '#f5d21e', '#ff8a1f', '#ff3b30']                        # fine, check, warning, failure
WORDS = ['OK', 'CHECK', 'WARNING', 'FAILURE']
W, ROW = 343, 36
X0, Y0 = -48, 292           # from the top right corner: right edge and top, under the lap times with best and previous
DARK = '#14151a'

L = 'hud_td_'


# ---------------------------------------------------------------- art
def icon(n, c, size=24):
    def line(*p):
        return '<path d="M' + ' L'.join(f'{p[i]} {p[i + 1]}' for i in range(0, len(p), 2)) + '"/>'

    def dot(x, y, r):
        return f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r}" fill="{c}" stroke="none"/>'
    b = {
        'engine': '<path d="M5 9H8L9 7H15L16 9H18V11H20.5V16H18V18.5H10L8 16H5Z"/>' + line(9.5, 4.5, 14.5, 4.5)
                  + line(12, 4.5, 12, 7) + line(2.5, 10.5, 2.5, 14.5) + line(2.5, 12.5, 5, 12.5),
        'ers': f'<rect x="3" y="7" width="16" height="10" rx="2"/><g fill="{c}" stroke="none"><rect x="19.6" y="10" width="2" '
               'height="4" rx=".8"/><path d="M13 8.6L8.2 12.9H11.2L10.8 15.4L15.8 11.1H12.6Z"/></g>',
        'gearbox': ''.join(line(g, 5.5, g, 18.5) + dot(g, 5, 2.1) + dot(g, 19, 2.1) for g in (5.5, 12, 18.5))
                   + line(5.5, 12, 18.5, 12),
        'brakes': '<circle cx="10.5" cy="12" r="7.3"/>' + dot(10.5, 12, 2.2)
                  + ''.join(dot(10.5 + 4.6 * math.cos(i * math.pi / 3 + .52), 12 + 4.6 * math.sin(i * math.pi / 3 + .52), .85)
                            for i in range(6)) + '<path stroke-width="3.2" d="M15.97 4.35A9.4 9.4 0 0 1 15.97 19.65"/>',
        'suspension': '<path d="M12 3.6L17.5 6L6.5 9L17.5 12L6.5 15L17.5 18L12 20.4"/>'
                      '<path stroke-width="2.2" d="M6 3.6H18M6 20.4H18"/>',
        'power': '<path d="M5.99 19.51A8.5 8.5 0 1 1 18.01 19.51"/>' + line(12, 13.5, 6.2, 11.2) + dot(12, 13.5, 1.9)
                 + line(9, 20.5, 15, 20.5)}[n]
    return H.svg(f'<g transform="scale({size / 24})" fill="none" stroke="{c}" stroke-width="1.8" stroke-linejoin="round" '
                 f'stroke-linecap="round">{b}</g>', size, size)


def edge_art(part):
    """The game look's panel in three pieces, 344 px wide: its top (32), a slice of its middle (4) and its bottom (8)."""
    w, h, y = 344, {'top': 32, 'mid': 4, 'bot': 8}[part], {'top': 0, 'mid': -20, 'bot': -32}[part]
    r, b = w - 1, 39
    d = (f'<linearGradient id="b" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="{w}" y2="0"><stop offset="0" stop-color="{DARK}" '
         f'stop-opacity="0"/><stop offset=".3" stop-color="{DARK}" stop-opacity=".72"/><stop offset="1" stop-color="{DARK}" '
         'stop-opacity=".9"/></linearGradient><linearGradient id="e" gradientUnits="userSpaceOnUse" x1="0" y1="0" '
         f'x2="{w}" y2="0"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset=".55" stop-color="#fff" '
         'stop-opacity=".55"/><stop offset="1" stop-color="#fff" stop-opacity=".95"/></linearGradient>')
    s = (f'M0 1H{r - 7}Q{r} 1 {r} 8V{b - 7}Q{r} {b} {r - 7} {b}H0')
    return H.svg(f'<g transform="translate(0 {y})"><path d="{s}Z" fill="url(#b)"/><path d="{s}" fill="none" stroke="url(#e)" '
                 'stroke-width="1.6"/></g>', w, h, d)


def row_art(c):
    d = ('<linearGradient id="m"><stop offset=".25" stop-color="#000"/><stop offset="1" stop-color="#fff"/></linearGradient>'
         '<pattern id="h" width="6" height="6" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width="2.6" '
         'height="6" fill="#fff"/></pattern><mask id="k"><rect width="340" height="36" fill="url(#m)"/></mask>')
    return H.svg(f'<g mask="url(#k)"><rect y="2" width="340" height="32" fill="{c}" opacity=".34"/><rect y="2" width="340" '
                 'height="32" fill="url(#h)" opacity=".10"/></g>', 340, 36, d)


def slash_art(n):
    return H.svg(''.join(f'<path d="M{2 + i * 9} 15L{8 + i * 9} 1h4.4L{6.4 + i * 9} 15Z" fill="{INK[n] if i < n else "#fff"}" '
                         f'opacity="{1 if i < n else .25}"/>' for i in range(3)), 32, 16)


def flat(c, a=1):
    return H.svg(f'<rect width="4" height="4" fill="{c}" opacity="{a}"/>', 4, 4)


def art():
    s = {f'i_{p}{n}': icon(p, INK[n]) for p in PARTS for n in range(4)}
    s |= {'top': edge_art('top'), 'mid': edge_art('mid'), 'bot': edge_art('bot')}
    s |= {f'row{n}': row_art(INK[n]) for n in (1, 2, 3)}
    s |= {f'slash{n}': slash_art(n) for n in range(4)}
    s |= {f'f{n}': flat(INK[n]) for n in range(4)}
    s |= {'white': flat('#f9faff'), 'track': flat('#3A3C4A'), 'head': flat('#1C1E25'), 'cell': flat('#0C0E16'),
          'body': flat('#15161D'), 'foot': flat('#101117'), 'hair': flat('#ffffff', .2)}
    return s


# ---------------------------------------------------------------- scene and template, together
class Panel:
    def __init__(self, geom, emb):
        self.s = H.Scene(SCENE, 'nick.terminal-damage-probe')
        self.s.geom, self.emb = geom, emb
        self.leaves = {}

    def leaf(self, name, kind='bool'):
        assert self.leaves.setdefault(name, kind) == kind
        return L + name

    def group(self, parent, name, leaf, y=0, preview=False):
        """-> (scene null, its template node) visible while the leaf is true; preview: shown in the HUD editor's picture"""
        o = self.s.null(parent, name, 0, y, hidden=not preview)
        return o, H.show(self.leaf(leaf), name)

    def quad(self, parent, name, art, x, y, w, h, layer, leaf=None, preview=False):
        self.s.quad(parent, name, self.emb[art], x - W, y, w, h, layer, hidden=bool(leaf) and not preview)
        return [H.show(self.leaf(leaf), name)] if leaf else []

    def text(self, parent, name, x, mid, cap, style, align, box, col, literal=None, leaf=None):
        self.s.text(parent, name, x - W, mid, cap, style, align, box)
        return [H.words(name, literal, self.leaf(leaf, 'text') if leaf else None), H.colour(name, col)]

    def build(self):
        s = self.s
        s.point('tl_customisation', -W, 0)
        s.point('br_customisation', 0, 120)
        root = s.null(None, 'td_panel')
        on = H.show(self.leaf('on'), 'td_panel')
        for look in ('game', 'halo'):
            g, n = self.group(root, look, look, preview=look == 'game')
            getattr(self, look)(g, n[1].items)
            on[1].items.append(n)
        return on

    def rows(self, parent, k, look, mode, y, bg, cells, capped):
        """The problem rows under the header (mode a: option auto) or under the icon strip (mode s)."""
        g, n = self.group(parent, f'{k}_{mode}', f'rows_{mode}', y, preview=capped and mode == 's')
        for i in range(SLOTS):
            r, rn = self.group(g, f'{k}_{mode}{i}', f'r{i}', i * ROW)
            kids = rn[1].items
            kids += bg(r, f'{k}_{mode}{i}', i)
            for lv in (1, 2, 3):
                q, qn = self.group(r, f'{k}_{mode}{i}l{lv}', f'r{i}l{lv}')
                cells(q, f'{k}_{mode}{i}l{lv}', lv)
                ix = {'g': 64, 'h': 12}[k]
                for p, name in enumerate(PARTS):
                    qn[1].items += self.quad(q, f'{k}_{mode}{i}l{lv}p{p}', f'i_{name}{lv}', ix, 6, 24, 24, 40, f'r{i}p{p}')
                kids.append(qn)
            kids += self.text(r, f'{k}_{mode}{i}n', {'g': 100, 'h': 64}[k], ROW / 2 + .5, 12.2, 'OSD_17_bold', 'left',
                              {'g': 230, 'h': 265}[k], '#ffffff', leaf=f'r{i}t')
            n[1].items.append(rn)
        if capped:
            for i in range(SLOTS + 1):
                n[1].items += self.quad(g, f'{k}_{mode}end{i}', 'bot', -1, i * ROW, 344, 8, 20, f'n{i}', i == 0)
        return n

    def game(self, g, kids):
        self.quad(g, 'g_top', 'top', -1, 0, 344, 32, 20)
        for lv in range(4):
            q, n = self.group(g, f'g_w{lv}', f'w{lv}', preview=lv == 0)
            self.quad(q, f'g_slash{lv}', f'slash{lv}', W - 46, 9, 32, 16, 40)
            n[1].items += self.text(q, f'g_word{lv}', W - 56, 17, 10, 'OSD_17_bold', 'right', 220,
                                    INK[lv] if lv else '#ffffff', WORDS[lv] if lv else 'CAR STATUS')
            kids.append(n)
        st, n = self.group(g, 'g_strip', 'strip', 32, preview=True)
        self.quad(st, 'g_strip_bg', 'mid', -1, 0, 344, 44, 20)
        cw = (W - 14 - 74) / 6
        for p, name in enumerate(PARTS):
            for lv in range(4):
                n[1].items += self.quad(st, f'g_p{p}l{lv}', f'i_{name}{lv}', 74 + p * cw + cw / 2 - 12, 7, 24, 24, 40,
                                        f'p{p}l{lv}', lv == 0)
        kids.append(n)

        def bg(r, pre, i):
            self.quad(r, pre + '_bg', 'mid', -1, 0, 344, ROW, 20)
            return []

        def cells(q, pre, lv):
            self.quad(q, pre + '_fill', f'row{lv}', 0, 0, 340, ROW, 22)
        kids.append(self.rows(g, 'g', 'game', 's', 76, bg, cells, True))
        kids.append(self.rows(g, 'g', 'game', 'a', 32, bg, cells, True))

    def halo(self, g, kids):
        self.quad(g, 'h_head', 'head', 0, 0, W, 30, 20)
        kids += self.text(g, 'h_title', 15, 15.5, 10.3, 'OSD_17_regular', 'left', 200, '#f9faff', 'CAR STATUS')
        for lv in range(4):
            q, n = self.group(g, f'h_w{lv}', f'w{lv}')
            self.quad(q, f'h_line{lv}', f'f{lv}' if lv else 'white', 0, 30, W, 4, 22)
            n[1].items += self.text(q, f'h_word{lv}', W - 15, 15.5, 10.3, 'OSD_17_bold', 'right', 130,
                                    INK[lv] if lv else '#9ea2b3', WORDS[lv])
            kids.append(n)
        st, n = self.group(g, 'h_strip', 'strip', 34)
        self.quad(st, 'h_strip_bg', 'body', 0, 0, W, 50, 20)
        cw = (W - 30 - 25) / 6
        for p, name in enumerate(PARTS):
            x = 15 + p * (cw + 5)
            self.quad(st, f'h_track{p}', 'track', x, 39, cw, 4, 22)
            for lv in range(4):
                q, qn = self.group(st, f'h_p{p}l{lv}', f'p{p}l{lv}')
                self.quad(q, f'h_i{p}l{lv}', f'i_{name}{lv}', x + cw / 2 - 12, 8, 24, 24, 40)
                if lv:
                    self.quad(q, f'h_b{p}l{lv}', f'f{lv}', x, 39, cw, 4, 24)
                n[1].items.append(qn)
        kids.append(n)

        def bg(r, pre, i):
            self.quad(r, pre + '_bg', 'body' if i % 2 else 'foot', 0, 0, W, ROW, 20)
            self.quad(r, pre + '_cell', 'cell', 0, 0, 48, ROW, 21)
            return []

        def cells(q, pre, lv):
            self.quad(q, pre + '_bar', f'f{lv}', 48, 5, 4, ROW - 10, 24)
        kids.append(self.rows(g, 'h', 'halo', 's', 84, bg, cells, False))
        kids.append(self.rows(g, 'h', 'halo', 'a', 34, bg, cells, False))


def main():
    addon = sys.argv[1]
    os.makedirs(os.path.join(addon, 'erp'), exist_ok=True)
    race, pers = H.UI + 'flow_race.erp', H.UI + 'persistent.erp'
    st = H.read(race, [H.WW_SCENE, H.TEMPLATES])
    st.update(H.read(pers, [H.LAYOUTS]))
    emb, res, images = {}, [], art()
    for name, img in images.items():
        emb[name], r = H.sprite_resources('terminal_damage', 'td_' + name, img)
        res += r
    p = Panel(H.wrong_way_geom(st[H.WW_SCENE][0]), emb)
    tree = p.build()
    scene = p.s.to_bytes(st[H.WW_SCENE][0])
    tpl = H.template(st[H.TEMPLATES][0], TMPL, SCENE, KEY, [tree], look_back='car')
    lay = H.layout(st[H.LAYOUTS][0], KEY, TMPL, SCENE, 'anchor_top_right', X0, Y0)
    three = [race, H.UI + 'flow_options.erp', pers]
    out = {
        'td_panel': (race, [(SCENE, 'UILayout', [scene], H.WW_SCENE)] + [(n, t, f, None) for n, t, f in res], three),
        'td_template': (race, [(TEMPL, 'UIDF', [tpl], H.TEMPLATES)], three[:2]),
        'td_layout': (pers, [(H.LAYOUTS, 'UIDL', [lay], None)], [pers])}
    ops = []
    for name, (ref, r, erps) in out.items():
        size = H.write_erp(os.path.join(addon, 'erp', name + '.erp'), ref, r)
        ops.append({'op': 'overlay', 'erps': erps, 'source': f'erp/{name}.erp'})
        print(f'{name}.erp: {len(r)} resources, {size} bytes')
    with open(os.path.join(addon, 'erp', 'td_hud.json'), 'w', newline='\n') as f:
        json.dump({'schema_version': 1, 'ops': ops}, f, indent=2)
        f.write('\n')
    with open(os.path.join(HERE, 'leaves.txt'), 'w', newline='\n') as f:
        f.writelines(f'{k} {L}{n}\n' for n, k in sorted(p.leaves.items()))
    print(f'{len(p.s.names)} elements, {len(p.leaves)} leaves, scene {len(scene)} bytes, template {len(tpl)} bytes')
    if len(sys.argv) > 2:
        previews(sys.argv[2], scene, tpl, {emb[n]: i for n, i in images.items()})


def state(look, problems, strip):
    """The leaves the DLL writes for problems [(part, level)], worst first."""
    v = {'on': True, look: True, 'strip': strip, 'rows_s': strip, 'rows_a': not strip, f'n{len(problems)}': True}
    v[f'w{max([lv for _, lv in problems], default=0)}'] = True
    lv = dict(problems)
    for i, n in enumerate(PARTS):
        v[f'p{i}l{lv.get(n, 0)}'] = True
    for i, (n, l) in enumerate(problems):
        v |= {f'r{i}': True, f'r{i}l{l}': True, f'r{i}p{PARTS.index(n)}': True, f'r{i}t': n.upper()}
    return {'view_model_data.' + L + k: x for k, x in v.items()}


def previews(folder, scene, tpl, images):
    from PIL import Image
    from simulate import simulate
    os.makedirs(folder, exist_ok=True)
    frame = os.environ.get('HUD_FRAME')
    one, three = [('suspension', 3)], [('suspension', 3), ('gearbox', 2), ('power', 1)]
    states = (([], True), (one, False), (three, True), ([(p, 3 - i % 3) for i, p in enumerate(PARTS)], True))
    tiles = []
    for look in ('game', 'halo'):
        for problems, strip in states:
            size = (393, 340)
            bg = Image.open(frame).crop([round(v * 4 / 3) for v in (1504, 60, 1897, 400)]) if frame else None
            tiles.append(simulate(scene, tpl, images, state(look, problems, strip), size, (368, 20),
                                  os.path.join(HERE, 'saira.ttf'), bg=bg))
    w, h = tiles[0].size
    sheet = Image.new('RGB', (4 * (w + 8), 2 * (h + 8)))
    for i, t in enumerate(tiles):
        sheet.paste(t.convert('RGB'), (i % 4 * (w + 8), i // 4 * (h + 8)))
    sheet.save(os.path.join(folder, 'damage-panel.png'))


if __name__ == '__main__':
    main()
