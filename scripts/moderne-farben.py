#!/usr/bin/env python3
"""Moderne Oberfläche, Etappe 1: stellt die Akzentfarbe der Oberfläche um.

Nach einem Update von Bambu Lab einfach erneut ausführen, dann bekommen auch
neu hinzugekommene Stellen den neuen Ton:   python3 scripts/moderne-farben.py

Nicht angefasst werden Filamentfarben, Profile, Logos und die dunklen Symbole.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
#          alt (r, g, b)      neu (r, g, b)
TOENE = [((0, 174, 66),     (10, 143, 66)),   # Akzent
         ((61, 203, 115),   (15, 166, 80)),   # Maus darüber
         ((48, 221, 112),   (15, 166, 80)),   # Maus darüber (Slicen/Drucken)
         ((55, 238, 124),   (15, 166, 80)),   # Maus darüber (gewählt)
         ((27, 136, 68),    (7, 107, 49)),    # gedrückt
         ((23, 129, 63),    (7, 107, 49))]    # gedrückt (Slicen/Drucken)
# Zeilen mit mehreren Farbwerten in einer Liste sind Filament-Beispiele
FILAMENTLISTE = re.compile(r'\{\s*"#[0-9A-Fa-f]{6}"\s*,\s*"#')
AUSLASSEN = re.compile(r'(_dark\.svg|dark\.css|black\.css|logo(?!ut)|BambuStudio|/DeviceWeb/|/device_page/)', re.I)

def hexwert(c): return '%02X%02X%02X' % c

def umfaerben(text, code):
    raus = []
    for zeile in text.splitlines(keepends=True):
        if not (code and FILAMENTLISTE.search(zeile)):
            for alt, neu in TOENE:
                a, n = hexwert(alt), hexwert(neu)
                zeile = re.sub(r'(#|0x)' + a + r'(?![0-9A-Fa-f])', r'\g<1>' + n, zeile)
                zeile = re.sub(r'(#|0x)' + a.lower() + r'(?![0-9A-Fa-f])', r'\g<1>' + n.lower(), zeile)
                zeile = re.sub(r'(?<![\d.])%d(\s*,\s*)%d(\s*,\s*)%d(?![\d.])' % alt,
                               lambda m: f'{neu[0]}{m[1]}{neu[1]}{m[2]}{neu[2]}', zeile)
            # Kommazahlen für die 3D-Ansicht
            zeile = re.sub(r'174(\.0f?)( */ *255)', r'143\1\2', zeile)
            zeile = zeile.replace('0.682f, 0.259f', '0.561f, 0.259f')
        raus.append(zeile)
    return ''.join(raus)

def main():
    n = 0
    for ordner, endungen in (('src/slic3r', ('.cpp', '.hpp', '.mm')),
                             ('resources/images', ('.svg',)),
                             ('resources/web', ('.svg', '.css'))):
        for f in sorted((ROOT / ordner).rglob('*')):
            if f.suffix not in endungen or not f.is_file() or AUSLASSEN.search('/' + str(f.relative_to(ROOT))):
                continue
            try:
                alt = f.read_bytes().decode('utf-8')
            except UnicodeDecodeError:
                continue
            neu = umfaerben(alt, f.suffix in ('.cpp', '.hpp', '.mm'))
            if neu != alt:
                f.write_bytes(neu.encode('utf-8'))
                n += 1
    print(f'{n} Dateien umgestellt')

if __name__ == '__main__':
    main()
