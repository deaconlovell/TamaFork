"""Downloads finished PixelLab jobs listed in jobs.txt (key job_id) into raw/<key>.png."""
import os, sys, time, urllib.request
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, 'raw'), exist_ok=True)
missing = 0
for line in open(os.path.join(here, 'jobs.txt')):
    if not line.strip(): continue
    key, job = line.split()
    out = os.path.join(here, 'raw', key + '.png')
    if os.path.exists(out): continue
    try:
        with urllib.request.urlopen(f'https://api.pixellab.ai/mcp/images/{job}/download', timeout=30) as r:
            data = r.read()
        if data[:4] == b'\x89PNG': open(out, 'wb').write(data)
        else: missing += 1
    except Exception as e:
        missing += 1; print(key, e, file=sys.stderr)
print(len(os.listdir(os.path.join(here, 'raw'))), 'downloaded,', missing, 'not ready')
