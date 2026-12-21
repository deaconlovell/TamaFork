"""Downloads the redo jobs (redo_jobs.txt: key job_id) into raw_v2/<key>.png, then draws them side by side."""
import os, sys, urllib.request
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
keys = []
for line in open(os.path.join(here, 'redo_jobs.txt')):
    if not line.strip(): continue
    key, job = line.split(); keys.append(key)
    out = os.path.join(here, 'raw_v2', key + '.png')
    if os.path.exists(out) or job == "-": continue
    with urllib.request.urlopen(f'https://api.pixellab.ai/mcp/images/{job}/download', timeout=30) as r:
        open(out, 'wb').write(r.read())
sheet = Image.new('RGBA', (len(keys) * 100, 100), (120, 190, 255, 255))
for i, k in enumerate(keys):
    im = Image.open(os.path.join(here, 'raw_v2', k + '.png')).convert('RGBA')
    s = 90 / max(im.size); im = im.resize((int(im.width * s), int(im.height * s)), Image.Resampling.NEAREST)
    sheet.alpha_composite(im, (i * 100 + 5, 5))
sheet.save(sys.argv[1])
