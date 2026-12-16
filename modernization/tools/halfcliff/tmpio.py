"""TMP (TS isometric tile) read/write that keeps every header byte. Used for the half-height trial only."""
import struct
def half(y): return 0 if (y<0 or y>22) else (2*(y+1) if y<12 else 2*(23-y))
class Cell:
    pass
def read(d):
    bx,by,w,h=struct.unpack_from('<4i',d,0)
    cells=[]
    for i in range(bx*by):
        off,=struct.unpack_from('<I',d,16+4*i)
        if not off: cells.append(None); continue
        c=Cell(); c.hdr=bytearray(d[off:off+52])
        (c.x,c.y,c.extra_off,c.z_off,c.extra_z_off,c.ex,c.ey,c.ew,c.eh,c.flags)=struct.unpack_from('<9iI',d,off)
        c.height,c.tile_type,c.ramp=struct.unpack_from('<Bbb',d,off+40)
        c.pix=bytes(d[off+52:off+52+576])
        c.z=bytes(d[off+c.z_off:off+c.z_off+576]) if c.flags&2 else None
        if c.flags&1:
            n=c.ew*c.eh
            c.extra=bytes(d[off+c.extra_off:off+c.extra_off+n])
            c.extra_z=bytes(d[off+c.extra_z_off:off+c.extra_z_off+n]) if (c.flags&2) else None
        else:
            c.extra=None; c.extra_z=None
        c.order=sorted([(c.z_off,'z')]*(1 if c.flags&2 else 0)+[(c.extra_off,'e')]*(1 if c.flags&1 else 0)+[(c.extra_z_off,'ez')]*(1 if (c.flags&1 and c.flags&2) else 0))
        cells.append(c)
    return dict(bx=bx,by=by,w=w,h=h,cells=cells)
def write(t):
    n=t['bx']*t['by']
    out=bytearray(struct.pack('<4i',t['bx'],t['by'],t['w'],t['h']))+bytearray(4*n)
    for i,c in enumerate(t['cells']):
        if c is None: continue
        off=len(out); struct.pack_into('<I',out,16+4*i,off)
        hdr=bytearray(c.hdr); body=bytearray(c.pix); pos=52+576
        z_off=extra_off=extra_z_off=None
        flags=(c.flags&~3)|(2 if c.z is not None else 0)|(1 if c.extra is not None else 0)
        if c.z is not None: z_off=pos; body+=c.z; pos+=576
        if c.extra is not None:
            extra_off=pos; body+=c.extra; pos+=len(c.extra)
            if c.z is not None: extra_z_off=pos; body+=c.extra_z; pos+=len(c.extra_z)
        struct.pack_into('<2i',hdr,0,c.x,c.y)
        if extra_off is not None: struct.pack_into('<i',hdr,8,extra_off)
        if z_off is not None: struct.pack_into('<i',hdr,12,z_off)
        if extra_z_off is not None: struct.pack_into('<i',hdr,16,extra_z_off)
        if c.extra is not None: struct.pack_into('<4i',hdr,20,c.ex,c.ey,c.ew,c.eh)
        struct.pack_into('<I',hdr,36,flags); struct.pack_into('<Bbb',hdr,40,c.height,c.tile_type,c.ramp)
        out+=hdr+body
    return bytes(out)
