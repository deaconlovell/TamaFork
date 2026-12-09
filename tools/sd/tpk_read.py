"""Reads a TPK2 creature file (see firmware/tama/sprite.h) into PIL images: {action: (frames, ms)}."""
import struct
from PIL import Image
def load(f):
    """f: a file's path, or its bytes."""
    b=f if isinstance(f,(bytes,bytearray)) else open(f,'rb').read(); n=b[4]; pc=struct.unpack('<H',b[5:7])[0]
    pal=[struct.unpack('<H',b[7+i*2:9+i*2])[0] for i in range(pc)]
    pal=[((c>>11)*255//31,((c>>5)&63)*255//63,(c&31)*255//31,255) for c in pal]
    o=7+pc*2; acts={}
    for i in range(n):
        aid,w,h,fr=b[o],b[o+1],b[o+2],b[o+3]; ms=struct.unpack('<%dH'%fr,b[o+4:o+4+fr*2]); o+=4+fr*2
        frames=[]
        for k in range(fr):
            im=Image.new('RGBA',(w,h),(0,0,0,0)); px=b[o:o+w*h]; o+=w*h
            im.putdata([pal[p] if p!=255 else (0,0,0,0) for p in px]); frames.append(im)
        acts[aid]=(frames,ms)
    return acts
