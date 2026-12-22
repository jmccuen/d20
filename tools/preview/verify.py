# Compares two draw logs of the same scenario frame by frame. See verify.sh.
import sys, os
from itertools import zip_longest
from PIL import ImageChops
from render import render

log_a, log_b, root, outdir = sys.argv[1:5]
os.makedirs(outdir, exist_ok=True)
frames = bad = 0
for a, b in zip_longest(render(log_a, root), render(log_b, root)):
    if a is None or b is None or a[0] != b[0]:
        print('the two runs do not have the same frames')
        sys.exit(2)
    frames += 1
    box = ImageChops.difference(a[1].convert('RGB'), b[1].convert('RGB')).getbbox()
    if not box:
        continue
    bad += 1
    if bad <= 12:
        print('%s differs in x %d..%d, y %d..%d' % (a[0], box[0], box[2] - 1, box[1], box[3] - 1))
        a[1].convert('RGB').save(os.path.join(outdir, a[0] + '_partial.png'))
        b[1].convert('RGB').save(os.path.join(outdir, b[0] + '_full.png'))
print('%d frames, %d differ' % (frames, bad))
sys.exit(1 if bad else 0)
