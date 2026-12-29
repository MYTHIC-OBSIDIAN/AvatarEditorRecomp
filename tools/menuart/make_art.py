#!/usr/bin/env python3
"""Draws the menus' artwork and packs it into menuart.pack (read by src/menu_art.cpp).

  make_art.py OUT.pack --background PICTURE [--glyphs FOLDER] [--keys FOLDER] [--icons FOLDER] [--font FILE] [--music FILE]
              [--sheet SHEET.png]

Needs rsvg-convert, Pillow, and ffmpeg for --music. PICTURE is what stands behind the avatar. --glyphs holds
button_A.png and friends, the controller buttons shown in the hints (the originals stay where a file is missing); --keys
holds Key_Enter.png, Mouse_left_click.png and friends for the keyboard and mouse. --icons holds your own white-on-dark
tile icons: props, accessories, headwear and dressup, as .png. --font is a TrueType
face for the name box and panels. --music plays in place of the menu music."""
import argparse, base64, io, os, random, struct, subprocess, tempfile
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageDraw
import icons

WHITE, PALE, ORANGE, ORANGE_HI = '#ffffff', '#a9b8cf', '#b8451f', '#f0642a'
TILE_SCALE = 2                 # caption tiles stretch to their place, so they can be sharper than the originals
SCALE = 1                      # everything else is shown at its own size

DEFS = '''<defs>
<linearGradient id="pu" x2="0" y2="1"><stop offset="0" stop-color="#3a4f74"/><stop offset=".5" stop-color="#22324f"/><stop offset="1" stop-color="#172339"/></linearGradient>
<linearGradient id="ps" x2="0" y2="1"><stop offset="0" stop-color="#6f8fbd"/><stop offset=".5" stop-color="#38557f"/><stop offset="1" stop-color="#253c60"/></linearGradient>
<radialGradient id="wu" cy=".42" r=".75"><stop offset="0" stop-color="#1d3252"/><stop offset="1" stop-color="#080e1b"/></radialGradient>
<radialGradient id="ws" cy=".42" r=".75"><stop offset="0" stop-color="#3f7cc0"/><stop offset=".6" stop-color="#1c4378"/><stop offset="1" stop-color="#0c1e3c"/></radialGradient>
<linearGradient id="gu" x2="0" y2="1"><stop offset="0" stop-color="#b4bfd0"/><stop offset="1" stop-color="#8291a8"/></linearGradient>
<linearGradient id="gs" x2="0" y2="1"><stop offset="0" stop-color="#f2f7fd"/><stop offset="1" stop-color="#a5c3e4"/></linearGradient>
<linearGradient id="dg" x2="0" y2="1"><stop offset="0" stop-color="#2b3c5a"/><stop offset=".12" stop-color="#1b2942"/><stop offset="1" stop-color="#101a2d"/></linearGradient>
<linearGradient id="sh" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".26"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>
<linearGradient id="bar" x2="0" y2="1"><stop offset="0" stop-color="#e8622c"/><stop offset="1" stop-color="#a83a16"/></linearGradient>
<filter id="b1" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="1.6"/></filter>
<filter id="b3" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="3.2"/></filter>
</defs>'''

def render(w, h, body, scale=1):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w * scale}" height="{h * scale}">{DEFS}{body}</svg>'
    return subprocess.run(['rsvg-convert', '-f', 'png'], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout

def panel(x0, y0, x1, y1, r=6, tab=None):
    """The panel outline: rounded, its top edge stepping up near the right and sloping off to the corner."""
    if tab is None: tab = max(3.0, min(7.0, (x1 - x0) * .035))
    s = x0 + (x1 - x0) * .64
    e = s + tab * 3
    t = y0 + tab
    return (f'M{x0} {t + r}Q{x0} {t} {x0 + r} {t}H{s}Q{s + tab} {t} {(s + e) / 2} {y0 + tab / 2}T{e} {y0}'
            f'L{x1 - r} {y0 + tab * .4}Q{x1} {y0 + tab * .5} {x1} {y0 + tab * .4 + r}V{y1 - r}Q{x1} {y1} {x1 - r} {y1}H{x0 + r}Q{x0} {y1} {x0} {y1 - r}Z')

def frame(path, selected, fill=None):
    if selected:
        return (f'<path d="{path}" fill="none" stroke="#9cc8ff" stroke-width="6" filter="url(#b3)" opacity=".9"/>'
                f'<path d="{path}" fill="none" stroke="#fff" stroke-width="4" filter="url(#b1)" opacity=".8"/>'
                f'<path d="{path}" fill="{fill or "url(#ps)"}" stroke="#fff" stroke-width="2.6"/>')
    return (f'<path d="{path}" fill="#000" filter="url(#b1)" opacity=".5"/>'
            f'<path d="{path}" fill="{fill or "url(#pu)"}" stroke="#66799b" stroke-width="1.2"/>')

def stars(x0, y0, x1, y1, n, seed):
    r = random.Random(seed)
    return ''.join(f'<circle cx="{r.uniform(x0, x1):.1f}" cy="{r.uniform(y0, y1):.1f}" r="{r.choice((.4, .5, .6, .9))}" fill="#cfe2ff" opacity="{r.uniform(.25, .8):.2f}"/>' for _ in range(n))

def palette(state):
    return {'sel': (WHITE, '#a8cdf5', '#143056', ORANGE_HI), 'un': ('#b7c4d8', '#6c7f9f', '#0f1a2e', ORANGE),
                  'dis': ('#55637a', '#3a465b', '#101828', '#5a3a30')}[state]

def tint(icon, state):
    if callable(icon): return icon(state)
    f, m, k, o = palette(state)
    return icon.replace('{F}', f).replace('{M}', m).replace('{K}', k).replace('{O}', o)

def icon_at(icon, x, y, size, state):
    g = f'<g transform="translate({x} {y}) scale({size / 100})">{tint(icon, state)}</g>'
    glow = f'<g filter="url(#b3)" opacity=".55">{g}</g>' if state == 'sel' else ''
    return glow + g

def tile(icon, state, seed):
    """160x235: a picture well over a caption plate."""
    sel = state == 'sel'
    p = panel(7, 7, 153, 228, 6, 5)
    body = frame(p, sel)
    body += f'<rect x="14" y="19" width="132" height="132" rx="3" fill="url(#{"ws" if sel else "wu"})" stroke="{"#cfe4ff" if sel else "#41557a"}" stroke-width="1"/>'
    body += stars(16, 21, 144, 149, 26, seed) + icon_at(icon, 32, 37, 96, state)
    body += '<path d="M14 19H146V62Q80 78 14 92Z" fill="url(#sh)" opacity=".45"/>'
    body += f'<rect x="14" y="157" width="132" height="64" rx="3" fill="#060b16" opacity="{.35 if sel else .45}"/>'
    if state != 'dis':
        # on the frame, clear of the longest captions
        if sel: body += f'<rect x="9" y="163" width="4" height="52" fill="{ORANGE_HI}" filter="url(#b1)"/>'
        body += '<rect x="9" y="163" width="4" height="52" fill="url(#bar)"/>'
    return render(160, 235, body if state != 'dis' else f'<g opacity=".7">{body}</g>', TILE_SCALE)

def square(icon, state, w=128, h=128, box=(12, 11, 116, 116), pale=False, accent=None, scale=SCALE, isize=None):
    sel = state == 'sel'
    x0, y0, x1, y1 = box
    body = frame(panel(x0, y0, x1, y1, 6, 4), sel, f'url(#{"gs" if sel else "gu"})' if pale else None)
    if not pale:
        body += f'<rect x="{x0 + 6}" y="{y0 + 9}" width="{x1 - x0 - 12}" height="{y1 - y0 - 15}" rx="3" fill="url(#{"ws" if sel else "wu"})"/>'
        body += stars(x0 + 8, y0 + 11, x1 - 8, y1 - 8, 16, w * h)
    if accent:
        body += f'<rect x="{x0 + 6}" y="{y1 - 11}" width="{x1 - x0 - 12}" height="4" fill="{accent}"/>'
    if icon:
        s = isize or min(x1 - x0, y1 - y0) * .62
        body += icon_at(icon, (x0 + x1 - s) / 2, (y0 + y1 - s) / 2 + 1, s, state)
    return render(w, h, body, scale)

def ring_frame(state, holes, w=128, h=128, box=(9, 9, 119, 118)):
    """A frame with colours showing through; holes are (x0, y0, x1, y1), nested even-odd."""
    x0, y0, x1, y1 = box
    sel = state == 'sel'
    d = panel(x0, y0, x1, y1, 5, 4) + ''.join(f'M{a} {b}H{c}V{e}H{a}Z' for a, b, c, e in holes)
    glow = (f'<path d="{panel(x0, y0, x1, y1, 5, 4)}" fill="none" stroke="#9cc8ff" stroke-width="5" filter="url(#b3)"/>' if sel else '')
    edge = f'<path d="{d}" fill-rule="evenodd" fill="url(#{"ps" if sel else "pu"})" stroke="{"#fff" if sel else "#66799b"}" stroke-width="{2.4 if sel else 1.2}"/>'
    return render(w, h, glow + edge, SCALE)

def badge(cx, cy, r, fill, glyph, w=128, h=128, stroke='#fff'):
    s = r * 1.25
    return render(w, h, f'<circle cx="{cx}" cy="{cy}" r="{r + 1}" fill="#000" filter="url(#b1)" opacity=".6"/><circle cx="{cx}" cy="{cy}" r="{r}" fill="{fill}" stroke="{stroke}" stroke-width="1.8"/>'
                  + f'<g transform="translate({cx - s / 2} {cy - s / 2}) scale({s / 100})">{glyph}</g>', SCALE)

def wide(w, h, box, sel, pale=False, fill=None):
    return render(w, h, frame(panel(*box, 8), sel, fill or (f'url(#{"gs" if sel else "gu"})' if pale else None)), 1)

def art():
    a = {}
    M = lambda n, f, *x, **k: a.__setitem__('MEDIA/' + n, (f, x, k))
    for i, (stem, ic) in enumerate(icons.TILES.items()):
        for suffix, st in (('selected', 'sel'), ('unselected', 'un')): M(f'{stem}_{suffix}.png', tile, ic, st, i)
        if stem.startswith('colour_') or stem in ('goto_marketplace', 'photobooth'): M(f'{stem}_pressdisable.png', tile, ic, 'dis', i)
    for stem, ic in icons.REMOVE.items():
        for suffix, st in (('selected', 'sel'), ('unselected', 'un')): M(f'{stem}_{suffix}.png', square, ic, st)
    for suffix, st in (('selected', 'sel'), ('unselected', 'un'), ('pressdisable', 'dis')): M(f'award_locked_{suffix}.png', square, icons.AWARD_LOCKED, st)
    for side, ic in (('left', icons.CHEV_L), ('right', icons.CHEV_R)):
        # the title's file names are the way round the arrow travels, not the way it points
        ic = icons.CHEV_R if side == 'left' else icons.CHEV_L
        M(f'continue_arrow_{side}.png', square, ic, 'sel'); M(f'continue_arrow_{side}_unselected.png', square, ic, 'un')
    M('option_dialog_yes_selected.png', square, icons.CHECK, 'sel'); M('option_dialog_yes_unselected.png', square, icons.CHECK, 'un')
    M('AMP_option_dialog_yes_selected.png', square, icons.CHECK, 'sel')
    M('option_dialog_no_selected.png', square, icons.CROSS, 'sel', accent=ORANGE_HI); M('option_dialog_no_unselected.png', square, icons.CROSS, 'un', accent=ORANGE)
    tall = dict(w=180, h=235, box=(20, 20, 160, 213))
    M('option_dialog_no_tall_selected.png', square, icons.CROSS, 'sel', accent=ORANGE_HI, **tall); M('option_dialog_no_tall_unselected.png', square, icons.CROSS, 'un', accent=ORANGE, **tall)
    M('outfit_delete_selected.png', square, icons.BIN, 'sel', **tall); M('outfit_delete_unselected.png', square, icons.BIN, 'un', **tall)
    M('box_art_panel_selected.png', square, None, 'sel', pale=True, **tall); M('box_art_panel.png', square, None, 'un', pale=True, **tall)
    # backs of the item grids: light, so dark clothes stay readable
    for n in ('border_nofill_bg', '130x130_icon_selected'): M(n + '.png', square, None, 'sel', pale=True)
    for n in ('border_nofill_bgunselected', '130x130_icon_unselected'): M(n + '.png', square, None, 'un', pale=True)
    M('border_nofill_selected.png', ring_frame, 'sel', [(15, 17, 113, 112)]); M('border_nofill_unselected.png', ring_frame, 'un', [(15, 17, 113, 112)])
    for suffix, st in (('selected', 'sel'), ('unselected', 'un')):
        M(f'colour_tile_{suffix}.png', ring_frame, st, [(21, 21, 107, 107)])
        M(f'colour_tile_three_{suffix}.png', ring_frame, st, [(21, 21, 107, 107), (32, 32, 96, 96), (36, 36, 92, 92), (47, 47, 81, 81), (51, 51, 77, 77)])
        M(f'nav_lozenge_{suffix}.png', square, None, st, 230, 108, (14, 14, 215, 93))
    bar_x = lambda c1, c2: f'<path d="M18 30L30 18L64 52L98 18L110 30L76 64L110 98L98 110L64 76L30 110L18 98L52 64Z" fill="{c1}" stroke="{c2}" stroke-width="3"/>'
    M('delete_item_x_selected.png', render, 128, 128, bar_x(ORANGE_HI, '#fff'), SCALE); M('delete_item_x_unselected.png', render, 128, 128, bar_x(ORANGE, '#e8c4b6'), SCALE)
    M('saveoutfit_pressdisable.png', square, icons.CROSS, 'un', accent=ORANGE)
    disk = '<path d="M80 62V104M80 104L62 88M80 104L98 88" stroke="{F}" stroke-width="9" fill="none"/><path d="M52 104V126H108V104" stroke="{O}" stroke-width="8" fill="none"/>'
    M('saveoutfit_selected.png', render, 160, 235, disk.replace('{F}', '#1c3a66').replace('{O}', '#c8501f'), SCALE); M('saveoutfit_unselected.png', render, 160, 235, disk.replace('{F}', '#22324f').replace('{O}', '#a8431c'), SCALE)
    # panels
    M('main_preview_panel.png', wide, 431, 350, (18, 22, 413, 326), False, True); M('main_preview_panel_selected.png', wide, 431, 350, (18, 22, 413, 326), True, True)
    M('sub_preview_panel.png', wide, 230, 190, (17, 19, 212, 170), False, True); M('sub_preview_panel_selected.png', wide, 230, 190, (17, 19, 212, 170), True, True)
    M('dialog_bg.png', wide, 358, 358, (24, 27, 335, 329), False, False, 'url(#dg)'); M('AMP_dialog_bg.png', wide, 358, 358, (27, 30, 333, 326), False, False, 'url(#dg)')
    M('graphic_scene.png', wide, 410, 250, (3, 3, 407, 247), False, False, 'url(#dg)')
    M('marketplacebutton_selected.png', wide, 180, 120, (10, 10, 170, 110), True)
    M('ico_64x_Back.png', render, 64, 64, '<path d="M15 32L31 18V27H47V37H31V46Z" fill="#fff"/>', SCALE)
    # badges in the corners of grid items
    M('item_selected_tick.png', badge, 100, 102, 18, '#2c69ad', tint(icons.CHECK, 'sel'))
    M('item_purchased.png', badge, 100, 102, 18, '#22334f', tint(icons.HANGER + '<path d="M50 28L6 72H94Z" fill="none" stroke="{F}" stroke-width="9"/>', 'sel'), stroke='#a9b8cf')
    M('awardeditem.png', badge, 18, 18, 15, ORANGE, tint(icons.TROPHY.replace('{M}', '{F}').replace('{K}', '{F}'), 'sel'))
    M('awardeditemnotinstalled.png', badge, 18, 18, 15, '#56647c', tint(icons.TROPHY.replace('{M}', '{F}').replace('{K}', '{F}'), 'sel'), stroke='#a9b8cf')
    star = '<path d="M50 4L63 37L98 39L71 61L80 95L50 76L20 95L29 61L2 39L37 37Z" fill="#fff"/>'
    M('newitem.png', badge, 17, 17, 14, ORANGE, star)
    M('loadfailed.png', badge, 64, 64, 21, '#3b4b66', '<path d="M42 6H58L55 62H45Z M42 74H58V90H42Z" fill="#fff"/>')
    M('new_item_indicator.png', render, 64, 64, f'<path d="M16 7H46V57L31 47L16 57Z" fill="{ORANGE}" stroke="#fff" stroke-width="1.5"/><g transform="translate(20 15) scale(.22)">{star}</g>', SCALE)
    chips = ''.join(f'<rect x="{8 + 7 * i}" y="102" width="5.5" height="16" fill="{c}"/>' for i, c in enumerate(('#d8453a', '#58a860', '#3f7ed0')))
    M('more_colours.png', render, 128, 128, f'<rect x="4" y="97" width="27" height="26" rx="4" fill="#14213a" stroke="#fff" stroke-width="1.4"/>{chips}', SCALE)
    # the mirror
    p = panel(74, 24, 438, 486, 10, 9)
    hole = 'M103 57H409V455H103Z'
    M('closet_mirror_border.png', render, 512, 512, f'<path d="{p}" fill="none" stroke="#9cc8ff" stroke-width="7" filter="url(#b3)" opacity=".8"/><path d="{p}{hole}" fill-rule="evenodd" fill="url(#pu)"/><path d="{p}" fill="none" stroke="#fff" stroke-width="4"/><path d="{hole}" fill="none" stroke="#7f95b8" stroke-width="2"/><rect x="80" y="70" width="6" height="58" fill="url(#bar)"/>')
    M('closet_mirror_sheen.png', render, 512, 512, '<g fill="#b9d4f5" opacity=".20"><path d="M150 190L410 74V150L150 262Z M150 290L410 176V206L150 320Z M150 420L410 306V340L150 452Z"/></g>')
    M('editor_backsheen.png', render, 334, 720, '<defs><radialGradient id="q"><stop offset="0" stop-color="#6d9ad6" stop-opacity=".45"/><stop offset="1" stop-color="#6d9ad6" stop-opacity="0"/></radialGradient></defs><ellipse cx="167" cy="320" rx="160" ry="280" fill="url(#q)"/>')
    # height and width sliders
    ticks_v = ''.join(f'M4 {y}H20M63 {y}H79' for y in (72, 139, 206)); ticks_h = ''.join(f'M{x} 4V20M{x} 63V79' for x in (72, 139, 206))
    M('height_rail_bg.png', render, 83, 278, f'<rect x="5" y="5" width="73" height="268" rx="4" fill="#1c2d4b" fill-opacity=".75" stroke="#a9b8cf" stroke-width="2"/><path d="{ticks_v}" stroke="#fff" stroke-width="2.5"/>', SCALE)
    M('width_rail_bg.png', render, 278, 83, f'<rect x="5" y="5" width="268" height="73" rx="4" fill="#1c2d4b" fill-opacity=".75" stroke="#a9b8cf" stroke-width="2"/><path d="{ticks_h}" stroke="#fff" stroke-width="2.5"/>', SCALE)
    M('clasp_height.png', render, 131, 51, f'<path d="M9 6H122Q126 6 126 10V41Q126 45 122 45H9Q5 45 5 41V10Q5 6 9 6ZM16 13L28 25.5L16 38H115L103 25.5L115 13Z" fill-rule="evenodd" fill="#fff" stroke="{ORANGE}" stroke-width="1.5"/>', SCALE)
    M('clasp_width.png', render, 51, 131, f'<path d="M6 9V122Q6 126 10 126H41Q45 126 45 122V9Q45 5 41 5H10Q6 5 6 9ZM13 16L25.5 28L38 16V115L25.5 103L13 115Z" fill-rule="evenodd" fill="#fff" stroke="{ORANGE}" stroke-width="1.5"/>', SCALE)
    M('handle_track_arrow.png', render, 49, 51, '<path d="M43 5H28L6 25.5L28 46H43L22 25.5Z" fill="#fff"/>', SCALE)
    # page turning
    skip = '<path d="M20 38L38 57L20 76Z M40 38H45V76H40Z" fill="#fff"/>'
    glass = lambda: f'<rect x="5" y="4" width="49" height="107" rx="6" fill="#22365a" fill-opacity=".85" stroke="#fff" stroke-width="2.4"/><rect x="9" y="14" width="3" height="20" fill="{ORANGE_HI}"/>'
    M('page_turn_handle_left.png', render, 59, 115, glass() + skip, SCALE)
    M('page_turn_handle_right.png', render, 59, 115, glass() + f'<g transform="translate(59 0) scale(-1 1)">{skip}</g>', SCALE)
    M('page_turn_handle_radon_right.png', render, 57, 54, '<path d="M10 7L34 28L10 49Z M38 7H46V49H38Z" fill="#fff" stroke="#22365a" stroke-width="1.5"/>', SCALE)
    M('rotate_bar.png', render, 328, 72, '<g fill="none"><path d="M12 38Q164 74 316 38" stroke="#6d88b4" stroke-width="7"/><path d="M12 36Q164 70 316 36" stroke="#fff" stroke-width="2.5"/><path d="M12 36Q60 24 128 26M316 36Q268 24 200 26" stroke="#9fb4d4" stroke-width="5"/></g><path d="M124 12L156 26L124 40Z M204 12L172 26L204 40Z" fill="#fff"/>', SCALE)
    for n, c in (('neutralhandle', '#c3cfe0'), ('hoverhandle', '#fff'), ('grabbedhandle', ORANGE_HI)):
        M(n + '.png', render, 64, 64, f'<path d="M2 31.5L16 17V46Z M62 31.5L48 17V46Z" fill="{c}"/><circle cx="32" cy="31.5" r="14" fill="#14223c" stroke="{c}" stroke-width="4"/>', SCALE)
        a['controlp/../handles/' + n + '.png'] = (render, (70, 70, f'<circle cx="35" cy="35" r="17" fill="#22365a" stroke="{c}" stroke-width="4"/>', SCALE), {})
    glow = '<defs><radialGradient id="q"><stop offset=".3" stop-color="#6fb2ff" stop-opacity="0"/><stop offset=".55" stop-color="#6fb2ff" stop-opacity=".95"/><stop offset="1" stop-color="#6fb2ff" stop-opacity="0"/></radialGradient></defs><circle cx="35" cy="35" r="35" fill="url(#q)"/>'
    M('approachhandleglow.png', render, 70, 70, glow); a['controlp/../handles/approachhandleglow.png'] = (render, (70, 70, glow), {})
    shade = '<defs><radialGradient id="q"><stop offset=".2" stop-color="#02060f" stop-opacity=".75"/><stop offset="1" stop-color="#02060f" stop-opacity="0"/></radialGradient></defs>'
    M('AvatarShadow.png', render, 128, 128, shade + '<circle cx="64" cy="64" r="52" fill="url(#q)"/>'); M('editor_mirrorShadow.png', render, 400, 198, shade + '<ellipse cx="200" cy="99" rx="112" ry="20" fill="url(#q)"/>')
    M('photobooth_frame.png', render, 128, 128, '<path d="M32 32H42V85H96V95H32Z" fill="#fff"/><path d="M46 32H49V78H96V81H46Z" fill="#6fb2ff" opacity=".7"/>', SCALE)
    near, far = '<rect x="{x}" y="9" width="46" height="46" rx="3" fill="{b}" stroke="{s}" stroke-width="2"/>', None
    def distance(close):
        out = ''
        for x, on, g in ((14, not close, icons.person(37, 27, .55, '{F}')), (68, close, icons.scale(icons.BUST.replace('{c}', '{F}'), .4, 71, 16))):
            out += near.format(x=x, b='#2f66a8' if on else '#22304a', s='#fff' if on else '#66799b') + tint(g, 'sel' if on else 'un')
        return render(128, 64, out, SCALE)
    M('photobooth_distance_close.png', distance, True); M('photobooth_distance_far.png', distance, False)
    beam = lambda a, b: f'<defs><linearGradient id="q" x2="0" y2="1"><stop offset="0" stop-color="{a}" stop-opacity=".8"/><stop offset="1" stop-color="{b}" stop-opacity="0"/></linearGradient></defs><path d="M72 0H184L206 470H50Z" fill="url(#q)" filter="url(#b3)"/><path d="M108 0H148L156 430H100Z" fill="url(#q)" filter="url(#b3)" opacity=".6"/>'
    M('avatar_selection_beam.png', render, 256, 508, beam('#f59bff', '#a23fd6')); M('avatar_selection_beam_female.png', render, 256, 508, beam('#f59bff', '#a23fd6'))
    M('rainbow_blur.png', render, 400, 131, '<defs><radialGradient id="q"><stop offset="0" stop-color="#4f8fd8" stop-opacity=".55"/><stop offset="1" stop-color="#4f8fd8" stop-opacity="0"/></radialGradient></defs><ellipse cx="200" cy="65" rx="190" ry="60" fill="url(#q)"/>')
    M('camera_back.png', camera_back); M('camera_back_keys.png', camera_back, 'pgdn')
    for n, seed in (('outfits_tutorial.png', 1), ('popup_props.png', 2), ('popup_awards.jpg', 3)): M(n, banner, n, seed)
    return a

G = {}

def background_crop(w, h):
    im = G['background'].convert('RGB')
    s = min(im.width / w, im.height / h)
    cw, ch = w * s, h * s
    x = (im.width - cw) / 2
    return im.resize((w, h), Image.LANCZOS, (x, 0, x + cw, ch))   # from the top: that is where the detail is

def png(im):
    b = io.BytesIO(); im.save(b, 'PNG'); return b.getvalue()

def camera_back(key='rb'):
    p = panel(234, 108, 1073, 633, 22, 16)
    hole = 'M284 162H681V560H284Z'
    body = (f'<path d="{p}" fill="none" stroke="#9cc8ff" stroke-width="9" filter="url(#b3)" opacity=".8"/><path d="{p}" fill="url(#dg)" stroke="#fff" stroke-width="4"/>'
            '<rect x="735" y="160" width="292" height="402" rx="8" fill="#0b1424" fill-opacity=".8" stroke="#66799b" stroke-width="2"/><rect x="250" y="176" width="7" height="70" fill="url(#bar)"/>'
            f'<path d="{hole}" fill="none" stroke="#7f95b8" stroke-width="3"/>')
    im = background_crop(1280, 753).convert('RGBA')
    im.alpha_composite(Image.open(io.BytesIO(render(1280, 753, body))).convert('RGBA'))
    if key == 'rb' and G.get('rb'):
        im.alpha_composite(G['rb'].resize((108, 96), Image.LANCZOS), (906, 34))
    elif G.get(key):
        im.alpha_composite(Image.open(io.BytesIO(glyph(G[key], 108, 78, (10, 8, 98, 70), 1))), (900, 38))
    ImageDraw.Draw(im).rectangle((285, 163, 679, 558), fill=(0, 0, 0, 0))
    return png(im)

def banner(name, seed):
    pick = {1: ('loadoutfit', 'tops', 'bottoms', 'hat', 'shoes'), 2: ('carry', 'carry', 'glasses', 'watch', 'carry'), 3: ('hat', 'awardables', 'awardables', 'awardables', 'tops')}[seed]
    if seed == 2: pick = ('glasses', 'watch', 'carry', 'ring', 'hat')
    if seed == 3: pick = ('tops', 'hat', 'awardables', 'glasses', 'carry')
    body = '<rect width="592" height="144" fill="url(#ws)"/>' + stars(0, 0, 592, 144, 120, seed)
    for i, n in enumerate(pick):
        big = i == 2
        s = 96 if big else 60
        body += icon_at(icons.TILES[n], 60 + i * 118 - s / 2, 72 - s / 2, s, 'sel' if big else 'un')
    body += '<rect y="140" width="592" height="4" fill="url(#bar)"/>'
    data = render(592, 144, body)
    if name.endswith('.jpg'):
        b = io.BytesIO(); Image.open(io.BytesIO(data)).convert('RGB').save(b, 'JPEG', quality=93); return b.getvalue()
    return data

# Layout colours, AARRGGBB, old to new.
COLOURS = {
    'ff6d6d6d': 'ff16243d', 'c80f0f0f': 'c8050a14',                                # pop-ups and the dimming behind them
    'ff9f98b0': 'ff2a426b', 'ff7ba082': 'ff14233d',                                # the mirror's glass
    'ff85bd12': 'ff6fb2ff', 'ff00eb00': 'ff6fb2ff', '00a052d2': '006fb2ff', 'ffa052d2': 'ff6fb2ff',
    'ffa5eb7f': 'ffb5d6ff', 'f19ddf79': 'f1a5cbf5',                                # the photo booth's screen
    'ff808096': 'ffb4c4dc', 'ff606060': 'ff1d3050', 'ff787878': 'ff9fb0cb',        # quiet text, now on a dark ground
}

# Captions wrap inside the tile's plate: the text box narrower and still centred on the tile, and so its pivot.
LAYOUT = '''EditorSkin.xur FLOT 151.667 126
EditorSkin.xur VECT 9.1667 165 0 22 165 0
EditorSkin.xur VECT 77.5 -43.6333 0 64.6667 -43.6333 0
'''

# Wording that sends people to the store, old then new; the new line may not be longer.
STRINGS = '''Get props inside some games or purchase them at Avatar Marketplace.
Get props inside some games or add them to your closet folder.
Get props from Avatar Marketplace, or earn them in games.
Add props to your closet folder, or earn them in games.
'''

def glyph(im, w, h, content, scale=None):
    """im's drawn part (its soft shadow left out of the measure) scaled so it fills the box content = (x0, y0, x1, y1)."""
    im = im.convert('RGBA')
    bb = im.split()[3].point(lambda v: 255 if v > 200 else 0).getbbox()
    scale = scale or SCALE
    x0, y0, x1, y1 = (v * scale for v in content)
    s = min((x1 - x0) / (bb[2] - bb[0]), (y1 - y0) / (bb[3] - bb[1]))
    big = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    out = Image.new('RGBA', (w * scale, h * scale))
    cx, cy = (bb[0] + bb[2]) / 2 * s, (bb[1] + bb[3]) / 2 * s
    layer = Image.new('RGBA', out.size); layer.paste(big, (round((x0 + x1) / 2 - cx), round((y0 + y1) / 2 - cy)))
    return png(Image.alpha_composite(out, layer))

def glyphs(folder):
    files = {}
    def find(name):
        for root, _, names in os.walk(folder):
            if name in names: return Image.open(os.path.join(root, name))
    for b in 'ABXY':
        im = find(f'button_{b}.png')
        if im: files[f'controlp/Legend_{b}.png'] = glyph(im, 32, 32, (2, 2, 30, 30))
    for b, w, h, box in (('LB', 75, 65, (7, 14, 68, 51)), ('RB', 75, 65, (7, 14, 68, 51)), ('LT', 65, 75, (8, 13, 57, 62)), ('RT', 65, 75, (8, 13, 57, 62))):
        im = find(f'PC_button_{b.lower()}.png')
        if im: files[f'MEDIA/legend_{b}.png'] = glyph(im, w, h, box)
        if b == 'RB' and im: G['rb'] = im.convert('RGBA')
        if b == 'RT' and im:
            a = im.convert('RGBA').split()[3].point(lambda v: 255 if v > 200 else 0)
            files['MEDIA/trigger_glow.png'] = glyph(Image.merge('RGBA', (*(Image.new('L', im.size, v) for v in (111, 178, 255)), a)), 65, 75, (5, 10, 60, 65))
    im = find('PC_button_dpad_lr.png'); ud = find('PC_button_dpad_ud.png')
    if im and ud:
        # both pairs of arrows on one pad
        im, ud = im.convert('RGBA'), ud.convert('RGBA')
        both = im.copy(); w, h = im.size
        for box in ((w // 3, 0, w * 2 // 3, h * 2 // 5), (w // 3, h * 3 // 5, w * 2 // 3, h)): both.paste(ud.crop(box), box[:2])
        files['MEDIA/legend_DPad.png'] = glyph(both, 70, 70, (9, 9, 61, 61))
    return files

def keys(folder):
    files = {}
    def find(name):
        for root, _, names in sorted(os.walk(folder)):
            if 'Outlined' in root and name in names: return Image.open(os.path.join(root, name)).convert('RGBA')
    blank = png(Image.new('RGBA', (32, 32)))
    for out, name in {'Key_Enter': 'Key_Enter', 'Key_Esc': 'Key_Esc', 'Key_X': 'Key_X', 'Key_F': 'Key_F', 'Mouse_Left': 'Mouse_left_click',
                      'Mouse_Right': 'Mouse_right_click', 'Key_Comma': 'Key_Comma', 'Key_Period': 'Key_Full_stop', 'Key_PgUp': 'Key_PgUp',
                      'Key_PgDn': 'Key_PgDn', 'Mouse_Drag': 'Mouse_drag'}.items():
        im = find(name + '.png')
        if not im: continue
        # the hint row's pictures are 32 square, the ones on the turning bar 65x75
        files[f'controlp/{out}.png'] = glyph(im, 32, 32, (0, 1, 32, 31))
        # the shoulder buttons' places lie the other way
        files[f'MEDIA/{out}.png'] = glyph(im, 75, 65, (7, 10, 68, 55)) if 'Pg' in out else glyph(im, 65, 75, (3, 10, 62, 65))
        if out == 'Key_PgDn': G['pgdn'] = im
    # two keys in one picture
    for out, a, b, w, h in (('Key_Arrows', 'Key_Arrows_left_right', 'Key_Arrows_up_down', 70, 70), ('Key_Zoom', 'Key_Minus', 'Key_Plus', 80, 70)):
        a, b = find(a + '.png'), find(b + '.png')
        if not a or not b: continue
        a, b = (i.crop(i.split()[3].point(lambda v: 255 if v > 200 else 0).getbbox()) for i in (a, b))
        pair = Image.new('RGBA', (a.width + b.width + a.width // 14, a.height)); pair.paste(a, (0, 0)); pair.paste(b, (pair.width - b.width, 0))
        files[f'MEDIA/{out}.png'] = glyph(pair, w, h, (2, 12, w - 2, h - 12))
    files['controlp/Blank.png'] = blank; files['MEDIA/Blank.png'] = png(Image.new('RGBA', (65, 75)))
    return files

ICON_TILES = {'props': ('carry',), 'accessories': ('access',), 'headwear': ('hat', 'hat_female'), 'dressup': ('malecostume', 'femalecostume')}

def supplied_icon(file):
    """A white-on-dark picture as an icon: its light is the shape, painted in the state's main tone."""
    light = Image.open(file).convert('L').point(lambda v: max(0, min(255, round((v - 45) * 255 / 180))))
    light = light.crop(light.point(lambda v: 255 if v > 128 else 0).getbbox())
    side = max(light.size)
    shape = Image.new('L', (side, side)); shape.paste(light, ((side - light.width) // 2, (side - light.height) // 2))
    shape = shape.resize((384, 384), Image.LANCZOS)
    def draw(state):
        pic = Image.new('RGBA', shape.size, palette(state)[0]); pic.putalpha(shape)
        return f'<image width="100" height="100" href="data:image/png;base64,{base64.b64encode(png(pic)).decode()}"/>'
    return draw

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out'); ap.add_argument('--background', required=True); ap.add_argument('--glyphs'); ap.add_argument('--sheet'); ap.add_argument('--keys'); ap.add_argument('--icons'); ap.add_argument('--font'); ap.add_argument('--music')
    o = ap.parse_args()
    G['background'] = Image.open(o.background)
    files = glyphs(o.glyphs) if o.glyphs else {}
    if o.keys: files.update(keys(o.keys))
    for stem, tiles in (ICON_TILES.items() if o.icons else ()):
        file = os.path.join(o.icons, stem + '.png')
        if not os.path.exists(file): continue
        for tile_name in tiles:
            icons.TILES[tile_name] = supplied_icon(file)
            if f'remove_{tile_name}' in icons.REMOVE: icons.REMOVE[f'remove_{tile_name}'] = icons.TILES[tile_name]
    if o.font: files['ui.ttf'] = open(o.font, 'rb').read()
    if o.music:
        # level with the title's own tunes: many ambient tracks are mastered far quieter
        probe = subprocess.run(['ffmpeg', '-nostdin', '-i', o.music, '-af', 'volumedetect', '-f', 'null', '-'], stderr=subprocess.PIPE, text=True).stderr
        peak = float(probe.split('max_volume:')[1].split()[0])
        with tempfile.TemporaryDirectory() as tmp:
            wav = os.path.join(tmp, 'music.wav')       # a pipe would leave the sizes out of the header
            subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-i', o.music, '-af', f'volume={-9 - peak}dB', '-ac', '2', '-ar', '48000',
                            '-c:a', 'pcm_s16le', '-map_metadata', '-1', '-fflags', '+bitexact', wav], check=True)
            files['music.wav'] = open(wav, 'rb').read()
    b = io.BytesIO(); background_crop(*G.get('size', (1280, 720))).save(b, 'JPEG', quality=95); files['MEDIA/background.jpg'] = files['controlp/aura_background.jpg'] = b.getvalue()
    # the console's faint badge in the corner of the backdrop
    for n in ('Legend_Menu', 'SphereHighlight'): files[f'controlp/{n}.png'] = png(Image.new('RGBA', (96, 96)))
    # the lights and the white floor that lay over the green one
    for n, size in (('aura_floor', (8, 720)), ('aura_highlight', (1282, 414)), ('aura_lowlight', (1288, 408))): files[f'controlp/{n}.png'] = png(Image.new('RGBA', size))
    jobs = art()
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        for name, data in zip(jobs, pool.map(lambda j: j[0](*j[1], **j[2]), jobs.values())): files[name] = data
    files['colours.txt'] = ''.join(f'{k} {v}\n' for k, v in COLOURS.items()).encode()
    files['layout.txt'] = LAYOUT.encode()
    files['strings.txt'] = STRINGS.encode()
    with open(o.out, 'wb') as f:
        f.write(b'AEART1\n\0' + struct.pack('>I', len(files)))
        for name, data in sorted(files.items()):
            n = name.encode(); f.write(struct.pack('>I', len(n)) + n + struct.pack('>I', len(data)) + data)
    print(len(files), 'files,', os.path.getsize(o.out), 'bytes')
    if o.sheet:
        names = [n for n in sorted(files) if n.endswith(('.png', '.jpg'))]
        cols, cw, ch = 16, 150, 175
        sheet = Image.new('RGB', (cols * cw, -(-len(names) // cols) * ch), '#2a2f45'); d = ImageDraw.Draw(sheet)
        for i, n in enumerate(names):
            im = Image.open(io.BytesIO(files[n])).convert('RGBA'); im.thumbnail((cw - 6, ch - 20)); x, y = i % cols * cw, i // cols * ch
            sheet.paste(im, (x + 3, y + 3), im); d.text((x + 3, y + ch - 14), n.split('/')[-1][:24], fill='#fff')
        sheet.save(o.sheet)

if __name__ == '__main__': main()
