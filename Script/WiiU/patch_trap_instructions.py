#!/usr/bin/env python3
"""Replaces conditional PowerPC trap instructions with nop in the executable sections of a linked ELF.

Cemu 2.6 hangs the emulated thread on trap-word instructions (tw, twi, tweq, ...) even when the trap
condition is false. GCC emits them for conditional __builtin_trap(), for example the use count overflow check in
every libstdc++ std::shared_ptr copy, and prebuilt libraries (libstdc++, wut, CafeGLSL) contain them too. The
overflow checks never fire in normal use, so a nop keeps the behavior. The unconditional trap (TO = 31) is left
alone, reaching it is a crash on purpose.

usage: patch_trap_instructions.py <file.elf>        patches the file in place, prints the number of words
       patch_trap_instructions.py --self-test        checks the instruction matcher
"""
import struct
import sys

NOP = 0x60000000
SHF_EXECINSTR = 0x4
SHT_PROGBITS = 1


def is_conditional_trap(word: int) -> bool:
    """True for tw/twi whose trap condition is not "always" (TO != 31)."""
    primary = word >> 26
    to_field = (word >> 21) & 0x1F
    if to_field == 31:
        return False
    if primary == 3:  # twi TO,RA,SI
        return True
    # tw TO,RA,RB: primary 31, extended opcode 4, Rc 0
    return primary == 31 and ((word >> 1) & 0x3FF) == 4 and (word & 1) == 0


def patch_elf(data: bytearray) -> int:
    """Patches data in place and returns how many instruction words were replaced."""
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 2:
        raise ValueError("not a 32-bit big-endian ELF file")
    shoff = struct.unpack_from(">I", data, 0x20)[0]
    shentsize, shnum = struct.unpack_from(">HH", data, 0x2E)
    if shoff == 0 or shentsize < 40 or shoff + shentsize * shnum > len(data):
        raise ValueError("invalid section header table")

    patched = 0
    for index in range(shnum):
        base = shoff + index * shentsize
        sh_type, sh_flags, _addr, offset, size = struct.unpack_from(">IIIII", data, base + 4)
        if sh_type != SHT_PROGBITS or not sh_flags & SHF_EXECINSTR:
            continue
        if offset + size > len(data):
            raise ValueError(f"section {index} is outside the file")
        for position in range(offset, offset + (size & ~3), 4):
            word = struct.unpack_from(">I", data, position)[0]
            if is_conditional_trap(word):
                struct.pack_into(">I", data, position, NOP)
                patched += 1
    return patched


def self_test() -> None:
    # Encodings taken from the disassembly of the real binary: tweq r10,r9 and tweq r8,r10.
    cases = {
        0x7C8A4808: True,   # tweq r10,r9 (TO=4, RA=10, RB=9)
        0x7C885008: True,   # tweq r8,r10
        0x7FE00008: False,  # trap = tw 31,0,0 (unconditional)
        0x0C0A0000: True,   # twi 0,r10,0
        0x7C000378: False,  # mr r0,r0 (or r0,r0,r0): not a trap
        0x60000000: False,  # nop
        0x7D404828: False,  # lwarx
    }
    for word, expected in cases.items():
        assert is_conditional_trap(word) is expected, hex(word)
    print("self test ok")


def main() -> int:
    if len(sys.argv) == 2 and sys.argv[1] == "--self-test":
        self_test()
        return 0
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    with open(sys.argv[1], "rb") as handle:
        data = bytearray(handle.read())
    count = patch_elf(data)
    with open(sys.argv[1], "wb") as handle:
        handle.write(data)
    print(f"patch_trap_instructions: replaced {count} conditional trap instructions in {sys.argv[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
