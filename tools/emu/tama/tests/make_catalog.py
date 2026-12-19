"""A made-up library catalog for the tests (docs/ereader.md §3): tests/sd/books/catalog.tsv, catalog.json
and two 60 x 90 thumbnails in tests/sd/books/thumbs/."""
import json, os, struct

BOOKS = [  # id, title, author, series, series_index, words, size, added, subtitle
    ('c0ffee000001', '1999 Stories', 'Pat Numbers', '', '', 40000, 300000, '2026-11-02', ''),
    ('c0ffee000002', 'An Apple a Day', 'Lee, Morgan', '', '', 61000, 420000, '2026-12-01', 'Notes on Orchards and Everything Else in a Very Long Subtitle'),
    ('c0ffee000003', 'Bramble Hollow', 'Ada Quill', 'Hollow Tales', '1', 88000, 600000, '2026-10-11', ''),
    ('c0ffee000004', 'Bramble Winter', 'Ada Quill', 'Hollow Tales', '2', 91000, 610000, '2026-12-18', ''),
    ('c0ffee000005', 'The Clockmaker\'s Daughter, Who Ran Away With the Circus', 'Zed Albers & Kim Cole', '', '', 120000, 800000, '2026-09-30', ''),
    ('c0ffee000006', 'Dune Songs', 'Omar Haddad', '', '', 5000, 40000, '2026-12-05', ''),
    ('c0ffee000007', 'Éclair Mornings', 'Chloé Martin', '', '', 72000, 500000, '2026-12-10', ''),
    ('c0ffee000008', 'A Field Guide to Love', 'Bea Lovelace', '', '', 66000, 450000, '2026-11-20', ''),
    ('c0ffee000009', 'Harbour Lights', 'Sam Wells', '', '', 77000, 520000, '2026-11-21', ''),
    ('c0ffee00000a', 'Lovely Bones of the Sea', 'Ann Diver', '', '', 83000, 560000, '2026-11-22', ''),
    ('c0ffee00000b', 'Quiet Rooms', 'Ruth Yates', '', '', 54000, 380000, '2026-11-23', ''),
    ('a0b1c2d3e4f5', 'The Test Book', 'Tama Tests', '', '', 2414, 30000, '2026-12-12', ''),
    ('c0ffee00000c', 'Under the Willow', 'Ivy Moss', '', '', 59000, 400000, '2026-11-24', ''),
    ('c0ffee00000d', 'Zebra Crossing', 'Abe Zimmer', '', '', 47000, 330000, '2026-11-25', ''),
]

def key(t):
    for a in ('The ', 'A ', 'An '):
        if t.startswith(a): return t[len(a):].lower()
    return t.lower()

def thumb(path, top, bottom):
    px = []
    for y in range(90):
        c = top if y < 45 else bottom
        if y in (0, 89): c = (20, 20, 20)
        r, g, b = c
        px.append(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    rows = b''
    for y in range(90):
        rows += b''.join(struct.pack('<H', px[y] if 2 < x < 57 else 0x18C3) for x in range(60))
    open(path, 'wb').write(rows)

if __name__ == '__main__':
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sd', 'books')
    os.makedirs(os.path.join(root, 'thumbs'), exist_ok=True)
    lines = ['#id\ttitle\tauthor\tseries\tseries_index\twords\tsize\tadded\tsubtitle']
    for b in sorted(BOOKS, key=lambda b: key(b[1])):
        lines.append('\t'.join(str(v) for v in b))
    open(os.path.join(root, 'catalog.tsv'), 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    json.dump({'schema': 1, 'version': 1, 'generated': '2026-12-19 12:00:00', 'count': len(BOOKS), 'file': 'catalog.tsv'},
              open(os.path.join(root, 'catalog.json'), 'w'))
    thumb(os.path.join(root, 'thumbs', 'c0ffee000003.565'), (60, 120, 80), (230, 200, 120))
    thumb(os.path.join(root, 'thumbs', 'a0b1c2d3e4f5.565'), (200, 80, 60), (250, 240, 220))
