"""Small read-only reader for the installed game's cooked packages (UE3 v845)."""
import collections, pathlib, struct, subprocess

MAGIC = 0x9E2A83C1


class Decoder:
    """Keeps one decompressor process open. It sees compressed blocks only, over a pipe."""

    def __init__(self, exe):
        self.p = subprocess.Popen([str(exe)], stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def __call__(self, packed, raw):
        if len(packed) == raw:
            return packed
        self.p.stdin.write(struct.pack("<II", len(packed), raw) + packed)
        self.p.stdin.flush()
        ok = self.p.stdout.read(1)
        out = self.p.stdout.read(raw)
        if ok != b"\x01" or len(out) != raw:
            raise ValueError("decompression failed")
        return out


def blocks(data, at, decode):
    """Decode one UE3 compressed chunk. Returns the bytes and the end offset."""
    tag, size, packed, raw = struct.unpack_from("<4I", data, at)
    if tag != MAGIC:
        raise ValueError("bad chunk tag")
    n = (raw + size - 1) // size
    table = list(struct.iter_unpack("<II", data[at + 16:at + 16 + 8 * n]))
    at += 16 + 8 * n
    out = []
    for c, u in table:
        out.append(decode(data[at:at + c], u))
        at += c
    return b"".join(out), at


Import = collections.namedtuple("Import", "outer name package cls")
Export = collections.namedtuple("Export", "cls sup outer name archetype size offset")
Tag = collections.namedtuple("Tag", "name type data struct index")


class Package:
    def __init__(self, path, decode):
        self.path = pathlib.Path(path)
        b = self.path.read_bytes()
        if struct.unpack_from("<I", b, 4)[0] in (0x20000, 0x200000):
            b, _ = blocks(b, 0, decode)
        b = self._inflate(b, decode)
        self.b = b
        p = 12
        _, p = self._string(b, p)
        flags, nn, no, ne, eo, ni, io, self.depends = struct.unpack_from("<I7i", b, p)
        self.names, p = [], no
        for _ in range(nn):
            s, p = self._string(b, p)
            self.names.append(s)
            p += 8
        self.imports = []
        for k in range(ni):
            p = io + 28 * k
            self.imports.append(Import(struct.unpack_from("<i", b, p + 16)[0], self.fname(p + 20),
                                       self.fname(p), self.fname(p + 8)))
        self.exports, p = [None], eo
        for _ in range(ne):
            cls, sup, outer = struct.unpack_from("<3i", b, p)
            arch, = struct.unpack_from("<i", b, p + 20)
            size, off = struct.unpack_from("<2i", b, p + 32)
            self.exports.append(Export(cls, sup, outer, self.fname(p + 12), arch, size, off))
            p += 68 + 4 * struct.unpack_from("<i", b, p + 44)[0]
        self.by_path = None

    @staticmethod
    def _string(b, p):
        n, = struct.unpack_from("<i", b, p)
        p += 4
        if n >= 0:
            return b[p:p + n - 1].decode("latin1") if n else "", p + n
        return b[p:p - 2 * n - 2].decode("utf-16le"), p - 2 * n

    def _inflate(self, b, decode):
        _, p = self._string(b, 12)
        # flags, 7 counts/offsets, 4 more offsets, guid, generations, versions, compression
        gen, = struct.unpack_from("<i", b, p + 64)
        k = p + 68 + 12 * gen + 8
        kind, n = struct.unpack_from("<Ii", b, k)
        if not kind:
            return b
        chunks = [struct.unpack_from("<4i", b, k + 8 + 16 * i) for i in range(n)]
        out = bytearray(b[:k + 8] + b[k + 8 + 16 * n:chunks[0][2]])
        if len(out) != chunks[0][0]:
            raise ValueError("unexpected package prefix")
        for lo, raw, po, _ in chunks:
            if lo != len(out):
                raise ValueError("gap between chunks")
            d, _ = blocks(b, po, decode)
            out += d
        return bytes(out)

    def fname(self, p):
        i, n = struct.unpack_from("<2i", self.b, p)
        return self.names[i] + (f"_{n - 1}" if n else "")

    def name(self, r):
        return self.exports[r].name if r > 0 else self.imports[-r - 1].name if r else "None"

    def outer(self, r):
        return self.exports[r].outer if r > 0 else self.imports[-r - 1].outer

    def full(self, r):
        parts = []
        while r:
            parts.append(self.name(r))
            r = self.outer(r)
        return ".".join(reversed(parts))

    def cls(self, r):
        if r > 0:
            c = self.exports[r].cls
            return self.name(c) if c else "Class"
        return self.imports[-r - 1].cls

    def find(self, full):
        if self.by_path is None:
            self.by_path = {}
            for r in range(1, len(self.exports)):
                self.by_path.setdefault(self.full(r).lower(), []).append(r)
        return self.by_path.get(full.lower(), [])

    def payload(self, r):
        e = self.exports[r]
        return self.b[e.offset:e.offset + e.size]

    def tags(self, p, end=None):
        """Read tagged properties at an absolute offset. Returns tags and the end offset."""
        out, b = [], self.b
        while True:
            name = self.fname(p)
            p += 8
            if name == "None":
                return out, p
            kind = self.fname(p)
            n, i = struct.unpack_from("<2i", b, p + 8)
            p += 16
            if not kind.endswith("Property") or n < 0 or n > len(b) - p:
                raise ValueError(f"bad tag {name} {kind} {n}")
            extra = None
            if kind in ("StructProperty", "ByteProperty"):
                extra = self.fname(p)
                p += 8
            if kind == "BoolProperty":
                n = 1
            out.append(Tag(name, kind, (p, n), extra, i))
            p += n

    def start(self, r):
        """Offset of an export's first tag. Objects with a script state have a longer prefix."""
        e = self.exports[r]
        for skip in (4, 26, 8, 16, 30):
            p = e.offset + skip
            try:
                t, q = self.tags(p)
                if q <= e.offset + e.size and (t or skip != 4 or e.size >= 12):
                    return p, t, q
            except (ValueError, IndexError, struct.error):
                pass
        raise ValueError(f"no tags in {self.full(r)}")

    def props(self, r):
        return {t.name: t for t in self.start(r)[1]}

    def i32(self, t):
        return struct.unpack_from("<i", self.b, t.data[0])[0]

    def f32(self, t, n=1):
        v = struct.unpack_from(f"<{n}f", self.b, t.data[0])
        return v[0] if n == 1 else v

    def ints(self, t, n):
        return struct.unpack_from(f"<{n}i", self.b, t.data[0])

    def refs(self, t):
        n = self.i32(t)
        return struct.unpack_from(f"<{n}i", self.b, t.data[0] + 4)
