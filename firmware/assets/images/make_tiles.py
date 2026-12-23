#!/usr/bin/env python3
"""Draws the start menu's tiles, header strip and selection frame."""
import cairo, math, os, random, sys
import numpy as np
W, H, R = 212, 148, 12
FONT = sys.argv[1] if len(sys.argv) > 1 else 'M PLUS Rounded 1c'
BG = (0.86, 0.92, 0.985)

def rounded(c, x, y, w, h, r):
    c.new_sub_path()
    for cx, cy, a in ((x+w-r, y+r, -90), (x+w-r, y+h-r, 0), (x+r, y+h-r, 90), (x+r, y+r, 180)):
        c.arc(cx, cy, r, math.radians(a), math.radians(a+90))
    c.close_path()

def cartridge(c):
    c.move_to(-44, 30); c.line_to(-44, -8); c.curve_to(-43, -22, -34, -28, -20, -30); c.line_to(20, -30)
    c.curve_to(34, -28, 43, -22, 44, -8); c.line_to(44, 30); c.close_path()
    rounded(c, -24, -20, 48, 36, 4)
    for x in (-37, 31): c.rectangle(x, 6, 6, 24)
    c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD); c.fill()

def memory(c):
    # a memory card with a down arrow going into it
    c.move_to(-30, -32); c.line_to(18, -32); c.line_to(30, -20); c.line_to(30, 32); c.line_to(-30, 32); c.close_path()
    for i in range(4): c.rectangle(-22 + i*10, -27, 5, 12)
    c.move_to(-5, -8); c.line_to(5, -8); c.line_to(5, 8); c.line_to(15, 8); c.line_to(0, 24); c.line_to(-15, 8); c.line_to(-5, 8); c.close_path()
    c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD); c.fill()

def sliders(c):
    c.set_line_width(7); c.set_line_cap(cairo.LINE_CAP_ROUND)
    for y, k in ((-22, 16), (0, -14), (22, 6)):
        c.move_to(-38, y); c.line_to(38, y); c.stroke()
        c.save(); c.arc(k, y, 10, 0, 7); c.fill(); c.restore()

def bracket(c):
    c.set_line_width(9); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND)
    for s in (-1, 1):
        c.move_to(s*24, -22); c.line_to(s*44, 0); c.line_to(s*24, 22); c.stroke()
    c.move_to(8, -30); c.line_to(-8, 30); c.stroke()

def tile(name, text, icon, rgb):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); c = cairo.Context(s)
    c.set_source_rgb(*BG); c.paint()
    dark = tuple(v * 0.52 for v in rgb)
    rounded(c, 1, 1, W-2, H-2, R); c.set_source_rgb(*dark); c.fill()
    rounded(c, 1, 1, W-2, H-8, R); c.save(); c.clip()
    g = cairo.LinearGradient(0, 0, W, 0)
    for at, k in ((0, .80), (.16, 1.0), (.24, .70), (.42, 1.02), (.60, .86), (.78, 1.12), (.90, .78), (1, .92)):
        g.add_color_stop_rgb(at, *(min(1, v*k) for v in rgb))
    c.set_source(g); c.paint()
    rnd = random.Random(name)
    for y in range(H):
        c.set_source_rgba(*((1, 1, 1) if rnd.random() < .5 else (0, 0, 0)), rnd.random() * .07); c.rectangle(0, y, W, 1); c.fill()
    c.restore()
    c.select_font_face(FONT, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD); c.set_font_size(27)
    e = c.text_extents(text); x = W/2 - e.width/2 - e.x_bearing
    for dx, dy, col in ((1.5, 2, (*(v*.4 for v in rgb), .8)), (0, 0, (1, 1, 1, 1))):
        c.set_source_rgba(*col); c.move_to(x+dx, 37+dy); c.show_text(text)
    for dx, dy, col in ((2, 3, (*(v*.4 for v in rgb), .8)), (0, 0, (1, 1, 1, 1))):
        c.save(); c.translate(W/2+dx, 91+dy); c.set_source_rgba(*col); icon(c); c.restore()
    # square corners become see-through
    a = np.ndarray((H, W, 4), np.uint8, s.get_data()).copy(); m = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); mc = cairo.Context(m)
    rounded(mc, 1, 1, W-2, H-2, R); mc.fill(); ma = np.ndarray((H, W, 4), np.uint8, m.get_data())
    a[ma[..., 3] < 20] = 0
    out = cairo.ImageSurface.create_for_data(a, cairo.FORMAT_ARGB32, W, H); out.write_to_png(name + '.png')

tile('tile_games', 'Games', cartridge, (0.86, 0.05, 0.07))
tile('tile_saves', 'Saves', memory, (0.95, 0.66, 0.03))
tile('tile_settings', 'Settings', sliders, (0.05, 0.27, 0.85))
tile('tile_homebrew', 'Homebrew', bracket, (0.13, 0.68, 0.10))

# header: one narrow brushed strip, stretched sideways by the menu
s = cairo.ImageSurface(cairo.FORMAT_ARGB32, 32, 72); c = cairo.Context(s); rnd = random.Random(4)
for y in range(72):
    k = .80 - .18 * (y / 71) + rnd.uniform(-.035, .035)
    if y >= 70: k = .45
    c.set_source_rgb(k*.97, k*.985, k); c.rectangle(0, y, 32, 1); c.fill()
s.write_to_png('header.png')
