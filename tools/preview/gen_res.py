# Builds build/res_ids.h: RESOURCE_ID_* enum + per-resource quantised
# palettes, mimicking Pebble's "smallest palettised format" conversion.
# Only the resources package.json gives the platform, as in the SDK: code
# that names one it does not have fails to compile here too.
# Usage: python gen_res.py <repo root> <out dir> <platform>
import json, sys, os
from PIL import Image
root, out_dir, platform = sys.argv[1], sys.argv[2], sys.argv[3]
d = json.load(open(root + '/package.json', encoding='utf-8'))
d['pebble']['resources']['media'] = [m for m in d['pebble']['resources']['media']
                                     if platform in m.get('targetPlatforms', [platform])]
q = lambda v: min(3, int(v / 85 + 0.5))
out = ['#pragma once', 'enum {']
pals = []
for i, m in enumerate(d['pebble']['resources']['media']):
    out.append(f'  RESOURCE_ID_{m["name"]} = {i},')
    im = Image.open(root + '/resources/' + m['file']).convert('RGBA')
    cols = set()
    data = im.tobytes()
    for i in range(0, len(data), 4):
        r, g, b, a = data[i:i + 4]
        cols.add(0 if a < 128 else (0xC0 | q(r) << 4 | q(g) << 2 | q(b)))
    cols = sorted(cols)
    fmt = 2 if len(cols) <= 2 else 3 if len(cols) <= 4 else 4 if len(cols) <= 16 else 1
    if fmt == 1: cols = []
    pals.append((m['name'], m['file'], im.size, fmt, cols))
out.append('};')
out.append('typedef struct { const char *file; int w, h, fmt, n; unsigned char pal[16]; } MockRes;')
out.append('static const MockRes s_mock_res[] = {')
for name, f, (w, h), fmt, cols in pals:
    pal = ', '.join(str(c) for c in (cols + [0] * 16)[:16])
    out.append(f'  {{ "{f}", {w}, {h}, {fmt}, {len(cols)}, {{ {pal} }} }},')
out.append('};')
open(os.path.join(out_dir, 'res_ids.h'), 'w').write('\n'.join(out) + '\n')

