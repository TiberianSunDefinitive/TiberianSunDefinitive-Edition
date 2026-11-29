"""EA asset manifest (.manifest, version 5, little endian, RefPack compressed) reader. Read only."""
import struct
try:
    import cnc3_refpack as rp
except ImportError:  # imported from another folder
    import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import cnc3_refpack as rp

class Asset:
    __slots__ = ("type_id", "instance_id", "type_hash", "instance_hash", "ref_off", "ref_cnt", "name", "src_off",
                 "inst_size", "reloc_size", "imp_size", "refs")
    def cdata_name(self):
        """Name of the streamed-data file of this asset inside the .big (without the extension)."""
        return "%08x.%08x.%08x.%08x" % (self.type_id, self.type_hash, self.instance_id, self.instance_hash)

def load(data):
    if data[:2] == b"\x10\xfb":
        data = rp.decompress(data)
    be, linked, ver = struct.unpack("<BBH", data[:4])
    (chk, alltypes, n, tot, mi, mr, mimp, refsz, linksz, namesz, srcsz) = struct.unpack("<11I", data[4:48])
    p = 48 + n * 44
    refs = data[p:p + refsz]; p += refsz
    p += linksz                       # linked manifest names (e.g. 'global_common.manifest')
    names = data[p:p + namesz]; p += namesz
    out = []
    for i in range(n):
        f = struct.unpack("<11I", data[48 + i * 44: 48 + i * 44 + 44])
        a = Asset()
        (a.type_id, a.instance_id, a.type_hash, a.instance_hash, a.ref_off, a.ref_cnt, no, a.src_off,
         a.inst_size, a.reloc_size, a.imp_size) = f
        e = names.index(b"\0", no)
        a.name = names[no:e].decode("latin-1")
        a.refs = [struct.unpack("<II", refs[a.ref_off + 8 * k: a.ref_off + 8 * k + 8]) for k in range(a.ref_cnt)] \
            if a.ref_cnt else []
        out.append(a)
    return out
