#!/usr/bin/env python3
"""Рисует текстовый файл шрифтом консоли PSF2 в PNG.

Так получаются <<снимки экрана>> Moka для слайдов: текст рисуется тем же
шрифтом Unicode Terminus 10 x 18, что и на мониторе платы
(misc/fonts/Uni2-Terminus18x10.psf.gz).

Запуск: psf2png.py ШРИФТ.psf.gz ТЕКСТ.txt КАРТИНКА.png [--scale N]
        [--fg RRGGBB] [--bg RRGGBB] [--margin N]
"""

import argparse
import gzip
import struct

from PIL import Image


def load_psf2(path):
    """Читает шрифт PSF2: размеры знака, их растры и таблицу Unicode."""
    data = gzip.open(path).read()
    magic, _version, header_size, flags, count, char_size, height, width = struct.unpack(
        '<IIIIIIII', data[:32])
    if magic != 0x864AB572:
        raise SystemExit(f'{path}: not a PSF2 font')
    glyphs = [data[header_size + i * char_size:header_size + (i + 1) * char_size]
              for i in range(count)]
    # Таблица Unicode: для каждого знака — его коды в UTF-8 до байта 0xFF;
    # последовательности после 0xFE (составные знаки) не нужны.
    codes = {}
    if flags & 1:
        pos = header_size + count * char_size
        for index in range(count):
            end = data.index(b'\xff', pos)
            for ch in data[pos:end].split(b'\xfe')[0].decode('utf-8'):
                codes.setdefault(ch, index)
            pos = end + 1
    return width, height, glyphs, codes


def color(text):
    """Цвет RRGGBB в кортеж (r, g, b)."""
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def main():
    parser = argparse.ArgumentParser(description='Render a text file with a PSF2 font.')
    parser.add_argument('font')
    parser.add_argument('text')
    parser.add_argument('png')
    parser.add_argument('--scale', type=int, default=4, help='pixels per font dot')
    parser.add_argument('--fg', default='AAAAAA', help='text colour, RRGGBB')
    parser.add_argument('--bg', default='000000', help='background colour, RRGGBB')
    parser.add_argument('--margin', type=int, default=1, help='margin in character cells')
    args = parser.parse_args()

    width, height, glyphs, codes = load_psf2(args.font)
    with open(args.text, encoding='utf-8') as f:
        lines = f.read().rstrip('\n').split('\n')
    cols = max(len(line) for line in lines) + 2 * args.margin
    rows = len(lines) + 2 * args.margin

    image = Image.new('RGB', (cols * width, rows * height), color(args.bg))
    pixels = image.load()
    fg = color(args.fg)
    row_bytes = (width + 7) // 8
    for r, line in enumerate(lines, args.margin):
        for c, ch in enumerate(line, args.margin):
            glyph = glyphs[codes.get(ch, codes.get('?', 0))]
            for y in range(height):
                bits = int.from_bytes(glyph[y * row_bytes:(y + 1) * row_bytes], 'big')
                for x in range(width):
                    if bits & (1 << (row_bytes * 8 - 1 - x)):
                        pixels[c * width + x, r * height + y] = fg

    # Каждая точка шрифта — квадрат scale x scale: при масштабировании в PDF
    # знаки остаются чёткими.
    image = image.resize((image.width * args.scale, image.height * args.scale), Image.NEAREST)
    image.save(args.png)


if __name__ == '__main__':
    main()
