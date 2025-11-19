# Panasonic WhisperGreen UART Notes

## Bus framing

- Saleae captures show 8-bit data with even parity and one stop bit at 4800 baud.
- Frames are delimited by the ASCII control characters `STX` (`0x02`) and `ETX` (`0x03`).
- Between `STX` and `ETX` the payload is ten ASCII hex digits (`[0-9A-F]`) representing five binary bytes.
- A single binary checksum byte follows `ETX`.

```
0x02 | d0 d1 d2 d3 d4 d5 d6 d7 d8 d9 | 0x03 | checksum
```

Where `d0…d9` are ASCII characters. Pairs `(d1 d0)…(d9 d8)` form five bytes `B0…B4` (first nibble is least significant).

## Direction conventions

The Saleae annotations label the fan as `RX UART (to ESP)` and the WP100PBA module as `TX UART (From ESP)`. Throughout the code we map:

- `fan->module` → Panasonic indoor unit to WP100PBA.
- `module->fan` → WP100PBA to indoor unit.

## Observed packet families

All packets observed so far carry exactly five payload bytes. The first byte (`B0`) acts as a group identifier.

| Group | Direction      | Typical payloads (hex) | Notes |
|-------|----------------|------------------------|-------|
| `0x01` | fan→module | `01 00 XX 00 YY` | Register snapshots. `XX` is the register address, `YY` the value. |
| `0x31` | fan→module | `31 01 02 00 00`, `31 02 01 00 00` | Alternates between two values once per heartbeat cycle. |
| `0x21` / `0x23` | fan→module | `21 33 03 13 03`, `23 00 00 00 00` | Rare, observed when the user manipulates controls. |
| `0x33` | fan→module | `33 D9 00 00 00` → `33 4E 00 00 00` | Fan speed / airflow telemetry (raw ramp that settles once the requested preset is reached). |
| `0x34` | fan→module | `34 23 00 00 00`, `34 22 00 00 00` | Power telemetry (see below for encoding). |
| `0x15` | fan→module | `15 02 32 00 02`, `15 03 28 00 01` | Event records. Seen when buttons are pressed; bytes 1–2 look like event codes and bytes 3–4 form a 16-bit payload. |
| `0x61` | fan→module | `61 00 00 00 00` | Rare; likely another status word. |
| `0x00` / `0x20` / `0x02` / `0x22` / `0x05` / `0x06` / `0x0A` | module→fan | Commands transmitted by the WP100PBA during startup and polling. Only the first two bytes are non-zero in the captures so far. |

### Example sequence when pressing the “off” button

```
fan->module 33 D9 00 00 00   (checksum 0x18)
fan->module 34 23 00 00 00   (checksum 0x5A)
fan->module 33 D7 00 00 00   (checksum 0xF1)
fan->module 34 23 00 00 00   (checksum 0x5A)
fan->module 33 D6 00 00 00   (checksum 0xE1)
fan->module 34 23 00 00 00   (checksum 0x5A)
fan->module 53 D5 00 00 00   (checksum 0xD1)
fan->module 34 22 00 00 00   (checksum 0x6B)
fan->module 15 02 32 00 02   (checksum 0x9F)
fan->module 15 03 28 00 01   (checksum 0x0F)
```

The middle byte of the `0x33` packets decreases as the fan slows, while the paired `0x34` packet changes once the fan transitions to a different state. The `0x15` packets mark the user action and accompanying status.

### Group `0x10`: register reports

`0x10` packets always follow the pattern `10 00 <register> 00 <value>`. The register byte acts like an address; the value is usually `0x00` or `0x10`. New captures reveal at least ten addresses that flip to `0x10` in direct response to the module selecting specific presets or timer lengths.

| Register | Observed behaviour | Example capture |
|----------|-------------------|-----------------|
| `0x32` | Baseline heartbeat, always returns to `0x00`. | Most captures |
| `0x00` | Set when the fan is commanded to the 0 CFM preset. | `set to 0…110 cfm` |
| `0x1E` | First non-zero preset (≈30 CFM). | `set to 0…110 cfm` |
| `0x28` | Second preset (≈40 CFM). | `set to 0…110 cfm` |
| `0x3C` | Third preset (≈60 CFM). | `set to 0…110 cfm` |
| `0x46` | Fourth preset (≈70 CFM). | `set to 0…110 cfm` |
| `0x50` | Fifth preset (≈80 CFM). | `set to 0…110 cfm` |
| `0x5A` | Sixth preset (≈90 CFM). | `set to 0…110 cfm` |
| `0x64` | Used when the timer buttons are pressed (20/40/60 min boost). | `20 min 40 min 60 min on` |
| `0x6E` | High-speed / boost preset and default at power-up. | `boost 20min`, `plug in power on` |

Registers generally flip to `0x10` shortly after a `module->fan` command, then fall back to `0x00` when the next preset is selected.

### Group `0x33`/`0x34`: telemetry details

`0x33` frames ramp quickly whenever the fan changes presets, then plateau once the requested airflow is reached. The behaviour matches “fan speed” (or a directly proportional RPM/CFM value) much more closely than the wattage shown in the Swidget app. When the fan sits at a fixed preset, `0x33` remains almost constant even as the load on the blower changes.

`0x34` frames, in contrast, continue to rise and fall with the electrical load even while `0x33` is flat. A good example is `power ramp up and down.sal.csv`: `0x33` hits a plateau after ~55 s, while `0x34` keeps climbing until the duct is fully restricted, then backs off in step with the real-time wattage reported by the Swidget module.

The encoding for the power mantissa looks like:

```
mantissa = ((B2 & 0x0F) << 8) | B1          // 12-bit value (range 0…~1600 seen so far)
```

The mantissa scales linearly with measured watts; 38 W corresponds to a mantissa of ~960 in the ramp capture. A configurable multiplier in the ESPHome component allows calibrating the final wattage (the current default of 0.04 yields ≈38 W for mantissa 960). Bytes 3–4 of the packet are still zero in all power captures observed so far.

### Group `0x15`: event payloads

Event packets fall into two sub-types:

- `15 02 <register> <hi> <lo>` — emitted immediately after the module transmits a `00 05 …` command. The `<hi><lo>` field is binary-coded decimal (BCD). Examples: `0x0002` after selecting the 20 CFM minimum, `0x0008` after triggering the boost preset.
- `15 03 <register> <hi> <lo>` — confirmation/status packets. `0x03` events referencing register `0x28` with data `0x0001` appear during occupancy transitions, while register `0x64` with data `0x0007` records a 70-minute timer selection (BCD `0x07` → decimal 7 × 10 minutes).

### Module commands (`module->fan` group `0x00`)

The Wi-Fi module drives the fan by sending `00 05 xx 01 01` (or `00 05 00 00 01`) packets in sequence. The third byte `xx` increments with each higher preset:

```
00 05 00 00 01  -> 0 CFM preset (register 0x00 set)
00 05 01 01 01  -> ~40 CFM preset (register 0x28 set)
00 05 07 01 01  -> Timer/boost mode (register 0x64 set)
00 05 08 01 01  -> High-speed/boost preset (register 0x6E set)
```

Each command is followed by a pair of `15` events (`0x02` then `0x03`) and the corresponding `0x10` register flipping to `0x10`.

## Checksum behaviour

The checksum is **not** a simple two’s complement of the payload sum, but it is closely related:

- Let `S = (B0 + B1 + B2 + B3 + B4) mod 256`.
- Let `C = (-S) mod 256` (two’s complement of the sum).
- The transmitted checksum is `checksum = (C + offset) mod 256`, where `offset` depends on the packet type.

Examples:

| Payload | Sum `S` | Two’s complement `C` | Offset | Checksum |
|---------|---------|----------------------|--------|----------|
| `01 00 23 00 00` | `0x24` | `0xDC` | `0x20` | `0xFC` |
| `31 01 02 00 00` | `0x34` | `0xBD` | `0x40` | `0xFD` |
| `33 CD 00 00 00` | `0x00` | `0x00` | `0xFB` | `0xFB` |
| `43 32 00 00 00` | `0x75` | `0x8B` | `0x6F` | `0xFA` |
| `51 20 23 00 20` | `0xB4` | `0x4C` | `0xAD` | `0xF9` |

The offset is consistent per message variant, suggesting it may encode additional metadata (priority, origin, or similar). The current library reports the offset so we can continue investigating with new captures.

## Remaining unknowns / next steps

- Derive the exact checksum algorithm (identify how each packet family chooses its offset).
- Confirm the serial configuration on the hardware (baud rate, parity) with direct probing.
- Map packet groups to fan functions by capturing more scenarios (timer changes, humidity sensor updates, multiple speed settings).
- Determine whether payload bytes 3–4 ever carry non-zero values outside the `0x15` event packets.

The CLI tool can be used to diff new captures and extend this document as more behaviour is understood.




