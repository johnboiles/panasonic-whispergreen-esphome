# Panasonic WhisperGreen UART Notes

## Bus framing

- Saleae captures show 7-bit data with even parity and one stop bit (Saleae flags the first captured byte with a parity error when the capture begins mid-frame).
- Frames are delimited by the ASCII control characters `STX` (`0x02`) and `ETX` (`0x03`).
- Between `STX` and `ETX` the payload is ten ASCII hex digits (`[0-9A-F]`) representing five binary bytes.
- A single binary checksum byte follows `ETX`.

```
0x02 | d0 d1 d2 d3 d4 d5 d6 d7 d8 d9 | 0x03 | checksum
```

Where `d0…d9` are ASCII characters. Pairs `(d0 d1)…(d8 d9)` form five bytes `B0…B4`.

## Direction conventions

The Saleae annotations label the fan as `RX UART (to ESP)` and the WP100PBA module as `TX UART (From ESP)`. Throughout the code we map:

- `fan->module` → Panasonic indoor unit to WP100PBA.
- `module->fan` → WP100PBA to indoor unit.

## Observed packet families

All packets observed so far carry exactly five payload bytes. The first byte (`B0`) acts as a group identifier.

| Group | Direction      | Typical payloads (hex) | Notes |
|-------|----------------|------------------------|-------|
| `0x01` | fan→module | `01 00 23 00 00` | Appears every 300 ms as a heartbeat. Byte2 (`0x23`) looks like a register ID. |
| `0x13` | fan→module | `13 10 20 00 00`, `13 20 10 00 00` | Alternates between two values once per heartbeat cycle. |
| `0x21` / `0x23` | fan→module | `21 33 03 13 03`, `23 00 00 00 00` | Rare, observed when the user manipulates controls. |
| `0x33` | fan→module | `33 CD 00 00 00` → `33 4D 00 00 00` | Byte1 tracks fan speed / state. It ramps down after pressing “off”. |
| `0x43` | fan→module | `43 32 00 00 00`, `43 22 00 00 00` | Secondary status; the second byte changes alongside `0x33` packets. |
| `0x51` | fan→module | `51 20 23 00 20`, `51 30 82 00 10` | Event records. Seen when buttons are pressed; bytes 1–2 look like event codes and bytes 3–4 form a 16-bit payload. |
| `0x61` | fan→module | `61 00 00 00 00` | Rare; likely another status word. |
| `0x00` / `0x02` / `0x20` / `0x22` / `0x50` / `0x60` / `0xA0` | module→fan | Commands transmitted by the WP100PBA during startup and polling. Only the first two bytes are non-zero in the captures so far. |

### Example sequence when pressing the “off” button

```
fan->module 33 9D 00 00 00   (checksum 0x81)
fan->module 43 32 00 00 00   (checksum 0xFA)
fan->module 33 7D 00 00 00   (checksum 0x8F)
fan->module 43 32 00 00 00   (checksum 0xFA)
fan->module 33 6D 00 00 00   (checksum 0x8E)
fan->module 43 32 00 00 00   (checksum 0xFA)
fan->module 35 5D 00 00 00   (checksum 0x8D)
fan->module 43 22 00 00 00   (checksum 0xFB)
fan->module 51 20 23 00 20   (checksum 0xF9)
fan->module 51 30 82 00 10   (checksum 0xF0)
```

The middle byte of the `0x33` packets decreases as the fan slows, while the paired `0x43` packet changes once the fan transitions to a different state. The `0x51` packets mark the user action and accompanying status.

## Checksum behaviour

The checksum is **not** a simple two’s complement of the payload sum, but it is closely related:

- Let `S = (B0 + B1 + B2 + B3 + B4) mod 256`.
- Let `C = (-S) mod 256` (two’s complement of the sum).
- The transmitted checksum is `checksum = (C + offset) mod 256`, where `offset` depends on the packet type.

Examples:

| Payload | Sum `S` | Two’s complement `C` | Offset | Checksum |
|---------|---------|----------------------|--------|----------|
| `01 00 23 00 00` | `0x24` | `0xDC` | `0x20` | `0xFC` |
| `13 10 20 00 00` | `0x43` | `0xBD` | `0x40` | `0xFD` |
| `33 CD 00 00 00` | `0x00` | `0x00` | `0xFB` | `0xFB` |
| `43 32 00 00 00` | `0x75` | `0x8B` | `0x6F` | `0xFA` |
| `51 20 23 00 20` | `0xB4` | `0x4C` | `0xAD` | `0xF9` |

The offset is consistent per message variant, suggesting it may encode additional metadata (priority, origin, or similar). The current library reports the offset so we can continue investigating with new captures.

## Remaining unknowns / next steps

- Derive the exact checksum algorithm (identify how each packet family chooses its offset).
- Confirm the serial configuration on the hardware (baud rate, parity) with direct probing.
- Map packet groups to fan functions by capturing more scenarios (timer changes, humidity sensor updates, multiple speed settings).
- Determine whether payload bytes 3–4 ever carry non-zero values outside the `0x51` event packets.

The CLI tool can be used to diff new captures and extend this document as more behaviour is understood.




