"""Crash-consistency reference model; not a physical-device driver or proof."""
from dataclasses import dataclass
import hashlib, json, zlib

SECTOR = 4096
PAGE = 256
NOR_SIZE = 2 * 1024 * 1024
REPLICAS, SLOTS, SLOT_SIZE = 3, 2, 256
COMMIT, INVALID = b"CMIT", b"\xff" * 4

class PowerCut(RuntimeError):
    pass

class Cut:
    def __init__(self, after=None): self.left = after
    def hit(self):
        if self.left is None: return
        self.left -= 1
        if self.left == 0: raise PowerCut("injected power loss")

class Nor:
    """W25Q-class geometry abstraction: 256-byte page, 4-KiB sector."""
    def __init__(self, image=None):
        self.data = bytearray(image if image is not None else b"\xff" * NOR_SIZE)
        if len(self.data) != NOR_SIZE: raise ValueError("invalid NOR image size")
    def read(self, a, n):
        if a < 0 or n < 0 or a+n > NOR_SIZE: raise ValueError("NOR read out of range")
        return bytes(self.data[a:a+n])
    def program(self, a, payload, cut=None):
        payload = bytes(payload)
        if not payload or a < 0 or a+len(payload) > NOR_SIZE: raise ValueError("invalid program range")
        if a//PAGE != (a+len(payload)-1)//PAGE: raise ValueError("page boundary crossed")
        for i, b in enumerate(payload):
            if (self.data[a+i] & b) != b: raise ValueError("NOR 0-to-1 transition")
            self.data[a+i] = b
            if cut: cut.hit()
    def erase(self, a, cut=None):
        if a < 0 or a % SECTOR or a+SECTOR > NOR_SIZE: raise ValueError("invalid sector erase")
        for i in range(SECTOR):
            self.data[a+i] = 0xff
            if cut: cut.hit()

class Fram:
    def __init__(self, image=None):
        size = REPLICAS*SLOTS*SLOT_SIZE
        self.data = bytearray(image if image is not None else b"\xff"*size)
        if len(self.data) != size: raise ValueError("invalid FRAM image size")
    def read(self, a, n): return bytes(self.data[a:a+n])
    def write(self, a, data, cut=None):
        for i, b in enumerate(data):
            self.data[a+i] = b
            if cut: cut.hit()

@dataclass(frozen=True)
class Mapping:
    generation: int
    active: int
    backup: int
    sha256: str

def encode(m):
    payload = json.dumps(m.__dict__, sort_keys=True, separators=(",", ":")).encode()
    body = len(payload).to_bytes(2, "little") + payload + (zlib.crc32(payload)&0xffffffff).to_bytes(4, "little")
    if len(body) > SLOT_SIZE-4: raise ValueError("journal record too large")
    return body.ljust(SLOT_SIZE-4, b"\xff")

def decode(raw):
    if len(raw) != SLOT_SIZE or raw[-4:] != COMMIT: return None
    n = int.from_bytes(raw[:2], "little")
    if not n or n > SLOT_SIZE-10: return None
    p = raw[2:2+n]
    if zlib.crc32(p)&0xffffffff != int.from_bytes(raw[2+n:6+n], "little"): return None
    try:
        m = Mapping(**json.loads(p))
        return m if m.generation >= 0 and m.active != m.backup else None
    except (ValueError, TypeError, KeyError): return None

class Journal:
    """Three replicas, two slots each; boot requires a 2-of-3 mapping quorum."""
    def __init__(self, fram): self.fram = fram
    def addr(self, r, s): return (r*SLOTS+s)*SLOT_SIZE
    def valid(self, r):
        out=[]
        for s in range(SLOTS):
            m=decode(self.fram.read(self.addr(r,s), SLOT_SIZE))
            if m: out.append((m.generation,s,m))
        return out
    def boot(self):
        votes=[]
        for r in range(REPLICAS):
            v=self.valid(r); votes.append(max(v,key=lambda x:x[0])[2] if v else None)
        counts={}
        for m in votes:
            if m:
                k=(m.generation,m.active,m.backup,m.sha256); counts[k]=counts.get(k,0)+1
        winners=[k for k,n in counts.items() if n>=2]
        if len(winners)!=1: raise RuntimeError("no unique 2-of-3 journal quorum")
        return Mapping(*winners[0])
    def commit(self, m, cut=None):
        body=encode(m)
        for r in range(REPLICAS):
            v=self.valid(r)
            used={s for _,s,_ in v}
            target=next((s for s in range(SLOTS) if s not in used), None) if len(v)<2 else min(v,key=lambda x:x[0])[1]
            a=self.addr(r,target)
            self.fram.write(a+SLOT_SIZE-4, INVALID, cut)
            self.fram.write(a, body, cut)
            self.fram.write(a+SLOT_SIZE-4, COMMIT, cut)

class Controller:
    def __init__(self,nor,fram): self.nor,self.fram,self.journal=nor,fram,Journal(fram); self.mapping=None
    def boot(self):
        m=self.journal.boot(); active=self.nor.read(m.active*SECTOR,SECTOR)
        if hashlib.sha256(active).hexdigest()!=m.sha256:
            backup=self.nor.read(m.backup*SECTOR,SECTOR)
            if hashlib.sha256(backup).hexdigest()!=m.sha256: raise RuntimeError("active and backup corrupt")
            raise RuntimeError("active corrupt; relocation transaction required")
        self.mapping=m; return m
    def relocate(self,destination,cut=None):
        old=self.mapping or self.journal.boot()
        if destination in (old.active,old.backup): raise ValueError("destination is not spare")
        image=self.nor.read(old.backup*SECTOR,SECTOR)
        if hashlib.sha256(image).hexdigest()!=old.sha256: raise RuntimeError("backup integrity failure")
        base=destination*SECTOR; self.nor.erase(base,cut)
        for off in range(0,SECTOR,PAGE): self.nor.program(base+off,image[off:off+PAGE],cut)
        if hashlib.sha256(self.nor.read(base,SECTOR)).hexdigest()!=old.sha256: raise RuntimeError("destination verify failed")
        new=Mapping(old.generation+1,destination,old.backup,old.sha256)
        self.journal.commit(new,cut); self.mapping=new; return new

def provision():
    nor,fram=Nor(),Fram(); image=bytes((i*73+19)&255 for i in range(SECTOR))
    for s in (1,2):
        for off in range(0,SECTOR,PAGE): nor.program(s*SECTOR+off,image[off:off+PAGE])
    m=Mapping(1,1,2,hashlib.sha256(image).hexdigest()); Journal(fram).commit(m)
    return nor,fram,m
