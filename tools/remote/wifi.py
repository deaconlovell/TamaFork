#!/usr/bin/env python3
"""Save a Wi-Fi network on the board over USB serial, without the password showing anywhere.

    python3 tools/remote/wifi.py --port COM3            asks for the network and password
    python3 tools/remote/wifi.py --port COM3 --forget   forgets the saved network

The password is typed at a hidden prompt; it isn't echoed by this script or the board.
"""
import argparse, getpass, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument('--port', default='COM3')
ap.add_argument('--forget', action='store_true')
args = ap.parse_args()

if args.forget:
    cmd = 'wifi forget'
else:
    ssid = input('Network name: ').strip()
    pw = getpass.getpass('Password (hidden): ')
    if '|' in ssid or '\n' in pw:
        raise SystemExit("The network name can't contain |")
    cmd = f'wifi set {ssid}|{pw}'

s = serial.Serial(args.port, 115200, timeout=0.2)
time.sleep(2.5)
s.reset_input_buffer()
s.write((cmd + '\n').encode('utf-8'))
cmd = pw = None
out, end = b'', time.time() + 30
while time.time() < end:
    out += s.read(4096)
    if b'joining' in out or b'forgotten' in out or b'use:' in out:
        break
for line in out.decode('utf-8', 'replace').splitlines():
    if line.startswith('[net]'):
        print(line)
