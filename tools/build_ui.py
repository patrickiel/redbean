#!/usr/bin/env python3
"""Builds ui/index.html from ui/index.src.html, with the desk (ui/desk.src.html) behind the face.

Embeds the LCD fonts (the public-domain X11 misc-fixed 6x10 and 4x6 bitmap fonts, read from the
system's PCF files) and the body outline, traced from the controls reference drawing in the PODxt
manual (page 4): the right half as four smooth Bezier segments, mirrored.
usage: tools/build_ui.py [fontdir]
"""
import gzip, json, os, struct, sys
def load(path):
    b=gzip.open(path).read()
    assert b[:4]==b'\x01fcp'
    n=struct.unpack('<I',b[4:8])[0]; tabs={}
    for i in range(n):
        t,fmt,size,off=struct.unpack('<IIII',b[8+16*i:24+16*i]); tabs[t]=(fmt,off)
    def hdr(t):
        fmt,off=tabs[t]; f=struct.unpack('<I',b[off:off+4])[0]; e='>' if f&4 else '<'; return f,e,off+4
    # metrics (type 4)
    f,e,o=hdr(1<<2)
    if f&0x100:
        cnt=struct.unpack(e+'H',b[o:o+2])[0]; o+=2
        met=[tuple(x-0x80 for x in b[o+5*i:o+5*i+5]) for i in range(cnt)]
    else:
        cnt=struct.unpack(e+'I',b[o:o+4])[0]; o+=4
        met=[struct.unpack(e+'hhhhhH',b[o+12*i:o+12*i+12])[:5] for i in range(cnt)]
    # bitmaps (type 8)
    f,e,o=hdr(1<<3)
    cnt=struct.unpack(e+'I',b[o:o+4])[0]; o+=4
    offs=struct.unpack(e+f'{cnt}I',b[o:o+4*cnt]); o+=4*cnt
    sizes=struct.unpack(e+'4I',b[o:o+16]); o+=16
    pad=1<<(f&3); bitmsb=bool(f&8); bytemsb=bool(f&4)
    data=b[o:o+sizes[f&3]]
    # encodings (type 0x20)
    f2,e2,o2=hdr(1<<5)
    minc,maxc,minb,maxb,default=struct.unpack(e2+'5H',b[o2:o2+10]); o2+=10
    ncodes=(maxc-minc+1)*(maxb-minb+1)
    idx=struct.unpack(e2+f'{ncodes}H',b[o2:o2+2*ncodes])
    # accelerators for ascent
    acc=1<<1 if (1<<1) in tabs else 1<<8
    fa,ea,oa=hdr(acc); asc,desc=struct.unpack(ea+'ii',b[oa+8:oa+16])
    glyphs={}
    for c in range(32,127):
        gi=idx[c-minc] if minb==0 else idx[c-minc]
        if gi==0xffff: continue
        lsb,rsb,width,ascent,descent=met[gi]
        h=ascent+descent; wbits=rsb-lsb; stride=((wbits+7)//8+pad-1)//pad*pad
        rows=[]
        for r in range(h):
            row=data[offs[gi]+r*stride:offs[gi]+r*stride+stride]
            v=0
            for x in range(wbits):
                byte=row[x//8]; bit=(byte>>(7-x%8))&1 if bitmsb else (byte>>(x%8))&1
                v|=bit<<x
            rows.append(v)
        glyphs[c]=dict(w=width,l=lsb,a=ascent,rows=rows)
    return dict(ascent=asc,descent=desc,glyphs=glyphs)

def fonts(fontdir, names):
    out = {}
    for name in names:
        f = load(os.path.join(fontdir, name + '.pcf.gz'))
        out[name] = dict(a=f['ascent'], d=f['descent'], g={chr(c): [g['w'], g['l'], g['a']] + g['rows'] for c, g in f['glyphs'].items()})
    return out

# The right half as four cubic Bezier segments, each joining the next with the same tangent (no kinks); checked
# against points traced from the drawing: (510,36) (568,80) (597,293) (553,370) (480,407). Mirrored for the left.
AXIS = 327
RIGHT_HALF = [	# start, control 1, control 2, end
    ((327, 19), (470, 19), (545, 40), (590, 108)),		# top edge to the right shoulder
    ((590, 108), (608, 135), (616, 170), (614, 215)),	# shoulder to the widest point
    ((614, 215), (612, 280), (575, 395), (505, 404)),	# down the side to the bottom of the lobe
    ((505, 404), (463, 409), (380, 385), (327, 385)),	# lobe to the waist in the middle
]

def body_path():
    f = lambda p: f"{p[0]:g},{p[1]:g}"
    m = lambda p: (2 * AXIS - p[0], p[1])
    s = "M" + f(RIGHT_HALF[0][0])
    for _, c1, c2, e in RIGHT_HALF:
        s += f"C{f(c1)} {f(c2)} {f(e)}"
    for a, c1, c2, _ in reversed(RIGHT_HALF):
        s += f"C{f(m(c2))} {f(m(c1))} {f(m(a))}"
    return s + "Z"

if __name__ == '__main__':
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    fontdir = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/X11/misc'
    src = open(os.path.join(root, 'ui', 'index.src.html')).read()
    # the desk the unit lies on (ui/desk.src.html), behind the face
    desk = open(os.path.join(root, 'ui', 'desk.src.html')).read()
    src = src.replace('<body>', '<body>\n' + desk, 1)
    html = src.replace('__BODY__', body_path()).replace('__FONTS__', json.dumps(fonts(fontdir, ['6x10', '4x6']), separators=(',', ':')))
    open(os.path.join(root, 'ui', 'index.html'), 'w').write(html)
    print('ui/index.html', len(html), 'bytes')
