#!/usr/bin/env python3
"""Identifica una copia local de Jaleco Rally Big Run (Super Famicom).

Uso: python3 tools/probe_rom.py /ruta/a/tu/copia.sfc

Solo lee la copia del usuario para verificarla; no extrae ni distribuye
contenido del juego.
"""
import hashlib
import struct
import sys

EXPECTED_SHA256 = "44e1b0434c9ceed6d94f26518955597a3ad91d02d8f4270795360eb80a7f0023"
EXPECTED_SIZE = 1048576


def main(path: str) -> int:
    data = open(path, "rb").read()
    print(f"Tamaño: {len(data)} bytes")
    if len(data) % 1024 == 512:
        print("Aviso: parece tener cabecera de copiadora de 512 bytes.")
        data = data[512:]

    for name in ("md5", "sha1", "sha256"):
        print(f"{name.upper()}: {hashlib.new(name, data).hexdigest()}")

    # Cabecera LoROM en 0x7FC0; si el título no cuadra, probar HiROM 0xFFC0.
    off = 0x7FC0
    if data[off:off + 7] != b"BIG RUN":
        off = 0xFFC0
    h = data[off:off + 32]
    title = h[:21].decode("ascii", "replace").strip()
    complement, checksum = struct.unpack_from("<HH", h, 0x1C)
    print(f"Título interno: {title!r} (cabecera en {off:#x})")
    print(f"Modo de mapeo: {h[0x15]:#04x}  Tipo cartucho: {h[0x16]:#04x}")
    print(f"Tamaño ROM: 2^{h[0x17]} KiB  RAM: {h[0x18]}  País: {h[0x19]}  "
          f"Licenciatario: {h[0x1A]:#04x}  Versión: {h[0x1B]}")
    print(f"Checksum: {checksum:#06x}  Complemento: {complement:#06x}  "
          f"XOR: {complement ^ checksum:#06x}")
    print(f"Suma de bytes mod 0x10000: {sum(data) & 0xFFFF:#06x}")

    vectors = data[off + 0x20:off + 0x40]
    nmi = struct.unpack_from("<H", vectors, 0x0A)[0]
    irq = struct.unpack_from("<H", vectors, 0x0E)[0]
    reset = struct.unpack_from("<H", vectors, 0x1C)[0]
    print(f"Vectores: RESET ${reset:04X}  NMI ${nmi:04X}  IRQ ${irq:04X}")

    ok = (len(data) == EXPECTED_SIZE
          and hashlib.sha256(data).hexdigest() == EXPECTED_SHA256
          and (complement ^ checksum) == 0xFFFF)
    print("Resultado:", "COPIA CORRECTA, es la revisión objetivo."
          if ok else "NO coincide con la revisión objetivo.")
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__)
        raise SystemExit(2)
    raise SystemExit(main(sys.argv[1]))
