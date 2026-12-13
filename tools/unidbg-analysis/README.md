# unidbg analysis tools

Bit-level reverse-engineering tools used to compare the clean-room encoder
against Huawei's `libl2hcV2.so`. Migrated from the original CodecInjector
`clearroom` branch (`.cache/cleanroom-playback/`) so the 96 kHz work can
continue on a fresh machine.

## What is here

- **`bitmatch96.c`** — the authoritative frame-level A/B tester. Builds an
  aarch64 executable that dlopens both `.so` files, encodes the same PCM, and
  compares output byte-by-byte. Use `bitmatch96v3` semantics: the right-channel
  second tone is fixed at **800 Hz** (`F2R` env overrides). A broken variant
  once used `f2*0.8`, which made every DIFF compare two different signals —
  do not reintroduce that.
  ```sh
  clang --target=aarch64-linux-android24 -O2 -lm -o bitmatch96v3 bitmatch96.c
  adb push bitmatch96v3 /data/local/tmp/ && adb shell chmod 777 /data/local/tmp/bitmatch96v3
  adb shell 'cd /data/local/tmp && F1=440 F2=1200 A1=0.5 A2=0.3 \
    ./bitmatch96v3 /data/local/tmp/libl2hcV2_huawei.so /data/local/tmp/libl2hc_clean.so \
    96000 960 320 out_h.bin out_c.bin'
  ```
- **`L2hcPipeline.java` / `L2hc4Cfg.java`** — unidbg harnesses that hook Huawei's
  encoder internals (QuantMDCT, CalcPsyScale, PackMDCTRes, CountBitsExact, …)
  and dump SF/BD/QS, instruction streams, and gain-loop state.
- **`trace_clean.c`** — emits the clean encoder's `PackBits` instruction stream
  (`val/len` pairs) for bit-level diff against Huawei's `packbits.csv`.
- **`bitcount_model.py`** — Python model of Huawei's bit packing, for searching
  scale/gain candidates offline.
- **`dump_*.sh`, `build_trace.sh`, `trace_latest.sh`** — remote helpers that run
  on the Ubuntu analysis box (see the handover doc for connection details).
- **`*.csv`, `*.txt`** — ground-truth dumps (Huawei spec, BD/QS, pack instruction
  streams, table values). Treat these as reference data.

## Dependencies (on the analysis box)

- unidbg + HookZz at `~/l2hc_re/unidbg` (classpath saved in `/tmp/l2hc_cp.txt`
  on that machine)
- Huawei `libl2hcV2.so` (proprietary, **not** in this repo) at
  `~/l2hc_re/libl2hcV2_huawei.so`
- Android NDK clang for the on-device C tools
- A rooted Android device with the so pushed to `/data/local/tmp/`

See `docs/HANDOVER.md` (in this repo) for machine/network setup and the current
technical status.
