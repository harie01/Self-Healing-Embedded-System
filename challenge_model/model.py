"""Crash-consistency reference model for AegisMem.

This is a host-side executable model, not a silicon-accurate flash driver,
not production firmware, and not a formal proof.
"""
from dataclasses import dataclass
import hashlib
import json
import zlib

SECTOR = 4096
PAGE = 256
NOR_SIZE = 2 * 1024 * 1024
SECTOR_COUNT = NOR_SIZE // SECTOR
REPLICAS, SLOTS, SLOT_SIZE = 3, 2, 256
COMMIT = b"CMIT"
INVALID = b"\xff" * 4
MAX_GENERATION = (1 << 64) - 1


class PowerCut(RuntimeError):
    """Deterministic simulated loss of power."""


class Cut:
    def __init__(self, after=None):
        if after is not None and after < 1:
            raise ValueError("cut position must be >= 1 or None")
        self.left = after

    def hit(self):
        if self.left is None:
            return
        self.left -= 1
        if self.left == 0:
            raise PowerCut("injected power loss")


class Nor:
    """W25Q16JV-class geometry abstraction (not an electrical model)."""
    def __init__(self, image=None):
        self.data = bytearray(image if image is not None else b"\xff" * NOR_SIZE)
        if len(self.data) != NOR_SIZE:
            raise ValueError("invalid NOR image size")

    def _range(self, address, length):
        if isinstance(address, bool) or isinstance(length, bool) or not isinstance(address, int) or not isinstance(length, int):
            raise TypeError("address and length must be integers")
        if address < 0 or length < 0 or address + length > NOR_SIZE:
            raise ValueError("NOR address out of range")

    def read(self, address, length):
        self._range(address, length)
        return bytes(self.data[address:address + length])

    def program(self, address, payload, cut=None):
        payload = bytes(payload)
        self._range(address, len(payload))
        if not payload:
            raise ValueError("empty NOR program")
        if address // PAGE != (address + len(payload) - 1) // PAGE:
            raise ValueError("NOR page boundary crossed")
        for offset, value in enumerate(payload):
            current = self.data[address + offset]
            if (current & value) != value:
                raise ValueError("NOR programming cannot change 0 to 1")
            self.data[address + offset] = value
            if cut is not None:
                cut.hit()

    def erase(self, address, cut=None):
        self._range(address, SECTOR)
        if address % SECTOR:
            raise ValueError("NOR erase must be sector aligned")
        for offset in range(SECTOR):
            self.data[address + offset] = 0xFF
            if cut is not None:
                cut.hit()


class Fram:
    """Byte-addressable FRAM model with explicit bounds checking."""
    SIZE = REPLICAS * SLOTS * SLOT_SIZE

    def __init__(self, image=None):
        self.data = bytearray(image if image is not None else b"\xff" * self.SIZE)
        if len(self.data) != self.SIZE:
            raise ValueError("invalid FRAM image size")

    def _range(self, address, length):
        if not isinstance(address, int) or not isinstance(length, int):
            raise TypeError("address and length must be integers")
        if address < 0 or length < 0 or address + length > self.SIZE:
            raise ValueError("FRAM address out of range")

    def read(self, address, length):
        self._range(address, length)
        return bytes(self.data[address:address + length])

    def write(self, address, payload, cut=None):
        payload = bytes(payload)
        self._range(address, len(payload))
        for offset, value in enumerate(payload):
            self.data[address + offset] = value
            if cut is not None:
                cut.hit()


@dataclass(frozen=True)
class Mapping:
    generation: int
    active: int
    backup: int
    sha256: str


def validate_mapping(mapping):
    if not isinstance(mapping, Mapping):
        raise ValueError("mapping has the wrong type")
    if isinstance(mapping.generation, bool) or not isinstance(mapping.generation, int) or not 0 <= mapping.generation <= MAX_GENERATION:
        raise ValueError("generation outside uint64 range")
    for name, sector in (("active", mapping.active), ("backup", mapping.backup)):
        if isinstance(sector, bool) or not isinstance(sector, int) or not 0 <= sector < SECTOR_COUNT:
            raise ValueError(f"{name} sector outside NOR geometry")
    if mapping.active == mapping.backup:
        raise ValueError("active and backup sectors must differ")
    if not isinstance(mapping.sha256, str) or len(mapping.sha256) != 64:
        raise ValueError("SHA-256 must contain 64 hexadecimal characters")
    try:
        digest = bytes.fromhex(mapping.sha256)
    except ValueError as exc:
        raise ValueError("SHA-256 must be hexadecimal") from exc
    if len(digest) != 32:
        raise ValueError("SHA-256 must decode to exactly 32 bytes")


def encode(mapping):
    validate_mapping(mapping)
    payload = json.dumps(mapping.__dict__, sort_keys=True, separators=(",", ":")).encode()
    body = len(payload).to_bytes(2, "little") + payload
    body += (zlib.crc32(payload) & 0xFFFFFFFF).to_bytes(4, "little")
    if len(body) > SLOT_SIZE - 4:
        raise ValueError("journal record too large")
    return body.ljust(SLOT_SIZE - 4, b"\xff")


def decode(raw):
    if len(raw) != SLOT_SIZE or raw[-4:] != COMMIT:
        return None
    length = int.from_bytes(raw[:2], "little")
    if not 1 <= length <= SLOT_SIZE - 10:
        return None
    payload = raw[2:2 + length]
    stored_crc = int.from_bytes(raw[2 + length:6 + length], "little")
    if zlib.crc32(payload) & 0xFFFFFFFF != stored_crc:
        return None
    try:
        mapping = Mapping(**json.loads(payload))
        validate_mapping(mapping)
        return mapping
    except (ValueError, TypeError, KeyError, json.JSONDecodeError):
        return None


class Journal:
    """Three replicas x two slots; boot requires an exact 2-of-3 quorum."""
    def __init__(self, fram):
        self.fram = fram

    @staticmethod
    def addr(replica, slot):
        if not 0 <= replica < REPLICAS or not 0 <= slot < SLOTS:
            raise ValueError("journal replica/slot out of range")
        return (replica * SLOTS + slot) * SLOT_SIZE

    def valid(self, replica):
        records = []
        for slot in range(SLOTS):
            mapping = decode(self.fram.read(self.addr(replica, slot), SLOT_SIZE))
            if mapping is not None:
                records.append((mapping.generation, slot, mapping))
        return records

    def boot(self):
        votes = []
        for replica in range(REPLICAS):
            records = self.valid(replica)
            votes.append(max(records, key=lambda item: item[0])[2] if records else None)
        counts = {}
        for mapping in votes:
            if mapping is not None:
                key = (mapping.generation, mapping.active, mapping.backup, mapping.sha256)
                counts[key] = counts.get(key, 0) + 1
        winners = [key for key, count in counts.items() if count >= 2]
        if len(winners) != 1:
            raise RuntimeError("no unique 2-of-3 journal quorum")
        return Mapping(*winners[0])

    def commit(self, mapping, cut=None):
        validate_mapping(mapping)
        current = None
        try:
            current = self.boot()
        except RuntimeError:
            # First provision is allowed only when all replicas are blank/invalid.
            if any(self.valid(replica) for replica in range(REPLICAS)):
                raise
        if current is not None:
            if current.generation == MAX_GENERATION:
                raise OverflowError("journal generation exhausted; re-provisioning required")
            if mapping.generation != current.generation + 1:
                raise ValueError("journal generation must advance by exactly one")

        body = encode(mapping)
        for replica in range(REPLICAS):
            records = self.valid(replica)
            used = {slot for _, slot, _ in records}
            if len(used) < SLOTS:
                target = next(slot for slot in range(SLOTS) if slot not in used)
            else:
                target = min(records, key=lambda item: item[0])[1]
            address = self.addr(replica, target)
            # FRAM is byte writable. Invalidate the old commit marker first,
            # write the complete body, then publish the commit marker last.
            self.fram.write(address + SLOT_SIZE - 4, INVALID, cut)
            self.fram.write(address, body, cut)
            self.fram.write(address + SLOT_SIZE - 4, COMMIT, cut)


class Controller:
    def __init__(self, nor, fram):
        self.nor, self.fram = nor, fram
        self.journal = Journal(fram)
        self.mapping = None

    def boot(self):
        mapping = self.journal.boot()
        active = self.nor.read(mapping.active * SECTOR, SECTOR)
        if hashlib.sha256(active).hexdigest() != mapping.sha256:
            backup = self.nor.read(mapping.backup * SECTOR, SECTOR)
            if hashlib.sha256(backup).hexdigest() != mapping.sha256:
                raise RuntimeError("active and backup are not trustworthy")
            raise RuntimeError("active corrupt; verified backup available for relocation")
        backup = self.nor.read(mapping.backup * SECTOR, SECTOR)
        if hashlib.sha256(backup).hexdigest() != mapping.sha256:
            raise RuntimeError("backup integrity check failed")
        self.mapping = mapping
        return mapping

    def relocate(self, destination, cut=None):
        old = self.mapping or self.journal.boot()
        validate_mapping(old)
        if not isinstance(destination, int) or not 0 <= destination < SECTOR_COUNT:
            raise ValueError("destination sector outside NOR geometry")
        if destination in (old.active, old.backup):
            raise ValueError("destination is not a spare sector")
        image = self.nor.read(old.backup * SECTOR, SECTOR)
        if hashlib.sha256(image).hexdigest() != old.sha256:
            raise RuntimeError("backup integrity failure")
        base = destination * SECTOR
        self.nor.erase(base, cut)
        for offset in range(0, SECTOR, PAGE):
            self.nor.program(base + offset, image[offset:offset + PAGE], cut)
        if hashlib.sha256(self.nor.read(base, SECTOR)).hexdigest() != old.sha256:
            raise RuntimeError("destination verification failed")
        if old.generation == MAX_GENERATION:
            raise OverflowError("journal generation exhausted")
        updated = Mapping(old.generation + 1, destination, old.backup, old.sha256)
        self.journal.commit(updated, cut)
        self.mapping = updated
        return updated


def provision():
    nor, fram = Nor(), Fram()
    image = bytes((index * 73 + 19) & 0xFF for index in range(SECTOR))
    for sector in (1, 2):
        for offset in range(0, SECTOR, PAGE):
            nor.program(sector * SECTOR + offset, image[offset:offset + PAGE])
    mapping = Mapping(1, 1, 2, hashlib.sha256(image).hexdigest())
    Journal(fram).commit(mapping)
    return nor, fram, mapping
