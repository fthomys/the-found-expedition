"""Take a vertex program out of shaders.bin and show its instructions.

    python tools/vertex_program.py USERDIR/shaders.bin                 the programs and their names
    python tools/vertex_program.py USERDIR/shaders.bin 80A92AA6        one of them, instruction by instruction
    python tools/vertex_program.py USERDIR/shaders.bin 80A92AA6 --glsl what runtime/gpu/vertex_shader.c makes of it

The name is the one FE_GPU_BATCHES writes after "program". The fields are those of
runtime/gpu/vertex_shader.c; a constant is shown as Direct3D numbers it, c0 being the
chip's 96th. shaders.bin comes from the player's disc: never commit it.
"""

import argparse
import struct
import sys
from pathlib import Path

MASK64 = (1 << 64) - 1
VECTOR = ["NOP", "MOV", "MUL", "ADD", "MAD", "DP3", "DPH", "DP4", "DST", "MIN", "MAX", "SLT", "SGE", "ARL"]
SCALAR = ["NOP", "IMV", "RCP", "RCC", "RSQ", "EXP", "LOG", "LIT"]
OUTPUTS = ["oPos", "o1", "o2", "oD0", "oD1", "oFog", "oPts", "oB0", "oB1", "oT0", "oT1", "oT2", "oT3"]


def hash_round(total, value):
    total = (total + value * 0xC2B2AE3D27D4EB4F) & MASK64
    total = ((total << 31) | (total >> 33)) & MASK64
    return (total * 0x9E3779B185EBCA87) & MASK64


def hash_bytes(data, seed=0):
    """runtime/gpu/hash.h"""
    lane = [seed, seed + 1, seed + 2, seed + 3]
    total, at = (seed + len(data)) & MASK64, 0
    while len(data) - at >= 32:
        values = struct.unpack_from("<4Q", data, at)
        lane = [hash_round(lane[i], values[i]) for i in range(4)]
        at += 32
    for value in lane:
        total = hash_round(total, value)
    while at < len(data):
        part = data[at:at + 8]
        total = hash_round(total, int.from_bytes(part.ljust(8, b"\0"), "little"))
        at += len(part)
    total ^= total >> 33
    total = (total * 0x165667B19E3779F9) & MASK64
    return total ^ (total >> 29)


def programs(path):
    """{name: words} of every vertex program in the file."""
    data, at, found = Path(path).read_bytes(), 16, {}
    while at + 8 <= len(data):
        kind, size = struct.unpack_from("<II", data, at)
        if kind == 0:
            body = data[at + 12:at + 8 + size]
            found[f"{hash_bytes(body) & 0xFFFFFFFF:08X}"] = [struct.unpack_from("<4I", body, i) for i in range(0, len(body), 16)]
        at += 8 + size
    return found


def field(ins, dword, bit, width):
    return ins[dword] >> bit & ((1 << width) - 1)


def mask(bits):
    return "." + "".join("xyzw"[i] for i in range(4) if bits & 8 >> i)


def source(ins, which):
    constant = field(ins, 1, 13, 8)
    if which == 0:
        negative, swizzle, kind, index = field(ins, 1, 8, 1), field(ins, 1, 0, 8), field(ins, 2, 26, 2), field(ins, 2, 28, 4)
    elif which == 1:
        negative, swizzle, kind, index = field(ins, 2, 25, 1), field(ins, 2, 17, 8), field(ins, 2, 11, 2), field(ins, 2, 13, 4)
    else:
        negative, swizzle, kind = field(ins, 2, 10, 1), field(ins, 2, 2, 8), field(ins, 3, 28, 2)
        index = field(ins, 2, 0, 2) << 2 | field(ins, 3, 30, 2)
    if kind == 1:
        base = f"r{index}"
    elif kind == 2:
        base = f"v{field(ins, 1, 9, 4)}"
    else:
        base = f"c[a0+{constant - 96}]" if field(ins, 3, 1, 1) else f"c{constant - 96}"
    letters = "".join("xyzw"[swizzle >> shift & 3] for shift in (6, 4, 2, 0))
    return ("-" if negative else "") + base + ("" if letters == "xyzw" else "." + letters)


def show(ins):
    vector, scalar = field(ins, 1, 21, 4), field(ins, 1, 25, 3)
    temp, vector_mask, scalar_mask = field(ins, 3, 20, 4), field(ins, 3, 24, 4), field(ins, 3, 16, 4)
    output, output_mask, from_scalar = field(ins, 3, 3, 8), field(ins, 3, 12, 4), field(ins, 3, 2, 1)
    reads = {1: (0,), 2: (0, 1), 3: (0, 2), 4: (0, 1, 2), 13: (0,)}.get(vector, (0, 1) if vector else ())
    parts = []
    if vector:
        targets = [f"r{temp}{mask(vector_mask)}"] if vector_mask else []
        if output_mask and not from_scalar:
            targets.append(OUTPUTS[output] + mask(output_mask) if output < len(OUTPUTS) else f"o?{output}")
        parts.append(f"{VECTOR[vector]} {', '.join(targets) or '-'} = {', '.join(source(ins, i) for i in reads)}")
    if scalar:
        targets = [f"r{1 if vector else temp}{mask(scalar_mask)}"] if scalar_mask else []
        if output_mask and from_scalar:
            targets.append(OUTPUTS[output] + mask(output_mask) if output < len(OUTPUTS) else f"o?{output}")
        parts.append(f"{SCALAR[scalar]} {', '.join(targets) or '-'} = {source(ins, 2)}")
    if not field(ins, 3, 11, 1) and output_mask:
        parts.append(f"(writes constant {output})")
    return " ; ".join(parts) or "NOP"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=Path)
    parser.add_argument("name", nargs="?")
    parser.add_argument("--glsl", action="store_true")
    args = parser.parse_args()
    found = programs(args.file)
    if not args.name:
        for name, words in found.items():
            print(name, len(words), "instructions")
        return
    words = found.get(args.name.upper())
    if not words:
        sys.exit(f"no program {args.name} in {args.file}")
    for number, ins in enumerate(words):
        print(f"{number:3}  {show(ins)}")


if __name__ == "__main__":
    main()
