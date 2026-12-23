# Identidad de la revisión objetivo

Identificada el 2026-12-18 a partir de la copia legal de Ivan, usada solo
localmente para identificación y pruebas. La ROM no forma parte de este
repositorio ni de ninguna entrega.

## Archivo

| Campo | Valor |
|---|---|
| Tamaño | 1.048.576 bytes (`0x100000`, 8 Mbit) |
| Cabecera de copiadora (512 B) | No |
| MD5 | `dfe85cf6edfa7cc5ef63020d45775e81` |
| SHA-1 | `d79896f4ad042961a6b0111cee2f6e425c253059` |
| SHA-256 | `44e1b0434c9ceed6d94f26518955597a3ad91d02d8f4270795360eb80a7f0023` |

## Cabecera interna (LoROM, offset `0x7FC0`)

| Campo | Valor |
|---|---|
| Título | `BIG RUN` |
| Modo de mapeo (`0xFFD5`) | `0x20` — LoROM, velocidad lenta (2,68 MHz) |
| Tipo de cartucho (`0xFFD6`) | `0x00` — solo ROM, sin chip especial |
| Tamaño ROM (`0xFFD7`) | `0x0A` — 2^10 KiB = 1 MiB |
| Tamaño RAM (`0xFFD8`) | `0x00` — sin SRAM |
| País (`0xFFD9`) | `0x00` — Japón |
| Licenciatario (`0xFFDA`) | `0x0A` |
| Versión (`0xFFDB`) | `0` |
| Complemento (`0xFFDC`) | `0xA8FE` |
| Checksum (`0xFFDE`) | `0x5701` |

Comprobaciones: complemento XOR checksum = `0xFFFF`, y la suma de todos los
bytes del archivo módulo `0x10000` es `0x5701`, coincidiendo con el checksum
interno. Copia íntegra y sin modificar.

## Vectores

| Vector | Dirección |
|---|---|
| RESET (emulación, `0xFFFC`) | `$8000` |
| NMI (nativo, `0xFFEA`) | `$B032` |
| IRQ (nativo, `0xFFEE`) | `$B046` |
| Resto | `$FFFF` (sin usar) |

Puntos de entrada para el analizador: reset en banco `$00:$8000`, NMI en
`$00:$B032` e IRQ en `$00:$B046`.

## Conclusión

Revisión única y sencilla para recompilar: LoROM de 1 MiB, sin coprocesador y
sin SRAM. Es la revisión que el launcher debe aceptar por SHA-256; cualquier
otra revisión se rechaza hasta identificarla y añadirla explícitamente.
