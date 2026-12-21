"""Turns Ber's final picks (the review page's item list, review_page.html) into the shop:
copies each picture into tools/art/market/ and writes items_new.inc (the ITEMS rows) and
art_names.txt (the names to add to make_market.py's NAMES).

    python3 -I tools/art/market-new/build_items.py
"""
import json, os, re, shutil

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, '..', 'market')
PAT = os.path.join(HERE, '..', 'room', 'patterns')
src = open(os.path.join(HERE, 'review_page.html'), encoding='utf-8').read()
block = src[src.index('const S=['):]
block = block[len('const S='):block.index('];') + 1]
S = json.loads(block)

# items that already exist: the new picture replaces the old one, the id (and so ownership) stays
SAME = {'party_hat': (1, 'party_hat'), 'top_hat': (3, 'top_hat'), 'flower_crown': (4, 'flower_crown'),
        'scarf': (6, 'scarf'), 'bow_tie': (8, 'bow_tie'), 'wall_clock': (48, 'clock'), 'cactus': (36, 'cactus'),
        'rug_rainbow': (51, 'rug_rainbow')}
RENAME = {'rug_stars': 'rug_starry'}   # the Candy Stripe Rug's picture is already called rug_stars
SKIP = {'paint_mint_siding'}   # the cottage's own siding is already mint (id 57)
KIND = {'Hats': 'IK_HEAD', 'Glasses': 'IK_EYES', 'Neckwear': 'IK_NECK', 'Things to hold': 'IK_HELD',
        'Wall decor': 'IK_WALLDECOR', 'Floor decor': 'IK_FLOORDECOR', 'Rugs': 'IK_RUG',
        'Wallpaper': 'IK_WALLPAPER', 'Floors': 'IK_FLOOR'}
WALLS = ['stripe', 'dots', 'starry', 'floral', 'brick', 'gingham', 'hearts', 'plaid', 'scallop', 'waves', 'clouds', 'argyle']
FLOORS = ['checker', 'carpet', 'grass', 'stone', 'cloud', 'herringbone', 'terrazzo', 'planks', 'hex']
ROOM_WALLPAPERS, ROOM_FLOORS = 5, 3   # the recoloured ones before the patterns (room_data.h)
# house paint: (kind, style) in room.cpp's PAINT_COL order
PAINT = {'paint_peach': ('IK_SIDING', 3), 'paint_sky': ('IK_SIDING', 4), 'paint_navy': ('IK_SIDING', 5),
         'paint_mint': ('IK_ROOF', 3), 'paint_plum': ('IK_ROOF', 4), 'paint_lemon': ('IK_ROOF', 5), 'paint_rose': ('IK_ROOF', 6),
         'paint_lilac': ('IK_GATE', 3), 'paint_cherry': ('IK_GATE', 4), 'paint_coral': ('IK_GATE', 5), 'paint_teal': ('IK_GATE', 6)}

rows, names, nid = [], [], 70
for sec, _, mode, items in S:
    rows.append(f'  // {sec}')
    for it in items:
        key, name, price = it[0], it[1], it[2]
        if key in SKIP:
            continue
        if sec == 'House paint':
            kind, style = PAINT[key]
            rows.append(f'  {{{nid}, "{name}", {kind}, {price}, -1, {style}}},'); nid += 1
            continue
        if sec in ('Wallpaper', 'Floors'):
            pat = key.split('_', 1)[1]
            style = ROOM_WALLPAPERS + WALLS.index(pat) if sec == 'Wallpaper' else ROOM_FLOORS + FLOORS.index(pat)
            rows.append(f'  {{{nid}, "{name}", {KIND[sec]}, {price}, -1, {style}}},'); nid += 1
            continue
        if key in SAME:
            iid, art = SAME[key]
        else:
            iid, art = nid, RENAME.get(key, key)
            nid += 1
        shutil.copy(os.path.join(HERE, 'raw', key + '.png'), os.path.join(ART, art + '.png'))
        if art not in names and key not in SAME:
            names.append(art)
        rows.append(f'  {{{iid}, "{name}", {KIND[sec]}, {price}, ART_{art.upper()}, -1}},')
open(os.path.join(HERE, 'items_new.inc'), 'w', newline='\n').write('\n'.join(rows) + '\n')
open(os.path.join(HERE, 'art_names.txt'), 'w', newline='\n').write('\n'.join(names) + '\n')
print(len(rows), 'rows,', len(names), 'new pictures, ids up to', nid - 1)
