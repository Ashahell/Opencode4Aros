#!/usr/bin/env python3
"""Draw the OpenCode AROS Workbench icon (46x46 PNGs) and build the .info file.

Draws a coding-terminal themed icon: a screen with rounded corners, an "OC"
monogram in accent color, and a command prompt line. Produces normal and
selected (dimmed) images, then joins them with the SDK's ilbmtoicon using
dist/aros/icons/OpenCode.info.src.

Usage: python3 make_opencode_icon.py [ilbmtoicon_path] [outdir]
"""
import os
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageEnhance

S = 46
INK = (24, 26, 33, 255)
PAPER = (236, 236, 228, 255)
ACCENT = (64, 160, 255, 255)
SHADOW = (0, 0, 0, 90)
OUTLINE = (90, 94, 104, 255)

SRC_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'dist', 'aros', 'icons')


def base():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def screen(d, box=(5, 5, 40, 33)):
    """Draw a rounded-rectangle terminal screen."""
    x0, y0, x1, y1 = box
    # drop shadow
    d.rounded_rectangle((x0 + 2, y0 + 2, x1 + 2, y1 + 2), 5, fill=SHADOW)
    # screen body
    d.rounded_rectangle(box, 5, fill=INK, outline=OUTLINE)


def opencode_icon():
    """OpenCode icon: terminal screen with '>' prompt and code brackets."""
    im, d = base()
    screen(d)

    # Code brackets </> in accent color, left side of screen
    d.line((10, 12, 14, 16, 10, 20), fill=ACCENT, width=3, joint='curve')   # <
    d.line((16, 12, 20, 16, 16, 20), fill=ACCENT, width=3, joint='curve')   # >

    # Command prompt ">" on right side
    d.line((28, 14, 34, 18, 28, 22), fill=PAPER, width=2, joint='curve')

    # Cursor underscore
    d.line((35, 23, 39, 23), fill=ACCENT, width=2)

    # Stand/base
    d.rectangle((18, 34, 28, 38), fill=OUTLINE)

    return im


def main():
    ilbmtoicon = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(os.path.abspath(__file__)), 'build', 'sdk', 'tools', 'ilbmtoicon')
    outdir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
        os.path.dirname(os.path.abspath(__file__)), 'dist', 'ports', 'network', 'opencode', 'icons')

    os.makedirs(outdir, exist_ok=True)

    with tempfile.TemporaryDirectory() as t:
        name = 'OpenCode'
        im = opencode_icon()
        sel = ImageEnhance.Brightness(im).enhance(0.7)
        a = os.path.join(t, name + '.png')
        b = os.path.join(t, name + '_s.png')
        im.save(a)
        sel.save(b)

        src = os.path.join(SRC_DIR, name + '.info.src')
        if not os.path.exists(src):
            sys.exit(f'make_opencode_icon: {src} missing')

        subprocess.run([ilbmtoicon, src, a, b, os.path.join(outdir, name + '.info')], check=True)

    print(f'make_opencode_icon: {name}.info in {outdir}')


if __name__ == '__main__':
    main()
