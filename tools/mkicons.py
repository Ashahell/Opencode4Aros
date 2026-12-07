#!/usr/bin/env python3
"""mkicons.py ILBMTOICON OUTDIR - the Workbench icons of the release drawer (PNG icons).

Draws each icon (46x46, normal and selected image) with Pillow and joins them with the AROS
SDK's ilbmtoicon into NAME.info, using the dist/aros/icons/NAME.info.src descriptions.
Icons: OpenCode (tool), OCUpdate (tool), OpenCode.guide (project, MultiView),
Install-OpenCode (project, Installer), ocworker-autostart (project, IconX) and the drawer.
"""
import os
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageEnhance

S = 46
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'dist', 'aros', 'icons')
INK, PAPER, ACCENT, SHADOW = (24, 26, 33, 255), (236, 236, 228, 255), (64, 160, 255, 255), (0, 0, 0, 90)


def base():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def screen(d, box=(4, 6, 41, 37)):
    x0, y0, x1, y1 = box
    d.rounded_rectangle((x0 + 2, y0 + 2, x1 + 2, y1 + 2), 5, fill=SHADOW)
    d.rounded_rectangle(box, 5, fill=INK, outline=(90, 94, 104, 255))


def opencode():
    im, d = base()
    screen(d)
    d.line((11, 15, 17, 21, 11, 27), fill=ACCENT, width=3, joint='curve')   # ">" prompt
    d.line((20, 28, 30, 28), fill=PAPER, width=3)                           # "_" cursor
    d.rectangle((14, 38, 31, 41), fill=(90, 94, 104, 255))                   # stand
    return im


def ocupdate():
    im, d = base()
    screen(d)
    d.arc((12, 11, 33, 32), 200, 160, fill=ACCENT, width=3)
    d.polygon(((28, 8), (36, 14), (27, 18)), fill=ACCENT)                    # arrow head
    return im


def guide():
    im, d = base()
    d.rectangle((10, 6, 38, 41), fill=SHADOW)
    d.rectangle((8, 4, 36, 39), fill=PAPER, outline=INK)
    d.rectangle((8, 4, 12, 39), fill=ACCENT)
    for y in range(11, 34, 5):
        d.line((16, y, 32, y), fill=(120, 120, 120, 255), width=2)
    d.text((24, 31), '?', fill=INK)
    return im


def installer():
    im, d = base()
    d.polygon(((7, 18), (23, 10), (39, 18), (39, 36), (23, 44), (7, 36)), fill=(176, 132, 72, 255), outline=INK)
    d.line((7, 18, 23, 26, 39, 18), fill=INK)
    d.line((23, 26, 23, 44), fill=INK)
    d.polygon(((19, 2), (27, 2), (27, 10), (31, 10), (23, 18), (15, 10), (19, 10)), fill=ACCENT, outline=INK)
    return im


def script():
    im, d = base()
    d.rectangle((9, 6, 37, 41), fill=SHADOW)
    d.rectangle((7, 4, 35, 39), fill=PAPER, outline=INK)
    d.line((12, 12, 16, 15, 12, 18), fill=ACCENT, width=2)
    for y in (22, 27, 32):
        d.line((12, y, 30, y), fill=(120, 120, 120, 255), width=2)
    return im


def drawer():
    im, d = base()
    d.rectangle((5, 14, 42, 41), fill=SHADOW)
    d.polygon(((3, 12), (16, 12), (19, 9), (40, 9), (40, 39), (3, 39)), fill=(214, 170, 82, 255), outline=INK)
    d.rounded_rectangle((13, 18, 31, 32), 3, fill=INK)
    d.line((17, 22, 20, 25, 17, 28), fill=ACCENT, width=2)
    return im


ICONS = {'OpenCode': opencode, 'OCUpdate': ocupdate, 'OpenCode.guide': guide,
         'Install-OpenCode': installer, 'ocworker-autostart': script, 'drawer': drawer}


def main():
    tool, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        for name, draw in ICONS.items():
            im = draw()
            sel = ImageEnhance.Brightness(im).enhance(0.7)
            a, b = os.path.join(t, name + '.png'), os.path.join(t, name + '_s.png')
            im.save(a)
            sel.save(b)
            src = os.path.join(SRC, name + '.info.src')
            if not os.path.exists(src):
                sys.exit(f'mkicons: {src} missing')
            subprocess.run([tool, src, a, b, os.path.join(out, name + '.info')], check=True)
    print(f'mkicons: {len(ICONS)} icons in {out}')


if __name__ == '__main__':
    main()
