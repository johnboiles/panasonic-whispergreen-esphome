# Panasonic WhisperGreen UART Toolkit

Utilities for analysing the packets exchanged between a Panasonic WhisperGreen FV-0511VKSL3 ventilation fan and the WP100PBA Wi-Fi module.

## Contents

- `include/` and `src/`: C++ library for parsing Saleae CSV captures and representing fan packets.
- `apps/whispergreen-dump`: Command line tool that prints a human readable view of capture files.
- `docs/protocol.md`: Notes gathered from the current captures.
- `captures/`: Saleae captures provided for reference.

## Building

```
cmake -S . -B build
cmake --build build
```

The `whispergreen-dump` executable will appear in `build/apps/`.

## Usage

```
./build/apps/whispergreen-dump captures/power\ on.sal.csv
```

Output includes per-packet timing, direction, payload bytes, checksum analysis, and the current best-effort interpretation. Summaries at the end of each run show packet frequencies. Re-run the tool on future captures to spot new packet types quickly.

## Next steps

Review `docs/protocol.md` for the open questions about the checksum and remaining unknown packet fields. The code is structured so we can add dedicated decoders for each packet family as we gather more evidence.




