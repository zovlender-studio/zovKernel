#!/usr/bin/env python3
"""Кладёт файл с компьютера в образ zovFS: zovput.py disk.img файл имя
QEMU в этот момент должен быть закрыт."""
import struct
import sys

BS, INODE_BLK, DATA_BLK, NINODES = 4096, 2, 10, 256

if len(sys.argv) != 4:
    sys.exit(__doc__)
image, source, name = sys.argv[1], sys.argv[2], sys.argv[3].encode()
data = open(source, "rb").read()
if len(data) > 12 * BS:
    sys.exit("файл больше 48 КБ")
if not 0 < len(name) < 60 or b" " in name:
    sys.exit("имя: от 1 до 59 байт без пробелов")

with open(image, "r+b") as f:
    def read(n):
        f.seek(n * BS)
        return bytearray(f.read(BS))

    def write(n, block):
        f.seek(n * BS)
        f.write(bytes(block).ljust(BS, b"\0"))

    sup = read(0)
    if sup[:6] != b"ZOVFS\0":
        sys.exit("это не zovFS: сначала выполни mkfs в zovKernel")
    nblocks = struct.unpack_from("<I", sup, 12)[0]
    bitmap = read(1)
    root = struct.unpack_from("<I", read(INODE_BLK), 8)[0]
    directory = read(root)

    def inode(n):
        block = read(INODE_BLK + n // 32)
        return block, (n % 32) * 128

    slot = free = None
    for off in range(0, BS, 64):
        n = struct.unpack_from("<I", directory, off)[0]
        if n and directory[off + 4:off + 64].split(b"\0")[0] == name:
            slot = off
        elif not n and free is None:
            free = off

    if slot is not None:  # замена: освобождаем старые блоки
        number = struct.unpack_from("<I", directory, slot)[0]
        block, at = inode(number)
        for b in struct.unpack_from("<12I", block, at + 8):
            if DATA_BLK <= b < nblocks:
                bitmap[b // 8] &= ~(1 << (b % 8)) & 0xFF
    else:
        slot = free
        number = next((n for n in range(1, NINODES)
                       if not struct.unpack_from("<I", *inode(n))[0]), None)
        if slot is None or number is None:
            sys.exit("нет места в каталоге")

    count = (len(data) + BS - 1) // BS
    blocks = [b for b in range(DATA_BLK, nblocks)
              if not bitmap[b // 8] & (1 << (b % 8))][:count]
    if len(blocks) < count:
        sys.exit("нет свободных блоков")
    for i, b in enumerate(blocks):
        bitmap[b // 8] |= 1 << (b % 8)
        write(b, data[i * BS:(i + 1) * BS])

    block, at = inode(number)
    block[at:at + 128] = struct.pack("<II12I", 1, len(data),
                                     *(blocks + [0] * (12 - count))).ljust(128, b"\0")
    write(INODE_BLK + number // 32, block)
    directory[slot:slot + 64] = struct.pack("<I60s", number, name)
    write(root, directory)
    write(1, bitmap)

print(f"{name.decode()}: {len(data)} байт записано в {image}")
