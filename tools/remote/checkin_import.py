#!/usr/bin/env python3
"""Bring check-ins from another app onto the board over USB serial (decision 133).

    python3 tools/remote/checkin_import.py FILE                check the file, change nothing
    python3 tools/remote/checkin_import.py FILE --port COM3    send it (safe to run again)

FILE has a day a line: the date, the bleeding (none spotting light medium heavy flooding), then the
items by their key in tools/art/checkin_items.py, with :STRENGTH if known (1-10 for pain, else 1-3):

    2026-10-06 none acne fatigue upset:1

The board only ever adds: a day it already has keeps its own answers and gains the items it lacked.
Check-ins are private: keep FILE in private/ (never committed).
"""
import argparse, datetime, os, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'art'))
import checkin_items as ck  # noqa: E402

IDS = {it[1]: n for n, it in enumerate(ck.ITEMS)}
FLOWS = [f[1].lower() for f in ck.FLOW]
MAX = 78   # the board reads at most 80 characters a line


def scale(key):
    kinds = [ck.QUESTIONS[q][1] for q in ck.item_qs(ck.ITEMS[IDS[key]])]
    return 10 if 'dial' in kinds else 3 if 'sev' in kinds else 0


def device_lines(path):
    """The board's commands; a day with many items takes more than one (it adds them up)."""
    out, seen = [], set()
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        w = line.split('#')[0].split()
        if not w:
            continue
        try:
            day = datetime.date.fromisoformat(w[0])
            assert day not in seen, 'the day is there twice'
            seen.add(day)
            head = f'ckin {day} {FLOWS.index(w[1])} 0 '
            items = []
            for it in w[2:]:
                key, _, sev = it.partition(':')
                assert key in IDS, f'no item called {key}'
                assert not sev or 1 <= int(sev) <= scale(key), f'{it}: strength out of range'
                items.append(str(IDS[key]) + (':' + sev if sev else ''))
        except (AssertionError, ValueError, IndexError) as e:
            raise SystemExit(f'{path} line {n}: {e}')
        cur = ''
        for it in items:
            if cur and len(head) + len(cur) + 1 + len(it) > MAX:
                out.append(head + cur)
                cur = ''
            cur += (',' if cur else '') + it
        out.append(head + (cur or '-'))
    return out, len(seen)


def send(port, lines):
    import serial
    s = serial.Serial(port, 115200, timeout=0.2)
    time.sleep(12)   # opening the port can restart the board
    s.reset_input_buffer()
    count = {}
    for n, line in enumerate(lines, 1):
        s.write((line + '\n').encode())
        got, end = b'', time.time() + 15
        while time.time() < end and not any(x.endswith(b'\n') and (b'[ckin]' in x or b'unknown command' in x)
                                            for x in got.splitlines(True)):
            got += s.read(4096)
        ans = [x for x in got.decode('utf-8', 'replace').splitlines() if '[ckin]' in x]
        if not ans or 'refused' in ans[0]:
            raise SystemExit(f'Stopped at line {n} of {len(lines)}: ' +
                             (ans[0] if ans else 'no answer. Does the board have the new program?'))
        k = ans[0].split('[ckin] ')[1].strip()
        count[k] = count.get(k, 0) + 1
    print('Sent:', ', '.join(f'{v} {k}' for k, v in count.items()))


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('file')
    ap.add_argument('--port')
    ap.add_argument('--lines', action='store_true', help='print the commands')
    a = ap.parse_args()
    lines, days = device_lines(a.file)
    print(f'{days} days, {len(lines)} commands: the file is fine', file=sys.stderr)
    if a.lines:
        print('\n'.join(lines))
    if a.port:
        send(a.port, lines)
