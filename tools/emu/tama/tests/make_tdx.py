"""A tiny TDX v1 dictionary for the tests (docs/ereader.md §6.4): tests/sd/books/dict/en.tdx.
Definitions written for the tests (not WordNet's)."""
import json, os, struct, zlib

ENTRIES = {
    'rain': '\x03rain\n\x02noun\x02\n1. water falling in drops from clouds\n\x01the rain kept on all night\x01\n'
            'Synonyms: rainfall\n\x02verb\x02\n1. to fall as water from the sky\n',
    'stone': '\x03stone\n\x02noun\x02\n1. a small hard piece of rock\n2. the hard seed inside some fruits\n',
    'cat': '\x03cat\n\x02noun\x02\n1. a small furry animal kept as a pet\n',
    'spring': '\x03spring\n' + ''.join('\x02%s\x02\n' % pos + ''.join('%d. meaning number %d of spring as a %s, long enough to wrap\n' % (i, i, pos) for i in range(1, 13))
                                      for pos in ('noun', 'verb', 'adjective')),
}
KEYS = {'rain': ['rain'], 'rained': ['rain'], 'stone': ['stone'], 'stones': ['stone'], 'cat': ['cat'], 'cats': ['cat'],
        'spring': ['spring'], 'sprang': ['spring'], 'café': ['cat']}

def build(path):
    ents, offs = b'', {}
    for k in sorted(ENTRIES):
        t = ENTRIES[k].encode()
        offs[k] = len(ents)
        ents += struct.pack('<I', len(t)) + t
    meta = json.dumps({'source': 'Tama tests', 'keys': len(KEYS)}).encode()
    body, recs = meta, []
    for k in sorted(KEYS, key=lambda s: s.encode()):
        recs.append(32 + len(body))
        es = KEYS[k]
        body += k.encode() + b'\0' + bytes([len(es)]) + b''.join(struct.pack('<I', offs[e]) for e in es)
    offs_off = 32 + len(body)
    body += b''.join(struct.pack('<I', r) for r in recs)
    ent_off = 32 + len(body)
    body += ents
    head = struct.pack('<4sHHIIIII4x', b'TDX1', 1, 0, len(KEYS), offs_off, ent_off, len(ents), zlib.crc32(body))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'wb').write(head + body)

if __name__ == '__main__':
    build(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sd', 'books', 'dict', 'en.tdx'))
