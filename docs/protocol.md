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
| `0x01` | fan→module | `01 00 XX 00 YY` | Register snapshots. `XX` is the register address, `YY` the value. |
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

### Group `0x01`: register reports

`0x01` packets always follow the pattern `01 00 <register> 00 <value>`. The register byte acts like an address; the value is usually `0x00` or `0x01`. New captures reveal at least ten addresses that flip to `0x01` in direct response to the module selecting specific presets or timer lengths.

| Register | Observed behaviour | Example capture |
|----------|-------------------|-----------------|
| `0x23` | Baseline heartbeat, always returns to `0x00`. | Most captures |
| `0x00` | Set when the fan is commanded to the 0 CFM preset. | `set to 0…110 cfm` |
| `0xE1` | First non-zero preset (≈30 CFM). | `set to 0…110 cfm` |
| `0x82` | Second preset (≈40 CFM). | `set to 0…110 cfm` |
| `0xC3` | Third preset (≈60 CFM). | `set to 0…110 cfm` |
| `0x64` | Fourth preset (≈70 CFM). | `set to 0…110 cfm` |
| `0x05` | Fifth preset (≈80 CFM). | `set to 0…110 cfm` |
| `0xA5` | Sixth preset (≈90 CFM). | `set to 0…110 cfm` |
| `0x46` | Used when the timer buttons are pressed (20/40/60 min boost). | `20 min 40 min 60 min on` |
| `0xE6` | High-speed / boost preset and default at power-up. | `boost 20min`, `plug in power on` |

Registers generally flip to `0x01` shortly after a `module->fan` command, then fall back to `0x00` when the next preset is selected.

### Group `0x33`/`0x43`: telemetry details

The second byte of `0x33` remains the best real-time indicator of fan output. Two additional observations from the new captures:

- The third byte toggles between `0x00` and `0x10`. A non-zero value appears whenever the fan is executing a timed boost (`20 min 40 min 60 min on`) or during preset sweeps, suggesting flag bits for control mode.
- The paired `0x43` packet shares the same cadence and mirrors large transitions (e.g. when `0x33` jumps from `0xDD` to `0x0E`, `0x43` moves from `0x32` to `0x42`).

### Group `0x51`: event payloads

Event packets fall into two sub-types:

- `51 20 <register> <hi> <lo>` — emitted immediately after the module transmits a `00 50 …` command. The `<hi><lo>` field is binary-coded decimal (BCD). Examples: `0x0020` after selecting the 20 CFM minimum, `0x0080` after triggering the boost preset.
- `51 30 <register> <hi> <lo>` — confirmation/status packets. `0x30` events referencing register `0x82` with data `0x0010` appear during occupancy transitions, while register `0x46` with data `0x0070` records a 70-minute timer selection (BCD `0x70` → decimal 70).

### Module commands (`module->fan` group `0x00`)

The Wi-Fi module drives the fan by sending `00 50 xx 10 10` (or `00 50 00 00 10`) packets in sequence. The third byte `xx` increases by `0x10` with each higher preset:

```
00 50 00 00 10  -> 0 CFM preset (register 0x00 set)
00 50 10 10 10  -> ~40 CFM preset (register 0x82 set)
00 50 70 10 10  -> Timer/boost mode (register 0x46 set)
00 50 80 10 10  -> High-speed/boost preset (register 0xE6 set)
```

Each command is followed by a pair of `51` events (`0x20` then `0x30`) and the corresponding `0x01` register flip to `0x01`.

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




